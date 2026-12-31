// The Sheet layout's sidebar: the search row, the two lists (drawn by sidebar.cpp in this layout's
// sizes) and the row with the machine and Settings; plus the marks of the spaces and the colours in
// their menu. The window's bars are part of it, so this layout has no status bar.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "agentdesk/ui/sheet.hpp"
#include "agentdesk/ui/updates.hpp"
#include "app_internal.hpp"

namespace agentdesk::desktop {
namespace detail {

namespace sheet = ui::sheet;

namespace {
constexpr float kSearchHeight = 28.0f;

// A 26 px high button of the sidebar, brighter under the pointer; `tip` may be null.
bool side_button(App::State& s, const char* id, const char* glyph, ImVec2 at, float w, const char* tip,
                 ImU32 col) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 size(w, px(26));
    ImGui::SetCursorScreenPos(at);
    const bool clicked = ImGui::InvisibleButton(id, size);
    const bool hov = ImGui::IsItemHovered();
    if (hov) {
        dl->AddRectFilled(at, ImVec2(at.x + size.x, at.y + size.y), g_pal->hover, px(7));
        if (tip != nullptr)
            ImGui::SetTooltip("%s", tip);
    }
    draw_icon(s, dl, glyph, fpx(15), ImVec2(at.x + size.x * 0.5f, at.y + size.y * 0.5f),
              hov ? g_pal->text : col);
    return clicked;
}

// What opens the command palette, `w` wide: the logo, the words and, in a wide enough sidebar
// (`side`), its shortcut.
void draw_search(App::State& s, ImVec2 at, float w, float side) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float h = px(kSearchHeight);
    if (w < px(40))
        return;
    ImGui::SetCursorScreenPos(at);
    if (ImGui::InvisibleButton("##sheet-search", ImVec2(w, h)))
        run_command(s, "app.palette");
    const bool hov = ImGui::IsItemHovered();
    dl->AddRectFilled(at, ImVec2(at.x + w, at.y + h), hov ? g_pal->selected : g_pal->hover, px(7));
    const float cy = at.y + h * 0.5f;
    draw_brand_mark(dl, ImVec2(at.x + px(9), cy - px(8)), px(16));
    const ImU32 col = hov ? g_pal->text : g_pal->faint;
    float right = at.x + w - px(9);
    const std::string chord = side >= px(210) ? s.keymap.chord_for("app.palette") : std::string();
    if (!chord.empty()) {
        right -= s.fonts.ui->CalcTextSizeA(fpx(11), FLT_MAX, 0, chord.c_str()).x;
        dl->AddText(s.fonts.ui, fpx(11), ImVec2(right, cy - fpx(11) * 0.6f), col, chord.c_str());
        right -= px(8);
    }
    const float x = at.x + px(9) + px(16) + px(8);
    text_clipped(dl, s.fonts.ui, fpx(12.5f), ImVec2(x, cy - fpx(12.5f) * 0.6f), col, tr("sheet.search"),
                 std::max(0.0f, right - x));
}

// The window's own buttons, round, over the sidebar's first row.
bool buttons_in_top_row(const App::State& s) {
    return s.lights.shown || window_system_buttons_width() > 0.0f;
}

void draw_top(App::State& s, ImVec2 pos, ImVec2 size, bool rail) {
    const bool hides = s.settings.styles.sheet_sidebar_button == "hide";
    const char* tip = rail    ? tr("sheet.sidebar.expand")
                      : hides ? tr("sheet.sidebar.hide")
                              : tr("sheet.sidebar.fold");
    const float b = px(26);
    // 11 px above: the middle of what is left lies on the tab names' line.
    const float cy = pos.y + (size.y + px(11)) * 0.5f;
    const bool lights = buttons_in_top_row(s);
    bool clicked = false;
    if (rail) {
        if (!lights)  // else the arrow at the bottom expands it
            clicked = side_button(s, "##sheet-toggle", ui::icon::kSidebar,
                                  ImVec2(pos.x + (size.x - b) * 0.5f, cy - b * 0.5f), b, tip, g_pal->faint);
    } else {
        const float x = pos.x + size.x - px(8) - b;
        if (!lights)
            draw_search(s, ImVec2(pos.x + px(10), cy - px(kSearchHeight * 0.5f)), x - px(3) - pos.x - px(10),
                        size.x);
        clicked = side_button(s, "##sheet-toggle", ui::icon::kSidebar, ImVec2(x, cy - b * 0.5f), b, tip,
                              g_pal->faint);
    }
    if (clicked)
        run_command(s, hides && !rail ? "sidebar.toggle" : "sidebar.rail");
    window_drag_area(s, pos, ImVec2(pos.x + size.x, pos.y + size.y));
}

// ---------------------------------------------------------------- the machine and Settings
constexpr const char* kMachines = "##sheet-machines";

// This computer and every other machine that is set up or has a space, each with the space a click
// goes to (-1: none, a new one is made): the active one, else its first.
std::vector<std::pair<std::string, int>> machine_rows(const App::State& s) {
    std::map<std::string, int> found{{"", -1}};
    for (const auto& r : s.remotes)
        found.try_emplace(r.cfg.name, -1);
    for (int i = 0; i < static_cast<int>(s.ws.spaces.size()); ++i) {
        const auto [it, fresh] = found.try_emplace(s.ws.spaces[static_cast<std::size_t>(i)].machine, i);
        if (it->second < 0 || i == s.ws.active_space)
            it->second = i;
    }
    return {found.begin(), found.end()};
}

// A row that says something and does nothing.
void menu_note(App::State& s, const std::string& text, ImU32 col) {
    ImGui::PushStyleColor(ImGuiCol_Text, v4(col));
    ImGui::PushFont(s.fonts.ui, 12);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + px(8));
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + px(194));
    ImGui::TextWrapped("%s", text.c_str());
    ImGui::PopTextWrapPos();
    ImGui::PopFont();
    ImGui::PopStyleColor();
}

