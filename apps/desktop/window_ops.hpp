#pragma once

// What the window contents ask of the window they live in: title bar buttons, the window.*
// commands, dragging and the title. win/window_ops_win.cpp implements them with Win32 calls on the
// HWND; on macOS (ADR-30) the shell in macos/main_macos.mm does for its NSWindow, and the
// system's own window buttons (traffic lights) replace the ones the chrome draws on Windows.

#include <string>

namespace agentdesk::desktop {

using NativeWindow = void*;  // HWND on Windows, the shell's NSWindow on macOS

bool window_is_maximized(NativeWindow w);
void window_minimize(NativeWindow w);
void window_toggle_maximize(NativeWindow w);
// Like the window's X: the app decides what closing means (design doc 4.3).
void window_close(NativeWindow w);
// A press on the drag area starts the system's move loop (Aero Snap on Windows).
void window_begin_drag(NativeWindow w);
void window_set_title(NativeWindow w, const std::string& utf8);
// Un-minimized and in front of the other apps' windows: a notification of ours was clicked.
void window_bring_to_front(NativeWindow w);
// Whether the chrome draws minimize / maximize / close itself (Windows) or the system does.
bool window_draws_own_buttons();
// Room the system keeps at the left of the top bar for its own window buttons (logical px).
float window_system_buttons_width();
// How far down from the window's top those buttons reach (logical px; 0 where there are none).
float window_system_buttons_height();
// Whether this platform can make translucent windows (Settings > Look offers it only then), and
// whether this window is one: that is settled when the window is made (saved_translucent), so a
// window started opaque needs a restart. Turning it on or off in a translucent window lands with
// the next frame: cleared to transparent, colours with alpha below 255 let the blur through.
bool window_offers_translucency();
bool window_supports_translucency();
void window_set_translucent(NativeWindow w, bool on);
// macOS's Cmd+H / Cmd+Alt+H (keys.macos.json): this app, or every other app; nothing on Windows.
void app_hide(bool others);

}  // namespace agentdesk::desktop
