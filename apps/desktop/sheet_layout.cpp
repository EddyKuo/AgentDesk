// The Sheet layout: the active tab and the panes under it are one surface on the chrome. Its tab
// row, its panes' headers and edges, the background of a full-screen program run out to those edges,
// the see-through window's one coat of colour, and its Settings rows. The sidebar is in
// sheet_side.cpp, the rules without a screen in libs/ui sheet.hpp.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "agentdesk/ui/sheet.hpp"
#include "app_internal.hpp"

namespace agentdesk::desktop {
namespace detail {

namespace sheet = ui::sheet;

namespace {
constexpr float kTabHeight = 35.0f;  // the tabs stand on the row's bottom edge
constexpr float kTabRadius = 9.0f;

ImU32 u32(sheet::Rgb c) {
    return IM_COL32((c >> 16) & 255, (c >> 8) & 255, c & 255, 255);
}

sheet::Options options_of(const StyleSettings& st) {
    return {sheet::pane_gaps_of(st.sheet_pane_gaps), st.sheet_sidebar_button == "hide",
            st.sheet_space_marks == "letter", st.sheet_helpers == "folded"};
}

bool has_gaps(const App::State& s) {
    return sheet::pane_gaps_of(s.settings.styles.sheet_pane_gaps) > 0;
}

// ---------------------------------------------------------------- a program's own background
// The colours the backgrounds are worked out with, as one number to notice a change by.
std::uint64_t colors_key(const ui::TerminalTheme& t) {
    std::uint64_t h = 1469598103934665603ull;
    const auto add = [&h](ImU32 c) { h = (h ^ c) * 1099511628211ull; };
    add(t.default_bg);
    add(t.default_fg);
    if (t.ansi != nullptr)
        for (const ImU32 c : *t.ansi)
            add(c);
    return h;
}

// What the full-screen program in `id` fills its terminal with. Nothing for one that does not use
// the alternate screen, and in a pane another window sizes: its screen ends somewhere inside.
const StyleUi::Sheet::Program& program_fill(App::State& s, const std::string& id) {
    static const StyleUi::Sheet::Program kNothing;
    const auto v = s.views_by_id.find(id);
    const auto it = s.by_id.find(id);
    if (v == s.views_by_id.end() || it == s.by_id.end() || !v->second.is_controller)
        return kNothing;
    const auto snap = it->second->snapshot();
    if (!snap || !snap->alt_screen) {
        s.styles.sheet.programs.erase(id);
        return kNothing;
    }
    ui::TerminalTheme theme;
    theme.default_bg = g_pal->term_bg;
    theme.default_fg = g_pal->term_fg;
    theme.ansi = g_pal->ansi;
    const std::uint64_t colors = colors_key(theme);
    auto [at, fresh] = s.styles.sheet.programs.try_emplace(id);
    StyleUi::Sheet::Program& p = at->second;
    if (!fresh && p.generation == snap->generation && p.seq == snap->seq && p.colors == colors)
        return p;
    if (p.colors != colors)
        p.fill.reset();  // another theme's colours say nothing about this one's
    p.generation = snap->generation;
    p.seq = snap->seq;
    p.colors = colors;
    const sheet::Screen screen{snap->rows, snap->cols, ui::drawn_backgrounds(*snap, theme)};
    p.fill = sheet::screen_background(screen, p.fill);
    p.edges = sheet::edge_runs(screen, p.fill.value_or(std::nullopt));
    return p;
}

// The colour itself, for what joins the terminal: its header, its edge and the tab above it.
std::optional<sheet::Rgb> program_color(App::State& s, const std::string& id) {
    return program_fill(s, id).fill.value_or(std::nullopt);
}

// The pane that is alone on the sheet under the active tab ("" when several share it).
std::string pane_on_sheet(App::State& s) {
    const ui::Tab* tab = s.ws.active_tab();
    if (tab == nullptr)
        return {};
    if (!tab->zoomed.empty())
        return tab->zoomed;
    const auto ids = s.ws.sessions_in(*tab);
    return ids.size() == 1 ? ids.front() : std::string();
}

// ---------------------------------------------------------------- the tab row
struct RowTab {
    int i = 0;
    std::string label;
    Attention att = Attention::kNone;
    float w = 0.0f;  // screen px, the active one's feet included
};

struct Row {
    ImVec2 pos;
    ImVec2 size;
    sheet::TabRow plan;
    ImU32 fill = 0;   // the active tab's colour, the sheet's under it
    ImU32 ink = 0;    // what is written on it
    ImU32 close = 0;  // its close button
    bool program = false;
    [[nodiscard]] float top() const { return pos.y + size.y - px(kTabHeight); }
    [[nodiscard]] float bottom() const { return pos.y + size.y; }
    [[nodiscard]] float middle() const { return pos.y + size.y - px(kTabHeight * 0.5f); }
};

float text_width(ImFont* font, float size, const std::string& text) {
    return font->CalcTextSizeA(fpx(size), FLT_MAX, 0, text.c_str()).x;
}

std::vector<RowTab> measure(App::State& s, ui::Space& sp, const sheet::TabRow& plan) {
    std::vector<RowTab> tabs;
    for (int i = 0; i < static_cast<int>(sp.tabs.size()); ++i) {
        const ui::Tab& tab = sp.tabs[static_cast<std::size_t>(i)];
        const auto ids = s.ws.sessions_in(tab);
        RowTab t{i, tab_label(s, tab, i, ids, false), tab_attention(s, ids), 0.0f};
        sheet::TabParts parts;
        parts.active = i == sp.active_tab;
        parts.name = text_width(parts.active ? s.fonts.ui_medium : s.fonts.ui, 12.5f, t.label) / g_scale;
        parts.zoomed = !tab.zoomed.empty();
        parts.spinner = t.att == Attention::kWorking;
        parts.dot = t.att == Attention::kBlocked || t.att == Attention::kDone;
        t.w = std::ceil(sheet::tab_width(parts, plan) * g_scale);
        tabs.push_back(std::move(t));
    }
    return tabs;
}

// The active tab's shape in [a, b]: round at the top, and unless the row is compact a foot at each
// side that curves out into the sheet. A see-through window has had no chrome painted here, so what
// the curves leave out gets it now.
void draw_active_shape(App::State& s, ImDrawList* dl, const Row& row, ImVec2 a, ImVec2 b) {
    const float foot = row.plan.compact ? 0.0f : px(sheet::kTabFoot);
    const float r = px(kTabRadius);
    const ImVec2 ta(a.x + foot, a.y);
    const ImVec2 tb(b.x - foot, b.y);
    dl->AddRectFilled(ta, tb, row.fill, r, ImDrawFlags_RoundCornersTop);
    if (foot > 0.0f) {
        corner_wedge(dl, ImVec2(ta.x, b.y), foot, ImVec2(-1.0f, -1.0f), row.fill);
        corner_wedge(dl, ImVec2(tb.x, b.y), foot, ImVec2(1.0f, -1.0f), row.fill);
    }
    if (!window_see_through(s))
        return;
    const ImU32 chrome = g_pal->sidebar;
    corner_wedge(dl, ta, r, ImVec2(1.0f, 1.0f), chrome);
    corner_wedge(dl, ImVec2(tb.x, ta.y), r, ImVec2(-1.0f, 1.0f), chrome);
    if (foot <= 0.0f)
        return;
    dl->AddRectFilled(a, ImVec2(ta.x, b.y - foot), chrome);
    dl->AddRectFilled(ImVec2(tb.x, a.y), ImVec2(b.x, b.y - foot), chrome);
    constexpr float kHalfPi = 1.57079633f;
    dl->PathLineTo(ImVec2(a.x, b.y - foot));
    dl->PathArcTo(ImVec2(a.x, b.y - foot), foot, 0.0f, kHalfPi);
    dl->PathFillConvex(chrome);
    dl->PathLineTo(ImVec2(b.x, b.y - foot));
    dl->PathArcTo(ImVec2(b.x, b.y - foot), foot, kHalfPi, 2.0f * kHalfPi);
    dl->PathFillConvex(chrome);
}

// One tab in [a, b]. Selects on mouse-up over the same tab; a press dragged onto another tab sets
// `drop`; double-click renames.
void draw_tab(App::State& s, ImDrawList* dl, ui::Space& sp, const RowTab& t, const Row& row, ImVec2 a,
              ImVec2 b, int& drop, std::string& close_tab) {
    const ui::Tab& tab = sp.tabs[static_cast<std::size_t>(t.i)];
    const bool active = t.i == sp.active_tab;
    const bool squeeze = active && row.plan.squeeze;
    const float foot = active && !row.plan.compact ? px(sheet::kTabFoot) : 0.0f;
    const ImVec2 ta(a.x + foot, a.y);
    const ImVec2 tb(b.x - foot, b.y);
    if (tb.x <= ta.x)
        return;
    ImGui::PushID(tab.id.c_str());
    ImGui::SetCursorScreenPos(ta);
    ImGui::SetNextItemAllowOverlap();  // the close button on it takes its own clicks
    ImGui::InvisibleButton("##tab", ImVec2(tb.x - ta.x, tb.y - ta.y));
    const bool hov = ImGui::IsItemHovered();
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    if (ImGui::IsItemActivated())
        s.drag_tab = t.i;
    // Also in the frame of the release, which is when the drop counts.
    if (s.drag_tab >= 0 && s.drag_tab != t.i &&
        (ImGui::IsMouseDown(ImGuiMouseButton_Left) || ImGui::IsMouseReleased(ImGuiMouseButton_Left)) &&
        mouse.x >= ta.x && mouse.x < tb.x && mouse.y >= ta.y && mouse.y < tb.y)
        drop = t.i;
    if (hov && ImGui::IsMouseReleased(ImGuiMouseButton_Left) && s.drag_tab == t.i) {
        s.ws.select_tab(t.i);
        s.focus_view(s.ws.focused_session());
    }
    if (hov && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        run_command(s, "tab.rename:" + tab.id);
    tab_menu(s, tab, close_tab);
    if (active)
        draw_active_shape(s, dl, row, a, b);
    if (hov && !(active && row.program))
        dl->AddRectFilled(ta, tb, g_pal->hover, px(kTabRadius), ImDrawFlags_RoundCornersTop);

    const float cy = row.middle();
    // Not rounded one by one: they have to add up to the width the tab was given.
    const auto exact = [](float v) { return v * g_scale; };
    const float pad = exact(squeeze ? 4.0f : 13.0f);
    const float gap = exact(squeeze ? 4.0f : 7.0f);
    const ImU32 ink = active ? row.ink : g_pal->dim;
    float x = ta.x + pad;
    const auto ids = s.ws.sessions_in(tab);
    if (const auto v = s.views_by_id.find(ids.empty() ? std::string() : lead_pane(s, ids));
        v != s.views_by_id.end())
        with_alpha(dl, active ? 1.0f : 0.6f, [&] {
            program_icon(dl, program_of(v->second), ImVec2(std::round(x), cy - px(7)), px(14), ink);
        });
    x += exact(14.0f) + gap;
    const bool zoomed = !squeeze && !tab.zoomed.empty();
    const bool spinner = !squeeze && t.att == Attention::kWorking;
    const bool dot = !squeeze && (t.att == Attention::kBlocked || t.att == Attention::kDone);
    const bool closes = active && !squeeze;
    float after = pad;
    for (const auto& [shown, w] :
         {std::pair{zoomed, 12.0f}, std::pair{spinner, 12.0f}, std::pair{dot, 6.0f}, std::pair{closes, 12.0f}})
        after += shown ? gap + exact(w) : 0.0f;
    const float room = std::min(tb.x - after - x + 1.0f, exact(sheet::kTabName) + 1.0f);
    const float fs = fpx(12.5f);
    x += text_clipped(dl, active ? s.fonts.ui_medium : s.fonts.ui, fs, ImVec2(x, cy - fs * 0.6f), ink, t.label,
                      std::max(0.0f, room));
    if (zoomed) {
        draw_icon(s, dl, ui::icon::kUnzoom, fpx(12), ImVec2(x + gap + px(6), cy), g_pal->focus);
        x += gap + px(12);
    }
    if (spinner) {
        status_mark(s, dl, x + gap - px(1), cy, t.att, true);
        x += gap + px(12);
    } else if (dot) {
        const ImU32 col = tok::cross_fade(ImGui::GetID("##tab-dot"),
                                          t.att == Attention::kBlocked ? g_pal->needs_you : g_pal->done);
        dl->AddCircleFilled(ImVec2(x + gap + px(3), cy), px(3), col);
        x += gap + px(6);
    }
    bool on_close = false;
    if (closes) {
        const ImVec2 c(x + gap + px(6), cy);
        ImGui::SetCursorScreenPos(ImVec2(c.x - px(9), c.y - px(9)));
        if (ImGui::InvisibleButton("##x", ImVec2(px(18), px(18))))
            close_tab = tab.id;
        on_close = ImGui::IsItemHovered();
        draw_icon(s, dl, ui::icon::kClose, fpx(12), c, on_close ? row.ink : row.close);
        if (on_close)
            ImGui::SetTooltip("%s", tr("common.close_tab"));
    }
    if (hov && active && !on_close && s.drag_tab < 0)
        ImGui::SetTooltip("%s", t.label.c_str());
    ImGui::PopID();
}

// A see-through window: the row's one coat of chrome, around the active tab's slot.
void paint_row_around(App::State& s, ImDrawList* dl, const Row& row, std::optional<ui::Rect> slot) {
    if (!window_see_through(s))
        return;
    std::vector<ui::Rect> holes;
    if (slot)
        holes.push_back(*slot);
    for (const ui::Rect& r : sheet::around({row.pos.x, row.pos.y, row.size.x, row.size.y}, holes))
        dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.x + r.w, r.y + r.h), g_pal->sidebar);
}

// The tabs from x in at most `room`; returns where they end, the pill at the right included.
float draw_tabs(App::State& s, ImDrawList* dl, ui::Space& sp, const Row& row, float x, float room,
                std::string& close_tab) {
    const std::vector<RowTab> tabs = measure(s, sp, row.plan);
    std::vector<float> widths;
    float total = 0.0f;
    for (const RowTab& t : tabs) {
        widths.push_back(t.w);
        total += t.w;
    }
    const ui::TabStrip strip =
        ui::place_tabs(widths, 0.0f, sp.active_tab, room, s.tab_scroll,
                       [&](bool left, int count) { return hidden_tabs_width(s, left, count); });
    s.tab_scroll = strip.scroll;
    const float end = x + std::min(room, total);
    const float x0 = x + strip.left;
    const float x1 = std::max(x0, end - strip.right);
    float at = x0 - strip.scroll;
    float active0 = x1;
    float active1 = x0;
    std::optional<ui::Rect> slot;
    for (const RowTab& t : tabs) {
        if (t.i == sp.active_tab) {
            active0 = std::clamp(at, x0, x1);
            active1 = std::clamp(at + t.w, x0, x1);
            if (active1 > active0)
                slot = ui::Rect{active0, row.top(), active1 - active0, row.bottom() - row.top()};
        }
        at += t.w;
    }
    paint_row_around(s, dl, row, slot);
    if (!strip.hidden_left.empty())
        draw_hidden_tabs_pill(s, dl, sp, true, strip.hidden_left, x, row.middle());
    if (!strip.hidden_right.empty())
        draw_hidden_tabs_pill(s, dl, sp, false, strip.hidden_right, x1 + px(4), row.middle());
    // ImGui's own clip rectangle, so a tab that runs under "+" does not take its clicks either.
    ImGui::PushClipRect(ImVec2(x0, row.pos.y), ImVec2(x1, row.bottom()), true);
    int drop = -1;
    at = x0 - strip.scroll;
    for (const RowTab& t : tabs) {
        const ImVec2 a(at, row.top());
        const ImVec2 b(at + t.w, row.bottom());
        at = b.x;
        if (b.x >= x0 && a.x <= x1)
            draw_tab(s, dl, sp, t, row, a, b, drop, close_tab);
    }
    if (!window_see_through(s)) {  // there a fade would be a second coat
        if (!strip.hidden_left.empty())
            fade_strip_end(dl, true, x0, x1, active0, active1, row.pos.y, row.bottom());
        if (!strip.hidden_right.empty())
            fade_strip_end(dl, false, x0, x1, active0, active1, row.pos.y, row.bottom());
    }
    ImGui::PopClipRect();
    draw_hidden_tabs_menu(s, sp);
    if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
        if (s.drag_tab >= 0 && drop >= 0)
            s.ws.move_tab(s.ws.active_space, s.drag_tab, drop);
        s.drag_tab = -1;
    }
    wheel_switch_tabs(s, ImVec2(x, row.pos.y), ImVec2(end, row.bottom()));
    return end;
}

struct PanelButton {
    const char* panel;
    const char* icon;
    const char* label;  // a key of the string table
};

std::vector<PanelButton> panel_buttons(const App::State& s) {
    std::vector<PanelButton> out;
    for (const PanelButton& b : {PanelButton{"files", ui::icon::kFile, "common.files"},
                                 PanelButton{"changes", ui::icon::kChanges, "common.changes"}})
        if (std::find(s.settings.panels.begin(), s.settings.panels.end(), b.panel) != s.settings.panels.end())
            out.push_back(b);
    return out;
}

// 28 px high: 9 px either side, a 14 px icon and, with room, 6 px and the word.
float panel_button_width(App::State& s, const PanelButton& b, bool words) {
    return px(9) + px(14) + (words ? px(6) + std::ceil(text_width(s.fonts.ui, 12.5f, tr(b.label))) : 0.0f) +
           px(9);
}

void draw_panel_button(App::State& s, ImDrawList* dl, const PanelButton& b, float x, float cy, bool words) {
    ui::Space* sp = s.ws.active();
    const float w = panel_button_width(s, b, words);
    const ImVec2 a(x, cy - px(14));
    const ImVec2 e(x + w, a.y + px(28));
    ImGui::SetCursorScreenPos(a);
    ImGui::PushID(b.panel);
    const bool clicked = ImGui::InvisibleButton("##panel", ImVec2(w, px(28)));
    ImGui::PopID();
    const bool hov = ImGui::IsItemHovered();
    const bool on = sp != nullptr && sp->panel == b.panel;
    if (on || hov)
        dl->AddRectFilled(a, e, hov ? g_pal->hover : g_pal->selected, px(7));
    const ImU32 col = on ? g_pal->text : g_pal->dim;
    draw_icon(s, dl, b.icon, fpx(14), ImVec2(x + px(16), cy), col);
    if (words)
        dl->AddText(s.fonts.ui, fpx(12.5f), ImVec2(x + px(29), cy - fpx(12.5f) * 0.6f), col, tr(b.label));
    else if (hov)
        ImGui::SetTooltip("%s", tr(b.label));
    if (clicked && sp != nullptr) {
        sp->panel = on ? std::string() : std::string(b.panel);
        s.doc_changed();
    }
}

// Windows' three buttons from `x`, in the row's own sizes.
void draw_row_window_buttons(App::State& s, ImDrawList* dl, const sheet::TabRow& plan, float x, float cy) {
    const float b = px(plan.button);
    const float icon = fpx(plan.compact ? 14.0f : 16.0f);
    const bool full = window_is_maximized(s.config.window);
    if (icon_button(s, "##win-min", ui::icon::kMinimize, ImVec2(x, cy - b * 0.5f), b, icon,
                    tr("common.minimize"), g_pal->dim))
        window_minimize(s.config.window);
    x += b + px(plan.button_gap);
    if (icon_button(s, "##win-max", full ? ui::icon::kRestore : ui::icon::kMaximize, ImVec2(x, cy - b * 0.5f),
                    b, icon, full ? tr("sheet.window.restore") : tr("sheet.window.maximize"), g_pal->dim))
        window_toggle_maximize(s.config.window);
    x += b + px(plan.button_gap);
    const ImVec2 at(x, cy - b * 0.5f);
    ImGui::SetCursorScreenPos(at);
    const bool close = ImGui::InvisibleButton("##win-close", ImVec2(b, b));
    const bool hov = ImGui::IsItemHovered();
    if (hov) {  // the theme's close colour, as in the other layouts
        dl->AddRectFilled(at, ImVec2(at.x + b, at.y + b), window_button_color(0, g_pal->sidebar), px(6));
        ImGui::SetTooltip("%s", tr("common.close_window"));
    }
    draw_icon(s, dl, ui::icon::kWinClose, icon, ImVec2(at.x + b * 0.5f, cy),
              hov ? window_button_glyph(0, g_pal->sidebar) : g_pal->dim);
    if (close)
        window_close(s.config.window);
}
}  // namespace

