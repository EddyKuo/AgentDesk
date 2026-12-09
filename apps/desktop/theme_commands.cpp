// The theme features' glue: picking this frame's palette (the layout's theme for the appearance,
// the theme editor's draft in its place while the editor is open, then the tint by agent state),
// and their commands, so commands.cpp and frame.cpp only hand over to here.
#include "app_internal.hpp"
#include "window_ops.hpp"

namespace agentdesk::desktop {
namespace detail {

namespace {

// The translucent window's palette: the chrome (sidebar, tab bar, headers) and the terminals'
// background at `opacity` over the blurred desktop; the canvas under them is not painted at all
// (frame.cpp), so each place has one coat. The canvas colour itself stays solid, as do cards,
// popovers, dialogs and fields, so what sits on top of the window stays readable.
Palette translucent_palette(const Palette& p, float opacity) {
    const auto fade = [opacity](ImU32 c) {
        return alpha(c, static_cast<int>(std::lround(static_cast<float>(c >> 24) * opacity)));
    };
    Palette t = p;
    t.sidebar = fade(p.sidebar);
    t.term_bg = fade(p.term_bg);
    return t;
}

}  // namespace

bool window_translucent(const App::State& s) {
    return s.config.window != nullptr && s.settings.translucent && window_supports_translucency();
}

bool window_see_through(const App::State& s) {
    return window_translucent(s) && s.settings.window_opacity < 1.0f;
}

void update_palette(App::State& s) {
    static const Palette* shown_base = nullptr;
    static Palette glass{};  // the translucent copy g_pal points at while the window is translucent
    static const Palette* glass_of = nullptr;
    static float glass_opacity = 1.0f;
    const auto pair = layout_theme_pair(s.settings);
    const Palette* base =
        effective_palette(resolved_appearance(s), pair.first, pair.second, s.layout().theme);
    bool draft_changed = false;
    if (const Palette* draft = theme_editor_draft(s, &draft_changed))
        base = draft;  // the whole window previews the theme being edited
    const AmbientResult tinted = ambient_palette(s, base, theme_editor_open(s));

    const bool translucent = window_translucent(s);
    window_set_translucent(s.config.window, translucent);
    const float opacity = translucent ? s.settings.window_opacity : 1.0f;
    const Palette* shown = tinted.palette;
    bool glass_changed = false;
    if (opacity < 1.0f) {
        if (glass_of != tinted.palette || glass_opacity != opacity || tinted.recolor || draft_changed) {
            glass = translucent_palette(*tinted.palette, opacity);
            glass_changed = true;
        }
        shown = &glass;
    } else if (glass_of != nullptr) {
        glass_changed = true;  // back to the solid palette
    }
    glass_of = opacity < 1.0f ? tinted.palette : nullptr;
    glass_opacity = opacity;

    if (base != shown_base) {  // another theme (or its other kind): the whole style again
        shown_base = base;
        g_pal = shown;
        apply_style(s.dpi, ui_scale(s.settings));
    } else if (shown != g_pal || tinted.recolor || draft_changed ||
               glass_changed) {  // only the colours moved
        g_pal = shown;
        apply_style_colors();
    }
}

std::optional<std::string> exec_theme_command(App::State& s, const std::string& name,
                                              const std::string& arg) {
    if (auto r = exec_appearance_command(s, name, arg))
        return r;
    if (auto r = exec_suggest_command(s, name))
        return r;
    if (name == "theme.ambient") {
        if (arg != "off" && arg != "subtle")
            return std::string("theme.ambient is off or subtle");
        s.settings.ambient = arg;
        save_settings(s.settings);
        return std::string();
    }
    if (auto r = exec_theme_editor_command(s, name, arg))
        return r;
    return std::nullopt;
}

}  // namespace detail
}  // namespace agentdesk::desktop
