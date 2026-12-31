#pragma once

// The size a terminal will have once its pane is on screen, known before the terminal starts: a
// program that starts at that size draws its first screen once instead of being resized under it.

#include <optional>
#include <string>

#include "agentdesk/ui/input_mapping.hpp"
#include "agentdesk/ui/workspace.hpp"

namespace agentdesk::ui {

// Where a new terminal goes in the tab it opens in.
struct NewPane {
    enum class Kind {
        kWhole,    // a tab or space of its own, or shown alone
        kSplit,    // beside or below `of`
        kReplace,  // in the place of `of`
    };
    Kind kind = Kind::kWhole;
    std::string of;         // a session id
    Dir dir = Dir::kRight;  // kSplit
};

// How panes are drawn, in pixels.
struct PaneMetrics {
    Rect area;          // the tab's
    float gap = 0;      // between panes
    float chrome_w = 0;  // what a pane's frame, header and padding take from its rectangle
    float chrome_h = 0;
    float cell_w = 0;  // one character cell
    float cell_h = 0;
};

// nullopt while the metrics are not known yet, or when nothing usable would be left.
std::optional<GridSize> new_pane_grid(const Workspace& ws, const NewPane& pane, const PaneMetrics& m);

}  // namespace agentdesk::ui
