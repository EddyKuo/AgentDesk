// Panes: one terminal pane with its frame, header, banner and body; the split tree of panes with
// pane dragging and dividers; and the side panel header.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "app_internal.hpp"

namespace agentdesk::desktop {
namespace detail {

namespace {
// Each layout style frames its panes differently. The radius, the border and focus lines and the
// header height come from the layout's pane frame (ui::styles::pane_look), with each style's own
// defaults:
// - default: radius 10, a 1 px border (the accent when focused), a 30 px header;
// - Terminals: radius 12, a quiet border and focus edge (its own colours), its own 38 px header;
// - Focus mode: no frame, the default header only while the pointer rests at the top;
// - Classic: drawn by its own file (draw_styled_pane).
enum class PaneStyle : std::uint8_t { kDefault, kTerminals, kFocus, kStyled };

PaneStyle pane_style(App::State& s) {
    if (s.settings.focus_on)
        return PaneStyle::kFocus;
    const std::string& st = s.layout().style;
    if (st == "terminals")
        return PaneStyle::kTerminals;
    return styled_panes(st) ? PaneStyle::kStyled : PaneStyle::kDefault;
}

// The pane is the only one on screen: its tab's only one, or zoomed.
bool lone_pane(App::State& s) {
    const auto* tab = s.ws.active_tab();
    return tab == nullptr || !tab->zoomed.empty() || s.ws.sessions_in(*tab).size() < 2;
}

void draw_pane_frame(ImDrawList* dl, ImVec2 pos, ImVec2 max, PaneStyle style,
                     const ui::styles::PaneLook& look, bool focused) {
    const bool tm = style == PaneStyle::kTerminals;
    const TerminalsLook tl = terminals_look();
    const float radius = px(look.radius);
    const lay::Line& line = focused ? look.focus : look.border;
    dl->AddRectFilled(pos, max, g_pal->term_bg, radius);
    // The Terminals layout keeps its own quiet edge colours (taken from the theme); the others
    // use the colour the layout names.
    const ImU32 col = tm ? (focused ? tl.pane_focus : tl.pane_border)
                         : layout_color(line.color).value_or(focused ? g_pal->focus : g_pal->border);
    dl->AddRect(pos, max, col, radius, 0, line_px(line.width));
}

}  // namespace

// The default header's title: the start name, else the program name for agents and shells, else
// the live terminal title, else the program name, else "shell".
std::string default_pane_title(App::State& s, const std::string& id, const ui::SessionView& v,
                               const ui::Program& prog) {
    std::string title = s.pane_title(id);
    if (v.name.empty() && !prog.agent && !prog.shell)
        if (const auto si = s.by_id.find(id); si != s.by_id.end()) {
            std::string t = si->second->snapshot()->title;
            while (!t.empty() && std::isspace(static_cast<unsigned char>(t.back())))
                t.pop_back();
            if (!t.empty() && (title.empty() || title == prog.name))
                title = t;
        }
    if (title.empty())
        title = "shell";
    return title;
}

// The drag grip: 28x18 in the middle of the header, two rows of three dots; shown only with two or
// more panes, not zoomed, while the header is hovered or the pane is being dragged. Dragging it
// starts a pane move (see handle_pane_drag).
void draw_pane_grip(App::State& s, ImDrawList* dl, const std::string& id, ImVec2 pos, ImVec2 max, float w,
                    float header_h, float cy) {
    const auto* tab = s.ws.active_tab();
    const bool can_drag = tab != nullptr && tab->zoomed.empty() && s.ws.sessions_in(*tab).size() >= 2 &&
                          !s.settings.focus_on;  // Focus shows one pane: nowhere to drop it
    const bool header_hov = ImGui::IsMouseHoveringRect(pos, ImVec2(max.x, pos.y + header_h), false) &&
                            !ui::adapter::pointer_elsewhere();
    if (!can_drag || !(header_hov || s.drag_pane == id))
        return;
    const ImVec2 g(pos.x + w * 0.5f - px(14), cy - px(9));
    ImGui::SetCursorScreenPos(g);
    ImGui::InvisibleButton("##grip", ImVec2(px(28), px(18)));
    const bool gh = ImGui::IsItemHovered() || s.drag_pane == id;
    if (ImGui::IsItemActivated()) {
        s.drag_pane = id;
        s.drag_pane_from = ImGui::GetIO().MousePos;
    }
    if (gh)
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    dl->AddRectFilled(g, ImVec2(g.x + px(28), g.y + px(18)), alpha(g_pal->term_bg, 217), px(4));
    for (int row = 0; row < 2; ++row)
        for (int col = 0; col < 3; ++col)
            dl->AddCircleFilled(ImVec2(g.x + px(9) + static_cast<float>(col) * px(5),
                                       g.y + px(6.5f) + static_cast<float>(row) * px(5)),
                                px(1), gh ? g_pal->text : g_pal->faint);
}

namespace {
// The default pane header (30 px): program icon, title (12 px medium), the status, the folder
// (~ for home, 12 px faint) and, while the header is hovered, split right, split down, zoom and
// close with no tooltips. A press elsewhere on the header focuses the pane.
void draw_default_pane_header(App::State& s, const std::string& id, const ui::SessionView& v, ImVec2 pos,
                              ImVec2 max, float w, float header_h) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const Attention att = s.attention_of(id);
    const float cy = pos.y + header_h * 0.5f;
    // Pressing a button makes it the active item; that must not hide the buttons before the
    // release lands.
    const bool pane_hovered = ImGui::IsMouseHoveringRect(pos, ImVec2(max.x, pos.y + header_h), false) &&
                              ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows |
                                                     ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    float hx = pos.x + px(10);
    const ui::Program prog = program_of(v);
    program_icon(dl, prog, ImVec2(hx, cy - px(7)), px(14), g_pal->dim);
    hx += px(14) + px(8);
    const std::string title = default_pane_title(s, id, v, prog);
    const float tw = text_clipped(dl, s.fonts.ui_medium, fpx(12), ImVec2(hx, cy - fpx(12) * 0.6f),
                                  g_pal->text, title, std::min(px(260), w * 0.4f));
    hx += tw + px(8);