void draw_machine_menu(App::State& s) {
    ImGui::SetNextWindowPos(s.styles.sheet.machines_at, ImGuiCond_Always, ImVec2(0.0f, 1.0f));
    const auto rows = machine_rows(s);
    ImGui::SetNextWindowSizeConstraints(ImVec2(px(220), 0), ImVec2(px(220), rows.size() > 7 ? px(300) : FLT_MAX));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(5), px(5)));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
    const bool open = ImGui::BeginPopup(kMachines);
    ImGui::PopStyleVar(2);
    if (!open)
        return;
    menu_keys();
    // What other layouts say in their status bar.
    if (!s.host->connected()) {
        menu_note(s, trf("status_bar.host_disconnected", {s.host->last_error()}), g_pal->needs_you);
        if (menu_row(s, ui::icon::kRefresh, trl("status_bar.start_host")))
            s.host->request_start_host();
        menu_separator();
    } else if (s.host->host_dies_with_launcher()) {
        menu_note(s, tr("status_bar.host_dies_with_launcher"), g_pal->working);
        menu_separator();
    }
    const ui::Space* active = s.ws.active();
    const std::string here = active != nullptr ? active->machine : std::string();
    for (const auto& [machine, space] : rows) {
        const std::string label = machine.empty() ? std::string(tr("common.this_computer")) : machine;
        ImGui::PushID(machine.c_str());
        const ImVec2 a = ImGui::GetCursorScreenPos();
        const float w = std::max(ImGui::GetContentRegionAvail().x, px(190));
        const bool clicked = menu_row(s, machine.empty() ? ui::icon::kMonitor : ui::icon::kServer,
                                      (label + "###machine").c_str());
        if (machine == here)
            draw_icon(s, ImGui::GetWindowDrawList(), ui::icon::kCheck, fpx(14),
                      ImVec2(a.x + w - px(15), a.y + px(15.5f)), g_pal->text);
        ImGui::PopID();
        if (!clicked)
            continue;
        if (space >= 0)
            run_command(s, "space.select:" + std::to_string(space + 1));
        else
            run_command(s, machine.empty() ? std::string("space.new") : "space.new_on:" + machine);
    }
    menu_separator();
    if (menu_row(s, ui::icon::kPlus, trl("common.add_a_machine")))
        run_command(s, "machine.add");
    if (menu_row(s, ui::icon::kSettings, trl("sheet.machines.manage")))
        run_command(s, "app.settings:machines");
    ImGui::EndPopup();
}

