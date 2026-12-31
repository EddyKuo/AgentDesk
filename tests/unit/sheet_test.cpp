// Tests for the Sheet layout's rules: its options on the tree, the tab row's widths, a program's
// own background in the padding, the sidebar's rows and what moves over from the former default.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "agentdesk/ui/sheet.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "agentdesk/terminal/vt_engine.hpp"
#include "agentdesk/ui/keymap.hpp"
#include "agentdesk/ui/layout_styles.hpp"
#include "agentdesk/ui/terminal_view.hpp"

namespace layout = agentdesk::ui::layout;
namespace sheet = agentdesk::ui::sheet;
using agentdesk::ui::Rect;
using sheet::Bg;
using sheet::EdgeRun;
using sheet::Side;

namespace {

const Bg kBase = 0x185795;
const Bg kRed = 0xAD374F;
const Bg kPurple = 0x692287;
const Bg kGreen = 0x17895C;
const Bg kYellow = 0xE8AE3B;

sheet::Screen screen_of(int rows, int cols, const Bg& fill) {
    sheet::Screen s;
    s.rows = rows;
    s.cols = cols;
    s.cells.assign(static_cast<std::size_t>(rows) * static_cast<std::size_t>(cols), fill);
    return s;
}

void paint(sheet::Screen& s, int row, int from, int to, const Bg& c) {
    for (int col = from; col < to; ++col)
        s.cells[static_cast<std::size_t>(row * s.cols + col)] = c;
}

// The colour of every cell along the four edges: top, bottom, left, right.
std::array<std::vector<Bg>, 4> strips(const sheet::Screen& s, const Bg& base) {
    std::array<std::vector<Bg>, 4> out;
    out[0].resize(static_cast<std::size_t>(s.cols));
    out[1].resize(static_cast<std::size_t>(s.cols));
    out[2].resize(static_cast<std::size_t>(s.rows));
    out[3].resize(static_cast<std::size_t>(s.rows));
    for (const EdgeRun& r : sheet::edge_runs(s, base))
        for (int i = r.from; i < r.to; ++i)
            out[static_cast<std::size_t>(r.side)][static_cast<std::size_t>(i)] = r.color;
    return out;
}

std::vector<Bg> all(int n, const Bg& c) {
    return std::vector<Bg>(static_cast<std::size_t>(n), c);
}

float area_of(const std::vector<Rect>& rects) {
    float a = 0.0f;
    for (const Rect& r : rects)
        a += r.w * r.h;
    return a;
}

bool overlap(const Rect& a, const Rect& b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

}  // namespace

// ---------------------------------------------------------------- options
TEST(Sheet, PaneGapsReadTheirWordsAndNothingElse) {
    for (const int g : {4, 8, 12}) {
        EXPECT_EQ(sheet::pane_gaps_of(std::to_string(g)), g);
        EXPECT_EQ(sheet::pane_gaps_word(g), std::to_string(g));
    }
    for (const char* w : {"off", "", "5", "8px", "true"})
        EXPECT_EQ(sheet::pane_gaps_of(w), 0) << w;
    EXPECT_EQ(sheet::pane_gaps_word(0), "off");
    EXPECT_EQ(sheet::pane_gaps_word(6), "off");
}

TEST(Sheet, TheShippedTreeIsOneSheetWithHairlinesBetweenPanes) {
    layout::Node tree = layout::builtin("sheet");
    const layout::Node before = tree;
    sheet::apply_options(tree, {});
    EXPECT_EQ(tree, before);
    EXPECT_EQ(agentdesk::ui::styles::style_of_tree(tree), "sheet");
    const layout::Node* s = tree.find("sheet");
    ASSERT_NE(s, nullptr);
    ASSERT_TRUE(s->corners);
    EXPECT_EQ(s->corners->radii, (std::array<float, 4>{11, 11, 11, 11}));
    EXPECT_EQ(s->corners->outside, "chrome");
    const layout::Node* main = tree.find("main");
    ASSERT_NE(main, nullptr);
    ASSERT_TRUE(main->content.pane);
    EXPECT_EQ(main->content.pane->gap, 1.0f);
    EXPECT_EQ(main->content.pane->focus_lone, false);
    ASSERT_TRUE(main->content.pane->header);
    EXPECT_TRUE(main->content.pane->header->program_background);
}

TEST(Sheet, PaneGapsMakeEveryPaneACardOfItsOwn) {
    layout::Node tree = layout::builtin("sheet");
    sheet::apply_options(tree, {.pane_gaps = 8});
    const layout::Node* s = tree.find("sheet");
    EXPECT_FALSE(s->corners);
    EXPECT_FALSE(s->divider);
    EXPECT_EQ(s->gap, 8.0f);
    EXPECT_EQ(s->background, "chrome");
    const layout::Node* main = tree.find("main");
    EXPECT_EQ(main->background, "chrome");
    EXPECT_EQ(main->content.pane->gap, 8.0f);
    ASSERT_TRUE(main->content.pane->corners);
    EXPECT_EQ(main->content.pane->corners->radii[0], 11.0f);
    const layout::Node* panel = tree.find("panel");
    EXPECT_EQ(panel->background, "background");
    EXPECT_TRUE(panel->corners);
    EXPECT_EQ(panel->padding, layout::Padding{});
    // A tree without those parts is left as it is.
    layout::Node other;
    other.id = "root";
    const layout::Node same = other;
    sheet::apply_options(other, {.pane_gaps = 12});
    EXPECT_EQ(other, same);
}

TEST(Sheet, TheLeftMarginShowsWhileTheSidebarIsHidden) {
    layout::Node tree = layout::builtin("sheet");
    sheet::follow_sidebar(tree);
    EXPECT_TRUE(tree.find("sheet-left-margin")->hidden);
    tree.find("sidebar")->hidden = true;
    sheet::follow_sidebar(tree);
    EXPECT_FALSE(tree.find("sheet-left-margin")->hidden);
}

TEST(Sheet, CornersAndDividerColoursSurviveAFile) {
    const layout::Node tree = layout::builtin("sheet");
    std::string error;
    const auto again = layout::parse_text(layout::to_json(tree).dump(), &error);
    ASSERT_TRUE(again) << error;
    EXPECT_EQ(*again, tree);
    const layout::Node* lists = tree.find("sidebar-lists");
    ASSERT_NE(lists, nullptr);
    ASSERT_TRUE(lists->divider);
    EXPECT_EQ(lists->divider->color_for(false, false), "border");
    EXPECT_EQ(lists->divider->color_for(true, false), "accent");
    EXPECT_EQ(lists->divider->color_for(true, true), "accent");
    EXPECT_EQ((layout::Line{1.0f, "border", "hover", {}}.color_for(false, true)), "hover");
    EXPECT_EQ((layout::Line{1.0f, "border", {}, {}}.color_for(true, true)), "border");
}

// ---------------------------------------------------------------- the sidebar button
TEST(Sheet, TheButtonsOptionTurnsARailIntoAHiddenSidebarAndBack) {
    using sheet::Sidebar;
    EXPECT_EQ(sheet::sidebar_for_button(true, {44, false}, 300, 44), (Sidebar{300, true}));
    EXPECT_EQ(sheet::sidebar_for_button(true, {44, false}, 90, 44), (Sidebar{160, true}));
    EXPECT_EQ(sheet::sidebar_for_button(false, {300, true}, 300, 44), (Sidebar{44, false}));
    EXPECT_FALSE(sheet::sidebar_for_button(true, {268, false}, 268, 44));
    EXPECT_FALSE(sheet::sidebar_for_button(false, {268, false}, 268, 44));
    EXPECT_FALSE(sheet::sidebar_for_button(false, {44, false}, 268, 44));
}

// ---------------------------------------------------------------- the tab row
TEST(Sheet, TheTabRowGivesUpWordsThenIconsThenItsOwnRoom) {
    using sheet::PanelButtons;
    sheet::TabRowIn in{.width = 1000, .buttons = true, .panels = 2, .panel_words = 150};
    sheet::TabRow r = sheet::plan_tab_row(in);
    EXPECT_FALSE(r.compact);
    EXPECT_EQ(r.left, 11.0f);
    EXPECT_EQ(r.right, 12.0f);
    EXPECT_EQ(r.buttons_width(), 116.0f);
    EXPECT_EQ(r.panels, PanelButtons::kWords);
    EXPECT_EQ(r.tabs, 1000 - 11 - 12 - 116 - 28 - 150.0f);
    EXPECT_FALSE(r.squeeze);

    in.width = 11 + 12 + 116 + 28 + 110 + 149;  // a pixel short for the words
    r = sheet::plan_tab_row(in);
    EXPECT_EQ(r.panels, PanelButtons::kIcons);
    EXPECT_EQ(r.tabs, 110 + 149 - 64.0f);

    in.width = 11 + 12 + 116 + 28 + 110 + 63;  // nor for two icons
    r = sheet::plan_tab_row(in);
    EXPECT_EQ(r.panels, PanelButtons::kNone);
    EXPECT_EQ(r.tabs, 173.0f);

    in.width = 11 + 12 + 116 + 28 + 89;
    r = sheet::plan_tab_row(in);
    EXPECT_TRUE(r.compact);
    EXPECT_EQ(r.left, 4.0f);
    EXPECT_EQ(r.buttons_width(), 68.0f);
    EXPECT_EQ(r.tabs, in.width - 4 - 4 - 68 - 28);

    in = {.width = 600, .lights = 40, .restore = true};
    r = sheet::plan_tab_row(in);
    EXPECT_EQ(r.left, 40.0f);
    EXPECT_EQ(r.panels, PanelButtons::kNone);
    EXPECT_EQ(r.tabs, 600 - 40 - 12 - 28 - 28.0f);
}

TEST(Sheet, TheActiveTabHasFeetAndNeverLeavesTheRow) {
    const sheet::TabRow wide = sheet::plan_tab_row({.width = 1000});
    sheet::TabParts t{.name = 50};
    EXPECT_EQ(sheet::tab_width(t, wide), 13 + 14 + 7 + 50 + 13.0f);
    t.active = true;
    EXPECT_EQ(sheet::tab_width(t, wide), 13 + 14 + 7 + 50 + 7 + 12 + 13 + 18.0f);
    t.zoomed = t.spinner = true;
    EXPECT_EQ(sheet::tab_width(t, wide), 13 + 14 + 7 + 50 + 3 * (7 + 12) + 13 + 18.0f);
    t = {.name = 900};
    EXPECT_EQ(sheet::tab_width(t, wide), 13 + 14 + 7 + 170 + 13.0f);

    const sheet::TabRow narrow = sheet::plan_tab_row({.width = 11 + 12 + 28 + 100});
    ASSERT_TRUE(narrow.squeeze);
    t = {.name = 900, .active = true, .zoomed = true, .dot = true};
    EXPECT_EQ(sheet::tab_width(t, narrow), narrow.tabs);
    t.name = 20;
    EXPECT_EQ(sheet::tab_width(t, narrow), 4 + 14 + 4 + 20 + 4 + 18.0f);
}

// ---------------------------------------------------------------- colours on a program's background
TEST(Sheet, InkIsBlackOrWhiteWithItsLessImportantShades) {
    const auto on_dark = sheet::ink_on(0x101010);
    EXPECT_EQ(on_dark.text, 0xffffffu);
    EXPECT_GT(on_dark.text, on_dark.dim);
    EXPECT_GT(on_dark.dim, on_dark.hover);
    EXPECT_GT(on_dark.hover, 0x101010u);
    const auto on_light = sheet::ink_on(0xf4f0e8);
    EXPECT_EQ(on_light.text, 0x000000u);
    EXPECT_GE(agentdesk::ui::color::contrast(on_light.dim, 0xf4f0e8), 4.5);
}

// ---------------------------------------------------------------- a program's own background
TEST(Sheet, AColourNeedsFourFifthsOfTheScreenAndKeepsItWithSeven) {
    sheet::Screen s = screen_of(10, 10, std::nullopt);
    for (int row = 0; row < 7; ++row)
        paint(s, row, 0, 10, kBase);
    std::optional<Bg> base = sheet::screen_background(s, std::nullopt);
    // The terminal's own background is no majority either.
    EXPECT_FALSE(base);
    paint(s, 7, 0, 10, kBase);
    base = sheet::screen_background(s, base);
    EXPECT_EQ(base, std::optional<Bg>(kBase));
    for (int i = 0; i < 3; ++i) {
        paint(s, 7, 0, 10, std::nullopt);
        base = sheet::screen_background(s, base);
        EXPECT_EQ(base, std::optional<Bg>(kBase));
        paint(s, 7, 0, 10, kBase);
        base = sheet::screen_background(s, base);
        EXPECT_EQ(base, std::optional<Bg>(kBase));
    }
    paint(s, 6, 0, 10, std::nullopt);
    paint(s, 7, 0, 10, std::nullopt);
    base = sheet::screen_background(s, base);
    EXPECT_FALSE(base);
    paint(s, 6, 0, 10, kBase);
    EXPECT_FALSE(sheet::screen_background(s, base));
}

TEST(Sheet, ScrollingStripesKeepTheMajorityColour) {
    for (int offset = 0; offset <= 5; ++offset) {
        sheet::Screen s = screen_of(80, 100, kBase);
        for (int row = 0; row < 80; ++row)
            if ((row + 1 + offset) % 5 == 3)
                paint(s, row, 0, 100, kRed);
        EXPECT_EQ(sheet::screen_background(s, std::nullopt), std::optional<Bg>(kBase)) << offset;
        EXPECT_EQ(sheet::screen_background(s, kBase), std::optional<Bg>(kBase)) << offset;
    }
}

TEST(Sheet, APopupInTheMiddleKeepsTheColourAroundIt) {
    sheet::Screen s = screen_of(40, 100, kBase);
    const auto base = sheet::screen_background(s, std::nullopt);
    ASSERT_EQ(base, std::optional<Bg>(kBase));
    for (int row = 3; row < 37; ++row)
        paint(s, row, 5, 95, kRed);
    EXPECT_FALSE(sheet::screen_background(s, std::nullopt));
    EXPECT_EQ(sheet::screen_background(s, base), base);
}

TEST(Sheet, AScreenOfTheTerminalsOwnBackgroundIsAMajorityWithoutAColour) {
    const auto base = sheet::screen_background(screen_of(10, 20, std::nullopt), std::nullopt);
    ASSERT_TRUE(base);
    EXPECT_FALSE(*base);
    EXPECT_FALSE(sheet::screen_background({}, std::nullopt));
    EXPECT_FALSE(sheet::screen_background(screen_of(1, 3, kBase), std::nullopt));  // too small to tell
}

TEST(Sheet, AShortPillAtTheEndOfABarDoesNotSplitIt) {
    for (const int width : {2, 3})
        for (const auto& [row, strip] : {std::pair{0, 0u}, std::pair{9, 1u}})
            for (const int start : {0, 20 - width}) {
                sheet::Screen s = screen_of(10, 20, kBase);
                paint(s, row, 0, 20, kRed);
                paint(s, row, start, start + width, kYellow);
                const auto actual = strips(s, kBase);
                EXPECT_EQ(actual[strip], all(20, kRed)) << row << ' ' << start << ' ' << width;
                EXPECT_EQ(actual[2][static_cast<std::size_t>(row)], kRed);
                EXPECT_EQ(actual[3][static_cast<std::size_t>(row)], kRed);
            }
}

TEST(Sheet, AFullHeightColumnReachesItsEdge) {
    for (const auto& [col, side] : {std::pair{0, 2u}, std::pair{19, 3u}}) {
        sheet::Screen s = screen_of(12, 20, kBase);
        for (int row = 0; row < 12; ++row)
            paint(s, row, col, col + 1, row == 5 ? kYellow : kGreen);
        const auto actual = strips(s, kBase);
        EXPECT_EQ(actual[side], all(12, kGreen));
        EXPECT_EQ(actual[0], all(20, kBase));
        EXPECT_EQ(actual[1], all(20, kBase));
    }
}

TEST(Sheet, AFullWidthBarReachesTheEdgeBesideAColumn) {
    for (const auto& [row, strip] : {std::pair{0, 0u}, std::pair{11, 1u}})
        for (const auto& [col, side] : {std::pair{0, 2u}, std::pair{19, 3u}}) {
            sheet::Screen s = screen_of(12, 20, kBase);
            for (int r = 0; r < 12; ++r)
                paint(s, r, col, col + 1, kGreen);
            paint(s, row, 0, 20, kRed);
            auto expected = all(12, kGreen);
            expected[static_cast<std::size_t>(row)] = kRed;
            const auto actual = strips(s, kBase);
            EXPECT_EQ(actual[strip], all(20, kRed));
            EXPECT_EQ(actual[side], expected) << row << ' ' << col;
        }
}

TEST(Sheet, GapsAndNeighbouringAccentsKeepHighlightsInsideTheGrid) {
    for (const Bg& gap : {kBase, Bg{}}) {
        sheet::Screen s = screen_of(12, 20, kBase);
        paint(s, 0, 0, 20, kRed);
        paint(s, 0, 5, 6, gap);
        paint(s, 0, 12, 13, gap);
        EXPECT_EQ(strips(s, kBase)[0], all(20, kBase));
    }
    sheet::Screen s = screen_of(12, 20, kBase);
    paint(s, 0, 0, 20, kRed);
    paint(s, 0, 8, 10, kYellow);
    paint(s, 0, 10, 12, kGreen);
    EXPECT_EQ(strips(s, kBase)[0], all(20, kBase));
}

TEST(Sheet, IsolatedHighlightsStayInsideTheGrid) {
    for (const Bg& base : {Bg{}, kBase}) {
        sheet::Screen s = screen_of(12, 30, base);
        paint(s, 0, 0, 8, kPurple);
        paint(s, 0, 9, 15, kGreen);
        paint(s, 0, 16, 22, kGreen);
        paint(s, 0, 23, 30, kRed);
        paint(s, 4, 0, 4, kRed);
        paint(s, 7, 26, 30, kRed);
        paint(s, 11, 4, 14, kYellow);
        const auto actual = strips(s, base);
        EXPECT_EQ(actual[0], all(30, base));
        EXPECT_EQ(actual[1], all(30, base));
        EXPECT_EQ(actual[2], all(12, base));
        EXPECT_EQ(actual[3], all(12, base));
    }
}

TEST(Sheet, BarsReachTheEdgesOfAScreenWithoutABackground) {
    sheet::Screen s = screen_of(6, 8, std::nullopt);
    paint(s, 0, 0, 8, kGreen);
    paint(s, 5, 0, 8, kRed);
    EXPECT_EQ(sheet::edge_runs(s, std::nullopt),
              (std::vector<EdgeRun>{{Side::kTop, 0, 8, *kGreen},
                                    {Side::kBottom, 0, 8, *kRed},
                                    {Side::kLeft, 0, 1, *kGreen},
                                    {Side::kLeft, 5, 6, *kRed},
                                    {Side::kRight, 0, 1, *kGreen},
                                    {Side::kRight, 5, 6, *kRed}}));
}

// What the view draws, not what the program named: reversed cells show their text colour, and the
// right half of a wide character has its left half's.
TEST(Sheet, BackgroundsOfAScreenAreTheOnesDrawn) {
    agentdesk::terminal::VtEngineOptions o;
    o.rows = 2;
    o.cols = 6;
    agentdesk::terminal::VtEngine vt(o);
    vt.feed("a\x1b[48;2;24;87;149mb\x1b[0m\x1b[38;2;24;87;149;7mc\x1b[0m\x1b[48;2;24;87;149m\xE4\xB8\xAD");
    const auto shot = vt.snapshot();
    const auto cells = agentdesk::ui::drawn_backgrounds(shot, {});
    ASSERT_EQ(cells.size(), 12u);
    EXPECT_FALSE(cells[0]);
    EXPECT_EQ(cells[1], kBase);
    EXPECT_EQ(cells[2], kBase);
    EXPECT_EQ(cells[3], kBase);
    EXPECT_EQ(cells[4], kBase);
    EXPECT_FALSE(cells[5]);
}

// ---------------------------------------------------------------- the terminal in its pane
TEST(Sheet, TheGridTakesWholeRowsAndSplitsWhatIsLeft) {
    const Rect g = sheet::grid_area({100, 50, 412, 245}, 6, 18, 8, 20);
    EXPECT_EQ(g.x, 106.0f);
    EXPECT_EQ(g.w, 400.0f);
    EXPECT_EQ(g.h, 200.0f);  // 209 px hold 10 rows
    EXPECT_EQ(g.y, 50 + 18 + 4.0f);
    const Rect tiny = sheet::grid_area({0, 0, 10, 10}, 6, 18, 8, 20);
    EXPECT_EQ(tiny.w, 0.0f);
    EXPECT_EQ(tiny.h, 20.0f);
}

TEST(Sheet, WhatIsAroundTheHolesIsCoveredOnce) {
    const Rect area{0, 0, 100, 80};
    EXPECT_EQ(sheet::around(area, {}).size(), 1u);
    const std::vector<Rect> holes{{10, 10, 30, 60}, {50, 10, 40, 20}, {50, 40, 60, 30}};
    const auto rects = sheet::around(area, holes);
    float open = 0.0f;
    for (const Rect& h : holes)
        open += std::min(h.x + h.w, 100.0f) * h.h - h.x * h.h;
    EXPECT_FLOAT_EQ(area_of(rects), 100 * 80 - open);
    for (std::size_t i = 0; i < rects.size(); ++i) {
        for (const Rect& h : holes)
            EXPECT_FALSE(overlap(rects[i], h));
        for (std::size_t k = i + 1; k < rects.size(); ++k)
            EXPECT_FALSE(overlap(rects[i], rects[k]));
    }
    EXPECT_TRUE(sheet::around(area, {area}).empty());
}

// ---------------------------------------------------------------- the sidebar's rows
TEST(Sheet, LettersReadOnEveryColour) {
    for (const char* c : {"ansi1", "ansi2", "ansi3", "ansi4", "ansi5", "ansi6"})
        EXPECT_GE(agentdesk::ui::color::contrast(sheet::letter_color(c), 0xffffff), 3.0) << c;
    EXPECT_EQ(sheet::letter_color("nope"), sheet::letter_color("ansi6"));
}

TEST(Sheet, ALeadingEmojiIsTheSpacesMark) {
    using P = std::pair<std::string, std::string>;
    EXPECT_EQ(sheet::split_emoji("api"), (P{"", "api"}));
    EXPECT_EQ(sheet::split_emoji(""), (P{"", ""}));
    EXPECT_EQ(sheet::split_emoji("\xF0\x9F\x9A\x80 rocket"), (P{"\xF0\x9F\x9A\x80", "rocket"}));
    EXPECT_EQ(sheet::split_emoji("\xF0\x9F\x9A\x80"), (P{"\xF0\x9F\x9A\x80", ""}));
    // Text symbols are part of the name, unless asked to be a picture.
    EXPECT_EQ(sheet::split_emoji("\xE2\x9C\x93 done"), (P{"", "\xE2\x9C\x93 done"}));
    EXPECT_EQ(sheet::split_emoji("\xE2\x9C\x94\xEF\xB8\x8F ok"), (P{"\xE2\x9C\x94\xEF\xB8\x8F", "ok"}));
    // One picture of several code points: a flag, a skin tone, a joined family.
    EXPECT_EQ(sheet::split_emoji("\xF0\x9F\x87\xB9\xF0\x9F\x87\xBCtw"),
              (P{"\xF0\x9F\x87\xB9\xF0\x9F\x87\xBC", "tw"}));
    EXPECT_EQ(sheet::split_emoji("\xF0\x9F\x91\x8D\xF0\x9F\x8F\xBD ok"),
              (P{"\xF0\x9F\x91\x8D\xF0\x9F\x8F\xBD", "ok"}));
    const std::string coder = "\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x92\xBB";
    EXPECT_EQ(sheet::split_emoji(coder + "dev"), (P{coder, "dev"}));
    EXPECT_EQ(sheet::split_emoji("\xE4\xB8\xAD\xE6\x96\x87"), (P{"", "\xE4\xB8\xAD\xE6\x96\x87"}));
}

TEST(Sheet, HelpersFoldByChoiceThenByOptionAndNeverWhileOneIsBlocked) {
    EXPECT_FALSE(sheet::helpers_folded(std::nullopt, false, false));
    EXPECT_TRUE(sheet::helpers_folded(std::nullopt, true, false));
    EXPECT_FALSE(sheet::helpers_folded(false, true, false));
    EXPECT_TRUE(sheet::helpers_folded(true, false, false));
    EXPECT_FALSE(sheet::helpers_folded(true, true, true));
}

// ---------------------------------------------------------------- the new default
TEST(Sheet, OnlyTheFormerDefaultMovesToTheNewOneAndOnlyOnce) {
    EXPECT_EQ(layout::kDefaultLayout, "sheet");
    EXPECT_TRUE(sheet::takes_new_default("workspace", false, false));
    EXPECT_FALSE(sheet::takes_new_default("workspace", true, false));   // went back to it since
    EXPECT_FALSE(sheet::takes_new_default("workspace", false, true));   // a file of their own
    for (const char* l : {"terminals", "stage", "mac", "mine", "sheet"})
        EXPECT_FALSE(sheet::takes_new_default(l, false, false)) << l;
}

// Keys bound for the former default go on working in the layout that replaced it.
TEST(Sheet, TakesTheFormerDefaultsKeysUntilItHasItsOwn) {
    using agentdesk::ui::Keymap;
    const auto f9 = *Keymap::parse("f9");
    Keymap k = Keymap::defaults();
    ASSERT_TRUE(k.apply({{"layout:workspace", {{"f9", "tab.new"}}}}).empty());
    k.set_layout("sheet");
    EXPECT_EQ(k.global(f9), "tab.new");
    EXPECT_EQ(k.layout_map().size(), 1u);
    k.set_layout("terminals");
    EXPECT_FALSE(k.global(f9).has_value());
    ASSERT_TRUE(k.apply({{"layout:sheet", {{"f9", "space.new"}}}}).empty());
    k.set_layout("sheet");
    EXPECT_EQ(k.global(f9), "space.new");
    k.set_layout("workspace");
    EXPECT_EQ(k.global(f9), "tab.new");
}

TEST(Sheet, TheSidebarAndPanelKeepTheirSizesInTheNewDefault) {
    layout::State from;
    from.nodes["sidebar"] = {.size = layout::Span::pixels(320), .hidden = true};
    from.nodes["spaces"].size = layout::Span::weight(2);
    from.nodes["panel"] = {.size = layout::Span::pixels(500), .hidden = false};
    from.nodes["status"].hidden = true;
    const layout::State to = sheet::carried_clicks(from);
    ASSERT_EQ(to.nodes.size(), 3u);
    EXPECT_EQ(to.nodes.at("sidebar").size, layout::Span::pixels(320));
    EXPECT_EQ(to.nodes.at("sidebar").hidden, true);
    EXPECT_EQ(to.nodes.at("spaces").size, layout::Span::weight(2));
    EXPECT_EQ(to.nodes.at("panel").size, layout::Span::pixels(500));
    EXPECT_FALSE(to.nodes.at("panel").hidden);
}
