// Windows over the app that stay until closed: Settings, What's new, feedback and the welcome. A
// press on any part that isn't a control drags one, the one pressed last is on top, nothing behind
// is dimmed or blocked, and Settings and feedback open where they were last left.
#pragma once

#include "app_internal.hpp"

namespace agentdesk::desktop::detail {

struct FloatSpec {
    const char* key;        // names the window, and its place when `remembered`
    ImVec2 size;            // pixels; a height of 0 takes the content's
    ImVec2 padding{0, 0};   // pixels
    bool remembered = false;
};

// Asks the window to come to the front with the keyboard (opening it counts too).
void raise_float(App::State& s, const char* key);
// Always followed by end_float(), like ImGui::Begin.
void begin_float(App::State& s, const FloatSpec& spec);
void end_float(App::State& s);
// Between the two: whether key presses are this window's.
bool float_takes_keys(const App::State& s);
// Between the two: Esc, or a shortcut that closes a pane, tab or space, pressed while this window
// has the keyboard. The first Esc only leaves a text field or closes a list.
bool float_escape(App::State& s);
// The window has closed: if it had the keyboard, whoever had it before gets it back.
void float_closed(App::State& s, const char* key);
// Whether one of these windows has the keyboard.
bool float_focused(const App::State& s);
// The keyboard goes back to whoever had it before the palette, a dialog or a window that closed: a
// window still open, else the terminal (or the Inbox's queue).
void return_keyboard(App::State& s);
// In the main window, before the layout is drawn: a terminal that would take the keyboard from the
// window in use (one just started, another layout) doesn't, unless the person went to it.
void settle_keyboard(App::State& s);
// In the main window, after the layout is drawn: a click on something that doesn't use the keyboard
// (a row, a divider, a menu that closed) leaves it with the terminal.
void keyboard_after_click(App::State& s);
// After all of them had their turn to be drawn.
void floats_drawn(App::State& s);
// Whether any of these windows was drawn in the last frame.
bool any_float(const App::State& s);

}  // namespace agentdesk::desktop::detail