// ---------------------------------------------------------------- the tree
lay::Node sheet_layout_tree(const App::State& s, const lay::Node& tree) {
    lay::Node t = tree;
    sheet::apply_options(t, options_of(s.settings.styles));
    sheet::follow_sidebar(t);
    return t;
}

// Left to right: "show sidebar" while it is hidden, the tabs, "+", and at the right end Files and
// Changes and the window's buttons.
void draw_sheet_tabs(App::State& s, ImVec2 pos, float w, float h) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const lay::Node* side = s.layout().tree.find("sidebar");
    const bool restore = side != nullptr && side->hidden;
    const auto panels = panel_buttons(s);
    sheet::TabRowIn in;
    in.width = w / g_scale;
    // With the sidebar hidden (or a rail narrower than them) the round window buttons are over here.
    const float clear = clear_of_traffic_lights(s, pos.x, pos.y, pos.y + h, px(12));
    in.lights = std::max(0.0f, clear - pos.x) / g_scale;
    in.buttons = windows_window_buttons(s);
    in.restore = restore;
    in.panels = static_cast<int>(panels.size());
    for (const PanelButton& b : panels)
        in.panel_words += panel_button_width(s, b, true) / g_scale;

    Row row{pos, ImVec2(w, h), sheet::plan_tab_row(in), g_pal->term_bg, g_pal->text, g_pal->faint, false};
    if (const auto color = program_color(s, pane_on_sheet(s))) {
        const sheet::Ink ink = sheet::ink_on(*color);
        row.program = true;
        row.fill = u32(*color);
        row.ink = u32(ink.text);
        row.close = u32(ink.dim);
    }
    const sheet::TabRow& plan = row.plan;
    const float cy = row.middle();
    float right = pos.x + w - px(plan.right);
    if (in.buttons)
        right -= px(plan.button) * 3.0f + px(plan.button_gap) * 2.0f + px(plan.button_margin);
    const float buttons_x = right + px(plan.button_margin);
    const bool words = plan.panels == sheet::PanelButtons::kWords;
    if (plan.panels != sheet::PanelButtons::kNone)
        for (const PanelButton& b : panels)
            right -= panel_button_width(s, b, words);
    float x = pos.x + px(plan.left);
    const float plus = px(28);
    const float tabs_x = x + (restore ? plus : 0.0f);
    std::string close_tab;  // closed once everything is drawn, by id
    float end = tabs_x;
    if (ui::Space* sp = s.ws.active(); sp != nullptr)
        end = draw_tabs(s, dl, *sp, row, tabs_x, std::max(0.0f, right - plus - tabs_x), close_tab);
    else
        paint_row_around(s, dl, row, std::nullopt);
    if (restore && icon_button(s, "##sidebar-show", ui::icon::kSidebar, ImVec2(x, cy - plus * 0.5f), plus,
                               fpx(15), tr("common.show_sidebar"), g_pal->dim))
        run_command(s, "sidebar.toggle");
    if (icon_button(s, "##tab-new", ui::icon::kPlus, ImVec2(end, cy - plus * 0.5f), plus, fpx(15),
                    tr("common.new_tab"), g_pal->dim))
        ImGui::OpenPopup("##newmenu");
    draw_new_menu(s);
    if (plan.panels != sheet::PanelButtons::kNone)
        for (const PanelButton& b : panels) {
            draw_panel_button(s, dl, b, right, cy, words);
            right += panel_button_width(s, b, words);
        }
    if (in.buttons)
        draw_row_window_buttons(s, dl, plan, buttons_x, cy);
    if (!close_tab.empty())
        run_command(s, "tab.close:" + close_tab);
    window_drag_area(s, pos, ImVec2(pos.x + w, pos.y + h));
}

