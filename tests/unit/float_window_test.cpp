// Where AgentDesk's own movable windows go (ui/float_window.hpp).
#include "agentdesk/ui/float_window.hpp"

#include <gtest/gtest.h>

namespace fw = agentdesk::ui::float_window;
using fw::Point;

TEST(FloatWindow, OpensInTheMiddleAndStaysReachable) {
    const fw::Size size{600, 400}, view{1000, 700};
    EXPECT_EQ(fw::shown_at(std::nullopt, size, view), (Point{200, 150}));
    EXPECT_EQ(fw::shown_at(Point{10, 20}, size, view), (Point{10, 20}));
    EXPECT_EQ(fw::shown_at(Point{5000, 5000}, size, view), (Point{952, 652}));
    EXPECT_EQ(fw::shown_at(Point{-5000, -5000}, size, view), (Point{-552, 0}));
    // Taller than the view: the top edge, with the title and ✕, is what stays.
    EXPECT_EQ(fw::shown_at(std::nullopt, {600, 900}, view).y, 0);
}

TEST(FloatWindow, APressIsADragOnlyAfterFourPixels) {
    fw::Drag drag;
    drag.press("settings", {100, 100}, {80, 90});
    EXPECT_EQ(drag.move({103, 97}), std::nullopt);
    EXPECT_EQ(drag.move({104, 100}), (Point{84, 90}));
    EXPECT_EQ(drag.move({101, 100}), (Point{81, 90}));  // still the same drag close to the start
    EXPECT_EQ(drag.release(), (Point{81, 90}));
    EXPECT_TRUE(drag.key().empty());
    EXPECT_EQ(drag.move({500, 500}), std::nullopt);
}

TEST(FloatWindow, AClickMovesNothing) {
    fw::Drag drag;
    drag.press("settings", {100, 100}, {80, 90});
    EXPECT_EQ(drag.release(), std::nullopt);
}

TEST(FloatWindow, PlacesSurviveInTheFileWithWhateverElseItHolds) {
    std::string file = fw::with_place("", "settings", {12.4f, 80.6f});
    file = fw::with_place(file, "feedback", {-30, 0});
    const auto places = fw::parse_places(file);
    EXPECT_EQ(places.at("settings"), (Point{12, 81}));
    EXPECT_EQ(places.at("feedback"), (Point{-30, 0}));
    EXPECT_NE(fw::with_place(R"({"later":1})", "settings", {1, 2}).find("later"), std::string::npos);
}

TEST(FloatWindow, ABrokenFileIsNoPlaces) {
    EXPECT_TRUE(fw::parse_places("not json").empty());
    EXPECT_TRUE(fw::parse_places(R"({"places":[1,2]})").empty());
    EXPECT_TRUE(fw::parse_places(R"({"places":{"settings":["a",2]}})").empty());
    EXPECT_EQ(fw::parse_places(fw::with_place("not json", "settings", {1, 2})).size(), 1U);
}

TEST(FloatWindow, TheKeyboardGoesBackToWhoeverHadIt) {
    fw::Holders held;
    EXPECT_EQ(held.latest(), "");
    held.hold("");  // a terminal, then Settings, then feedback opened from it
    held.hold("settings");
    held.hold("feedback");
    held.hold("feedback");
    held.leave("feedback");
    EXPECT_EQ(held.latest(), "settings");
    held.leave("settings");
    EXPECT_EQ(held.latest(), "");
}

TEST(FloatWindow, AClickThatNothingTookTheKeyboardFromGivesItBack) {
    fw::Handback h;
    EXPECT_FALSE(h.step(false, false, false));  // nobody has it, but no click took it away
    EXPECT_FALSE(h.step(true, true, false));
    EXPECT_FALSE(h.step(false, true, false));  // still held: a divider is being dragged
    EXPECT_FALSE(h.waiting());
    EXPECT_FALSE(h.step(false, false, false));
    EXPECT_TRUE(h.waiting());
    EXPECT_FALSE(h.step(false, false, false));
    EXPECT_TRUE(h.step(false, false, false));
    EXPECT_FALSE(h.waiting());
    EXPECT_FALSE(h.step(false, false, false));  // once
}

TEST(FloatWindow, AClickThatOpenedAFieldLeavesTheKeyboardThere) {
    fw::Handback h;
    EXPECT_FALSE(h.step(true, true, false));
    EXPECT_FALSE(h.step(false, false, false));
    EXPECT_FALSE(h.step(false, false, true));  // the field has it now
    for (int i = 0; i < 5; ++i)
        EXPECT_FALSE(h.step(false, false, false));  // and may let go of it by itself
}

TEST(FloatWindow, AMenuGivesTheKeyboardBackWhenItCloses) {
    fw::Handback h;
    for (int i = 0; i < 9; ++i)
        EXPECT_FALSE(h.step(true, true, false));
    EXPECT_FALSE(h.step(false, false, false));
    EXPECT_FALSE(h.step(false, false, false));
    EXPECT_TRUE(h.step(false, false, false));
}

TEST(FloatWindow, ATerminalUsedSinceTheOtherWindowComesFirst) {
    fw::Holders held;
    held.hold("settings");
    held.hold("");
    held.hold("feedback");
    held.leave("feedback");
    EXPECT_EQ(held.latest(), "");
}
