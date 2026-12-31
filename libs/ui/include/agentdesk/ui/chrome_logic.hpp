#pragma once
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
// Rules behind the chrome overlays (context menus, the "Go to" picker), kept apart from the
// drawing so they can be unit-tested.
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "agentdesk/ui/workspace.hpp"

namespace agentdesk::ui {

// Keyboard in a context menu: the first row starts
// highlighted, Up/Down move with wrap-around, Enter runs the highlighted row. Rows are counted
// as they are drawn, so a frame's keys use the count of the frame before.
class MenuNav {
public:
    // A menu just opened.
    void open();
    // Once per frame, before the rows.
    void frame(bool up, bool down, bool enter);
    // Once per enabled row, in order. `pointed`: the pointer moved onto it (it takes the
    // highlight). Returns true when the row is highlighted; `*run` is set when Enter chose it.
    bool row(bool pointed, bool* run);
    [[nodiscard]] int at() const { return at_; }

private:
    int at_ = 0;
    int rows_ = 0;       // counted this frame
    int last_rows_ = 0;  // counted the frame before
    bool enter_ = false;
};

// One space as the picker sees it.
struct PickerSpace {
    bool status = false;   // any terminal in it has a status, idle included
    bool blocked = false;  // its status is "blocked" (one needs you)
    int tabs = 0;          // its tabs left after the filter
};

struct PickerPlan {
    std::vector<int> busy;       // spaces with a status, those that need you first
    std::vector<int> quiet;      // spaces without one
    bool earlier_row = false;    // the "earlier: N quiet spaces" row
    bool quiet_listed = false;   // the quiet spaces are listed
};

// busy = has a status and tabs left; quiet = no status and tabs left;
// busy sorted with blocked first (stable). Without a filter, quiet spaces fold under the "earlier"
// row until it is expanded; while filtering they are listed and there is no such row.
PickerPlan plan_picker(const std::vector<PickerSpace>& spaces, bool filtering, bool show_earlier);

// What was typed into the picker, as lower-case (ASCII) words.
std::vector<std::string> picker_words(std::string_view typed);
// Whether a tab matches: every word, in any order, is part of `visible` (what its row and space
// heading say) or of one of `names` (its panes' and terminals' other names). nullopt: no match.
// Otherwise the names only the search saw, for the row to show, joined by " · " ("" when what is
// visible explains the match).
std::optional<std::string> match_picker(const std::vector<std::string>& words, const std::string& visible,
                                        const std::vector<std::string>& names);

// The space and index of the tab with id `tab_id` (tabs are closed and renamed by id).
PaneLoc find_tab(const Workspace& ws, const std::string& tab_id);

}  // namespace agentdesk::ui
