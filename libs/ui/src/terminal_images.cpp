// TerminalImages: fetching, decoding and scaling the images of terminals, and their textures.
#include "agentdesk/ui/terminal_images.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>

#include <plutovg/plutovg.h>

#include "agentdesk/ui/imgui_adapter.hpp"

namespace agentdesk::ui {

namespace {

constexpr int kMaxTextureSide = 8192;  // every graphics card we run on takes this
constexpr double kKeepSeconds = 10.0;  // an image not drawn for this long is let go
constexpr double kRetrySeconds = 2.0;

struct Pixel {
    std::uint32_t r, g, b, a;  // colours multiplied by alpha
};

// Averages `shrink` x `shrink` pixels into each of the result's.
template <typename At>
DecodedImage shrink_pixels(int width, int height, int shrink, const At& at) {
    DecodedImage out;
    out.width = (width + shrink - 1) / shrink;
    out.height = (height + shrink - 1) / shrink;
    out.shrunk = shrink;
    out.rgba.resize(static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height) * 4);
    unsigned char* to = out.rgba.data();
    for (int oy = 0; oy < out.height; ++oy) {
        const int y1 = std::min(height, (oy + 1) * shrink);
        for (int ox = 0; ox < out.width; ++ox, to += 4) {
            const int x1 = std::min(width, (ox + 1) * shrink);
            std::array<std::uint64_t, 4> sum{};
            std::uint64_t n = 0;
            for (int y = oy * shrink; y < y1; ++y)
                for (int x = ox * shrink; x < x1; ++x, ++n) {
                    const Pixel p = at(x, y);
                    sum[0] += p.r;
                    sum[1] += p.g;
                    sum[2] += p.b;
                    sum[3] += p.a;
                }
            // A transparent pixel has no colour of its own, so it must not darken its neighbours.
            for (std::size_t c = 0; c < 3; ++c)
                to[c] = sum[3] == 0 ? 0
                                    : static_cast<unsigned char>(
                                          std::min<std::uint64_t>(255, (sum[c] * 255 + sum[3] / 2) / sum[3]));
            to[3] = static_cast<unsigned char>((sum[3] + n / 2) / n);
        }
    }
    return out;
}

bool png_has_size(std::string_view file, int width, int height) {
    static constexpr std::string_view kStart("\x89PNG\r\n\x1a\n\0\0\0\rIHDR", 16);
    if (file.size() < 33 || !file.starts_with(kStart))
        return false;
    const auto number = [&](std::size_t at) {
        std::uint32_t v = 0;
        for (std::size_t i = 0; i < 4; ++i)
            v = (v << 8) | static_cast<unsigned char>(file[at + i]);
        return v;
    };
    return number(16) == static_cast<std::uint32_t>(width) &&
           number(20) == static_cast<std::uint32_t>(height);
}

}  // namespace

int shrink_for(double scale) {
    if (!(scale > 0.0) || scale >= 1.0)
        return 1;
    return static_cast<int>(std::min(1.0 / scale + 1e-6, static_cast<double>(terminal::kMaxImageSide)));
}

std::optional<DecodedImage> decode_terminal_image(const terminal::TerminalImage& image, int shrink) {
    const int w = image.width, h = image.height;
    if (w < 1 || h < 1 || w > terminal::kMaxImageSide || h > terminal::kMaxImageSide ||
        static_cast<std::int64_t>(w) * h > terminal::kMaxImagePixels)
        return std::nullopt;
    shrink = std::max({shrink, 1, (std::max(w, h) + kMaxTextureSide - 1) / kMaxTextureSide});
    if (image.format == terminal::ImageFormat::kPng) {
        if (!png_has_size(image.data, w, h) || image.data.size() > terminal::kMaxImageBytes)
            return std::nullopt;
        const std::unique_ptr<plutovg_surface_t, decltype(&plutovg_surface_destroy)> surface(
            plutovg_surface_load_from_image_data(image.data.data(), static_cast<int>(image.data.size())),
            &plutovg_surface_destroy);
        if (!surface || plutovg_surface_get_width(surface.get()) != w ||
            plutovg_surface_get_height(surface.get()) != h)
            return std::nullopt;
        const unsigned char* data = plutovg_surface_get_data(surface.get());
        const auto stride = static_cast<std::ptrdiff_t>(plutovg_surface_get_stride(surface.get()));
        return shrink_pixels(w, h, shrink, [&](int x, int y) {
            std::uint32_t argb = 0;
            std::memcpy(&argb, data + y * stride + static_cast<std::ptrdiff_t>(x) * 4, 4);
            return Pixel{(argb >> 16) & 0xFFu, (argb >> 8) & 0xFFu, argb & 0xFFu, argb >> 24};
        });
    }
    const std::size_t bytes = image.format == terminal::ImageFormat::kRgba ? 4 : 3;
    if (image.data.size() != static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * bytes)
        return std::nullopt;
    const auto* data = reinterpret_cast<const unsigned char*>(image.data.data());
    return shrink_pixels(w, h, shrink, [&](int x, int y) {
        const unsigned char* p =
            data +
            (static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) * bytes;
        const std::uint32_t a = bytes == 4 ? p[3] : 255u;
        return Pixel{(p[0] * a + 127) / 255, (p[1] * a + 127) / 255, (p[2] * a + 127) / 255, a};
    });
}

