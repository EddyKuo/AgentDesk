// Reads the Windows clipboard for a terminal paste: dropped-file lists, Unicode text, images.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include <windows.h>

#include <fstream>

#include <shellapi.h>
#include <wincodec.h>
#include <wrl/client.h>

#include "agentdesk/platform/win/error.hpp"
#include "agentdesk/ui/clipboard.hpp"

namespace agentdesk::ui {

namespace {

// Another program may hold the clipboard for a moment.
bool open_clipboard() {
    for (int attempt = 0; attempt < 5; ++attempt) {
        if (OpenClipboard(nullptr) != FALSE)
            return true;
        Sleep(10);
    }
    return false;
}

UINT png_format() {
    static const UINT kPng = RegisterClipboardFormatW(L"PNG");
    return kPng;
}

// The clipboard's own PNG bytes (browsers, Snipping Tool), alpha kept.
bool write_png_bytes(const std::filesystem::path& file) {
    const UINT png = png_format();
    if (png == 0 || IsClipboardFormatAvailable(png) == FALSE)
        return false;
    HANDLE h = GetClipboardData(png);
    if (h == nullptr)
        return false;
    const auto* bytes = static_cast<const char*>(GlobalLock(h));
    if (bytes == nullptr)
        return false;
    const SIZE_T size = GlobalSize(h);
    bool ok = false;
    {
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        out.write(bytes, static_cast<std::streamsize>(size));
        ok = size > 0 && out.good();
    }
    GlobalUnlock(h);
    return ok;
}

// A bitmap (Windows makes CF_BITMAP from CF_DIB / CF_DIBV5), encoded as PNG with WIC. Screenshots'
// DIBs often carry an alpha of 0, so alpha is ignored.
bool write_bitmap_png(const std::filesystem::path& file) {
    using Microsoft::WRL::ComPtr;
    if (IsClipboardFormatAvailable(CF_BITMAP) == FALSE)
        return false;
    auto* bmp = static_cast<HBITMAP>(GetClipboardData(CF_BITMAP));
    if (bmp == nullptr)
        return false;
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    bool ok = false;
    {
        ComPtr<IWICImagingFactory> factory;
        ComPtr<IWICBitmap> bitmap;
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapEncoder> encoder;
        ComPtr<IWICBitmapFrameEncode> frame;
        UINT w = 0;
        UINT h = 0;
        WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
        ok = SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                        IID_PPV_ARGS(&factory))) &&
             SUCCEEDED(factory->CreateBitmapFromHBITMAP(bmp, nullptr, WICBitmapIgnoreAlpha, &bitmap)) &&
             SUCCEEDED(bitmap->GetSize(&w, &h)) && w > 0 && h > 0 &&
             SUCCEEDED(factory->CreateStream(&stream)) &&
             SUCCEEDED(stream->InitializeFromFilename(file.c_str(), GENERIC_WRITE)) &&
             SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) &&
             SUCCEEDED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) &&
             SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) && SUCCEEDED(frame->Initialize(nullptr)) &&
             SUCCEEDED(frame->SetSize(w, h)) && SUCCEEDED(frame->SetPixelFormat(&format)) &&
             SUCCEEDED(frame->WriteSource(bitmap.Get(), nullptr)) && SUCCEEDED(frame->Commit()) &&
             SUCCEEDED(encoder->Commit());
    }
    if (SUCCEEDED(init))
        CoUninitialize();
    return ok;
}

}  // namespace

ClipboardContent read_clipboard() {
    ClipboardContent out;
    if (!open_clipboard())
        return out;
    try {
        if (IsClipboardFormatAvailable(CF_HDROP)) {
            if (HANDLE h = GetClipboardData(CF_HDROP); h != nullptr) {
                if (auto* drop = static_cast<HDROP>(GlobalLock(h)); drop != nullptr) {
                    const UINT n = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
                    for (UINT i = 0; i < n; ++i) {
                        std::wstring path(DragQueryFileW(drop, i, nullptr, 0), L'\0');
                        DragQueryFileW(drop, i, path.data(), static_cast<UINT>(path.size() + 1));
                        if (!path.empty())
                            out.files.push_back(platform::win::to_utf8(path));
                    }
                    GlobalUnlock(h);
                }
            }
        }
        if (IsClipboardFormatAvailable(CF_UNICODETEXT)) {
            if (HANDLE h = GetClipboardData(CF_UNICODETEXT); h != nullptr) {
                if (const auto* w = static_cast<const wchar_t*>(GlobalLock(h)); w != nullptr) {
                    const std::size_t cap = GlobalSize(h) / sizeof(wchar_t);
                    std::size_t len = 0;
                    while (len < cap && w[len] != L'\0')
                        ++len;
                    out.text = platform::win::to_utf8(std::wstring_view(w, len));
                    GlobalUnlock(h);
                }
            }
        }
        const UINT png = png_format();
        out.image = IsClipboardFormatAvailable(CF_DIB) || IsClipboardFormatAvailable(CF_DIBV5) ||
                    IsClipboardFormatAvailable(CF_BITMAP) || (png != 0 && IsClipboardFormatAvailable(png));
    } catch (const std::exception&) {
        // Invalid UTF-16 on the clipboard: treat that part as absent.
    }
    CloseClipboard();
    return out;
}

bool save_clipboard_image(const std::filesystem::path& file) {
    if (!open_clipboard())
        return false;
    const bool ok = write_png_bytes(file) || write_bitmap_png(file);
    CloseClipboard();
    return ok;
}

}  // namespace agentdesk::ui