// ---------------------------------------------------------------- panes
namespace {
// The header's colours: the theme's, or black or white and steps of it on a program's background.
struct HeadInk {
    ImU32 text, muted, dim, hover, accent, working, blocked, done;
};

HeadInk head_ink(std::optional<sheet::Rgb> background) {
    if (!background)
        return {g_pal->text,  g_pal->dim,     g_pal->faint,     g_pal->hover,
                g_pal->focus, g_pal->working, g_pal->needs_you, g_pal->done};
    const sheet::Ink ink = sheet::ink_on(*background);
    const ImU32 t = u32(ink.text);
    return {t, t, u32(ink.dim), u32(ink.hover), t, t, t, t};
}

// "Zoomed · 3 panes", a click shows them all. Returns its width.
float draw_zoomed_badge(App::State& s, ImDrawList* dl, const std::string& id, std::size_t panes, float x,
                        float cy, const HeadInk& ink) {
    const std::string text = trnf("sheet.pane.zoomed", static_cast<long long>(panes));
    const float w = px(7) + px(12) + px(5) + std::ceil(text_width(s.fonts.ui_medium, 11.0f, text)) + px(7);
    const ImVec2 a(x, cy - px(10));
    const ImVec2 b(x + w, cy + px(10));
    ImGui::SetCursorScreenPos(a);
    if (ImGui::InvisibleButton("##zoomed", ImVec2(w, px(20)))) {
        s.ws.focus(id);
        run_command(s, "pane.zoom");
        s.focus_view(id);
    }
    const bool hov = ImGui::IsItemHovered();
    dl->AddRectFilled(a, b, alpha(ink.accent, hov ? 0x38 : 0x24), px(6));
    draw_icon(s, dl, ui::icon::kUnzoom, fpx(12), ImVec2(a.x + px(13), cy), ink.accent);
    dl->AddText(s.fonts.ui_medium, fpx(11), ImVec2(a.x + px(24), cy - fpx(11) * 0.6f), ink.accent, text.c_str());
    if (hov)
        ImGui::SetTooltip("%s", tr("sheet.pane.show_all"));
    return w;
}

// What the agent in the pane is doing, its right edge at `right`; returns the width with its gap.
float draw_head_status(App::State& s, ImDrawList* dl, Attention att, float right, float cy, const HeadInk& ink) {
    if (att == Attention::kWorking) {
        constexpr float kTurn = 2.0f * 3.14159265f / 0.9f;  // one turn per 900 ms
        const float from = static_cast<float>(ImGui::GetTime()) * kTurn;
        dl->PathArcTo(ImVec2(right - px(6), cy), px(5), from, from + 4.4f, 18);
        dl->PathStroke(ink.working, 0, px(1.6f));
        return px(12) + px(8);
    }
    if (att == Attention::kBlocked) {
        const char* label = tr("common.needs_you");
        const ImVec2 t = s.fonts.ui_bold->CalcTextSizeA(fpx(10.5f), FLT_MAX, 0, label);
        const float w = t.x + px(12);
        dl->AddRectFilled(ImVec2(right - w, cy - px(9)), ImVec2(right, cy + px(9)), alpha(ink.blocked, 0x26),
                          px(5));
        dl->AddText(s.fonts.ui_bold, fpx(10.5f), ImVec2(right - w + px(6), cy - t.y * 0.5f), ink.blocked, label);
        return w + px(8);
    }
    if (att == Attention::kDone) {
        dl->AddCircleFilled(ImVec2(right - px(3.5f), cy), px(3.5f), ink.done);
        return px(7) + px(8);
    }
    return 0.0f;
}

// 32 px: the program's icon, its name, the zoom badge, "folder · branch", the status and, while the
// pointer is over the header, the pane's buttons.
void draw_head(App::State& s, const std::string& id, const ui::SessionView& v, ImVec2 a, ImVec2 b,
               const HeadInk& ink, bool focused, bool program) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float cy = (a.y + b.y) * 0.5f;
    // A pressed button becomes the active item; the buttons must stay until its release.
    const bool hovered =
        ImGui::IsMouseHoveringRect(a, b, false) &&
        ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    const ui::Tab* tab = s.ws.active_tab();
    const bool zoomed = tab != nullptr && tab->zoomed == id;
    float right = b.x - px(14);
    if (hovered) {
        const auto button = [&](const char* bid, const char* glyph, const char* cmd) {
            const ImVec2 p(right - px(20), cy - px(10));
            ImGui::SetCursorScreenPos(p);
            const bool clicked = ImGui::InvisibleButton(bid, ImVec2(px(20), px(20)));
            const bool hov = ImGui::IsItemHovered();
            if (hov)
                dl->AddRectFilled(p, ImVec2(p.x + px(20), p.y + px(20)), ink.hover, px(4));
            draw_icon(s, dl, glyph, fpx(14), ImVec2(p.x + px(10), cy), hov ? ink.text : ink.dim);
            if (clicked) {
                s.ws.focus(id);
                run_command(s, cmd);
                if (std::string_view(cmd) == "pane.zoom")
                    s.focus_view(id);  // the click took the keys from the terminal
            }
            right = p.x - px(8);
        };
        button("##close", ui::icon::kClose, "pane.close");
        button("##zoom", zoomed ? ui::icon::kUnzoom : ui::icon::kZoom, "pane.zoom");
        button("##sd", ui::icon::kSplitDown, "pane.split:down");
        button("##sr", ui::icon::kSplitRight, "pane.split:right");
    }
    if (v.process_state == "Running")
        right -= draw_head_status(s, dl, s.attention_of(id), right, cy, ink);