struct TerminalImages::Slot {
    bool done = false;                  // guarded by Shared::mutex, as is `image`
    std::optional<DecodedImage> image;  // done without one: it could not be had
};

struct TerminalImages::Shared {
    struct Job {
        std::shared_ptr<Slot> slot;
        std::shared_ptr<const terminal::TerminalImage> image;
        int shrink = 1;
    };
    std::mutex mutex;
    std::condition_variable cv;
    std::deque<Job> jobs;
    bool stop = false;
    std::function<void()> wake;

    void decode_loop() {
        std::unique_lock lock(mutex);
        for (;;) {
            cv.wait(lock, [&] { return stop || !jobs.empty(); });
            if (stop)
                return;
            const Job job = std::move(jobs.front());
            jobs.pop_front();
            lock.unlock();
            std::optional<DecodedImage> image;
            try {
                if (job.image)
                    image = decode_terminal_image(*job.image, job.shrink);
            } catch (const std::exception&) {
                // Out of memory: its place stays empty.
            }
            lock.lock();
            job.slot->image = std::move(image);
            job.slot->done = true;
            if (stop)
                return;
            lock.unlock();
            if (wake)
                wake();
            lock.lock();
        }
    }
};

TerminalImages::TerminalImages(std::function<void()> wake) : shared_(std::make_shared<Shared>()) {
    shared_->wake = std::move(wake);
    decoder_ = std::thread([shared = shared_] { shared->decode_loop(); });
}

TerminalImages::~TerminalImages() {
    {
        std::lock_guard lock(shared_->mutex);
        shared_->stop = true;
    }
    shared_->cv.notify_all();
    decoder_.join();
    for (const auto& [id, e] : entries_)
        if (e.texture)
            adapter::unregister_texture(e.texture.get());
    for (const auto& t : retired_)
        adapter::unregister_texture(t.get());
}

void TerminalImages::retire(std::unique_ptr<ImTextureData> texture) {
    if (texture)
        retired_.push_back(std::move(texture));
}

TerminalImages::Picture TerminalImages::get(TerminalSource& source, std::uint64_t key, double scale) {
    const double now = ImGui::GetTime();
    Entry& e = entries_[{source.id(), key}];
    e.used_at = now;
    if (e.coming) {
        std::optional<DecodedImage> image;
        bool done = false;
        {
            std::lock_guard lock(shared_->mutex);
            done = e.coming->done;
            image = std::move(e.coming->image);
        }
        if (done)
            e.coming.reset();
        if (done && !image)
            e.retry_at = now + kRetrySeconds;
        if (image) {
            retire(std::move(e.texture));
            e.shrunk = image->shrunk;
            e.texture = std::make_unique<ImTextureData>();
            e.texture->Create(ImTextureFormat_RGBA32, image->width, image->height);
            std::memcpy(e.texture->GetPixels(), image->rgba.data(), image->rgba.size());
            e.texture->UseColors = true;
            e.texture->UsedRect = {0, 0, static_cast<unsigned short>(image->width),
                                   static_cast<unsigned short>(image->height)};
            adapter::register_texture(e.texture.get());
        }
    }
    const int shrink = shrink_for(scale);
    // Drawn larger than what it was scaled down for: once more, and the old one until that is here. A
    // texture at the largest size stays as it is.
    const bool too_small =
        e.texture && shrink < e.shrunk &&
        (std::max(e.texture->Width, e.texture->Height) + 1) * e.shrunk <= kMaxTextureSide * shrink;
    if (!e.coming && now >= e.retry_at && (!e.texture || too_small)) {
        e.coming = std::make_shared<Slot>();
        source.request_image(key, [shared = shared_, slot = e.coming,
                                   shrink](std::shared_ptr<const terminal::TerminalImage> image) {
            {
                std::lock_guard lock(shared->mutex);
                shared->jobs.push_back({slot, std::move(image), shrink});
            }
            shared->cv.notify_all();
        });
    }
    if (!e.texture)
        return {};
    return {e.texture->GetTexRef(), static_cast<float>(e.texture->Width * e.shrunk),
            static_cast<float>(e.texture->Height * e.shrunk)};
}

void TerminalImages::end_frame() {
    std::erase_if(retired_, [](const auto& t) { return adapter::retire_texture(t.get()); });
    const double now = ImGui::GetTime();
    std::erase_if(entries_, [&](auto& item) {
        Entry& e = item.second;
        if (now - e.used_at < kKeepSeconds)
            return false;
        retire(std::move(e.texture));
        return true;
    });
}

}  // namespace agentdesk::ui
