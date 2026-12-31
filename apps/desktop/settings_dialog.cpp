// The Settings window: the navigation on the left and the Look, Machines, Alerts and Mods pages
// (Updates and Privacy are in settings_pages.cpp). Every change applies and saves at once.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "float_window.hpp"
#include "overlay_kit.hpp"

namespace agentdesk::desktop {
namespace detail {

namespace {
// Up to 920 x 740 at scale 1, and never more than 86 % of the height.
constexpr float kMaxW = 920, kMaxH = 740;
constexpr float kNavW = 188, kNavNarrowW = 144;  // narrow: AgentDesk's window is under 700 px wide
constexpr float kHeadH = 48;                     // the brand row and the page title
constexpr float kContentW = 736;

// Tiles that wrap onto new rows, 6 px apart: where the next one goes.
struct TileFlow {
    float x0, right, x, y, row_h = 0;

    // Starts at the cursor and wraps at the right edge of the room there is.
    static TileFlow at_cursor(const App::State& s) {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        return TileFlow{p.x, p.x + settings_width(s), p.x, p.y};
    }
    ImVec2 next(ImVec2 size) {
        if (x > x0 && x + size.x > right) {
            x = x0;
            y += row_h + px(6);
            row_h = 0;
        }
        const ImVec2 a(x, y);
        x += size.x + px(6);
        row_h = std::max(row_h, size.y);
        return a;
    }
    // Moves the cursor below the last row.
    void end() const {
        ImGui::SetCursorScreenPos(ImVec2(x0, y + row_h));
        ImGui::Dummy(ImVec2(0, 0));
    }
};

// A tile to pick one of several pictures: rounded 8, a 2 px accent border when chosen, the picture
// 5 px in and a name under it. Returns true when clicked.
constexpr float kTilePad = 5;

ImVec2 tile_size(float w, float picture_h, bool named) {
    return ImVec2(px(w), px(picture_h) + px(kTilePad) * 2 + (named ? px(4) + line_h(12) : 0.0f));
}

bool tile(const char* id, ImVec2 a, ImVec2 size, bool chosen) {
    ImGui::SetCursorScreenPos(a);
    const bool clicked = ImGui::InvisibleButton(id, size);
    ImDrawList* d = ImGui::GetWindowDrawList();
    const ImVec2 b(a.x + size.x, a.y + size.y);
    if (ImGui::IsItemHovered())
        d->AddRectFilled(a, b, settings_colors().control_hover, px(8));
    if (chosen)
        d->AddRect(a, b, g_pal->focus, px(8), 0, px(2));
    return clicked;
}

// ------------------------------------------------------------------ pages
// `name` is the page's id (s.settings_section, commands); `key` is its shown name.
struct Page {
    const char* name;
    const char* glyph;
    const char* key;
};

const std::vector<Page>& pages() {
    static const std::vector<Page> kPages = [] {
        std::vector<Page> v{{"Look", ui::icon::kPalette, "settings.nav.look"}};
        if (os::has_keyboard_settings())
            v.push_back({"Keyboard", ui::icon::kTerminal, "settings.nav.keyboard"});  // macOS only (FR-40)
        v.insert(v.end(), {{"Machines", ui::icon::kServer, "settings.nav.machines"},
                           {"Alerts", ui::icon::kBell, "settings.nav.alerts"},
                           {"Mods", ui::icon::kExtensions, "common.mods"},
                           {"Updates", ui::icon::kRefresh, "settings.nav.updates"},
                           {"Privacy", ui::icon::kShield, "settings.nav.privacy"}});
        return v;
    }();
    return kPages;
}

// ------------------------------------------------------------------ navigation
// The brand row with the version, a row per page and "Send feedback" at the bottom.
void draw_settings_nav(App::State& s, float w, float h) {
    const auto& c = settings_colors();
    const bool narrow = w < px(kNavW);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 wp = ImGui::GetWindowPos();
    dl->AddRectFilled(wp, ImVec2(wp.x + w, wp.y + h), c.rail, px(8), ImDrawFlags_RoundCornersLeft);
    dl->AddRectFilled(ImVec2(wp.x + w - 1.0f, wp.y + 1.0f), ImVec2(wp.x + w, wp.y + h - 1.0f),
                      c.subtle_border);
    const float bx = wp.x + px(narrow ? 12.0f : 14.0f);
    const float by = wp.y + px(kHeadH) * 0.5f;
    draw_brand_mark(dl, ImVec2(bx, by - px(8)), px(16));
    const char* title = tr("cmd.app.settings");
    const ImVec2 tt = s.fonts.ui_bold->CalcTextSizeA(fpx(13), FLT_MAX, 0, title);
    dl->AddText(s.fonts.ui_bold, fpx(13), ImVec2(bx + px(16) + px(7), by - tt.y * 0.5f), c.text, title);
    const ImVec2 vt = s.fonts.ui->CalcTextSizeA(fpx(10.5f), FLT_MAX, 0, AGENTDESK_VERSION_STRING);
    dl->AddText(s.fonts.ui, fpx(10.5f),
                ImVec2(wp.x + w - px(narrow ? 12.0f : 14.0f) - vt.x, by - vt.y * 0.5f), c.dim,
                AGENTDESK_VERSION_STRING);

    // An update waiting to be installed puts a dot on Updates.
    const bool waiting = ui::updates::status().waiting();
    const float item_w = w - px(16);
    const float item_h = px(30);
    float y = wp.y + px(kHeadH);
    for (const auto& page : pages()) {
        const ImVec2 a(wp.x + px(8), y);
        const ImVec2 b(a.x + item_w, a.y + item_h);
        ImGui::SetCursorScreenPos(a);
        ImGui::PushID(page.name);
        if (ImGui::InvisibleButton("##nav", ImVec2(item_w, item_h)))
            s.settings_section = page.name;
        const bool hov = ImGui::IsItemHovered();
        ImGui::PopID();
        const bool on = s.settings_section == page.name;
        if (on || hov)
            dl->AddRectFilled(a, b, on ? c.nav_active : c.nav_hover, px(6));
        if (on)
            dl->AddRectFilled(ImVec2(a.x, a.y + px(7)), ImVec2(a.x + px(2), a.y + px(23)), g_pal->focus,
                              px(1));
        const float cy = a.y + item_h * 0.5f;
        draw_icon(s, dl, page.glyph, fpx(14), ImVec2(a.x + px(9) + px(7), cy), on ? c.text : c.dim);
        const float tx = a.x + px(9) + px(14) + px(9);
        const bool dot = waiting && std::string_view(page.name) == "Updates";
        ImFont* font = on ? s.fonts.ui_medium : s.fonts.ui;
        const char* shown = tr(page.key);
        const float th = font->CalcTextSizeA(fpx(13), FLT_MAX, 0, shown).y;
        text_clipped(dl, font, fpx(13), ImVec2(tx, cy - th * 0.5f), on || hov ? c.text : c.muted, shown,
                     b.x - px(9) - (dot ? px(16) : 0.0f) - tx);
        if (dot)
            dl->AddCircleFilled(ImVec2(b.x - px(9) - px(3.5f), cy), px(3.5f), g_pal->focus);
        y += item_h + px(2);
    }

    const ImVec2 fa(wp.x + px(8), wp.y + h - px(8) - px(28));
    const ImVec2 fb(fa.x + item_w, fa.y + px(28));
    if (fa.y < y)  // a very low window: the pages matter more
        return;
    dl->AddRectFilled(ImVec2(fa.x, fa.y - px(6) - 1.0f), ImVec2(fb.x, fa.y - px(6)), c.subtle_border);
    ImGui::SetCursorScreenPos(fa);
    if (ImGui::InvisibleButton("##st-feedback", ImVec2(item_w, px(28))))
        run_command(s, "app.feedback");
    const bool hov = ImGui::IsItemHovered();
    if (hov)
        dl->AddRectFilled(fa, fb, c.nav_hover, px(6));
    const float cy = fa.y + px(14);
    draw_icon(s, dl, ui::icon::kMessages, fpx(13), ImVec2(fa.x + px(9) + px(6.5f), cy), hov ? c.text : c.dim);
    const char* feedback = tr("cmd.app.feedback");
    const float th = s.fonts.ui->CalcTextSizeA(fpx(12), FLT_MAX, 0, feedback).y;
    const float tx = fa.x + px(9) + px(13) + px(8);
    text_clipped(dl, s.fonts.ui, fpx(12), ImVec2(tx, cy - th * 0.5f), hov ? c.text : c.dim, feedback,
                 fb.x - px(9) - tx);
}

// The page's title, its own button when it has one, and ✕. Returns true when Settings closes.
bool draw_settings_head(App::State& s, ImVec2 a, float w, float pad, const Page& page) {
    const auto& c = settings_colors();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float cy = a.y + px(kHeadH) * 0.5f;
    dl->AddRectFilled(ImVec2(a.x, a.y + px(kHeadH) - 1.0f), ImVec2(a.x + w - 1.0f, a.y + px(kHeadH)),
                      c.subtle_border);
    const float cross = px(26);
    const ImVec2 x0(a.x + w - std::max(px(10), pad - px(10)) - cross, cy - cross * 0.5f);
    ImGui::SetCursorScreenPos(x0);
    const bool close = ImGui::InvisibleButton("##st-close", ImVec2(cross, cross));
    const bool hov = ImGui::IsItemHovered();
    if (hov) {
        dl->AddRectFilled(x0, ImVec2(x0.x + cross, x0.y + cross), c.control_hover, px(6));
        ImGui::SetTooltip("%s", tr("settings.close"));
    }
    draw_icon(s, dl, ui::icon::kClose, fpx(14), ImVec2(x0.x + cross * 0.5f, cy), hov ? c.text : c.dim);
    float right = x0.x - px(10);
    if (std::string_view(page.name) == "Machines") {
        const std::string label = std::string("+ ") + tr("common.add_a_machine");
        const ImVec2 bs = settings_button_size(s, label.c_str(), s.fonts.ui_bold);
        ImGui::SetCursorScreenPos(ImVec2(right - bs.x, cy - bs.y * 0.5f));
        if (settings_button(s, "##st-m-add", label.c_str(), ButtonKind::kPrimary))
            s.show_machine_add = true;
        right -= bs.x + px(10);
    }
    const char* title = tr(page.key);
    const float th = s.fonts.ui_bold->CalcTextSizeA(fpx(17), FLT_MAX, 0, title).y;
    text_clipped(dl, s.fonts.ui_bold, fpx(17), ImVec2(a.x + pad, cy - th * 0.5f), c.text, title,
                 right - a.x - pad);
    return close;
}

// ------------------------------------------------------------------ Look page
// A layout's own picture (or the one drawn for it) in the theme that layout shows with.
void layout_picture(App::State& s, const LayoutSpec& l, ImVec2 a, ImVec2 size) {
    const Palette* const shown = std::exchange(g_pal, layout_palette(s, l));
    // The drawings have details of a fixed size, which can reach past a small picture.
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->PushClipRect(a, ImVec2(a.x + size.x, a.y + size.y), true);
    layout_preview(d, l.name, a, size);
    d->PopClipRect();
    g_pal = shown;
}

// The layout in use: its picture, its name and "In use".
void look_current_layout(App::State& s) {
    const auto& c = settings_colors();
    const auto it = std::find_if(s.layouts.begin(), s.layouts.end(),
                                 [&](const auto& l) { return l.name == s.settings.layout; });
    if (it == s.layouts.end())
        return;
    settings_block_begin(s);
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const ImVec2 size = tile_size(162, 86, false);
    tile("##layout-in-use", a, size, true);
    layout_picture(s, *it, ImVec2(a.x + px(kTilePad), a.y + px(kTilePad)),
                   ImVec2(size.x - px(kTilePad) * 2, px(86)));
    ImDrawList* d = ImGui::GetWindowDrawList();
    const float cy = a.y + size.y * 0.5f;
    const float tx = a.x + size.x + px(16);
    const std::string name = layout_display_name(it->name);
    const ImVec2 t = s.fonts.ui_bold->CalcTextSizeA(fpx(15), FLT_MAX, 0, name.c_str());
    d->AddText(s.fonts.ui_bold, fpx(15), ImVec2(tx, cy - t.y * 0.5f), c.text, name.c_str());
    const char* pill = tr("settings.layout.in_use");
    const ImVec2 pt = s.fonts.ui_medium->CalcTextSizeA(fpx(11), FLT_MAX, 0, pill);
    const ImVec2 pa(tx + t.x + px(8), cy - pt.y * 0.5f - px(2));
    d->AddRectFilled(pa, ImVec2(pa.x + pt.x + px(14), pa.y + pt.y + px(4)), c.control, px(6));
    d->AddText(s.fonts.ui_medium, fpx(11), ImVec2(pa.x + px(7), pa.y + px(2)), g_pal->focus, pill);
    ImGui::SetCursorScreenPos(ImVec2(a.x, a.y + size.y));
    ImGui::Dummy(ImVec2(0, 0));
    settings_block_end(s);
}

// The other layouts, shipped ones first, each a small picture over its name.
void look_other_layouts(App::State& s) {
    std::vector<const LayoutSpec*> others;
    for (const auto& l : s.layouts)
        if (l.name != s.settings.layout &&
            ui::styles::is_listed(l.name, s.settings.styles.fun_layouts, s.settings.layout))
            others.push_back(&l);
    if (others.empty())
        return;
    settings_heading(s, tr("settings.layout.others"), std::to_string(others.size()).c_str());
    TileFlow flow = TileFlow::at_cursor(s);
    std::string picked;
    for (const auto* l : others) {
        const ImVec2 size = tile_size(98, 50, true);
        const ImVec2 a = flow.next(size);
        ImGui::PushID(l->name.c_str());
        if (tile("##lay", a, size, false))
            picked = l->name;
        ImGui::PopID();
        layout_picture(s, *l, ImVec2(a.x + px(kTilePad), a.y + px(kTilePad)),
                       ImVec2(size.x - px(kTilePad) * 2, px(50)));
        text_clipped(ImGui::GetWindowDrawList(), s.fonts.ui, fpx(12),
                     ImVec2(a.x + px(kTilePad), a.y + px(kTilePad) + px(50) + px(4)), settings_colors().muted,
                     layout_display_name(l->name), size.x - px(kTilePad) * 2);
    }
    flow.end();
    if (!picked.empty())  // after the loop: switching may load the layouts again
        run_command(s, "layout:" + picked);
}

// A theme card's right-click menu: edit a copy of any theme; edit or delete the person's own.
void theme_card_menu(App::State& s, const Palette& p) {
    if (!begin_menu("##theme-menu"))
        return;
    if (menu_row(s, ui::icon::kEdit, trl("settings.theme.edit_copy")))
        edit_theme(s, p.id, false, true);
    if (is_user_theme(p.id)) {
        if (menu_row(s, ui::icon::kEdit, trl("settings.theme.edit")))
            edit_theme(s, p.id, true, true);
        if (menu_row(s, ui::icon::kClose, trl("settings.theme.delete"))) {
            s.confirm_title = trf("settings.theme.delete_title", {p.label});
            s.confirm_detail =
                trf("settings.theme.delete_detail", {data_file_text("themes", std::string(p.id) + ".json")});
            s.confirm_command = std::string("theme.delete:") + p.id;
            s.show_confirm = true;
        }
    }
    ImGui::EndPopup();
}

constexpr float kThemeW = 90, kThemeH = 30;

// The name centred under a theme's picture.
void theme_name(App::State& s, ImVec2 a, ImVec2 size, const std::string& name, ImU32 color) {
    const float w = size.x - px(kTilePad) * 2;
    const float tw = std::min(w, s.fonts.ui->CalcTextSizeA(fpx(11), FLT_MAX, 0, name.c_str()).x);
    text_clipped(ImGui::GetWindowDrawList(), s.fonts.ui, fpx(11),
                 ImVec2(a.x + px(kTilePad) + (w - tw) * 0.5f, a.y + px(kTilePad) + px(kThemeH) + px(4)),
                 color, name, w);
}

// The last tile of a row: a dashed outline with a plus, "New theme". It starts a copy of the
// layout's current theme of that kind.
void new_theme_tile(App::State& s, ImVec2 a, ImVec2 size, bool light) {
    ImGui::PushID(light ? "new-light" : "new-dark");
    const bool clicked = tile("##new-theme", a, size, false);
    const bool hov = ImGui::IsItemHovered();
    ImGui::PopID();
    const auto& c = settings_colors();
    ImDrawList* d = ImGui::GetWindowDrawList();
    const ImVec2 pa(a.x + px(kTilePad), a.y + px(kTilePad));
    const ImVec2 pb(a.x + size.x - px(kTilePad), pa.y + px(kThemeH));
    // Dashed outline: short segments along each side.
    const ImU32 line = hov ? c.muted : c.dim;
    const float dash = px(5), gap = px(4);
    for (float x = pa.x + px(6); x < pb.x - px(6); x += dash + gap) {
        d->AddLine(ImVec2(x, pa.y), ImVec2(std::min(x + dash, pb.x - px(6)), pa.y), line, px(1));
        d->AddLine(ImVec2(x, pb.y), ImVec2(std::min(x + dash, pb.x - px(6)), pb.y), line, px(1));
    }
    for (float y = pa.y + px(6); y < pb.y - px(6); y += dash + gap) {
        d->AddLine(ImVec2(pa.x, y), ImVec2(pa.x, std::min(y + dash, pb.y - px(6))), line, px(1));
        d->AddLine(ImVec2(pb.x, y), ImVec2(pb.x, std::min(y + dash, pb.y - px(6))), line, px(1));
    }
    draw_icon(s, d, ui::icon::kPlus, fpx(14), ImVec2((pa.x + pb.x) * 0.5f, (pa.y + pb.y) * 0.5f),
              hov ? c.text : c.muted);
    theme_name(s, a, size, tr("settings.theme.new"), hov ? c.text : c.muted);
    if (clicked) {
        const auto pair = layout_theme_pair(s.settings);
        edit_theme(s, light ? pair.second : pair.first, false, true);
    }
}

// The themes of one kind (dark or light) for the current layout, under their name. Each shows the
// theme's background with a bar in its terminal foreground and five dots (accent, then ANSI red,
// green, yellow, magenta). Returns true when one was picked.
bool look_themes(App::State& s, bool light) {
    const auto& c = settings_colors();
    bool changed = false;
    settings_block_begin(s);
    settings_wrapped(s, light ? tr("common.light") : tr("common.dark"), c.text, 13, 17, s.fonts.ui_medium);
    settings_gap(px(8));
    const auto suggested = usable_suggestion(s.layout());
    const auto in_use = layout_theme_pair(s.settings);
    const ImVec2 size(px(kThemeW), px(kTilePad) * 2 + px(kThemeH) + px(4) + line_h(11));
    TileFlow flow = TileFlow::at_cursor(s);
    ImDrawList* d = ImGui::GetWindowDrawList();
    for (const Palette* pal : all_palettes()) {
        const Palette& p = *pal;
        if (p.light != light)
            continue;
        const bool on = (light ? in_use.second : in_use.first) == p.id;
        const ImVec2 a = flow.next(size);
        ImGui::PushID(p.id);
        if (tile("##theme", a, size, on)) {
            run_command(s, std::string("theme:") + p.id);
            changed = true;
        }
        theme_card_menu(s, p);
        ImGui::PopID();
        const ImVec2 pa(a.x + px(kTilePad), a.y + px(kTilePad));
        const ImVec2 pb(a.x + size.x - px(kTilePad), pa.y + px(kThemeH));
        d->AddRectFilled(pa, pb, p.bg, px(6));
        d->AddRect(pa, pb, c.border, px(6));
        // The theme's ANSI table, else libvterm's defaults (what its terminals then show).
        const auto ansi = [&](int i) {
            static constexpr ImU32 kVterm[] = {IM_COL32(0, 0, 0, 255),   IM_COL32(224, 0, 0, 255),
                                               IM_COL32(0, 224, 0, 255), IM_COL32(224, 224, 0, 255),
                                               IM_COL32(0, 0, 224, 255), IM_COL32(224, 0, 224, 255)};
            return p.ansi != nullptr ? (*p.ansi)[static_cast<std::size_t>(i)] : kVterm[i];
        };
        const float dots_y = pb.y - px(5) - px(3);
        d->AddRectFilled(ImVec2(pa.x + px(6), dots_y - px(3) - px(6)), ImVec2(pa.x + px(42), dots_y - px(6)),
                         p.term_fg, px(2));
        float x = pa.x + px(6) + px(3);
        for (const ImU32 dot : {p.focus, ansi(1), ansi(2), ansi(3), ansi(5)}) {
            d->AddCircleFilled(ImVec2(x, dots_y), px(3), dot);
            x += px(10);
        }
        theme_name(s, a, size, p.label, on ? c.text : c.muted);
        // Made for this layout: a small accent star in the picture's top right corner.
        if (suggested && (light ? suggested->second : suggested->first) == p.id) {
            const ImVec2 at(pb.x - px(8), pa.y + px(8));
            d->AddCircleFilled(at, px(6), alpha(p.bg, 230));
            draw_suggested_mark(d, at, px(5), g_pal->focus);
        }
    }
    new_theme_tile(s, flow.next(size), size, light);
    flow.end();
    settings_block_end(s);
    return changed;
}

// Light or dark, the window's own look, then the themes.
bool look_appearance(App::State& s) {
    bool changed = false;
    settings_section(s, tr("common.appearance"));
    if (settings_choice(s, tr("settings.color_mode.label"), tr("settings.appearance.note"), "##appearance",
                        s.settings.appearance,
                        {{"system", tr("common.system")},
                         {"light", tr("common.light")},
                         {"dark", tr("common.dark")},
                         {"schedule", tr("settings.appearance.schedule")}})) {
        s.schedule_override_until.reset();
        changed = true;
    }
    if (s.settings.appearance == "schedule")
        changed |= look_schedule(s);
    if (window_draws_own_buttons())  // macOS keeps its own
        changed |= settings_choice(s, tr("settings.window_buttons.label"), tr("settings.window_buttons.note"),
                                   "##window-buttons", s.settings.window_buttons,
                                   {{"mac", tr("settings.window_buttons.round")}, {"windows", "Windows"}});
    if (window_offers_translucency()) {
        // A window made opaque only turns translucent once AgentDesk starts again.
        const bool later = s.settings.translucent && !window_supports_translucency();
        changed |= settings_switch(s, tr("settings.translucent.label"),
                                   tr(later ? "settings.translucent.restart" : "settings.translucent.note"),
                                   "##translucent", s.settings.translucent);
        if (s.settings.translucent && !later) {
            settings_row(s, tr("settings.window_opacity.label"), tr("settings.window_opacity.note"),
                         px(kStepperW), px(kStepperH));
            changed |=
                stepper(s, "window-opacity", s.settings.window_opacity, 0.05f, 0.3f, 1.0f, "%.0f%%", 100.0f);
            settings_row_done(s);
        }
    }
    changed |= look_ambient(s);
    return changed;
}

bool look_theme(App::State& s) {
    settings_section(s, tr("settings.theme.section"));
    bool changed = look_theme_suggestion(s);
    changed |= look_themes(s, false);
    changed |= look_themes(s, true);
    settings_footnote(s, tr("settings.theme.per_layout_note"));
    return changed;
}

// Zoom, interface text, the terminal and interface fonts and the terminal's metrics.
bool look_size_and_fonts(App::State& s) {
    bool changed = false;
    settings_section(s, tr("settings.size.section"));
    settings_row(s, tr("common.zoom"), tr("settings.zoom.note"),
                 px(kStepperW) + px(8) + settings_button_size(s, tr("common.reset")).x, px(kStepperH));
    if (stepper(s, "zoom", s.settings.zoom, 0.1f, 0.5f, 3.0f, "%.0f%%", 100.0f)) {
        apply_zoom(s);
        changed = true;
    }
    ImGui::SameLine(0, px(8));
    if (settings_button(s, "##st-zoom-reset", tr("common.reset")))
        run_command(s, "app.zoom_reset");
    settings_row_done(s);
    settings_row(s, tr("settings.ui_text.label"), tr("settings.ui_text.note"), px(kStepperW), px(kStepperH));
    if (stepper(s, "uitext", s.settings.ui_text, 1.0f, 11.0f, 24.0f, "%.0f px")) {
        apply_zoom(s);
        changed = true;
    }
    settings_row_done(s);
    // The font combo (220 wide), 8 px, then the size as a bare number.
    settings_row(s, tr("settings.terminal_font.label"), nullptr, px(220) + px(8) + px(kStepperW),
                 px(kStepperH));
    if (font_picker(s, "##tfont", s.settings.terminal_font, tr("settings.terminal_font.default"), px(220))) {
        apply_terminal_font(s);
        changed = true;
    }
    ImGui::SameLine(0, px(8));
    if (stepper(s, "tsize", s.settings.font_size, 1.0f, 8.0f, 32.0f, "%.0f"))
        changed = true;
    settings_row_done(s);
    // 100 to 900 in steps of 100; the family's nearest face is used (FontFamily::file_for).
    settings_row(s, tr("settings.terminal_weight.label"), tr("settings.terminal_weight.note"), px(kStepperW),
                 px(kStepperH));
    float weight = static_cast<float>(s.settings.terminal_weight);
    if (stepper(s, "tweight", weight, 100.0f, 100.0f, 900.0f, "%.0f")) {
        s.settings.terminal_weight = static_cast<int>(weight);
        apply_terminal_font(s);
        changed = true;
    }
    settings_row_done(s);
    settings_row(s, tr("settings.line_height.label"), nullptr, px(kStepperW), px(kStepperH));
    changed |= stepper(s, "lh", s.settings.line_height, 0.1f, 0.8f, 2.0f, "%.0f%%", 100.0f);
    settings_row_done(s);
    settings_row(s, tr("settings.cell_width.label"), nullptr, px(kStepperW), px(kStepperH));
    changed |= stepper(s, "cw", s.settings.cell_width, 0.05f, 0.8f, 2.0f, "%.0f%%", 100.0f);
    settings_row_done(s);
    settings_row(s, tr("settings.scroll_speed.label"), nullptr, px(kStepperW), px(kStepperH));
    changed |= stepper(s, "ss", s.settings.scroll_speed, 0.1f, 0.1f, 5.0f, "%.0f%%", 100.0f);
    settings_row_done(s);
    settings_row(s, tr("settings.ui_font.label"), nullptr, px(220), ImGui::GetFrameHeight());
    if (font_picker(s, "##uifont", s.settings.ui_font, tr("settings.ui_font.default"), px(220))) {
        apply_ui_font(s);
        changed = true;
    }
    settings_row_done(s);
    return changed;
}

// The shell, copy on select, keys.json (and what it could not use) and the worktrees folder.
bool look_terminals(App::State& s) {
    bool changed = false;
    settings_section(s, tr("common.terminals"));
    {
        const auto profiles = s.host->profiles();
        const std::string cur = pick_shell(s.settings.shell_profile, profiles);
        std::string label = cur.empty() ? std::string(tr("settings.shell.none")) : cur;
        for (const auto& [id, pname] : profiles)
            if (id == cur)
                label = pname;
        settings_row(s, tr("settings.shell.label"), tr("settings.shell.note"), px(220),
                     ImGui::GetFrameHeight());
        if (ImGui::BeginCombo("##shell", label.c_str())) {
            for (const auto& [id, pname] : profiles)
                if (ImGui::Selectable(pname.c_str(), id == cur)) {
                    s.settings.shell_profile = id;
                    changed = true;
                }
            ImGui::EndCombo();
        }
        settings_row_done(s);
    }
    changed |= settings_switch(s, tr("settings.copy_on_select.label"), tr("settings.copy_on_select.note"),
                               "##cos", s.settings.copy_on_select);
    settings_row(s, tr("common.keys"), tr("settings.keys.note"),
                 settings_button_size(s, tr("cmd.app.keys")).x);
    if (settings_button(s, "##keys", tr("cmd.app.keys")))
        run_command(s, "app.keys");
    settings_row_done(s);
    if (!s.keymap_errors.empty()) {
        settings_block_begin(s);
        for (const auto& e : s.keymap_errors)
            settings_wrapped(s, trf("settings.keys.error", {e}).c_str(), settings_colors().danger);
        settings_block_end(s);
    }
    static char buf[512];
    if (ImGui::IsWindowAppearing() || buf[0] == '\0')
        std::snprintf(buf, sizeof buf, "%s", s.settings.worktree_dir.c_str());
    // The default as this system writes it (home folder, its own separator).
    static const std::string default_dir = [] {
        const auto u8 = (home_dir() / ".agentdesk" / "worktrees").u8string();
        return std::string(u8.begin(), u8.end());
    }();
    const std::string default_note = trf("settings.worktrees.note", {default_dir});
    settings_row(s, tr("settings.worktrees.label"), default_note.c_str(), px(260), ImGui::GetFrameHeight());
    if (ImGui::InputText("##wt", buf, sizeof buf)) {
        s.settings.worktree_dir = buf;
        changed = true;
    }
    settings_row_done(s);
    return changed;
}

// Fun layouts: Classic and Garden join the cards and the Ctrl+Shift+L cycle.
bool look_fun_layouts_row(App::State& s) {
    return settings_switch(s, tr("settings.fun_layouts.label"), tr("settings.fun_layouts.note"),
                           "##fun-layouts", s.settings.styles.fun_layouts);
}

// The interface language: the system's, or one of the built-in ones, each named in itself so it
// can be found from any language.
bool look_language(App::State& s) {
    settings_section(s, tr("settings.language.section"));
    settings_row(s, tr("settings.language.label"), tr("settings.language.note"), px(220), ImGui::GetFrameHeight());
    const auto current = ui::i18n::from_code(s.settings.language);
    const std::string shown = current ? std::string(ui::i18n::native_name(*current)) : tr("common.system");
    bool changed = false;
    ImGui::SetNextItemWidth(px(220));
    if (ImGui::BeginCombo("##language", shown.c_str())) {
        if (ImGui::Selectable(trl("common.system"), !current)) {
            s.settings.language = "auto";
            changed = true;
        }
        for (const auto lang : ui::i18n::kLangs) {
            const std::string name(ui::i18n::native_name(lang));
            if (ImGui::Selectable((name + "###lang-" + std::string(ui::i18n::code(lang))).c_str(),
                                  current == lang)) {
                s.settings.language = std::string(ui::i18n::code(lang));
                changed = true;
            }
        }
        ImGui::EndCombo();
    }
    settings_row_done(s);
    if (changed)
        apply_language(s);
    return changed;
}

bool settings_look(App::State& s) {
    bool changed = look_language(s);
    settings_section(s, tr("common.layout"));
    look_current_layout(s);
    changed |= look_style_options(s);  // the shown layout's own rows, if any
    changed |= look_tips_row(s);
    changed |= look_fun_layouts_row(s);
    look_other_layouts(s);
    changed |= look_appearance(s);
    changed |= look_theme(s);
    changed |= look_size_and_fonts(s);
    changed |= look_terminals(s);
    return changed;
}

// ------------------------------------------------------------------ Machines page
// The machine being renamed or removed (both ask inline first), and the last outcome. Kept
// while the dialog is open; cleared when it opens.
struct MachineEdit {
    std::string machine;  // the row being edited
    std::string action;   // "rename" or "rm"
    char rename_buf[128] = {};
    bool focus_rename = false;
    // The last outcome: "removed" ({0} = machine) or "renamed" ({0} old, {1} new); worded when
    // drawn so it follows the language.
    std::string notice;
    std::string notice_a, notice_b;
};

// What a row asked for this frame.
struct MachineChange {
    int remove = -1;
    int rename = -1;
    std::string new_name;
};

// The inline rename field under a machine row: a label, then a 32 px input (rounded 7, accent
// border while focused) with Cancel and Save. `y` is the row's running bottom.
void machine_rename_field(App::State& s, const MachineConfig& m, int index, MachineEdit& edit,
                          MachineChange& change, ImDrawList* d, float x, float row_w, float button_h,
                          float& y) {
    y += px(6);  // 6 px under the label
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    const float buttons =
        settings_button_size(s, tr("common.cancel")).x + px(6) + settings_button_size(s, tr("common.save")).x;
    ImGui::SetNextItemWidth(std::max(px(120), row_w - buttons - px(6)));
    if (std::exchange(edit.focus_rename, false))
        ImGui::SetKeyboardFocusHere();
    ImGui::PushFont(s.fonts.ui, 13);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(px(10), (px(32) - ImGui::GetFontSize()) * 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, px(7));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);  // drawn below, in the accent while typing
    ImGui::PushStyleColor(ImGuiCol_FrameBg, v4(settings_colors().rail));
    const bool enter =
        ImGui::InputText("##rename", edit.rename_buf, sizeof edit.rename_buf,
                         ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
    ImGui::PopFont();
    d->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
               ImGui::IsItemActive() ? g_pal->focus : settings_colors().border, px(7));
    const float iy = ImGui::GetItemRectMin().y;
    ImGui::SameLine(0, px(6));
    ImGui::SetCursorScreenPos(ImVec2(ImGui::GetCursorScreenPos().x, iy + (px(32) - button_h) * 0.5f));
    if (settings_button(s, "##rn-cancel", tr("common.cancel")))
        edit.machine.clear();
    ImGui::SameLine(0, px(6));
    if (settings_button(s, "##rn-save", tr("common.save")) || enter) {
        const std::string name = trimmed(edit.rename_buf);
        const bool taken = std::any_of(s.settings.machines.begin(), s.settings.machines.end(),
                                       [&](const MachineConfig& o) { return o.name == name; });
        if (!name.empty() && name != m.name && !taken) {
            change.rename = index;
            change.new_name = name;
        } else if (name == m.name || name.empty()) {
            edit.machine.clear();
        }
    }
    y = iy + px(32);
}

// One machine: the name (13 px) over "target · state · agent-host version" (the version only once
// known), Rename and Remove, then a 7 px dot (green connected, the working colour while it
// connects, else blocked). Under it, when asked: the remove question or the rename field; and the
// last connection error.
void machine_row(App::State& s, int index, MachineEdit& edit, MachineChange& change) {
    const auto& m = s.settings.machines[static_cast<std::size_t>(index)];
    const auto& c = settings_colors();
    const std::string state = s.machine_state(m.name);
    const ImU32 dot = state == "connected"    ? g_pal->done
                      : state == "connecting" ? g_pal->working
                                              : g_pal->needs_you;
    const std::string version = state == "connected" ? s.host_for(m.name)->host_version() : std::string();
    const char* state_text = state == "connected"    ? tr("settings.machines.state.connected")
                             : state == "connecting" ? tr("common.connecting")
                                                     : tr("common.unreachable");
    const std::string sub = m.target + " \xC2\xB7 " + state_text +
                            (version.empty() ? std::string() : " \xC2\xB7 agent-host " + version);
    settings_block_begin(s);
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const float rw = settings_width(s);
    ImDrawList* d = ImGui::GetWindowDrawList();
    const ImVec2 bsz_rename = settings_button_size(s, tr("common.rename"));
    const ImVec2 bsz_remove = settings_button_size(s, tr("common.remove"));
    const float text_h = line_h(13) + px(2) + px(16);
    const float cy = a.y + text_h * 0.5f;
    d->AddCircleFilled(ImVec2(a.x + rw - px(3.5f), cy), px(3.5f), dot);
    const float bx = a.x + rw - px(7) - px(12) - bsz_remove.x - px(6) - bsz_rename.x;
    text_clipped(d, s.fonts.ui_medium, fpx(13), a, c.text, m.name, bx - px(12) - a.x);
    text_clipped(d, s.fonts.ui, fpx(11.5f), ImVec2(a.x, a.y + line_h(13) + px(2)), c.muted, sub,
                 bx - px(12) - a.x);
    ImGui::SetCursorScreenPos(ImVec2(bx, cy - bsz_rename.y * 0.5f));
    if (settings_button(s, "##rename-btn", tr("common.rename"))) {
        edit.machine = m.name;
        edit.action = "rename";
        std::snprintf(edit.rename_buf, sizeof edit.rename_buf, "%s", m.name.c_str());
        edit.notice.clear();
        edit.focus_rename = true;
    }
    ImGui::SetCursorScreenPos(ImVec2(bx + bsz_rename.x + px(6), cy - bsz_rename.y * 0.5f));
    if (settings_button(s, "##remove-btn", tr("common.remove"), ButtonKind::kDanger)) {
        edit.machine = m.name;
        edit.action = "rm";
        edit.notice.clear();
    }
    float y = a.y + text_h;
    auto line = [&](const std::string& text, ImU32 color) {
        y += px(8);
        ImGui::SetCursorScreenPos(ImVec2(a.x, y));
        settings_wrapped(s, text.c_str(), color);
        y = ImGui::GetCursorScreenPos().y;
    };
    if (edit.machine == m.name && edit.action == "rm") {
        line(trf("settings.machines.remove_confirm", {m.name}), c.muted);
        y += px(8);
        const float cancel_w = settings_button_size(s, tr("common.cancel")).x;
        const float remove_w =
            settings_button_size(s, tr("settings.machines.remove_button"), s.fonts.ui_bold).x;
        ImGui::SetCursorScreenPos(ImVec2(a.x + rw - remove_w - px(8) - cancel_w, y));
        if (settings_button(s, "##rm-cancel", tr("common.cancel")))
            edit.machine.clear();
        ImGui::SetCursorScreenPos(ImVec2(a.x + rw - remove_w, y));
        if (settings_button(s, "##rm-confirm", tr("settings.machines.remove_button"), ButtonKind::kConfirm))
            change.remove = index;
        y += bsz_rename.y;
    } else if (edit.machine == m.name && edit.action == "rename") {
        line(tr("settings.machines.rename_label"), c.dim);
        machine_rename_field(s, m, index, edit, change, d, a.x, rw, bsz_rename.y, y);
    }
    if (state != "connected")
        for (const auto& r : s.remotes)
            if (r.cfg.name == m.name && !r.host->last_error().empty())
                line(r.host->last_error(), c.danger);
    ImGui::SetCursorScreenPos(ImVec2(a.x, y));
    ImGui::Dummy(ImVec2(0, 0));
    settings_block_end(s);
}

// Applies a remove or rename asked for this frame. A rename also moves the spaces and the folded
// state that name the machine. Returns true when ui.json changed.
bool apply_machine_change(App::State& s, const MachineChange& change, MachineEdit& edit) {
    bool changed = false;
    if (change.remove >= 0) {
        edit.notice = "removed";
        edit.notice_a = s.settings.machines[static_cast<std::size_t>(change.remove)].name;
        s.settings.machines.erase(s.settings.machines.begin() + change.remove);
        edit.machine.clear();
        changed = true;
        start_remotes(s);
    }
    if (change.rename >= 0) {
        auto& m = s.settings.machines[static_cast<std::size_t>(change.rename)];
        const std::string old = m.name;
        m.name = change.new_name;
        for (auto& sp : s.ws.spaces)
            if (sp.machine == old)
                sp.machine = change.new_name;
        for (auto& f : s.settings.folded_machines)
            if (f == old)
                f = change.new_name;
        edit.notice = "renamed";
        edit.notice_a = old;
        edit.notice_b = change.new_name;
        edit.machine.clear();
        s.doc_dirty = true;
        s.doc_dirty_at = Clock::now();
        changed = true;
        start_remotes(s);
    }
    return changed;
}

// "This computer" with a green dot, then a row per machine; "Add a machine" is in the page's head.
bool settings_machines(App::State& s) {
    settings_section(s, tr("settings.nav.machines"));
    {
        const std::string v = s.host->host_version();
        const std::string note = v.empty() ? std::string(tr("settings.machines.local_unknown"))
                                           : trf("settings.machines.local_version", {v});
        settings_row(s, tr("common.this_computer"), note.c_str(), px(7), px(7));
        const ImVec2 dp = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(dp.x + px(3.5f), dp.y + px(3.5f)), px(3.5f),
                                                    g_pal->done);
        settings_row_done(s);
    }
    static MachineEdit edit;
    if (ImGui::IsWindowAppearing()) {
        edit.machine.clear();
        edit.notice.clear();
    }
    MachineChange change;
    for (int i = 0; i < static_cast<int>(s.settings.machines.size()); ++i) {
        ImGui::PushID(i);
        machine_row(s, i, edit, change);
        ImGui::PopID();
    }
    if (s.settings.machines.empty()) {
        settings_block_begin(s);
        settings_wrapped(s, tr("settings.machines.empty"), settings_colors().muted);
        settings_block_end(s);
    }
    if (!edit.notice.empty()) {
        settings_block_begin(s);
        const std::string notice = edit.notice == "removed"
                                       ? trf("settings.machines.removed", {edit.notice_a})
                                       : trf("settings.machines.renamed", {edit.notice_a, edit.notice_b});
        settings_wrapped(s, notice.c_str(), g_pal->done);
        settings_block_end(s);
    }
    settings_footnote(s, tr("settings.machines.note"));
    return apply_machine_change(s, change, edit);
}

// ------------------------------------------------------------------ Alerts page
// Sounds and the corner notes, each with its own switch.
bool settings_alerts(App::State& s) {
    bool changed = false;
    settings_section(s, tr("settings.alerts.section"));
    changed |= settings_switch(s, tr("settings.alerts.sounds.label"), tr("settings.alerts.sounds.note"),
                               "##st-sounds", s.settings.sounds);
    // Each sound by its file's name (not its path), with a Play button.
    auto sound_row = [&](const char* label, const std::string& file, bool blocked) {
        const auto slash = file.find_last_of("\\/");
        const std::string name = slash == std::string::npos ? file : file.substr(slash + 1);
        settings_row(s, label, file.empty() ? tr("settings.alerts.default_sound") : name.c_str(),
                     settings_button_size(s, tr("settings.alerts.play")).x);
        if (settings_button(s, blocked ? "##st-play-blocked" : "##st-play-done", tr("settings.alerts.play")))
            play_alert(s, blocked);
        settings_row_done(s);
    };
    sound_row(tr("settings.alerts.sound_blocked"), s.settings.sound_blocked, true);
    sound_row(tr("settings.alerts.sound_done"), s.settings.sound_done, false);
    settings_footnote(s, tr("settings.alerts.footnote"));

    settings_section(s, tr("settings.alerts.notes.section"));
    changed |= settings_switch(s, tr("settings.alerts.notes.label"), tr("settings.alerts.notes.note"),
                               "##st-toasts", s.settings.toasts);
    changed |= settings_choice(
        s, tr("settings.alerts.where.label"), tr("settings.alerts.where.note"), "##st-notifications",
        s.settings.notifications,
        {{"in_app", tr("settings.alerts.where.in_app")}, {"system", tr("settings.alerts.where.system")}});
    settings_row(s, tr("settings.alerts.test.label"),
                 tr(system_notices::asks_permission() ? "settings.alerts.test.note_permission"
                                                      : "settings.alerts.test.note"),
                 settings_button_size(s, tr("settings.alerts.test.send")).x);
    if (settings_button(s, "##st-test-notification", tr("settings.alerts.test.send")))
        run_command(s, "app.test_notification");
    settings_row_done(s);
    // Focus mode, with the window in front: the window's edge glows instead of the note.
    changed |= settings_choice(s, tr("settings.alerts.focus.label"), tr("settings.alerts.focus.note"),
                               "##st-focus-alerts", s.settings.focus_alerts,
                               {{"edge", tr("settings.alerts.focus.edge")},
                                {"edge_sound", tr("settings.alerts.focus.edge_sound")},
                                {"normal", tr("settings.alerts.focus.normal")}});
    return changed;
}

// ------------------------------------------------------------------ Mods page
// A note on what mods are, a row with a switch per mod (its error under it), then Reload and the
// folder.
bool settings_mods(App::State& s) {
    bool changed = false;
    settings_section(s, tr("settings.mods.section"));
    for (const auto& m : s.mods->mods()) {
        ImGui::PushID(m.name.c_str());
        const bool on = s.settings.mods_enabled.contains(m.name);
        settings_row(s, m.name.c_str(), m.description.c_str(), px(36), px(20));
        if (settings_toggle("##on", on)) {
            if (!on) {
                s.mod_confirm = m.name;  // turning on asks first, below the row
            } else {
                s.settings.mods_enabled.erase(m.name);
                changed = true;
                s.mods->load(s.settings.mods_enabled);
            }
        }
        settings_row_done(s);
        if (!on && s.mod_confirm == m.name) {
            // A mod is code from someone else running as the person: say what that means before it
            // starts, every time one is turned on.
            settings_block_begin(s);
            settings_wrapped(s, trf("settings.mods.confirm", {m.name}).c_str(), settings_colors().danger);
            settings_gap(px(8));
            if (settings_button(s, "##mod-turn-on", tr("settings.mods.turn_on"), ButtonKind::kPrimary)) {
                s.settings.mods_enabled.insert(m.name);
                s.mod_confirm.clear();
                changed = true;
                s.mods->load(s.settings.mods_enabled);
            }
            ImGui::SameLine(0, px(8));
            if (settings_button(s, "##mod-cancel", tr("common.cancel")))
                s.mod_confirm.clear();
            settings_block_end(s);
        }
        if (!m.error.empty()) {
            settings_block_begin(s);
            settings_wrapped(s, m.error.c_str(), settings_colors().danger);
            settings_block_end(s);
        }
        ImGui::PopID();
    }
    if (s.mods->mods().empty()) {
        settings_block_begin(s);
        settings_wrapped(s, tr("settings.mods.empty"), settings_colors().muted);
        settings_block_end(s);
    }
    settings_footnote(s, tr("settings.mods.note"));
    settings_gap(px(14));
    if (settings_button(s, "##mods-reload", tr("settings.mods.reload")))
        run_command(s, "mods.reload");
    ImGui::SameLine(0, px(8));
    if (settings_button(s, "##mods-folder", tr("settings.mods.open_folder")))
        run_command(s, "mods.folder");
    return changed;
}

}  // namespace