    float x = a.x + px(14);
    const ui::Program prog = program_of(v);
    with_alpha(dl, focused || program ? 1.0f : 0.6f, [&] {
        program_icon(dl, prog, ImVec2(x, cy - px(7)), px(14), focused ? ink.text : ink.dim);
    });
    x += px(14) + px(8);
    const float fs = fpx(12.5f);
    x += text_clipped(dl, s.fonts.ui_medium, fs, ImVec2(x, cy - fs * 0.6f), focused ? ink.text : ink.muted,
                      default_pane_title(s, id, v, prog), std::max(0.0f, std::min(px(260), right - x))) +
         px(8);
    if (zoomed)
        x += draw_zoomed_badge(s, dl, id, s.ws.sessions_in(*tab).size(), x, cy, ink) + px(8);
    std::string where = display_path(v.cwd);
    if (const auto g = s.git.get(v.cwd, s.machine_of[id]); g.repo && !g.branch.empty())
        where += (where.empty() ? "" : " \xC2\xB7 ") +
                 (g.branch == "HEAD" ? std::string(tr("git.detached")) : g.branch);
    if (right > x)
        text_clipped(dl, s.fonts.ui, fs, ImVec2(x, cy - fs * 0.6f), ink.dim, where, right - x);
}

// The room between a terminal and its pane's edges, design px across and down.
ImVec2 terminal_padding(const App::State& s) {
    const Json& look = s.layout().tree.look;
    if (const Json* p = safe::field(look, "terminal_padding");
        p != nullptr && p->is_array() && p->size() == 2 && (*p)[0].is_number() && (*p)[1].is_number())
        return {std::clamp((*p)[0].get<float>(), 0.0f, 64.0f), std::clamp((*p)[1].get<float>(), 0.0f, 64.0f)};
    return {6.0f, 18.0f};
}
}  // namespace

