#pragma once
// Windows inside AgentDesk that stay until closed and move where they are dropped (Settings, What's
// new, feedback, the welcome): where one goes, when a press becomes a drag, and the file that
// remembers where each was left. Coordinates are relative to the work area, at 100 % DPI.
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace agentdesk::ui::float_window {

struct Point {
    float x = 0, y = 0;
    friend bool operator==(const Point&, const Point&) = default;
};
struct Size {
    float w = 0, h = 0;
};

inline constexpr float kDragStart = 4;   // how far the pointer moves before a press is a drag
inline constexpr float kKeepShown = 48;  // how much of a window stays on screen wherever it goes

// Where a window of `size` shows: at `place` when it was put somewhere, else in the middle; always
// with kKeepShown of it inside `view` and its top edge not above it.
[[nodiscard]] Point shown_at(std::optional<Point> place, Size size, Size view);

// One press on a window's empty part, until the button is released.
class Drag {
public:
    void press(std::string key, Point pointer, Point window);
    // The pointer moved with the button held: the window's place once this is a drag.
    std::optional<Point> move(Point pointer);
    // The button is up: where the window was dropped, or nothing when it was only a click.
    std::optional<Point> release();
    [[nodiscard]] const std::string& key() const { return key_; }  // empty: nothing is pressed

private:
    std::string key_;
    Point grab_, down_, at_;
    bool moving_ = false;
};

// Who had the keyboard, one after another: a window by its key, the terminals as "". What closes
// gives the keyboard back to whoever had it before.
class Holders {
public:
    void hold(std::string_view key);   // has the keyboard now
    void leave(std::string_view key);  // closed
    // The one that had it last, "" when nobody did.
    [[nodiscard]] std::string latest() const { return order_.empty() ? std::string() : order_.back(); }

private:
    std::vector<std::string> order_;  // each once, the latest last
};

using Places = std::map<std::string, Point>;
// windows.json: {"places": {"settings": [120, 80]}}. Entries that are not two numbers are skipped.
[[nodiscard]] Places parse_places(std::string_view json);
// `json` (the file as it is, or empty) with `key` at `at`, in whole pixels; the rest is kept.
[[nodiscard]] std::string with_place(std::string_view json, const std::string& key, Point at);

}  // namespace agentdesk::ui::float_window