void draw_foot(App::State& s, ImVec2 pos, ImVec2 size, bool rail) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ui::Space* active = s.ws.active();
    const std::string machine = active != nullptr ? active->machine : std::string();
    const std::string label = machine.empty() ? std::string(tr("common.this_computer")) : machine;
    const char* glyph = machine.empty() ? ui::icon::kMonitor : ui::icon::kServer;
    const bool down = !s.host->connected();
    const bool lost = down || !s.machine_connected(machine);
    const float cy = pos.y + size.y * 0.5f;
    const float b = px(26);
    float settings_x = 0.0f;
    float settings_w = b;
    bool open = false;
    if (rail) {
        const float w = px(22);
        const float x = pos.x + (size.x - w * 2.0f) * 0.5f;
        open = side_button(s, "##sheet-machine", glyph, ImVec2(x, cy - b * 0.5f), w, label.c_str(),
                           lost ? g_pal->needs_you : g_pal->faint);
        s.styles.sheet.machines_at = ImVec2(x, cy - b * 0.5f - px(4));
        settings_x = x + w;
        settings_w = w;
    } else {
        dl->AddLine(pos, ImVec2(pos.x + size.x, pos.y), g_pal->border);
        settings_x = pos.x + size.x - px(8) - b;
        const float x = pos.x + px(8);
        const std::string text =
            down ? trf("status_bar.host_disconnected", {s.host->last_error()}) : label;
        const float fs = fpx(12.5f);
        const float used = px(8) + px(15) + px(9) + px(9) + px(13) + px(8);
        const float room = std::max(0.0f, settings_x - x - used);
        const float tw = std::min(room, s.fonts.ui->CalcTextSizeA(fs, FLT_MAX, 0, text.c_str()).x);
        const ImVec2 a(x, cy - px(14));
        const ImVec2 e(x + used + tw, cy + px(14));
        ImGui::SetCursorScreenPos(a);
        open = ImGui::InvisibleButton("##sheet-machine", ImVec2(e.x - a.x, e.y - a.y));
        const bool hov = ImGui::IsItemHovered();
        if (hov)
            dl->AddRectFilled(a, e, g_pal->hover, px(7));
        if (hov && lost)
            ImGui::SetTooltip("%s", text.c_str());
        const ImU32 col = lost ? g_pal->needs_you : hov ? g_pal->text : g_pal->dim;
        draw_icon(s, dl, glyph, fpx(15), ImVec2(a.x + px(15.5f), cy), col);
        text_clipped(dl, s.fonts.ui, fs, ImVec2(a.x + px(32), cy - fs * 0.6f), col, text, room);
        draw_icon(s, dl, ui::icon::kChevronDown, fpx(13), ImVec2(e.x - px(14.5f), cy), col);
        s.styles.sheet.machines_at = ImVec2(a.x, a.y - px(4));
    }
    if (open)
        ImGui::OpenPopup(kMachines);
    draw_machine_menu(s);
    const ImVec2 at(settings_x, cy - b * 0.5f);
    if (side_button(s, "##sheet-settings", ui::icon::kSettings, at, settings_w, tr("cmd.app.settings"),
                    g_pal->faint))
        run_command(s, "app.settings");
    if (ui::updates::status().waiting())
        dl->AddCircleFilled(ImVec2(at.x + settings_w - px(5.5f), at.y + px(5.5f)), px(2.5f), g_pal->focus);
}
}  // namespace

