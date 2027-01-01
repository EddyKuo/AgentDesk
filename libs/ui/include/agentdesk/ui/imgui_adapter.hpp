#pragma once

// The only place that touches imgui_internal.h (skill rd/frontend-imgui, prohibited items).
// Re-verify these calls whenever Dear ImGui is upgraded.

#include <imgui.h>

namespace agentdesk::ui::adapter {

struct GridItem {
    bool visible = false;  // false: clipped, nothing to draw
    bool hovered = false;
    bool active = false;   // owns keyboard input this frame
    bool clicked = false;  // left click inside this frame
};

// Registers a focusable custom item covering [min, max) and handles click-to-focus,
// click-away-to-blur and taking ownership of all keyboard keys while active.
GridItem grid_item(const char* str_id, ImVec2 min, ImVec2 max, bool request_focus);

// Places the IME composition/candidate window at the caret (screen coordinates).
void set_ime_caret(ImVec2 caret_top_left, float line_height);

// The window shell calls this for every key-down message, before ImGui's backend sees it. `key`:
// ImGuiKey_None when ImGui has no such key (an input method took it). `repeat`: the system says the
// key was down already.
// - Terminals then repeat a key only when the system does (key_pressed_owned). ImGui repeats any
//   key it believes is held by its own clock, so a key whose key-up got lost (a remote desktop
//   session dropped it, focus moved away) would go to the program again at every redraw.
// - A new key press ends the repeat of the one before, as on a real keyboard: every other key ImGui
//   still holds is released, ahead of the new key in ImGui's queue.
void note_key_down(ImGuiKey key, bool repeat);

// ImGui spreads a burst of input over several frames; true while some of it waits for the next one.
bool input_pending();

// Milliseconds until Dear ImGui has something new to show by itself: the next step while a dialog's
// backdrop fades, or the next blink of a text box's cursor. Very large when there is nothing.
long long next_change_ms();

// True when the key was pressed this frame and is owned by the active grid item. Repeats: the
// system's once the shell reports them (note_key_down), ImGui's otherwise (macOS).
bool key_pressed_owned(ImGuiKey key, const char* str_id);

// Called inside a window (a modal): takes the keyboard away from an item of another window that
// holds it (a terminal grid stays active through a modal otherwise, and would see its keys).
void release_keyboard();
// Takes the keyboard away from whatever item holds it (a terminal grid in the same window too):
// a view that owns its own keys (the Inbox queue) starts with nothing holding them.
void clear_keyboard();

// The modal dialog on top this frame (after the dialogs are drawn): its rectangle, corner radius
// and draw list, so its elevation can be drawn around it. False when no modal is open.
struct WindowBox {
    ImVec2 min{};
    ImVec2 max{};
    float rounding = 0.0f;
    ImDrawList* draw_list = nullptr;
};
bool topmost_modal(WindowBox& out);

// Whether the pointer is over a window other than the current one (or a child of it): code that
// reads the mouse without an item asks this first, so a window lying over it keeps its presses.
bool pointer_elsewhere();
// Draws the current window above the others from now on, without giving it the keyboard.
void keep_window_on_top();
// Closes the popups opened from the current window. False when there was none.
bool close_popups_here();

// Turns off ImGui's Ctrl+Tab window switcher: AgentDesk uses Ctrl+Tab to switch tabs.
void disable_nav_windowing();

// ImGui 1.92 user textures (ImageCache): the renderer creates them from the pixels and recreates
// them after a lost device.
void register_texture(ImTextureData* tex);
void unregister_texture(ImTextureData* tex);
// Has the renderer let go of a registered texture that nothing draws any more. Call it once a frame until
// it returns true: `tex` is then unregistered, and only then may be deleted.
bool retire_texture(ImTextureData* tex);

}  // namespace agentdesk::ui::adapter
