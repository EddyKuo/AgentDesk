#pragma once

// Where the tabs of one space go when there are more of them than fit: the strip scrolls to keep
// the active tab whole, and a pill at either end counts the tabs scrolled out there. Lengths are
// in the caller's pixels.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.

#include <functional>
#include <vector>

namespace agentdesk::ui {

struct TabStrip {
    float left = 0;     // taken by the left pill and its margin (0: no pill)
    float right = 0;    // the same at the right
    float visible = 0;  // room for the tabs between them
    float scroll = 0;   // how far the tabs are moved left
    // Indexes of the tabs at least partly out of view on each side, in tab order; never the
    // active one.
    std::vector<int> hidden_left;
    std::vector<int> hidden_right;
};

// `widths`: each tab, `gap` apart; `room`: for the tabs and the pills; `scroll`: last frame's.
// `pill(left, count)`: the width a pill counting `count` tabs takes there, margin included.
TabStrip place_tabs(const std::vector<float>& widths, float gap, int active, float room, float scroll,
                    const std::function<float(bool left, int count)>& pill);

}  // namespace agentdesk::ui