void draw_sheet_side(App::State& s, const std::string& part, ImVec2 pos, ImVec2 size) {
    const bool rail = size.x < px(sheet::kRailBelow);
    if (part == "top") {
        draw_top(s, pos, size, rail);
    } else if (part == "agents") {
        draw_agents(s, pos, size.x, size.y, rail, true);
    } else if (part == "foot") {
        draw_foot(s, pos, size, rail);
    } else {
        refresh_git_facts(s);
        // The window's buttons have the first row: the search field comes under them.
        const float search = !rail && buttons_in_top_row(s) ? px(kSearchHeight) : 0.0f;
        if (search > 0.0f)
            draw_search(s, ImVec2(pos.x + px(8), pos.y), size.x - px(16), size.x);
        draw_spaces(s, ImVec2(pos.x, pos.y + search), size.x, size.y - search, rail, true);
    }
}

// ---------------------------------------------------------------- a space's mark and colour
namespace {
// The colours a space may have, in the order they are offered; the first is the default.
struct SpaceColor {
    const char* id;
    int ansi;
    const char* name;  // a key of the string table
};
constexpr SpaceColor kSpaceColors[] = {
    {"ansi6", 6, "sheet.color.cyan"},    {"ansi3", 3, "sheet.color.yellow"}, {"ansi4", 4, "sheet.color.blue"},
    {"ansi5", 5, "sheet.color.magenta"}, {"ansi2", 2, "sheet.color.green"},  {"ansi1", 1, "sheet.color.red"},
};

const SpaceColor& space_color(const std::string& id) {
    for (const SpaceColor& c : kSpaceColors)
        if (id == c.id)
            return c;
    return kSpaceColors[0];
}

bool letters(const App::State& s) {
    return s.settings.styles.sheet_space_marks == "letter";
}

// Letters stand on strong colours of their own; the plain marks have the theme's.
ImU32 mark_fill(const App::State& s, const std::string& color) {
    const SpaceColor& c = space_color(color);
    if (letters(s)) {
        const sheet::Rgb rgb = sheet::letter_color(c.id);
        return IM_COL32((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255, 255);
    }
    if (g_pal->ansi != nullptr)
        return (*g_pal->ansi)[static_cast<std::size_t>(c.ansi)] | IM_COL32_A_MASK;
    return avatar_color(c.id);
}

void choose_color(App::State& s, int space, const char* color) {
    if (space >= 0 && space < static_cast<int>(s.ws.spaces.size())) {
        s.ws.spaces[static_cast<std::size_t>(space)].color = color;
        s.doc_changed();
    }
    ImGui::CloseCurrentPopup();
}
}  // namespace

void draw_sheet_space_mark(App::State& s, ImDrawList* dl, ImVec2 c, const std::string& title,
                           const std::string& color, int opacity, bool rail) {
    const auto [emoji, rest] = sheet::split_emoji(title);
    const auto centred = [&](ImFont* font, float size, const std::string& text, ImU32 col) {
        const ImVec2 t = font->CalcTextSizeA(size, FLT_MAX, 0, text.c_str());
        dl->AddText(font, size, ImVec2(std::round(c.x - t.x * 0.5f), std::round(c.y - t.y * 0.5f)), col,
                    text.c_str());
    };
    const auto square = [&](float side, float radius, ImU32 col) {
        const ImVec2 a(std::round(c.x - px(side) * 0.5f), std::round(c.y - px(side) * 0.5f));
        dl->AddRectFilled(a, ImVec2(a.x + px(side), a.y + px(side)), col, px(radius));
    };
    const ImU32 fill = mark_fill(s, color);
    if (letters(s)) {
        const int a = rail ? 255 : opacity;
        square(18, 5, alpha(fill, a));
        centred(s.fonts.ui_bold, fpx(10.5f), emoji.empty() ? avatar_letter(title) : emoji,
                IM_COL32(255, 255, 255, a));
    } else if (!emoji.empty()) {
        centred(s.fonts.ui, fpx(rail ? 14.0f : 13.0f), emoji, alpha(g_pal->text, opacity));
    } else {
        square(rail ? 12.0f : 9.0f, rail ? 4.0f : 3.0f, alpha(fill, opacity));
    }
}

void sheet_space_colors(App::State& s, int space) {
    auto& st = s.styles.sheet;
    if (ImGui::IsWindowAppearing()) {
        st.colors_open = false;
        st.color_at = -1;
    }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const float w = std::max(ImGui::GetContentRegionAvail().x, px(190));
    // Not a menu_row: a click unfolds the colours and leaves the menu open.
    bool clicked = ImGui::InvisibleButton("##color", ImVec2(w, px(31)), ImGuiButtonFlags_None);
    const bool hov = ImGui::IsItemHovered();
    bool run = false;
    const bool on = g_menu_nav.row(false, &run);
    if (hov || on)
        dl->AddRectFilled(a, ImVec2(a.x + w, a.y + px(31)), hov ? g_pal->hover : g_pal->selected, px(7));
    const float cy = a.y + px(15.5f);
    draw_icon(s, dl, ui::icon::kPalette, fpx(14), ImVec2(a.x + px(15), cy), g_pal->dim);
    dl->AddText(s.fonts.ui, fpx(12.8f), ImVec2(a.x + px(31), cy - fpx(12.8f) * 0.6f), g_pal->text,
                tr("sheet.menu.color"));
    draw_icon(s, dl, st.colors_open ? ui::icon::kChevronDown : ui::icon::kChevronRight, fpx(11),
              ImVec2(a.x + w - px(13.5f), cy), g_pal->faint);
    constexpr int kCount = static_cast<int>(std::size(kSpaceColors));
    if (st.colors_open && on) {
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow))
            st.color_at = st.color_at < 0 ? 0 : (st.color_at + 1) % kCount;
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow))
            st.color_at = st.color_at < 0 ? kCount - 1 : (st.color_at + kCount - 1) % kCount;
    } else if (!on) {
        st.color_at = -1;
    }
    if (run && st.colors_open && st.color_at >= 0) {
        choose_color(s, space, kSpaceColors[st.color_at].id);
        return;
    }
    clicked = clicked || run;
    if (clicked) {
        st.colors_open = !st.colors_open;
        st.color_at = -1;
    }
    if (!st.colors_open)
        return;
    const std::string current = space_color(s.ws.spaces[static_cast<std::size_t>(space)].color).id;
    const ImVec2 row = ImGui::GetCursorScreenPos();
    for (int i = 0; i < kCount; ++i) {
        const SpaceColor& c = kSpaceColors[i];
        const ImVec2 at(row.x + px(6) + static_cast<float>(i) * px(31), row.y + px(2.5f));
        ImGui::SetCursorScreenPos(at);
        ImGui::PushID(c.id);
        const bool chosen = ImGui::InvisibleButton("##swatch", ImVec2(px(28), px(28)));
        const bool over = ImGui::IsItemHovered();
        ImGui::PopID();
        if (over || i == st.color_at)
            dl->AddRectFilled(at, ImVec2(at.x + px(28), at.y + px(28)), over ? g_pal->hover : g_pal->selected,
                              px(5));
        if (over)
            ImGui::SetTooltip("%s", tr(c.name));
        const ImVec2 q(at.x + px(6), at.y + px(6));
        dl->AddRectFilled(q, ImVec2(q.x + px(16), q.y + px(16)), mark_fill(s, c.id), px(4));
        if (current == c.id)
            draw_icon(s, dl, ui::icon::kCheck, fpx(11), ImVec2(q.x + px(8), q.y + px(8)), g_pal->sidebar);
        if (chosen)
            choose_color(s, space, c.id);
    }
    ImGui::SetCursorScreenPos(row);
    ImGui::Dummy(ImVec2(w, px(33)));
}

}  // namespace detail
}  // namespace agentdesk::desktop