StyledPane draw_sheet_pane(App::State& s, const std::string& id, const ui::SessionView& v, ImVec2 pos,
                           ImVec2 max, const ui::styles::PaneLook& look, bool lit) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const bool focused = s.ws.focused_session() == id;
    const bool lone = pane_on_sheet(s) == id;
    const lay::Line& line = lit ? look.focus : look.border;
    const float edge = line_px(line.width);
    const ImVec2 ha(pos.x + edge, pos.y + edge);
    const ImVec2 hb(max.x - edge, ha.y + px(look.header));
    dl->AddRectFilled(pos, max, g_pal->term_bg);
    const std::optional<sheet::Rgb> program = look.program_background ? program_color(s, id) : std::nullopt;
    // The terminal of a pane that isn't selected fades; what continues its colour fades with it.
    const float veil = focused || lone ? 0.0f : look.veil;
    const ImU32 joined = program ? u32(ui::color::mix(*program, rgb_of(g_pal->term_bg), veil)) : 0;
    if (program)
        dl->AddRectFilled(pos, ImVec2(max.x, hb.y), joined);
    // An edge in the terminal's own colour is no line: it goes with what the program painted.
    ImU32 col = 0;
    if (lit || look.border.color != "background")
        col = layout_color(line.color).value_or(lit ? g_pal->focus : g_pal->border);
    else if (program)
        col = joined;
    if (col != 0 && edge > 0.0f)
        dl->AddRect(pos, max, col, 0.0f, 0, edge);
    s.styles.pane_edges.push_back(
        {{pos.x, pos.y, max.x - pos.x, max.y - pos.y}, look.corners, col, col != 0 ? edge : 0.0f});

    draw_head(s, id, v, ha, hb, head_ink(program), focused, program.has_value());
    draw_pane_grip(s, dl, id, ha, ImVec2(hb.x, max.y), hb.x - ha.x, hb.y - ha.y, (ha.y + hb.y) * 0.5f);
    if (ImGui::IsMouseHoveringRect(ha, hb) && ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
        !ImGui::IsAnyItemHovered() && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows)) {
        s.ws.focus(id);
        s.views[id].focus_next = true;
    }
    return {ImVec2(ha.x, hb.y), ImVec2(hb.x, std::max(hb.y, max.y - edge))};
}