    float rx = max.x - px(8);
    if (pane_hovered) {
        auto hbtn = [&](const char* bid, const char* glyph, const char* cmd) {
            const float b = px(20);  // 14 px icon, 3 px padding
            rx -= b;
            if (icon_button(s, bid, glyph, ImVec2(rx, cy - b * 0.5f), b, fpx(14), nullptr, g_pal->dim)) {
                s.ws.focus(id);
                run_command(s, cmd);
            }
            rx -= px(2);
        };
        const auto* tab = s.ws.active_tab();
        const bool zoomed = tab != nullptr && tab->zoomed == id;
        hbtn("##close", ui::icon::kClose, "pane.close");
        hbtn("##zoom", zoomed ? ui::icon::kUnzoom : ui::icon::kZoom, "pane.zoom");
        hbtn("##sd", ui::icon::kSplitDown, "pane.split:down");
        hbtn("##sr", ui::icon::kSplitRight, "pane.split:right");
        rx -= px(4);
    }
    // Status: spinner / "Needs you" pill / done dot.
    if (v.process_state == "Running" && att != Attention::kNone && att != Attention::kIdle) {
        const float mw = status_mark(s, dl, 0, cy, att, false, true);
        if (rx - mw > hx) {
            status_mark(s, dl, rx - mw, cy, att, false);
            rx -= mw + px(8);
        }
    }
    text_clipped(dl, s.fonts.ui, fpx(12), ImVec2(hx, cy - fpx(12) * 0.6f), g_pal->faint, display_path(v.cwd),
                 rx - hx);
    draw_pane_grip(s, dl, id, pos, max, w, header_h, cy);
    if (ImGui::IsMouseHoveringRect(pos, ImVec2(max.x, pos.y + header_h)) &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsAnyItemHovered() &&
        ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows)) {
        s.ws.focus(id);
        s.views[id].focus_next = true;
    }
}

// The banner above a terminal that cannot be used normally: disconnected, lost, exited, or
// controlled by another window.
struct PaneBanner {
    std::string text;
    ImU32 color = 0;
};

PaneBanner pane_banner(const ui::SessionView& v, bool connected) {
    PaneBanner b{{}, g_pal->working};
    if (!connected) {
        b.text = tr("pane.banner.disconnected");
    } else if (v.lost) {
        b.text = tr("pane.banner.lost");
    } else if (v.process_state == "Exited") {
        b.text = v.exit_code ? trf("pane.banner.exited_code", {std::to_string(*v.exit_code)})
                             : std::string(tr("common.exited"));
        b.color = v.exit_code && *v.exit_code != 0 ? g_pal->needs_you : g_pal->dim;
    } else if (!v.is_controller && v.process_state == "Running") {
        b.text = tr("pane.banner.read_only");
        b.color = g_pal->info;
    }
    return b;
}

// Draws the banner (if any) at `top` with its action button; returns where the body starts.
float draw_pane_banner(App::State& s, ImDrawList* dl, const std::string& id, const ui::SessionView& v,
                       ui::RemoteSession& session, ImVec2 pos, ImVec2 max, float top, bool connected) {
    const PaneBanner banner = pane_banner(v, connected);
    if (banner.text.empty())
        return top;
    const ImU32 bc = banner.color;
    const float fs = ImGui::GetFontSize();
    dl->AddRectFilled(ImVec2(pos.x + px(10), top), ImVec2(max.x - px(10), top + px(30)), alpha(bc, 34),
                      px(7));
    dl->AddText(s.fonts.ui, fs, ImVec2(pos.x + px(20), top + (px(30) - fs) * 0.5f), bc, banner.text.c_str());
    const float bx = max.x - px(20);
    auto button = [&](const char* label) {
        const float bw = ImGui::CalcTextSize(label, nullptr, true).x + px(16);
        ImGui::SetCursorScreenPos(ImVec2(bx - bw, top + px(3)));
        return ImGui::Button(label, ImVec2(bw, px(24)));
    };
    if (connected && (v.lost || v.process_state == "Exited")) {
        if (button(trl("common.restart_here"))) {
            s.ws.focus(id);
            run_command(s, "session.restart");
        }
    } else if (connected && !v.lost && !v.is_controller) {
        if (button(trl("common.take_control")))
            session.take_control();
    }
    return top + px(36);
}

// The pane's right-click menu: Split right, Split down, Zoom, Rename, where right-clicks go,
// "Send back to <parent>" for a sub-agent, Close pane. Returns true when a row ran.
bool pane_menu_rows(App::State& s, const std::string& id, const std::string& parent) {
    menu_keys();
    auto pick = [&](const char* glyph, const char* label, const char* cmd) {
        if (!menu_row(s, glyph, label, cmd != nullptr ? s.keymap.chord_for(cmd) : std::string()))
            return false;
        s.ws.focus(id);
        return true;
    };
    if (pick(ui::icon::kSplitRight, trl("cmd.pane.split.right"), "pane.split:right")) {
        run_command(s, "pane.split:right");
        return true;
    }
    if (pick(ui::icon::kSplitDown, trl("cmd.pane.split.down"), "pane.split:down")) {
        run_command(s, "pane.split:down");
        return true;
    }
    if (pick(ui::icon::kSquare, trl("common.zoom"), "pane.zoom")) {
        run_command(s, "pane.zoom");
        return true;
    }
    if (pick(ui::icon::kEdit, trl("common.rename"), "pane.rename")) {
        run_command(s, "pane.rename");
        return true;
    }
    const bool to_program = s.ws.right_click_program.contains(id);
    if (pick(ui::icon::kTerminal, to_program ? trl("common.use_agentdesk_right_click_menu") : trl("common.send_right_clicks_to_pane"),
             nullptr)) {
        run_command(s, to_program ? "terminal.right_click:menu" : "terminal.right_click:program");
        return true;
    }
    if (!parent.empty() && s.views_by_id.count(parent)) {
        const std::string label = trf("common.send_back_to_n", {s.pane_title(parent)}) + "###pane.menu.send_back";
        if (pick(ui::icon::kTerminal, label.c_str(), nullptr)) {
            run_command(s, "pane.park");
            return true;
        }
    }
    menu_separator();
    if (pick(ui::icon::kClose, trl("common.close_pane"), "pane.close")) {
        run_command(s, "pane.close");
        return true;
    }
    return false;
}

// What a pane's frame, header and padding leave of its rectangle, for the size new terminals start
// with. The banner is not counted: a new terminal has none.
void note_chrome(App::State& s, ui::Rect pane, float body_w, float body_h) {
    s.pane_metrics.chrome_w = pane.w - body_w;
    s.pane_metrics.chrome_h = pane.h - body_h;
}

// A pane from under its header to its frame: the terminal with its padding.
struct PaneArea {
    ImVec2 min, max;
    float radius = 0.0f;  // of the bottom corners
};

// Another window decides this terminal's size and its grid is smaller than the pane: a line where
// the grid ends and stripes over the rest, so the empty part does not look like terminal.
void draw_unused(App::State& s, ImDrawList* dl, const PaneArea& area, const ui::RemoteSession& session,
                 ImVec2 body_min, ImVec2 body_size) {
    const auto snap = session.snapshot();
    if (!snap)
        return;
    // Inside the frame's line and clear of its rounded corners.
    const float in = std::max(1.0f, area.radius * 0.3f);
    const ImVec2 amin(area.min.x + in, area.min.y);
    const ImVec2 amax(area.max.x - in, area.max.y - in);
    const ui::CellSize cell = ui::cell_size(s.fonts, s.settings.cell_width, s.settings.line_height);
    const ui::UnusedArea u = ui::unused_area({amin.x, amin.y, amax.x - amin.x, amax.y - amin.y},
                                             {body_min.x, body_min.y, body_size.x, body_size.y},
                                             {snap->rows, snap->cols}, cell.w, cell.h);
    const ImU32 col = alpha(g_pal->border, 107);  // 42 %
    const auto strip = [&](const ui::Rect& r) {
        stripes(dl, ImVec2(r.x, r.y), ImVec2(r.x + r.w, r.y + r.h), amin, px(10), std::max(1.0f, px(0.75f)),
                col);
    };
    const float line = std::max(1.0f, std::round(px(1)));
    if (u.right) {
        strip(*u.right);
        dl->AddRectFilled(ImVec2(u.right->x, u.right->y), ImVec2(u.right->x + line, u.right->y + u.right->h),
                          g_pal->border);
    }
    if (u.below) {
        strip(*u.below);
        const float end = u.right ? u.right->x + line : u.below->x + u.below->w;
        dl->AddRectFilled(ImVec2(u.below->x, u.below->y), ImVec2(end, u.below->y + line), g_pal->border);
    }
}

// The terminal itself, in a child window. Settings and theme are handed to the view each frame;
// commands it asks for run with this pane focused. `veil`: how much the pane fades (0 to 1).
void draw_pane_body(App::State& s, const std::string& id, const ui::SessionView& v,
                    ui::RemoteSession& session, ImVec2 body_min, ImVec2 body_size, const PaneArea& area,
                    float veil) {
    auto& vs = s.views[id];
    ImGui::SetCursorScreenPos(body_min);
    ImGui::BeginChild(
        "##body", body_size, ImGuiChildFlags_None,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNav);
    vs.view.keymap = &s.keymap;
    vs.view.images = s.terminal_images.get();
    vs.view.copy_on_select = s.settings.copy_on_select;
    vs.view.scroll_speed = s.settings.scroll_speed;
    vs.view.line_height = s.settings.line_height;
    vs.view.right_click_to_program = s.ws.right_click_program.contains(id);
    vs.view.menu_rows = [&s, id, parent = v.parent] { return pane_menu_rows(s, id, parent); };
    vs.view.parent_name =
        !v.parent.empty() && s.views_by_id.count(v.parent) ? s.pane_title(v.parent) : std::string();
    vs.view.cell_width = s.settings.cell_width;
    vs.view.theme.default_bg = g_pal->term_bg;
    // Every layout paints term_bg under the body already; a translucent one must not get a second coat.
    vs.view.theme.fill_background = !window_see_through(s) && !style_paints_terminals(s);
    vs.view.theme.default_fg = g_pal->term_fg;
    vs.view.theme.cursor = g_pal->cursor;
    vs.view.theme.selection = g_pal->selection;
    vs.view.theme.ansi = g_pal->ansi;
    vs.view.theme.scrollbar = alpha(g_pal->dim, 120);
    style_terminal_theme(s, vs.view.theme);
    // A style holding the keyboard (a menu, a mode) keeps the focus request for later.
    const bool hold = style_holds_keyboard(s);
    const bool active = vs.view.draw("grid", session, s.fonts, vs.focus_next && !hold);
    if (!hold)
        vs.focus_next = false;
    if (active && s.ws.focused_session() != id)
        s.ws.focus(id);
    for (const auto& cmd : vs.view.take_commands()) {
        s.ws.focus(id);
        run_command(s, cmd);
    }
    style_terminal_overlay(s, body_min, body_size);
    // In the terminal's own window, over what it drew, and out into the padding around it.
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(area.min, area.max, false);
    if (!v.is_controller && !v.lost && v.process_state == "Running" && s.host->connected())
        draw_unused(s, dl, area, session, body_min, body_size);
    // The background colour without its alpha: a see-through terminal fades as well. It is only
    // drawn, so clicks go to the terminal under it.
    if (veil > 0.0f)
        dl->AddRectFilled(area.min, area.max, alpha(g_pal->term_bg, static_cast<int>(veil * 255.0f + 0.5f)),
                          area.radius, ImDrawFlags_RoundCornersBottom);
    dl->PopClipRect();
    ImGui::EndChild();
}

// Padding around the terminal, both sides together: default 14 px sides, 2 px top, 12 px bottom;
// Terminals 10 px sides and 6 px top and bottom.
ImVec2 body_inset(bool terminals) {
    return terminals ? ImVec2(px(20), px(12)) : ImVec2(px(28), px(2) + px(12));
}

void draw_pane(App::State& s, const std::string& id, ui::Rect r, bool connected,
               const ui::styles::PaneLook& look) {
    const auto vit = s.views_by_id.find(id);
    const auto sit = s.by_id.find(id);
    if (vit == s.views_by_id.end() || sit == s.by_id.end())
        return;
    const auto& v = vit->second;
    s.views[id];  // make sure the pane has its view state
    s.drawn_sessions.insert(id);
    const bool focused = s.ws.focused_session() == id;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 pos(r.x, r.y);
    const ImVec2 max(r.x + r.w, r.y + r.h);
    const PaneStyle style = pane_style(s);
    const bool lone = lone_pane(s);
    const bool lit = focused && (look.focus_lone || !lone);
    const float veil = focused || lone ? 0.0f : look.veil;
    if (style == PaneStyle::kStyled) {
        // The style draws its frame and header and says where the body goes; the banner and the
        // terminal are the same in every style.
        ImGui::PushID(id.c_str());
        const StyledPane sp = draw_styled_pane(s, id, v, pos, max, look, lit, connected);
        if (const auto chrome = style_pane_chrome(s, look))
            note_chrome(s, r, r.w - chrome->x, r.h - chrome->y);
        else
            note_chrome(s, r, sp.body_max.x - sp.body_min.x, sp.body_max.y - sp.body_min.y);
        const float top = draw_pane_banner(s, dl, id, v, *sit->second, pos, max, sp.body_min.y, connected);
        const ImVec2 area_min(sp.body_min.x, top);
        ImVec2 body_min = area_min;
        ImVec2 body_size(sp.body_max.x - sp.body_min.x, sp.body_max.y - top);
        if (const auto grid = style_terminal_grid(s, id, area_min, sp.body_max)) {
            body_min = ImVec2(grid->x, grid->y);
            body_size = ImVec2(grid->w, grid->h);
        }
        if (body_size.x > px(20) && body_size.y > px(10))
            draw_pane_body(s, id, v, *sit->second, body_min, body_size, {area_min, sp.body_max}, veil);
        ImGui::PopID();
        return;
    }
    const bool tm = style == PaneStyle::kTerminals;
    draw_pane_frame(dl, pos, max, style, look, lit);
    if (look.corners) {
        const lay::Line& line = lit ? look.focus : look.border;
        s.styles.pane_edges.push_back(
            {r, look.corners, layout_color(line.color).value_or(g_pal->border), line_px(line.width)});
    }

    const float header_h = px(look.header);
    ImGui::PushID(id.c_str());
    if (tm)
        draw_terminals_pane_header(s, id, v, pos, r.w, header_h, focused);
    else
        draw_default_pane_header(s, id, v, pos, max, r.w, header_h);

    const float top = draw_pane_banner(s, dl, id, v, *sit->second, pos, max, pos.y + header_h, connected);

    const ImVec2 inset = body_inset(tm);
    const ImVec2 body_min(pos.x + px(tm ? 10.0f : 14.0f), top + px(tm ? 6.0f : 2.0f));
    const ImVec2 body_size(r.w - inset.x, max.y - top - inset.y);
    note_chrome(s, r, body_size.x, r.h - header_h - inset.y);
    // Up to the frame's line, which stays as it is.
    const float edge = line_px((lit ? look.focus : look.border).width);
    const PaneArea around{ImVec2(pos.x + edge, top), ImVec2(max.x - edge, max.y - edge),
                          std::max(0.0f, px(look.radius) - edge)};
    if (body_size.x > px(20) && body_size.y > px(10))
        draw_pane_body(s, id, v, *sit->second, body_min, body_size, around, veil);
    ImGui::PopID();
}

// Focus mode's one pane: the terminal fills the area on its own background (12 px sides, 8 px top,
// 6 px bottom). The default header fades in over the terminal's top 30 px once the pointer has
// rested there (ui::focus::HeaderReveal), so the terminal never changes size for it.
void draw_focus_pane(App::State& s, const std::string& id, ui::Rect r, bool connected) {
    const auto vit = s.views_by_id.find(id);
    const auto sit = s.by_id.find(id);
    if (vit == s.views_by_id.end() || sit == s.by_id.end())
        return;
    const auto& v = vit->second;
    s.views[id];
    s.drawn_sessions.insert(id);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 pos(r.x, r.y);
    const ImVec2 max(r.x + r.w, r.y + r.h);
    dl->AddRectFilled(pos, max, g_pal->term_bg);
    const float header_h = px(30);
    const bool in_band = ImGui::IsMouseHoveringRect(pos, ImVec2(max.x, pos.y + header_h), false) &&
                         ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows |
                                                ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    // A drag that started in the terminal (selecting text) does not bring the header up.
    const bool band =
        in_band && (s.focus_mode.header.alpha() > 0.0f || !ImGui::IsMouseDown(ImGuiMouseButton_Left));
    const double now_ms = std::chrono::duration<double, std::milli>(Clock::now().time_since_epoch()).count();
    const float a = s.focus_mode.header.update(band, now_ms);
    ImGui::PushID(id.c_str());
    const float top = draw_pane_banner(s, dl, id, v, *sit->second, pos, max, pos.y + px(8), connected);
    const ImVec2 body_min(pos.x + px(12), top);
    const ImVec2 body_size(r.w - px(24), max.y - top - px(6));
    note_chrome(s, r, body_size.x, r.h - px(8) - px(6));
    if (body_size.x > px(20) && body_size.y > px(10))
        draw_pane_body(s, id, v, *sit->second, body_min, body_size, {ImVec2(pos.x, top), max, 0.0f}, 0.0f);
    if (a > 0.0f) {
        // Its own child window after the body's, so it sits over the terminal and takes the clicks.
        ImGui::SetCursorScreenPos(pos);
        ImGui::BeginChild("##focus-header", ImVec2(r.w, header_h), ImGuiChildFlags_None,
                          ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar |
                              ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNav);
        ImDrawList* hd = ImGui::GetWindowDrawList();
        with_alpha(hd, a, [&] {
            hd->AddRectFilled(pos, ImVec2(max.x, pos.y + header_h), g_pal->sidebar);
            hd->AddLine(ImVec2(pos.x, pos.y + header_h - 1.0f), ImVec2(max.x, pos.y + header_h - 1.0f),
                        g_pal->border);
            draw_default_pane_header(s, id, v, pos, max, r.w, header_h);
        });
        ImGui::EndChild();
    }
    ImGui::PopID();
}

// No tab open: a card that says how to start, with New terminal and Start a program buttons (the
// shared empty state with its small terminal drawing); a spinner while agent-host connects.
void draw_no_tab(App::State& s, ImDrawList* dl, ImVec2 pos, ImVec2 size, bool connected) {
    (void)dl;
    StateCard card;
    card.framed = !style_paints_terminals(s);  // on Sheet the sheet itself is the card
    card.title_size = ui::tokens::kTitle.size + 3.0f;
    if (!connected) {
        card.kind = CardKind::kLoading;
        card.title = tr("common.connecting_to_agent_host");
        card.hint = tr("pane.empty.connecting_hint");
    } else {
        card.art = tok::Art::kTerminal;
        card.title = tr("pane.empty.title");
        card.hint = tr("pane.empty.hint");
        card.buttons.push_back({with_chord(s, tr("common.new_terminal"), "tab.new"), "tab.new", nullptr});
        card.buttons.push_back({with_chord(s, tr("common.start_a_program"), "agent.new"), "agent.new", nullptr});
    }
    draw_state_card(s, pos, size, card);
}

// Pane drag: once the pointer has moved 4 px, the pane under it is the target. Its outer 25 %
// picks the nearest edge (the preview is that half), the middle swaps (the preview is the whole
// pane). Release drops, Esc cancels.
void handle_pane_drag(App::State& s) {
    const ImVec2 m = ImGui::GetIO().MousePos;
    const float dx = m.x - s.drag_pane_from.x, dy = m.y - s.drag_pane_from.y;
    const bool moved = dx * dx + dy * dy >= px(4) * px(4);
    std::string target;
    std::optional<Dir> edge;
    ui::Rect pr{};
    for (const auto& [pid, r] : s.pane_rects) {
        if (pid == s.drag_pane || m.x < r.x || m.x >= r.x + r.w || m.y < r.y || m.y >= r.y + r.h)
            continue;
        target = pid;
        const float fx = (m.x - r.x) / r.w, fy = (m.y - r.y) / r.h;
        const float d = std::min({fx, 1 - fx, fy, 1 - fy});
        pr = r;
        if (d < 0.25f) {
            if (d == fx) {
                edge = Dir::kLeft;
                pr.w *= 0.5f;
            } else if (d == 1 - fx) {
                edge = Dir::kRight;
                pr.x += r.w * 0.5f;
                pr.w *= 0.5f;
            } else if (d == fy) {
                edge = Dir::kUp;
                pr.h *= 0.5f;
            } else {
                edge = Dir::kDown;
                pr.y += r.h * 0.5f;
                pr.h *= 0.5f;
            }
        }
    }
    if (moved && !target.empty()) {
        ImDrawList* fg = ImGui::GetForegroundDrawList(ImGui::GetMainViewport());
        fg->AddRectFilled(ImVec2(pr.x, pr.y), ImVec2(pr.x + pr.w, pr.y + pr.h), alpha(g_pal->focus, 46),
                          px(10));
        fg->AddRect(ImVec2(pr.x, pr.y), ImVec2(pr.x + pr.w, pr.y + pr.h), g_pal->focus, px(10), 0, 2.0f);
    }
    if (moved)
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        s.drag_pane.clear();
    } else if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        if (moved && !target.empty() && s.ws.move_pane(s.drag_pane, target, edge))
            s.focus_view(s.drag_pane);
        s.drag_pane.clear();
    }
}

