// Scrolling and counting the tabs that do not fit (see tab_strip.hpp).
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "agentdesk/ui/tab_strip.hpp"

#include <algorithm>
#include <cstddef>

namespace agentdesk::ui {

namespace {

// A tab this little out of view still counts as shown (rounding).
constexpr float kSlack = 1.0f;

// Scrolls just enough to show the active tab, and finds what is out of view.
void scroll_and_count(TabStrip& t, const std::vector<float>& widths, float gap, int active) {
    float total = 0;
    float start = 0;
    float end = 0;
    for (std::size_t i = 0; i < widths.size(); ++i) {
        if (static_cast<int>(i) == active) {
            start = total;
            end = total + widths[i];
        }
        total += widths[i] + gap;
    }
    t.scroll = std::clamp(t.scroll, 0.0f, std::max(0.0f, total - t.visible));
    if (active >= 0) {
        t.scroll = std::max(t.scroll, end - t.visible);
        t.scroll = std::min(t.scroll, start);
    }
    t.hidden_left.clear();
    t.hidden_right.clear();
    float x = 0;
    for (std::size_t i = 0; i < widths.size(); ++i) {
        if (static_cast<int>(i) != active) {
            if (x < t.scroll - kSlack)
                t.hidden_left.push_back(static_cast<int>(i));
            else if (x + widths[i] > t.scroll + t.visible + kSlack)
                t.hidden_right.push_back(static_cast<int>(i));
        }
        x += widths[i] + gap;
    }
}

}  // namespace

TabStrip place_tabs(const std::vector<float>& widths, float gap, int active, float room, float scroll,
                    const std::function<float(bool left, int count)>& pill) {
    TabStrip t;
    t.scroll = scroll;
    t.visible = std::max(0.0f, room);
    scroll_and_count(t, widths, gap, active);
    // A pill takes room from the tabs, which can push another one out and bring in the pill at the
    // other end. Room is only ever taken, so this settles; two pills whose numbers grow a digit
    // are the longest way there.
    for (int pass = 0; pass < 6; ++pass) {
        const auto need = [&](bool left, const std::vector<int>& hidden, float now) {
            return hidden.empty() ? now : std::max(now, pill(left, static_cast<int>(hidden.size())));
        };
        const float left = need(true, t.hidden_left, t.left);
        const float right = need(false, t.hidden_right, t.right);
        if (left == t.left && right == t.right)
            break;
        t.left = left;
        t.right = right;
        t.visible = std::max(0.0f, room - left - right);
        scroll_and_count(t, widths, gap, active);
    }
    return t;
}

}  // namespace agentdesk::ui
