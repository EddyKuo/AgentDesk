// window_ops.hpp on Windows: Win32 calls on the HWND.
#include <windows.h>

#include "agentdesk/platform/win/error.hpp"
#include "window_ops.hpp"

namespace agentdesk::desktop {

namespace {

HWND hwnd(NativeWindow w) {
    return static_cast<HWND>(w);
}

// UI thread only: the app sets the wish, the frame loop reads it; the shell says whether its swap
// chain can be translucent (DirectComposition).
bool g_translucent_wanted = false;
bool g_translucency_supported = false;

}  // namespace

bool window_offers_translucency() {
    return true;
}

bool window_supports_translucency() {
    return g_translucency_supported;
}

void window_note_translucency(bool supported) {
    g_translucency_supported = supported;
}

void window_set_translucent(NativeWindow /*w*/, bool on) {
    g_translucent_wanted = on;
}

// The shell's side (main_win.cpp): what the next frame should be drawn as.
bool window_translucent_wanted() {
    return g_translucent_wanted;
}

bool window_is_maximized(NativeWindow w) {
    return ::IsZoomed(hwnd(w)) != FALSE;
}

void window_minimize(NativeWindow w) {
    ::ShowWindow(hwnd(w), SW_MINIMIZE);
}

void window_toggle_maximize(NativeWindow w) {
    ::ShowWindow(hwnd(w), ::IsZoomed(hwnd(w)) ? SW_RESTORE : SW_MAXIMIZE);
}

void window_close(NativeWindow w) {
    ::PostMessageW(hwnd(w), WM_CLOSE, 0, 0);
}

// A press on the drag area becomes a caption click, so the system move loop runs (Aero Snap).
void window_begin_drag(NativeWindow w) {
    ::ReleaseCapture();
    ::SendMessageW(hwnd(w), WM_NCLBUTTONDOWN, HTCAPTION, 0);
}

void window_set_title(NativeWindow w, const std::string& utf8) {
    ::SetWindowTextW(hwnd(w), platform::win::to_wide(utf8).c_str());
}

void window_bring_to_front(NativeWindow w) {
    if (::IsIconic(hwnd(w)))
        ::ShowWindow(hwnd(w), SW_RESTORE);
    ::SetForegroundWindow(hwnd(w));
    if (::GetForegroundWindow() == hwnd(w))
        return;
    // Windows lets only the process that got the last input come forward, and a click on a
    // notification went to the shell. A tap of Alt makes that input ours.
    INPUT tap[2] = {};
    tap[0].type = tap[1].type = INPUT_KEYBOARD;
    tap[0].ki.wVk = tap[1].ki.wVk = VK_MENU;
    tap[1].ki.dwFlags = KEYEVENTF_KEYUP;
    ::SendInput(2, tap, sizeof(INPUT));
    ::SetForegroundWindow(hwnd(w));
}

bool window_draws_own_buttons() {
    return true;
}

float window_system_buttons_width() {
    return 0.0f;
}

float window_system_buttons_height() {
    return 0.0f;
}

void app_hide(bool /*others*/) {}

}  // namespace agentdesk::desktop