// Draggable borders between panes; the one being dragged is highlighted.
// `grab`: the least a border's handle measures across, where the panes leave it more room than the
// gap between them.
void draw_dividers(ImDrawList* dl, ui::Tab& tab, const ui::Rect& area, float gap, float grab) {
    int n = 0;
    for (const auto& d : ui::dividers(tab.root, area, gap)) {
        ImGui::PushID(n++);
        ImVec2 at(d.bar.x, d.bar.y);
        ImVec2 handle(std::max(d.bar.w, 2.0f), std::max(d.bar.h, 2.0f));
        float& across = d.vertical ? handle.y : handle.x;
        if (across < grab) {
            (d.vertical ? at.y : at.x) -= std::floor((grab - across) * 0.5f);
            across = grab;
        }
        ImGui::SetCursorScreenPos(at);
        ImGui::InvisibleButton("##div", handle);
        if (ImGui::IsItemHovered() || ImGui::IsItemActive())
            ImGui::SetMouseCursor(d.vertical ? ImGuiMouseCursor_ResizeNS : ImGuiMouseCursor_ResizeEW);
        if (ImGui::IsItemActive()) {
            const ImVec2 m = ImGui::GetIO().MousePos;
            ui::drag_divider(tab.root, d, d.vertical ? m.y - gap * 0.5f : m.x - gap * 0.5f, gap);
            dl->AddRectFilled(ImVec2(d.bar.x, d.bar.y), ImVec2(d.bar.x + d.bar.w, d.bar.y + d.bar.h),
                              alpha(g_pal->focus, 120), px(3));
        }
        ImGui::PopID();
    }
}

}  // namespace

