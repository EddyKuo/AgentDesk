// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "agentdesk/ui/settings_palette.hpp"

namespace agentdesk::ui {

using color::contrast;
using color::kTextAA;
using color::mix;
using color::Rgb;

namespace {
// Below this luminance white text reads better than black.
constexpr double kDarkBelow = 0.179;
constexpr Rgb kWhite = 0xffffff;
constexpr Rgb kBlack = 0x000000;
}  // namespace

SettingsPalette settings_palette(const SettingsTheme& t) {
    // A theme's background may be one its interface text can't be read on: the first surface that
    // carries the text is the base of everything else.
    Rgb base = t.background;
    for (const Rgb c : {t.background, t.popover, t.surface})
        if (contrast(t.foreground, c) >= kTextAA) {
            base = c;
            break;
        }
    const bool dark = color::relative_luminance(base) < kDarkBelow;
    const Rgb tint_ink = contrast(t.foreground, base) >= kTextAA ? t.foreground : dark ? kWhite : kBlack;
    const auto tint = [&](double amount) { return mix(base, tint_ink, amount); };

    SettingsPalette p;
    p.canvas = dark ? base : tint(0.033);
    p.card = dark ? tint(0.055) : base;
    const Rgb ink = color::relative_luminance(p.card) < kDarkBelow ? kWhite : kBlack;
    // The colour itself, or as little of the ink mixed in as makes it readable on page and cards.
    const auto readable = [&](Rgb c) {
        for (int step = 0; step < 10; ++step) {
            const Rgb candidate = step == 0 ? c : mix(c, ink, step / 10.0);
            if (contrast(candidate, p.canvas) >= kTextAA && contrast(candidate, p.card) >= kTextAA)
                return candidate;
        }
        return ink;
    };
    p.foreground = readable(t.foreground);
    p.muted = readable(t.muted);
    p.dim = readable(tint(dark ? 0.55 : 0.61));
    p.danger = readable(t.blocked);
    p.danger_fill = mix(t.blocked, kBlack, 0.38);
    p.control = tint(dark ? 0.11 : 0.055);
    p.control_hover = tint(dark ? 0.17 : 0.095);
    p.rail = dark ? mix(base, kBlack, 0.18) : mix(tint(0.045), 0xb8ad9b, 0.04);
    p.border = tint(dark ? 0.13 : 0.15);
    p.subtle_border = tint(dark ? 0.08 : 0.10);
    p.nav_active = dark ? tint(0.11) : p.card;
    p.nav_hover = tint(dark ? 0.065 : 0.08);
    p.row_hover = tint(dark ? 0.085 : 0.035);
    p.switch_off = tint(dark ? 0.2 : 0.32);
    return p;
}

}  // namespace agentdesk::ui
