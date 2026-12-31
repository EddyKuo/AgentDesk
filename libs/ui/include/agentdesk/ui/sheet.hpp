#pragma once
// The Sheet layout's rules, apart from its drawing (apps/desktop/sheet_layout.cpp): its options, the
// tab row's widths, colours laid over a program's own background, how a full-screen program's
// background reaches the pane's edges, and what moves over from the layout it replaced as the
// default. Lengths are in the caller's pixels unless a comment says design px.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "agentdesk/ui/color_math.hpp"
#include "agentdesk/ui/layout.hpp"
#include "agentdesk/ui/workspace.hpp"

namespace agentdesk::ui::sheet {

// ---------------------------------------------------------------- options
struct Options {
    int pane_gaps = 0;            // design px between split panes: 0 (one sheet), 4, 8 or 12
    bool hides_sidebar = false;   // the sidebar button hides the sidebar instead of folding it
    bool letters = false;         // spaces are marked with a letter instead of a colour
    bool helpers_folded = false;  // an agent's sub-agents start folded away
    friend bool operator==(const Options&, const Options&) = default;
};
// The words ui.json keeps for each option. Anything else reads as the default.
int pane_gaps_of(std::string_view word);
std::string pane_gaps_word(int gaps);

// Puts the options on the layout's tree. With gaps every pane, and the side panel, becomes a
// rounded card of its own on the chrome instead of a part of one sheet.
void apply_options(layout::Node& tree, const Options& o);
// With the sidebar hidden the sheet gets the margin at its left that it has at its right.
void follow_sidebar(layout::Node& tree);

// ---------------------------------------------------------------- the sidebar button
inline constexpr float kRailBelow = 160.0f;  // a sidebar narrower than this is drawn as a rail
inline constexpr float kSidebarWidth = 268.0f;
struct Sidebar {
    float width = kSidebarWidth;
    bool hidden = false;
    friend bool operator==(const Sidebar&, const Sidebar&) = default;
};
// What becomes of a folded or hidden sidebar when the button's option changes: a rail turns into a
// hidden sidebar of its old width, and the other way round. nullopt: it stays as it is.
std::optional<Sidebar> sidebar_for_button(bool hides, Sidebar now, float restore, float rail);

// ---------------------------------------------------------------- the tab row (design px)
inline constexpr float kTabFoot = 9.0f;  // the curves that join the active tab to the sheet
struct TabRowIn {
    float width = 0.0f;
    float lights = 0.0f;   // room the round window buttons need at the left
    bool buttons = false;  // the window's own buttons are at the right end
    bool restore = false;  // the sidebar is hidden: a button to show it leads the row
    int panels = 0;        // panel buttons (Files, Changes) and their width with their words
    float panel_words = 0.0f;
};
enum class PanelButtons : std::uint8_t { kWords, kIcons, kNone };
struct TabRow {
    bool compact = false;  // hardly any room: small window buttons, tabs without their feet
    float left = 0.0f;     // paddings at the row's ends
    float right = 0.0f;
    float button = 28.0f;  // a window button's side, the gap between them and what is left of them
    float button_gap = 8.0f;
    float button_margin = 16.0f;
    PanelButtons panels = PanelButtons::kWords;
    float tabs = 0.0f;     // room for the tabs
    bool squeeze = false;  // the active tab shows its icon and name only
    [[nodiscard]] float buttons_width() const { return button * 3.0f + button_gap * 2.0f + button_margin; }
};
inline constexpr float kPanelIcon = 32.0f;  // a panel button without its word
TabRow plan_tab_row(const TabRowIn& in);

struct TabParts {
    float name = 0.0f;  // the name's width (at most kTabName is used)
    bool active = false;
    bool zoomed = false;
    bool spinner = false;
    bool dot = false;
};
inline constexpr float kTabName = 170.0f;
// The width of a tab in the row, the active one's feet included.
float tab_width(const TabParts& t, const TabRow& row);

// ---------------------------------------------------------------- colours on a program's background
using color::Rgb;
struct Ink {
    Rgb text = 0;   // black or white
    Rgb dim = 0;    // what is less important
    Rgb hover = 0;  // under the pointer
};
Ink ink_on(Rgb background);

// ---------------------------------------------------------------- a program's own background
// A cell's background: nullopt is the terminal's own.
using Bg = std::optional<Rgb>;
struct Screen {
    int rows = 0;
    int cols = 0;
    std::vector<Bg> cells;  // row-major
    [[nodiscard]] const Bg& at(int row, int col) const {
        return cells[static_cast<std::size_t>(row) * static_cast<std::size_t>(cols) +
                     static_cast<std::size_t>(col)];
    }
};
// The one background a full-screen program fills most of the screen with, or nothing. A colour
// needs 80 % of the cells to be taken; `before` (what this returned for the screen before) stays
// while it has 80 % of the outermost cells or 70 % of all, so a popup or a scrolling list does not
// make the pane's edges flicker.
std::optional<Bg> screen_background(const Screen& s, const std::optional<Bg>& before);

// How the screen's outermost cells go on into the padding around it: `base` everywhere, but a bar
// across the first or last row, or down the first or last column, reaches the edge it touches.
enum class Side : std::uint8_t { kTop, kBottom, kLeft, kRight };
struct EdgeRun {
    Side side = Side::kTop;
    int from = 0;  // cells along the edge
    int to = 0;
    Rgb color = 0;
    friend bool operator==(const EdgeRun&, const EdgeRun&) = default;
};
std::vector<EdgeRun> edge_runs(const Screen& s, const Bg& base);

// ---------------------------------------------------------------- the terminal in its pane
// The whole cells that fit in `area` inside its padding, the height left over split above and
// below.
Rect grid_area(Rect area, float pad_x, float pad_y, float cell_w, float cell_h);

// `area` without `holes` (none of which overlap another), as rectangles that do not overlap: a
// see-through window must get one coat of colour, not two.
std::vector<Rect> around(Rect area, const std::vector<Rect>& holes);

// ---------------------------------------------------------------- the sidebar's rows
// The colour behind a space's letter; `color` is its name ("ansi1" to "ansi6").
Rgb letter_color(std::string_view color);
// The emoji a title starts with ("" when none) and the title without it.
std::pair<std::string, std::string> split_emoji(const std::string& title);
// Whether an agent's sub-agents are folded: the person's own choice for it, else the option; never
// while one of them needs the person.
bool helpers_folded(std::optional<bool> own, bool option, bool blocked);

// ---------------------------------------------------------------- the new default
// A ui.json from before this layout was the default (`told`: it knows about it) that shows the
// former default moves to this one, unless the person has a file of their own for it.
bool takes_new_default(std::string_view layout, bool told, bool own_file);
// The clicks on the former default that mean the same here: the sidebar's and the panel's width,
// how the two lists share the sidebar, and whether the sidebar is hidden.
layout::State carried_clicks(const layout::State& from);

}  // namespace agentdesk::ui::sheet