ImVec2 sheet_pane_chrome(const ui::styles::PaneLook& look) {
    const float edge = line_px(look.border.width);
    return {2.0f * edge, 2.0f * edge + px(look.header)};
}

ui::Rect sheet_terminal_grid(App::State& s, const std::string& id, ImVec2 min, ImVec2 max) {
    const ui::CellSize cell = ui::cell_size(s.fonts, s.settings.cell_width, s.settings.line_height);
    const ImVec2 pad = terminal_padding(s);
    const ui::Rect grid =
        sheet::grid_area({min.x, min.y, max.x - min.x, max.y - min.y}, px(pad.x), px(pad.y), cell.w, cell.h);
    const StyleUi::Sheet::Program& program = program_fill(s, id);
    const auto it = s.by_id.find(id);
    if (program.edges.empty() || it == s.by_id.end())
        return grid;
    const auto snap = it->second->snapshot();
    if (!snap)
        return grid;
    // The outermost cells go on to the pane's edges.
    const float right = std::min(max.x, grid.x + static_cast<float>(snap->cols) * cell.w);
    const float bottom = std::min(max.y, grid.y + static_cast<float>(snap->rows) * cell.h);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (const sheet::EdgeRun& run : program.edges) {
        const float y0 = std::min(bottom, grid.y + static_cast<float>(run.from) * cell.h);
        const float y1 = std::min(bottom, grid.y + static_cast<float>(run.to) * cell.h);
        switch (run.side) {
            case sheet::Side::kTop:
                dl->AddRectFilled(min, ImVec2(max.x, grid.y), u32(run.color));
                break;
            case sheet::Side::kBottom:
                dl->AddRectFilled(ImVec2(min.x, bottom), max, u32(run.color));
                break;
            case sheet::Side::kLeft:
                dl->AddRectFilled(ImVec2(min.x, y0), ImVec2(grid.x, y1), u32(run.color));
                break;
            case sheet::Side::kRight:
                dl->AddRectFilled(ImVec2(right, y0), ImVec2(max.x, y1), u32(run.color));
                break;
        }
    }
    return grid;
}

