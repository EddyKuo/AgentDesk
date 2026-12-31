#pragma once
// The colours of the Settings window, worked out from the theme so that its text reads on both the
// page and the cards whatever the theme is.
#include "agentdesk/ui/color_math.hpp"

namespace agentdesk::ui {

struct SettingsTheme {
    color::Rgb background = 0, popover = 0, surface = 0;
    color::Rgb foreground = 0, muted = 0, blocked = 0;
};

struct SettingsPalette {
    color::Rgb rail = 0, canvas = 0, card = 0;           // the navigation, the page, a group of rows
    color::Rgb control = 0, control_hover = 0;           // buttons, steppers, combos
    color::Rgb foreground = 0, muted = 0, dim = 0;       // titles, notes, headings
    color::Rgb danger = 0, danger_fill = 0;              // problems; a button that removes something
    color::Rgb border = 0, subtle_border = 0;            // around controls; around cards, between rows
    color::Rgb nav_active = 0, nav_hover = 0, row_hover = 0;
    color::Rgb switch_off = 0;
};

[[nodiscard]] SettingsPalette settings_palette(const SettingsTheme& t);

}  // namespace agentdesk::ui
