// The style layouts' shared plumbing: settings in ui.json, the hooks the window's shared files call,
// and the dispatch to each style's own drawing file.
#include "agentdesk/ui/terminals_options.hpp"
#include "app_internal.hpp"

namespace agentdesk::desktop {
namespace detail {

namespace {
// The shown layout's style; none while Focus mode puts its own tree in place (its panes, toasts
// and keys are the plain ones then).
const std::string& style_of(const App::State& s) {
    static const std::string kNone;
    return s.settings.focus_on ? kNone : s.layout().style;
}

bool is_string(const nlohmann::json& j, const char* k) {
    return j.contains(k) && j[k].is_string();
}

bool is_bool(const nlohmann::json& j, const char* k) {
    return j.contains(k) && j[k].is_boolean();
}
}  // namespace

// Wrong types and unknown values fall back to the defaults. The Tiling layout's tiling_gaps and
// tiling_gaps_on carry over to Terminals until the new keys are written.
void read_style_settings(const nlohmann::json& j, StyleSettings& out) {
    auto number = [&](const char* k, const char* old) -> const nlohmann::json* {
        if (j.contains(k) && j[k].is_number())
            return &j[k];
        if (j.contains(old) && j[old].is_number())
            return &j[old];
        return nullptr;
    };
    auto boolean = [&](const char* k, const char* old) -> const nlohmann::json* {
        if (is_bool(j, k))
            return &j[k];
        if (is_bool(j, old))
            return &j[old];
        return nullptr;
    };
    if (const auto* g = number("terminals_gaps", "tiling_gaps"))
        out.terminals_gaps = ui::terminals::clamp_gaps(g->get<float>());
    if (const auto* g = boolean("terminals_gaps_on", "tiling_gaps_on"))
        out.terminals_gaps_on = g->get<bool>();
    if (is_bool(j, "terminals_square"))
        out.terminals_square = j["terminals_square"].get<bool>();
    if (is_bool(j, "fun_layouts"))
        out.fun_layouts = j["fun_layouts"].get<bool>();
    const StyleSettings d;
    if (is_string(j, "classic_effects")) {
        const std::string e = j["classic_effects"].get<std::string>();
        out.classic_effects = e == "off" || e == "full" ? e : d.classic_effects;
    }
    if (is_bool(j, "classic_mono_terminal"))
        out.classic_mono_terminal = j["classic_mono_terminal"].get<bool>();
    if (is_string(j, "sheet_pane_gaps"))
        out.sheet_pane_gaps =
            ui::sheet::pane_gaps_word(ui::sheet::pane_gaps_of(j["sheet_pane_gaps"].get<std::string>()));
    const auto one_of = [&](const char* k, const char* other, std::string& to) {
        if (is_string(j, k) && j[k].get<std::string>() == other)
            to = other;
    };
    one_of("sheet_sidebar_button", "hide", out.sheet_sidebar_button);
    one_of("sheet_space_marks", "letter", out.sheet_space_marks);
    one_of("sheet_helpers", "folded", out.sheet_helpers);
    if (is_bool(j, "sheet_idle_open"))
        out.sheet_idle_open = j["sheet_idle_open"].get<bool>();
    if (const auto it = j.find("sheet_helper_folds"); it != j.end() && it->is_object())
        for (const auto& [id, folded] : it->items())
            if (folded.is_boolean())
                out.sheet_helper_folds[id] = folded.get<bool>();
}

void write_style_settings(nlohmann::json& j, const StyleSettings& in) {
    j["terminals_square"] = in.terminals_square;
    j["terminals_gaps"] = in.terminals_gaps;
    j["terminals_gaps_on"] = in.terminals_gaps_on;
    j["fun_layouts"] = in.fun_layouts;
    j["classic_effects"] = in.classic_effects;
    j["classic_mono_terminal"] = in.classic_mono_terminal;
    j["sheet_pane_gaps"] = in.sheet_pane_gaps;
    j["sheet_sidebar_button"] = in.sheet_sidebar_button;
    j["sheet_space_marks"] = in.sheet_space_marks;
    j["sheet_helpers"] = in.sheet_helpers;
    j["sheet_idle_open"] = in.sheet_idle_open;
    j["sheet_helper_folds"] = in.sheet_helper_folds;
    // Keys of removed layouts leave the file in save_settings (ui::styles::drop_obsolete_settings):
    // `j` holds only what is written, not the file's own keys.
}

std::string style_chord_for(const App::State& s, const std::string& command) {
    for (const auto& [chord, cmd] : s.keymap.layout_map())
        if (cmd == command)
            return ui::Keymap::format(chord);
    return s.keymap.chord_for(command);
}

float line_px(float w) {
    if (w <= 1.0f)
        return std::max(0.0f, w);
    return std::max(1.0f, std::round(px(w)));
}

bool styled_panes(const std::string& style) {
    return style == "classic" || style == "pair" || style == "sheet";
}

StyledPane draw_styled_pane(App::State& s, const std::string& id, const ui::SessionView& v, ImVec2 pos,
                            ImVec2 max, const ui::styles::PaneLook& look, bool focused, bool connected) {
    if (style_of(s) == "classic")
        return draw_classic_pane(s, id, v, pos, max, look, focused, connected);
    if (style_of(s) == "pair")
        return draw_pair_pane(s, id, v, pos, max, focused);
    if (style_of(s) == "sheet")
        return draw_sheet_pane(s, id, v, pos, max, look, focused);
    return {pos, max};
}

std::optional<ui::Rect> style_terminal_grid(App::State& s, const std::string& id, ImVec2 min, ImVec2 max) {
    if (style_of(s) == "sheet")
        return sheet_terminal_grid(s, id, min, max);
    return std::nullopt;
}

bool style_paints_terminals(const App::State& s) {
    return style_of(s) == "sheet";
}

std::optional<ImVec2> style_pane_chrome(App::State& s, const ui::styles::PaneLook& look) {
    if (style_of(s) == "sheet")
        return sheet_pane_chrome(look);
    return std::nullopt;
}

void style_panes_backdrop(App::State& s, const ui::Rect& area, const std::vector<ui::Rect>& rects) {
    if (style_of(s) == "sheet")
        sheet_panes_backdrop(s, area, rects);
}

bool draw_styled_no_tab(App::State& s, ImDrawList* dl, ImVec2 pos, ImVec2 size, bool connected) {
    (void)connected;
    if (style_of(s) == "classic")
        return draw_classic_no_tab(s, dl, pos, size);
    return false;
}

void style_terminal_theme(App::State& s, ui::TerminalTheme& theme) {
    if (style_of(s) == "classic")
        classic_terminal_theme(s, theme);
}

bool style_holds_keyboard(const App::State& s) {
    return s.styles.resize.on || (style_of(s) == "classic" && s.styles.classic.menu >= 0);
}

void style_terminal_overlay(App::State& s, ImVec2 body_min, ImVec2 body_size) {
    if (style_of(s) == "classic")
        classic_terminal_overlay(s, body_min, body_size);
}

bool draw_style_block(App::State& s, const lay::Node& n, ImVec2 pos, ImVec2 size) {
    const std::string& m = n.content.value;
    if (m == "classic-menubar")
        draw_classic_menubar(s, pos, size.x, size.y);
    else if (m == "classic-tabs")
        draw_classic_tabs(s, pos, size.x, size.y);
    else if (m == "classic-status")
        draw_classic_status(s, pos, size.x, size.y);
    else if (m == "classic-sidebar")
        draw_classic_sidebar(s, pos, size.x, size.y);
    else if (m == "garden-bar")
        draw_garden_bar(s, pos, size.x, size.y);
    else if (m == "garden-scene")
        draw_garden_scene(s, pos, size);
    else if (m == "sheet-side")
        draw_sheet_side(s, safe::string_or(n.content.props, "part", "spaces"), pos, size);
    else if (m == "sheet-tabs")
        draw_sheet_tabs(s, pos, size.x, size.y);
    else
        return false;
    return true;
}

std::optional<lay::Node> style_layout_tree(const App::State& s, const lay::Node& tree) {
    if (style_of(s) == "terminals")
        return terminals_layout_tree(s, tree);
    if (style_of(s) == "stage")
        return stage_layout_tree(s, tree);
    if (style_of(s) == "sheet")
        return sheet_layout_tree(s, tree);
    return std::nullopt;
}

bool draw_style_backgrounds(App::State& s, const lay::Node& tree) {
    return style_of(s) == "sheet" && draw_sheet_backgrounds(s, tree);
}

void draw_style_backdrop(App::State& s, const lay::Node& tree) {
    (void)s;
    (void)tree;
}

void draw_style_overlay(App::State& s) {
    draw_resize_mode(s);  // any layout; ends itself in Focus or when the window loses focus
    draw_stage_overlay(s);  // the stage fading in after a swap
    if (style_of(s) == "classic")
        draw_classic_overlay(s);
}

void style_tick(App::State& s) {
    track_state_changes(s);  // whatever layout shows
    pair_tick(s);
}

ui::styles::ToastArea style_toast_area(const App::State& s) {
    return ui::styles::toast_area(style_of(s));
}

bool style_draws_window_buttons(const App::State& s) {
    return style_of(s) == "classic";  // text buttons in its menu bar
}

bool style_layout_preview(ImDrawList* d, const std::string& name, ImVec2 a, ImVec2 size) {
    if (name == "classic")
        classic_layout_preview(d, a, size);
    else if (name == "pair")
        pair_layout_preview(d, a, size);
    else if (name == "garden")
        garden_layout_preview(d, a, size);
    else if (name == "sheet")
        sheet_layout_preview(d, a, size);
    else
        return false;
    return true;
}

bool look_style_options(App::State& s) {
    const std::string& st = s.layout().style;  // the layout picked, also under Focus mode
    if (st != "terminals" && st != "classic" && st != "stage" && st != "sheet")
        return false;
    if (st == "sheet")
        return look_sheet_options(s);
    if (st == "terminals")
        return look_terminals_options(s);
    if (st == "stage")
        return look_stage_options(s);
    return look_classic_options(s);
}

void track_state_changes(App::State& s) {
    auto& ch = s.styles.changes;
    const long long now =
        std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
    for (const auto& [id, v] : s.views_by_id) {
        if (v.lost || v.process_state != "Running")
            continue;
        const Attention a = s.attention_of(id);
        const auto it = ch.last.find(id);
        if (it == ch.last.end() || it->second != a) {
            ch.last[id] = a;
            ch.changed_at[id] = now;
        }
    }
}

std::optional<std::string> exec_style_command(App::State& s, const std::string& name,
                                              const std::string& arg) {
    if (name == "pane.split" && arg == "auto") {
        // Toward the focused pane's longer side (any layout).
        const std::string id = s.ws.focused_session();
        ui::Rect r = s.pane_area;
        if (const auto it = s.pane_rects.find(id); it != s.pane_rects.end())
            r = it->second;
        run_command(s, std::string("pane.split:") + ui::terminals::split_direction(r.w, r.h));
        return std::string();
    }
    if (name == "pane.resize") {
        // "<dir>" moves 40 px, "<dir>:<px>" that far. In the resize mode a pane that cannot move
        // any further makes the hint flash once.
        const auto parsed = ui::terminals::parse_resize(arg);
        if (!parsed)
            return std::string("pane.resize needs <left|right|up|down>[:<px>]");
        if (!s.ws.resize(parse_dir(parsed->first), px(parsed->second), s.pane_area) && s.styles.resize.on)
            s.styles.resize.flash_until = Clock::now() + std::chrono::milliseconds(150);
        return std::string();
    }
    if (auto r = exec_terminals_command(s, name))
        return r;
    if (auto r = exec_garden_command(s, name, arg))
        return r;
    return exec_classic_command(s, name);
}

}  // namespace detail
}  // namespace agentdesk::desktop