// ---------------------------------------------------------------- backgrounds
// What shows between the panes is the block's own background already, unless the window is see-through:
// then nothing has been painted under the panes and only the gaps get their coat. With no tab the
// sheet itself shows.
void sheet_panes_backdrop(App::State& s, const ui::Rect& area, const std::vector<ui::Rect>& rects) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (rects.empty()) {
        dl->AddRectFilled(ImVec2(area.x, area.y), ImVec2(area.x + area.w, area.y + area.h), g_pal->term_bg);
        if (has_gaps(s))
            s.styles.pane_edges.push_back({area, lay::Corners{{11.0f, 11.0f, 11.0f, 11.0f}, "chrome"}, 0, 0.0f});
        return;
    }
    if (!window_see_through(s))
        return;
    const ImU32 col = has_gaps(s) ? g_pal->sidebar : g_pal->border;
    for (const ui::Rect& r : sheet::around(area, rects))
        dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.x + r.w, r.y + r.h), col);
}

float sheet_details_gap(const App::State& s) {
    return has_gaps(s) ? px(static_cast<float>(sheet::pane_gaps_of(s.settings.styles.sheet_pane_gaps)))
                       : line_px(1.0f);
}

void sheet_details_backdrop(App::State& s, float x, ImVec2 pos, ImVec2 size) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 end(pos.x + size.x, pos.y + size.y);
    const ImVec2 a(x + sheet_details_gap(s), pos.y);
    dl->AddRectFilled(a, end, g_pal->term_bg);
    if (window_see_through(s))  // elsewhere the block's own background shows between the two
        dl->AddRectFilled(ImVec2(x, pos.y), ImVec2(a.x, end.y), has_gaps(s) ? g_pal->sidebar : g_pal->border);
    if (!has_gaps(s))
        return;
    dl->AddRect(a, end, g_pal->border, 0.0f, 0, line_px(1.0f));
    s.styles.pane_edges.push_back({{a.x, a.y, end.x - a.x, end.y - a.y},
                                   lay::Corners{{11.0f, 11.0f, 11.0f, 11.0f}, "chrome"},
                                   g_pal->border,
                                   line_px(1.0f)});
}

// A see-through window lays one coat of colour everywhere: each background is painted around what
// lies on it instead of under it. The tab row and the panes paint theirs.
bool draw_sheet_backgrounds(App::State& s, const lay::Node& tree) {
    if (!window_see_through(s))
        return false;
    const lay::Placed* root = s.placed.at(tree.id);
    const lay::Placed* body = s.placed.at("sheet");
    const lay::Placed* main = s.placed.at("main");
    if (root == nullptr || body == nullptr || main == nullptr)
        return false;  // a copy with other parts: painted as any layout is
    const auto rect = [](const lay::Placed& p) {
        return ui::Rect{p.outer.x, p.outer.y, p.outer.w, p.outer.h};
    };
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const auto paint = [&](const ui::Rect& area, const std::vector<ui::Rect>& holes, ImU32 col) {
        for (const ui::Rect& r : sheet::around(area, holes))
            dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.x + r.w, r.y + r.h), col);
    };
    std::vector<ui::Rect> on_chrome{rect(*body)};
    if (const lay::Placed* tabs = s.placed.at("tabs"))
        on_chrome.push_back(rect(*tabs));
    paint(rect(*root), on_chrome, g_pal->sidebar);
    std::vector<ui::Rect> on_sheet{rect(*main)};
    if (const lay::Placed* panel = s.placed.at("panel")) {
        on_sheet.push_back(rect(*panel));
        paint(rect(*panel), {}, g_pal->term_bg);
    }
    paint(rect(*body), on_sheet, has_gaps(s) ? g_pal->sidebar : g_pal->term_bg);
    return true;
}

