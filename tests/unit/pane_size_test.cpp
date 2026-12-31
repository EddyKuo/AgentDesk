// The size a new terminal starts with (ui/pane_size.hpp).
#include "agentdesk/ui/pane_size.hpp"

#include <gtest/gtest.h>

using namespace agentdesk::ui;

namespace {

// 1000 x 600 with 10 px between panes; a pane keeps 20 x 40 px for itself; 10 x 20 px cells.
constexpr PaneMetrics kMetrics{{0, 0, 1000, 600}, 10, 20, 40, 10, 20};

NewPane split(const char* of, Dir dir) {
    return {NewPane::Kind::kSplit, of, dir};
}

}  // namespace

TEST(PaneSize, ATabOfItsOwnGetsTheWholeArea) {
    Workspace ws;
    EXPECT_EQ(new_pane_grid(ws, {}, kMetrics), (GridSize{28, 98}));
}

TEST(PaneSize, ASplitGetsTheRoomItWillHaveBesideItsNeighbours) {
    Workspace ws;
    ws.add_space("a");
    // (1000 - 10) / 2 = 495 wide; (600 - 10) / 2 = 295 high.
    EXPECT_EQ(new_pane_grid(ws, split("a", Dir::kRight), kMetrics), (GridSize{28, 47}));
    EXPECT_EQ(new_pane_grid(ws, split("a", Dir::kDown), kMetrics), (GridSize{12, 98}));
    ASSERT_TRUE(ws.split("a", "b", Dir::kRight));
    // A third pane in the row takes half of the one it splits.
    const auto third = new_pane_grid(ws, split("b", Dir::kRight), kMetrics);
    ASSERT_TRUE(third);
    ASSERT_TRUE(ws.split("b", "c", Dir::kRight));
    const Rect r = layout_tree(ws.active_tab()->root, kMetrics.area, kMetrics.gap).at("c");
    EXPECT_EQ(third->cols, static_cast<int>((r.w - 20) / 10));
    EXPECT_EQ(ws.all_sessions().size(), 3u) << "asking changed nothing";
}

TEST(PaneSize, ARestartKeepsThePanesPlace) {
    Workspace ws;
    ws.add_space("a");
    ASSERT_TRUE(ws.split("a", "b", Dir::kRight));
    EXPECT_EQ(new_pane_grid(ws, {NewPane::Kind::kReplace, "a"}, kMetrics), (GridSize{28, 47}));
    ws.toggle_zoom("a");
    EXPECT_EQ(new_pane_grid(ws, {NewPane::Kind::kReplace, "a"}, kMetrics), (GridSize{28, 98}));
}

TEST(PaneSize, AGoneNeighbourMeansATabAndTooLittleRoomMeansNoAnswer) {
    Workspace ws;
    EXPECT_EQ(new_pane_grid(ws, split("gone", Dir::kRight), kMetrics), (GridSize{28, 98}));
    EXPECT_FALSE(new_pane_grid(ws, {}, PaneMetrics{})) << "nothing drawn yet";
    PaneMetrics tiny = kMetrics;
    tiny.area.h = 50;
    EXPECT_FALSE(new_pane_grid(ws, {}, tiny));
}

// A grid another window sized, in a 200 x 200 px area with 10 px of padding: 18 x 9 cells fit.
TEST(PaneSize, WhatASmallerGridLeavesEmpty) {
    constexpr Rect kArea{0, 0, 200, 200};
    constexpr Rect kBody{10, 10, 180, 180};
    const auto eq = [](const std::optional<Rect>& r, Rect want) {
        return r && r->x == want.x && r->y == want.y && r->w == want.w && r->h == want.h;
    };

    const UnusedArea both = unused_area(kArea, kBody, {5, 10}, 10, 20);
    EXPECT_TRUE(eq(both.right, {120, 0, 80, 120}));  // ends where the strip below starts
    EXPECT_TRUE(eq(both.below, {0, 120, 200, 80}));

    const UnusedArea narrow = unused_area(kArea, kBody, {9, 10}, 10, 20);
    EXPECT_TRUE(eq(narrow.right, {120, 0, 80, 200}));
    EXPECT_FALSE(narrow.below.has_value());

    const UnusedArea low = unused_area(kArea, kBody, {5, 40}, 10, 20);
    EXPECT_FALSE(low.right.has_value());
    EXPECT_TRUE(eq(low.below, {0, 120, 200, 80}));

    for (const GridSize g : {GridSize{9, 18}, GridSize{40, 120}}) {
        const UnusedArea none = unused_area(kArea, kBody, g, 10, 20);
        EXPECT_FALSE(none.right.has_value());
        EXPECT_FALSE(none.below.has_value());
    }
    EXPECT_FALSE(unused_area(kArea, kBody, {5, 10}, 0, 0).right.has_value());
}
