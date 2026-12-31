// The Settings window's colours (ui/settings_palette.hpp).
#include "agentdesk/ui/settings_palette.hpp"

#include <gtest/gtest.h>

using agentdesk::ui::settings_palette;
using agentdesk::ui::SettingsTheme;
namespace color = agentdesk::ui::color;

namespace {
void expect_readable(const SettingsTheme& t) {
    const auto p = settings_palette(t);
    for (const color::Rgb text : {p.foreground, p.muted, p.dim, p.danger})
        for (const color::Rgb under : {p.canvas, p.card})
            EXPECT_GE(color::contrast(text, under), color::kTextAA) << std::hex << text << " on " << under;
}
}  // namespace

TEST(SettingsPalette, TextReadsOnThePageAndTheCards) {
    expect_readable({0x0d1017, 0x1f232d, 0x10141c, 0xe6e6e6, 0x8b93a5, 0xf07178});  // dark
    expect_readable({0xfafafa, 0xffffff, 0xf0f0f0, 0x202020, 0x9a9a9a, 0xff8080});  // light, weak greys
    expect_readable({0x808080, 0x808080, 0x808080, 0x888888, 0x808080, 0x808080});  // nothing readable
}

TEST(SettingsPalette, ABackgroundTheTextCannotSitOnIsNotTheBase) {
    // Dark interface text over a dark terminal background: the light surface carries it.
    const auto p = settings_palette({0x101010, 0x181818, 0xc0c0c0, 0x000000, 0x202020, 0x800000});
    EXPECT_GT(color::relative_luminance(p.card), 0.5);
}

TEST(SettingsPalette, CardsRiseFromADarkPageAndSitWhiteOnALightOne) {
    const auto dark = settings_palette({0x0d1017, 0x1f232d, 0x10141c, 0xe6e6e6, 0x8b93a5, 0xf07178});
    EXPECT_GT(color::relative_luminance(dark.card), color::relative_luminance(dark.canvas));
    EXPECT_LT(color::relative_luminance(dark.rail), color::relative_luminance(dark.canvas));
    const auto light = settings_palette({0xffffff, 0xffffff, 0xf5f5f5, 0x202020, 0x666666, 0xc02020});
    EXPECT_EQ(light.card, 0xffffffU);
    EXPECT_LT(color::relative_luminance(light.canvas), color::relative_luminance(light.card));
}