// ---------------------------------------------------------------- Settings > Look
// A small window: the sidebar's lines on the chrome, and one sheet that the first tab runs into, split
// in three.
void sheet_layout_preview(ImDrawList* d, ImVec2 a, ImVec2 size) {
    const float kx = size.x / 144.0f;
    const float ky = size.y / 92.0f;
    const auto at = [&](float x, float y) {
        return ImVec2(std::round(a.x + x * kx), std::round(a.y + y * ky));
    };
    const auto bar = [&](float x, float y, float w, ImU32 col) {
        d->AddRectFilled(at(x, y), at(x + w, y + 2.0f), col);
    };
    const float r = std::round(6.0f * kx);
    const ImVec2 b(a.x + size.x, a.y + size.y);
    d->AddRectFilled(a, b, g_pal->sidebar, px(6));
    d->AddRectFilled(at(6, 6), at(29, 12), g_pal->selected, 2.0f * kx);
    for (const auto& [y, w] : {std::pair{21.0f, 16.0f}, std::pair{28.0f, 18.0f}, std::pair{35.0f, 13.0f},
                               std::pair{48.0f, 16.0f}, std::pair{55.0f, 18.0f}, std::pair{62.0f, 12.0f}})
        bar(8, y, w, g_pal->dim);
    d->AddRectFilled(at(46, 4), at(75, 18), g_pal->term_bg, 4.0f * kx, ImDrawFlags_RoundCornersTop);
    d->AddRectFilled(at(34, 16), at(138, 84), g_pal->term_bg, r);
    bar(51, 9, 18, g_pal->text);
    bar(80, 9, 10, g_pal->dim);
    bar(120, 9, 8, g_pal->dim);
    bar(132, 9, 5, g_pal->dim);
    tok::vline(d, at(88, 0).x, at(0, 16).y, at(0, 84).y, g_pal->border);
    tok::hline(d, at(88, 0).x, at(138, 0).x, at(0, 50).y, g_pal->border);
    for (const auto& [x, y, w] : {std::tuple{42.0f, 23.0f, 26.0f}, {94.0f, 23.0f, 23.0f}, {94.0f, 56.0f, 24.0f}})
        bar(x, y, w, g_pal->dim);
    for (const auto& [x, y, w] :
         {std::tuple{43.0f, 32.0f, 35.0f}, {43.0f, 38.0f, 29.0f}, {43.0f, 44.0f, 37.0f}, {94.0f, 32.0f, 28.0f},
          {94.0f, 38.0f, 21.0f}, {94.0f, 64.0f, 35.0f}, {94.0f, 70.0f, 22.0f}})
        bar(x, y, w, g_pal->faint);
    d->AddRect(a, b, g_pal->border, px(6));
}

namespace {
// The sidebar button's option changed: a rail turns into a hidden sidebar and the other way round, so
// the button still has something to bring back.
void follow_button_option(App::State& s) {
    const bool hides = s.settings.styles.sheet_sidebar_button == "hide";
    for (LayoutSpec& l : s.layouts) {
        lay::Node* side = l.style == "sheet" ? l.tree.find("sidebar") : nullptr;
        if (side == nullptr)
            continue;
        const sheet::Sidebar now{side->size && side->size->px ? side->size->value : sheet::kSidebarWidth,
                                 side->hidden};
        const auto next = sheet::sidebar_for_button(hides, now, s.settings.sidebar_restore,
                                                    mac_window_buttons(s) ? 76.0f : 44.0f);
        if (!next)
            continue;
        if (now.width >= sheet::kRailBelow)
            s.settings.sidebar_restore = now.width;
        side->size = lay::Span::pixels(next->width);
        side->hidden = next->hidden;
        save_layout_state(l);
    }
}
}  // namespace

bool look_sheet_options(App::State& s) {
    StyleSettings& st = s.settings.styles;
    bool changed = settings_choice(s, tr("sheet.settings.gaps"), tr("sheet.settings.gaps.note"), "##sheet-gaps",
                                   st.sheet_pane_gaps,
                                   {{"off", tr("common.off")}, {"4", "4"}, {"8", "8"}, {"12", "12"}});
    if (settings_choice(s, tr("sheet.settings.button"), tr("sheet.settings.button.note"), "##sheet-button",
                        st.sheet_sidebar_button,
                        {{"rail", tr("sheet.settings.button.rail")}, {"hide", tr("settings.privacy.hide")}})) {
        follow_button_option(s);
        changed = true;
    }
    changed |= settings_choice(
        s, tr("sheet.settings.marks"), tr("sheet.settings.marks.note"), "##sheet-marks", st.sheet_space_marks,
        {{"color", tr("sheet.menu.color")}, {"letter", tr("sheet.settings.marks.letter")}});
    changed |= settings_choice(
        s, tr("details.sub_agents"), tr("sheet.settings.helpers.note"), "##sheet-helpers", st.sheet_helpers,
        {{"show", tr("settings.privacy.show")}, {"folded", tr("sheet.settings.helpers.folded")}});
    return changed;
}

// ---------------------------------------------------------------- the new default
void take_new_default_layout(App::State& s) {
    Settings& st = s.settings;
    if (st.layout_default == lay::kDefaultLayout)
        return;
    const auto named = [&](std::string_view name) {
        return std::find_if(s.layouts.begin(), s.layouts.end(), [&](const LayoutSpec& l) { return l.name == name; });
    };
    const auto from = named("workspace");
    const auto to = named(lay::kDefaultLayout);
    // Files of the person's own win: a workspace layout they changed stays theirs and on screen, and
    // a layout they had called "sheet" is not what anyone meant to give them.
    if (from != s.layouts.end() && to != s.layouts.end() && !to->from_file) {
        const bool shown = sheet::takes_new_default(st.layout, false, from->from_file);
        const bool back = sheet::takes_new_default(st.layout_return, false, from->from_file);
        if (shown)
            st.layout = lay::kDefaultLayout;
        if (back)
            st.layout_return = lay::kDefaultLayout;
        if (shown || back) {
            std::error_code ec;
            if (!std::filesystem::exists(layout_state_path(to->name), ec)) {
                sheet::carried_clicks(lay::State::between(from->file, from->tree)).apply(to->tree);
                save_layout_state(*to);
            }
            if (const auto themes = st.layout_themes.find(from->name); themes != st.layout_themes.end())
                st.layout_themes.try_emplace(to->name, themes->second);
        }
    }
    st.layout_default = lay::kDefaultLayout;
    save_settings(st);
}

}  // namespace detail
}  // namespace agentdesk::desktop
