// More tabs than fit: scrolling and the counts at either end (ui/tab_strip.hpp).
#include "agentdesk/ui/tab_strip.hpp"

#include <gtest/gtest.h>

using agentdesk::ui::place_tabs;
using agentdesk::ui::TabStrip;

namespace {

float pill(bool /*left*/, int count) {
    return count < 10 ? 30.0f : 40.0f;
}

TabStrip strip(int tabs, int active, float room, float scroll = 0) {
    return place_tabs(std::vector<float>(static_cast<std::size_t>(tabs), 97.0f), 3, active, room, scroll,
                      pill);
}

using Ids = std::vector<int>;

}  // namespace

TEST(TabStrip, TabsThatFitHaveNoPills) {
    const TabStrip t = strip(3, 2, 300, 50);
    EXPECT_EQ(t.left + t.right + t.scroll, 0);
    EXPECT_TRUE(t.hidden_left.empty());
    EXPECT_TRUE(t.hidden_right.empty());
    EXPECT_EQ(t.visible, 300);
    EXPECT_TRUE(strip(3, 2, 297).hidden_right.empty()) << "the last tab needs no gap after it";
}

TEST(TabStrip, TabsPastTheEndAreCountedThere) {
    const TabStrip t = strip(6, 0, 400);
    // The pill's 30 px leave room for three whole tabs.
    EXPECT_EQ(t.hidden_right, (Ids{3, 4, 5}));
    EXPECT_TRUE(t.hidden_left.empty());
    EXPECT_EQ(t.left, 0);
    EXPECT_EQ(t.right, 30);
    EXPECT_EQ(t.visible, 370);
}

TEST(TabStrip, TheActiveTabIsWholeAndBothSidesAreCounted) {
    const TabStrip t = strip(8, 4, 360);
    EXPECT_EQ(t.visible, 300);
    EXPECT_EQ(t.hidden_left, (Ids{0, 1})) << "the third is cut by less than a pixel's worth of gap";
    EXPECT_EQ(t.hidden_right, (Ids{5, 6, 7}));
    EXPECT_LE(400 + 97, t.scroll + t.visible + 0.01f);
    EXPECT_GE(400, t.scroll);
    // Every tab is either shown, active or counted.
    EXPECT_EQ(t.hidden_left.size() + t.hidden_right.size() + 3, 8u);
}

TEST(TabStrip, TheScrollStaysWhileTheActiveTabIsInView) {
    const TabStrip t = strip(8, 4, 360, 300);
    EXPECT_EQ(t.scroll, 300);
    EXPECT_EQ(t.hidden_left, (Ids{0, 1, 2}));
    EXPECT_EQ(t.hidden_right, (Ids{6, 7}));
}

TEST(TabStrip, AWiderCountTakesItsRoom) {
    const TabStrip t = strip(20, 0, 400);
    EXPECT_EQ(t.right, 40);
    EXPECT_EQ(t.hidden_right.size(), 17u);
}

TEST(TabStrip, TheActiveTabIsNeverCountedEvenWhenItDoesNotFit) {
    const TabStrip t = strip(3, 1, 80);
    EXPECT_EQ(t.hidden_left, (Ids{0}));
    EXPECT_EQ(t.hidden_right, (Ids{2}));
    EXPECT_EQ(t.scroll, 100) << "its beginning shows";
    EXPECT_TRUE(strip(0, -1, 100).hidden_right.empty());
}
