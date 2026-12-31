// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "agentdesk/ui/pane_size.hpp"

namespace agentdesk::ui {

namespace {

// No session has this id, so the pane made for it is the new one.
constexpr const char* kNew = "\x01new";

std::optional<Rect> new_pane_rect(const Workspace& ws, const NewPane& pane, const PaneMetrics& m) {
    if (pane.kind == NewPane::Kind::kWhole)
        return m.area;
    Workspace after = ws;  // the split is tried out on a copy
    const bool placed = pane.kind == NewPane::Kind::kSplit ? after.split(pane.of, kNew, pane.dir)
                                                           : after.replace(pane.of, kNew);
    if (!placed)
        return m.area;  // the pane it was meant for is gone: it opens in a tab of its own
    const PaneLoc loc = after.find(kNew);
    const Tab& tab =
        after.spaces[static_cast<std::size_t>(loc.space)].tabs[static_cast<std::size_t>(loc.tab)];
    if (tab.zoomed == kNew)
        return m.area;
    const auto rects = layout_tree(tab.root, m.area, m.gap);
    const auto it = rects.find(kNew);
    return it == rects.end() ? std::nullopt : std::optional(it->second);
}

}  // namespace

std::optional<GridSize> new_pane_grid(const Workspace& ws, const NewPane& pane, const PaneMetrics& m) {
    if (m.cell_w <= 0 || m.cell_h <= 0)
        return std::nullopt;
    const auto rect = new_pane_rect(ws, pane, m);
    if (!rect)
        return std::nullopt;
    const float w = rect->w - m.chrome_w;
    const float h = rect->h - m.chrome_h;
    if (w < m.cell_w * 2 || h < m.cell_h)
        return std::nullopt;
    return grid_for_area(w, h, m.cell_w, m.cell_h);
}

}  // namespace agentdesk::ui
