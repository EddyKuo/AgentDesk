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
// Between the two: Esc pressed while this window has the keyboard. The first Esc only leaves a
// text field or closes a list.
bool float_escape(App::State& s);
// The window has closed: the keyboard goes back to the terminal if the window had it.
void float_closed(App::State& s, const char* key);
// Whether any of these windows was drawn in the last frame.
bool any_float(const App::State& s);

}  // namespace agentdesk::desktop::detail