void draw_settings(App::State& s) {
    if (std::exchange(s.show_settings, false)) {
        s.settings_open = true;
        raise_float(s, "settings");
        if (!s.settings_tab.empty())
            s.settings_section = s.settings_tab;
        s.settings_tab.clear();
    }
    if (!s.settings_open)
        return;
    const auto page = std::find_if(pages().begin(), pages().end(),
                                   [&](const Page& p) { return s.settings_section == p.name; });
    const Page& shown = page != pages().end() ? *page : pages().front();
    s.settings_section = shown.name;

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 size(std::floor(std::clamp(vp->WorkSize.x - px(24), 1.0f, px(kMaxW))),
                      std::floor(std::max(1.0f, std::min(px(kMaxH), vp->WorkSize.y * 0.86f))));
    const bool narrow = vp->WorkSize.x < px(700);
    const float nav_w = px(narrow ? kNavNarrowW : kNavW);
    const float pad = px(narrow ? 14.0f : 28.0f);
    begin_float(s, {.key = "settings", .size = size, .remembered = true});
    const auto& c = settings_colors();
    const ImVec2 wp = ImGui::GetWindowPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2(wp.x + 1, wp.y + 1), ImVec2(wp.x + size.x - 1, wp.y + size.y - 1), c.canvas,
                      px(7));
    draw_settings_nav(s, nav_w, size.y);
    const float content_w = size.x - nav_w;
    const bool close = draw_settings_head(s, ImVec2(wp.x + nav_w, wp.y), content_w, pad, shown);

    // The page scrolls under its title, in a column of at most 736 px. Each page keeps its own
    // scroll position.
    const float side = std::max(0.0f, (content_w - px(kContentW)) * 0.5f) + pad;
    ImGui::SetCursorScreenPos(ImVec2(wp.x + nav_w, wp.y + px(kHeadH)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(side, px(20)));
    ImGui::BeginChild((std::string("##settings-") + shown.name).c_str(),
                      ImVec2(content_w - 1.0f, size.y - px(kHeadH) - 1.0f),
                      ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoBackground);
    ImGui::PopStyleVar();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(px(8), 0));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, px(7));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, v4(c.control));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, v4(c.control_hover));
    ImGui::PushStyleColor(ImGuiCol_Button, v4(c.control));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, v4(c.control_hover));
    ImGui::PushStyleColor(ImGuiCol_Border, v4(c.border));
    ImGui::PushStyleColor(ImGuiCol_Text, v4(c.text));
    s.settings_layout.first_group = true;
    bool changed = false;
    const std::string_view name = shown.name;
    if (name == "Look")
        changed = settings_look(s);
    else if (name == "Keyboard")
        changed = settings_keyboard(s);
    else if (name == "Machines")
        changed = settings_machines(s);
    else if (name == "Alerts")
        changed = settings_alerts(s);
    else if (name == "Mods")
        changed = settings_mods(s);
    else if (name == "Updates")
        settings_updates(s);
    else if (name == "Privacy")
        changed = settings_privacy(s);
    settings_card_end(s);
    ImGui::PopStyleColor(6);
    ImGui::PopStyleVar(3);
    ImGui::EndChild();
    if (changed)
        save_settings(s.settings);
    if (close || float_escape(s))
        s.settings_open = false;
    end_float(s);
    if (!s.settings_open)
        float_closed(s, "settings");
}
}  // namespace detail

}  // namespace agentdesk::desktop