void draw_one_pane(App::State& s, const std::string& id, ui::Rect r, bool connected,
                   const ui::styles::PaneLook& look) {
    draw_pane(s, id, r, connected, look);
}

void draw_panes(App::State& s, ImVec2 pos, ImVec2 size, bool connected, const lay::PaneFrame* frame) {
    s.pane_area = {pos.x, pos.y, size.x, size.y};
    s.pane_metrics.area = s.pane_area;
    const ui::CellSize cell = ui::cell_size(s.fonts, s.settings.cell_width, s.settings.line_height);
    s.pane_metrics.cell_w = cell.w;
    s.pane_metrics.cell_h = cell.h;
    ui::Tab* tab = s.ws.active_tab();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (s.settings.focus_on) {
        // Only the focused pane, at the tab's full size; the tab's own splits and zoom stay as
        // they are for when Focus ends.
        s.pane_rects.clear();
        std::string id = tab != nullptr ? s.ws.focused_session() : std::string();
        if (id.empty() && tab != nullptr) {
            const auto ids = s.ws.sessions_in(*tab);
            id = !tab->zoomed.empty() ? tab->zoomed : ids.empty() ? std::string() : ids.front();
        }
        if (id.empty() && !connected)
            draw_no_tab(s, dl, pos, size, connected);  // "Connecting to agent-host..."
        else if (id.empty())
            draw_focus_empty(s, dl, pos, size, connected);
        else
            draw_focus_pane(s, id, ui::Rect{pos.x, pos.y, size.x, size.y}, connected);
        return;
    }
    const ui::styles::PaneLook look = ui::styles::pane_look(s.layout().style, frame);
    const float gap = px(look.gap);
    s.pane_metrics.gap = gap;
    if (tab == nullptr) {
        // No pane on screen to measure: what the default ones and those of Terminals take.
        const ImVec2 inset = body_inset(pane_style(s) == PaneStyle::kTerminals);
        const ImVec2 chrome = style_pane_chrome(s, look).value_or(ImVec2(inset.x, px(look.header) + inset.y));
        s.pane_metrics.chrome_w = chrome.x;
        s.pane_metrics.chrome_h = chrome.y;
        style_panes_backdrop(s, {pos.x, pos.y, size.x, size.y}, {});
        if (!draw_styled_no_tab(s, dl, pos, size, connected))
            draw_no_tab(s, dl, pos, size, connected);
        return;
    }
    const ui::Rect area{pos.x, pos.y, size.x, size.y};
    if (!tab->zoomed.empty()) {
        style_panes_backdrop(s, area, {area});
        draw_pane(s, tab->zoomed, area, connected, look);
        return;
    }
    s.pane_rects = ui::layout_tree(tab->root, area, gap);
    std::vector<ui::Rect> rects;
    for (const auto& [id, r] : s.pane_rects)
        rects.push_back(r);
    style_panes_backdrop(s, area, rects);
    // Terminals without gaps: each pane reaches one pixel into its right and lower neighbour, so
    // two neighbours share one edge line instead of drawing two; the focused pane's edge goes on
    // top afterwards.
    const bool shared_edges = terminals_gapless(s);
    for (const auto& [id, r] : s.pane_rects) {
        ui::Rect d = r;
        if (shared_edges) {
            if (d.x + d.w < area.x + area.w - 0.5f)
                d.w += 1.0f;
            if (d.y + d.h < area.y + area.h - 0.5f)
                d.h += 1.0f;
        }
        draw_pane(s, id, d, connected, look);
    }
    if (shared_edges && (look.focus_lone || s.pane_rects.size() > 1))
        if (const auto it = s.pane_rects.find(s.ws.focused_session()); it != s.pane_rects.end()) {
            const ui::Rect& r = it->second;
            dl->AddRect(ImVec2(r.x, r.y), ImVec2(r.x + r.w, r.y + r.h), terminals_look().pane_focus,
                        px(look.radius));
        }
    if (!s.drag_pane.empty())
        handle_pane_drag(s);
    draw_dividers(dl, *tab, area, gap, style_paints_terminals(s) ? px(6) : 0.0f);
}

// The folder the side panels follow: the focused pane's live folder, on the machine that pane runs
// on ("" = this computer).
std::string panel_folder(App::State& s, std::string* machine) {
    const auto id = s.ws.focused_session();
    if (const auto it = s.views_by_id.find(id); it != s.views_by_id.end()) {
        if (machine != nullptr)
            *machine = s.machine_of[id];
        return it->second.cwd;
    }
    return {};
}

// Git status letter colours: added green, deleted or unmerged red, anything else yellow.
ImU32 mark_color(char m) {
    return m == 'A' ? g_pal->done : (m == 'D' || m == 'U') ? g_pal->needs_you : g_pal->working;
}

// The side panel's 42 px header: an optional back arrow, the title, and right-aligned faint text.
// `bare`, a part of the sheet instead of a card: 32 px like the pane headers beside it, no line.
void panel_header(App::State& s, ImDrawList* dl, ImVec2 a, float w, const char* title,
                  const std::string& right, bool back, bool* back_clicked, bool bare) {
    const float h = px(bare ? 32.0f : 42.0f);
    const float cy = a.y + h * 0.5f;
    float x = a.x + px(14);
    if (back) {
        ImGui::SetCursorScreenPos(ImVec2(x - px(4), cy - px(11)));
        if (ImGui::InvisibleButton("##back", ImVec2(px(20), px(22))) && back_clicked != nullptr)
            *back_clicked = true;
        draw_icon(s, dl, ui::icon::kArrowLeft, fpx(14), ImVec2(x + px(6), cy),
                  ImGui::IsItemHovered() ? g_pal->text : g_pal->dim);
        x += px(20) + px(4);
    }
    ImFont* font = bare ? s.fonts.ui_medium : s.fonts.ui_bold;
    const float fs = fpx(bare ? 12.5f : 13.0f);
    const ImVec2 t = font->CalcTextSizeA(fs, FLT_MAX, 0, title);
    dl->AddText(font, fs, ImVec2(x, cy - t.y * 0.5f), g_pal->text, title);
    x += t.x + px(8);
    if (!right.empty()) {
        const float rs = fpx(bare ? 12.5f : 12.0f);
        const float rw =
            std::min(s.fonts.ui->CalcTextSizeA(rs, FLT_MAX, 0, right.c_str()).x, a.x + w - px(14) - x);
        text_clipped(dl, s.fonts.ui, rs, ImVec2(a.x + w - px(14) - rw, cy - rs * 0.6f), g_pal->faint, right,
                     rw);
    }
    if (!bare)
        dl->AddLine(ImVec2(a.x, a.y + h), ImVec2(a.x + w, a.y + h), g_pal->border);
}
}  // namespace detail

}  // namespace agentdesk::desktop
