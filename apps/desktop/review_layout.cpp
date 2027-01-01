// The Review layout: the agent's terminal on the left and, on the right, the uncommitted changes
// of the folder it works in (list, diff, commit), following the focused agent.
#include "agentdesk/ui/review.hpp"
#include "agentdesk/ui/utf8.hpp"
#include "overlay_kit.hpp"
#include "style_layouts.hpp"

namespace agentdesk::desktop {
namespace detail {

namespace {
namespace rv = ui::review;

constexpr const char* kChevronLeft = "\xEE\xAA\xB5";  // U+EAB5 codicon chevron-left

bool review_shows(const App::State& s) {
    return s.layout().style == "review";
}

// The session Review follows: the focused pane when it is an agent; when the focus is on a plain
// shell, the last agent (review_follow "agent") or the shell itself ("focused"). With no agent seen
// yet, the shell is shown too, so a folder's changes are there without one. An agent's turn
// ending (Working to anything else) reads its changes again at once.
void update_target(App::State& s) {
    const std::string focused = s.ws.focused_session();
    const auto fv = s.views_by_id.find(focused);
    std::string next = s.review.target;
    if (s.settings.review_follow == "focused" || (fv != s.views_by_id.end() && is_agent(fv->second)))
        next = focused;
    else if (next.empty() || !s.views_by_id.contains(next))
        next = focused;
    const auto tv = s.views_by_id.find(next);
    const std::string state = tv != s.views_by_id.end() ? tv->second.agent_state : std::string();
    if (next != s.review.target) {
        s.review.target = next;
        s.review.committed.clear();
    } else if (s.review.target_state == "Working" && state != "Working" && !state.empty()) {
        s.panels->refresh_changes();
        if (tv != s.views_by_id.end())
            s.git.invalidate(tv->second.cwd);
    }
    s.review.target_state = state;
}

// The target's live folder and machine ("" = this computer); "" without a target.
std::string target_folder(App::State& s, std::string* machine) {
    const auto it = s.views_by_id.find(s.review.target);
    if (it == s.views_by_id.end())
        return {};
    if (machine != nullptr)
        *machine = s.machine_of.count(s.review.target) ? s.machine_of[s.review.target] : std::string();
    return it->second.cwd;
}

// Running agents (other than none) whose checkout is the target's: they all show in one list.
int agents_in_repo(App::State& s, const std::string& top, const std::string& machine) {
    if (top.empty())
        return 0;
    int n = 0;
    for (const auto& [id, v] : s.views_by_id) {
        if (!live_agent(s, id, v))
            continue;
        const std::string m = s.machine_of.count(id) ? s.machine_of[id] : std::string();
        if (m != machine)
            continue;
        const GitInfo g = s.git.get(v.cwd, m);
        if (g.repo && _stricmp(g.top.c_str(), top.c_str()) == 0)
            ++n;
    }
    return n;
}

std::string with_chord(const std::string& label, const std::string& chord) {
    return chord.empty() ? label : label + "  " + chord;
}

// A small pill (22 high, rounded 11) in `col` on its 15 % tint; returns its width.
float pill(App::State& s, ImDrawList* dl, float x, float cy, const std::string& text, ImU32 col,
           bool measure) {
    const ImVec2 t = s.fonts.ui_medium->CalcTextSizeA(fpx(11.5f), FLT_MAX, 0, text.c_str());
    const float w = t.x + px(16);
    if (!measure) {
        dl->AddRectFilled(ImVec2(x, cy - px(11)), ImVec2(x + w, cy + px(11)), alpha(col, 0x26), px(11));
        dl->AddText(s.fonts.ui_medium, fpx(11.5f), ImVec2(x + px(8), cy - t.y * 0.5f), col, text.c_str());
    }
    return w;
}

// ---------------------------------------------------------------- review-head (42 px)
// < > (previous / next agent), the target's icon, name, "space · task" and state; at the right
// the checkout's branch, Refresh, a warning when other agents share the checkout, and the window
// buttons when they are the Windows kind (the tab bar on the left leaves them out here).
void draw_head_contents(App::State& s, ImVec2 pos, float w, float h) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), g_pal->sidebar);
    dl->AddLine(ImVec2(pos.x, pos.y + h - 1), ImVec2(pos.x + w, pos.y + h - 1), g_pal->border);
    const float cy = pos.y + h * 0.5f;
    float right = pos.x + w - px(10);
    if (windows_window_buttons(s)) {
        draw_window_buttons(s, right + px(10) - px(6), pos.y, h);
        right -= px(26) * 3 + px(4) + px(12);
    }
    float x = clear_of_traffic_lights(s, pos.x + px(10), pos.y, pos.y + h, px(12));
    const float bs = px(24);
    if (icon_button(s, "##rv-prev", kChevronLeft, ImVec2(x, cy - bs * 0.5f), bs, fpx(14),
                    with_chord(tr("cmd.agent.prev"), s.keymap.chord_for("agent.prev")).c_str(), g_pal->dim))
        run_command(s, "agent.prev");
    x += bs + px(2);
    if (icon_button(s, "##rv-next", ui::icon::kChevronRight, ImVec2(x, cy - bs * 0.5f), bs, fpx(14),
                    with_chord(tr("cmd.agent.next"), s.keymap.chord_for("agent.next")).c_str(), g_pal->dim))
        run_command(s, "agent.next");
    x += bs + px(10);

    std::string machine;
    const std::string cwd = target_folder(s, &machine);
    const auto it = s.views_by_id.find(s.review.target);
    // Right side, right to left: branch, refresh, shared-checkout warning.
    const GitInfo g = cwd.empty() ? GitInfo{} : s.git.get(cwd, machine);
    if (g.repo && !g.branch.empty()) {
        std::string b = g.branch;
        if (g.ahead > 0)
            b += " \xE2\x86\x91" + std::to_string(g.ahead);
        if (g.behind > 0)
            b += " \xE2\x86\x93" + std::to_string(g.behind);
        const float bw = std::min(s.fonts.ui->CalcTextSizeA(fpx(12), FLT_MAX, 0, b.c_str()).x, px(180));
        const float bx = right - bw;
        text_clipped(dl, s.fonts.ui, fpx(12), ImVec2(bx, cy - fpx(12) * 0.6f), g_pal->faint, b, bw);
        draw_icon(s, dl, ui::icon::kBranch, fpx(13), ImVec2(bx - px(10), cy), g_pal->faint);
        right = bx - px(22);
    }
    bool loading = false;
    {
        std::lock_guard lock(s.panels->mutex);
        loading = s.panels->changes_loading || s.panels->committing;
    }
    if (!cwd.empty()) {
        const ImVec2 rp(right - bs, cy - bs * 0.5f);
        if (loading) {
            tok::draw_turning(dl, ImVec2(rp.x + bs * 0.5f, cy), px(5.5f), g_pal->dim, px(1.6f));
        } else if (icon_button(s, "##rv-refresh", ui::icon::kRefresh, rp, bs, fpx(14),
                               with_chord(tr("review.refresh"), s.keymap.chord_for("review.refresh")).c_str(),
                               g_pal->dim)) {
            run_command(s, "review.refresh");
        }
        right = rp.x - px(8);
    }
    if (const int n = agents_in_repo(s, g.top, machine); n >= 2) {
        const std::string t = trnf("review.agents_in_repo", n);
        const float pw = pill(s, dl, 0, cy, t, g_pal->working, true);
        if (right - pw > x + px(120)) {
            pill(s, dl, right - pw, cy, t, g_pal->working, false);
            if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) &&
                ImGui::IsMouseHoveringRect(ImVec2(right - pw, cy - px(11)), ImVec2(right, cy + px(11))))
                ImGui::SetTooltip("%s", tr("review.shared_checkout.tip"));
            right -= pw + px(8);
        }
    }
    // Left: who.
    if (it == s.views_by_id.end()) {
        dl->AddText(s.fonts.ui, fpx(13), ImVec2(x, cy - fpx(13) * 0.6f), g_pal->dim, tr("review.no_agent"));
        return;
    }
    const auto& v = it->second;
    program_icon(dl, program_of(v), ImVec2(x, cy - px(7)), px(14), g_pal->text);
    x += px(14) + px(8);
    const Attention att = s.attention_of(s.review.target);
    const float mark_w = status_mark(s, dl, 0, cy, att, false, true);
    const float room = right - x - (mark_w > 0 ? mark_w + px(10) : 0.0f);
    const std::string name = s.title_of(v);
    const float nw =
        text_clipped(dl, s.fonts.ui_bold, fpx(13), ImVec2(x, cy - fpx(13) * 0.6f), g_pal->text, name, room);
    float tx = x + nw;
    std::string detail;
    if (const auto loc = s.ws.find(s.review.target); loc.space >= 0)
        detail = s.ws.space_title(loc.space, s.session_cwds());
    if (const std::string task = agent_detail(s, s.review.target, v); !task.empty() && task != name)
        detail += (detail.empty() ? "" : " \xC2\xB7 ") + task;
    if (!detail.empty() && room - nw > px(40)) {
        tx += px(8);
        tx += text_clipped(dl, s.fonts.ui, fpx(12), ImVec2(tx, cy - fpx(12) * 0.6f), g_pal->dim, detail,
                           room - nw - px(8));
    }
    if (mark_w > 0)
        status_mark(s, dl, tx + px(10), cy, att, false);
}

// Empty parts of the head move the window (after its buttons, so they keep their clicks).
void draw_head(App::State& s, ImVec2 pos, float w, float h) {
    update_target(s);
    draw_head_contents(s, pos, w, h);
    window_drag_area(s, pos, ImVec2(pos.x + w, pos.y + h));
}

// ---------------------------------------------------------------- the list of changed files
// "CHANGES n" and, on the right, the totals or why there are none.
void draw_change_head(App::State& s, ImDrawList* dl, const SidePanels& p, ImVec2 at, float w, float h,
                      bool unreachable) {
    const float cy = at.y + h * 0.5f;
    const std::string title =
        p.changes.empty()
            ? std::string(tr("review.changes"))
            : trf("review.changes.count", {std::to_string(p.changes.size()) + (p.changes_more ? "+" : "")});
    // Letter-spaced 0.5 px, the small-caps look of the section titles. Steps by whole UTF-8
    // characters, so a translated title is not cut inside one.
    float tx = at.x + px(14);
    for (std::size_t i = 0; i < title.size();) {
        const std::string one(ui::next_char(title, i));
        dl->AddText(s.fonts.ui_bold, fpx(11.5f), ImVec2(tx, cy - fpx(11.5f) * 0.6f), g_pal->dim, one.c_str());
        tx += s.fonts.ui_bold->CalcTextSizeA(fpx(11.5f), FLT_MAX, 0, one.c_str()).x + px(0.5f);
    }
    if (unreachable) {
        const char* u = tr("common.machine_unreachable");
        const float uw = s.fonts.ui->CalcTextSizeA(fpx(11.5f), FLT_MAX, 0, u).x;
        dl->AddText(s.fonts.ui, fpx(11.5f), ImVec2(at.x + w - px(14) - uw, cy - fpx(11.5f) * 0.6f),
                    g_pal->needs_you, u);
    } else if (!p.changes.empty()) {
        int adds = 0, dels = 0;
        for (const auto& c : p.changes) {
            adds += c.add;
            dels += c.del;
        }
        float rx = at.x + w - px(14);
        const std::string del = "\xE2\x88\x92" + std::to_string(dels);
        const std::string add = "+" + std::to_string(adds);
        rx -= s.fonts.ui_medium->CalcTextSizeA(fpx(11.5f), FLT_MAX, 0, del.c_str()).x;
        dl->AddText(s.fonts.ui_medium, fpx(11.5f), ImVec2(rx, cy - fpx(11.5f) * 0.6f), g_pal->needs_you,
                    del.c_str());
        rx -= px(8) + s.fonts.ui_medium->CalcTextSizeA(fpx(11.5f), FLT_MAX, 0, add.c_str()).x;
        dl->AddText(s.fonts.ui_medium, fpx(11.5f), ImVec2(rx, cy - fpx(11.5f) * 0.6f), g_pal->done,
                    add.c_str());
    }
}

// One file from `a` to `b`: its letter, its folder (dim) and name, its counts.
void draw_change_row(App::State& s, ImDrawList* d, const SidePanels::Change& c, ImVec2 a, ImVec2 b, bool sel,
                     bool hov) {
    if (sel) {
        d->AddRectFilled(a, b, tok::selected(g_pal->bg));
        d->AddRectFilled(a, ImVec2(a.x + px(2), b.y), g_pal->focus);
    } else if (hov) {
        d->AddRectFilled(a, b, g_pal->hover);
    }
    const float ry = (a.y + b.y) * 0.5f;
    const char letter[2] = {c.untracked ? '?' : c.letter, 0};
    d->AddText(s.fonts.ui_bold, fpx(12), ImVec2(a.x + px(14), ry - fpx(12) * 0.6f),
               c.untracked ? g_pal->dim : mark_color(c.letter), letter);
    // Right: counts, or "binary" / "untracked".
    float rx = b.x - px(14);
    auto right_text = [&](const std::string& t, ImU32 col) {
        if (t.empty())
            return;
        rx -= s.fonts.ui->CalcTextSizeA(fpx(11.5f), FLT_MAX, 0, t.c_str()).x;
        d->AddText(s.fonts.ui, fpx(11.5f), ImVec2(rx, ry - fpx(11.5f) * 0.6f), col, t.c_str());
        rx -= px(8);
    };
    if (c.binary) {
        right_text(tr("review.binary"), g_pal->faint);
    } else if (c.untracked) {
        right_text(tr("review.untracked"), g_pal->faint);
    } else {
        right_text(c.del > 0 ? "\xE2\x88\x92" + std::to_string(c.del) : std::string(), g_pal->needs_you);
        right_text(c.add > 0 ? "+" + std::to_string(c.add) : std::string(), g_pal->done);
    }
    // Path: shortened in the middle (the root folder and the file name stay); the folder part dim.
    const float px0 = a.x + px(14) + px(18);
    const float room = std::max(0.0f, rx - px0 - px(4));
    ImFont* font = s.fonts.ui;
    const float fs = fpx(12.5f);
    const std::string shown = rv::middle_ellipsis(c.path, room, [&](std::string_view t) {
        return font->CalcTextSizeA(fs, FLT_MAX, 0, t.data(), t.data() + t.size()).x;
    });
    const auto slash = shown.find_last_of('/');
    const std::string dir = slash == std::string::npos ? std::string() : shown.substr(0, slash + 1);
    const std::string file = slash == std::string::npos ? shown : shown.substr(slash + 1);
    float x = px0;
    if (!dir.empty()) {
        d->AddText(s.fonts.ui, fs, ImVec2(x, ry - fs * 0.6f), g_pal->dim, dir.c_str());
        x += s.fonts.ui->CalcTextSizeA(fs, FLT_MAX, 0, dir.c_str()).x;
    }
    d->AddText(s.fonts.ui, fs, ImVec2(x, ry - fs * 0.6f), g_pal->text, file.c_str());
}

// A header (30) and a row of 26 for each file. Returns the path of the one clicked.
std::string draw_change_list(App::State& s, const SidePanels& p, ImVec2 at, ImVec2 size, bool unreachable) {
    std::string picked;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float hh = px(30);
    draw_change_head(s, dl, p, at, size.x, hh, unreachable);
    const ImVec2 body(at.x, at.y + hh);
    const ImVec2 body_size(size.x, std::max(px(10), size.y - hh));
    if (p.changes.empty()) {
        if (!p.changes_error.empty())
            return picked;  // the caller shows the error card
        if (p.repo_top.empty() || p.changes_loading) {
            draw_skeleton_rows(dl, ImVec2(body.x + px(14), body.y + px(13)), body_size.x - px(28),
                               {0.70f, 0.50f, 0.60f, 0.45f}, px(26), px(8));
            return picked;
        }
        dl->AddText(s.fonts.ui, fpx(12.5f), ImVec2(body.x + px(14), body.y + px(6)), g_pal->faint,
                    tr("common.no_uncommitted_changes"));
        return picked;
    }
    ImGui::SetCursorScreenPos(body);
    ImGui::BeginChild("##rv-list", body_size, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    ImDrawList* d = ImGui::GetWindowDrawList();
    const float rh = px(26);
    const float rw = ImGui::GetContentRegionAvail().x;
    const bool scroll_to_open = p.open_diff != s.review.shown_diff;
    for (const auto& c : p.changes) {
        const ImVec2 a = ImGui::GetCursorScreenPos();
        ImGui::PushID(c.path.c_str());
        const bool clicked = ImGui::InvisibleButton("##row", ImVec2(rw, rh));
        const bool hov = ImGui::IsItemHovered();
        ImGui::PopID();
        const bool sel = c.path == p.open_diff;
        if (sel && scroll_to_open)
            ImGui::SetScrollHereY(0.5f);
        if (clicked)
            picked = c.path;
        draw_change_row(s, d, c, a, ImVec2(a.x + rw, a.y + rh), sel, hov);
        if (hov)
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
    if (p.changes_more) {
        const ImVec2 a = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(rw, rh));
        d->AddText(s.fonts.ui, fpx(12), ImVec2(a.x + px(14), a.y + rh * 0.5f - fpx(12) * 0.6f), g_pal->faint,
                   tr("review.more_files"));
    }
    ImGui::EndChild();
    return picked;
}

// ---------------------------------------------------------------- the diff
// Title: the file and < > for the previous / next file, `h` high.
void draw_diff_head(App::State& s, ImDrawList* dl, const SidePanels& p, ImVec2 at, float w, float h) {
    const float cy = at.y + h * 0.5f;
    dl->AddLine(ImVec2(at.x, at.y + h), ImVec2(at.x + w, at.y + h), g_pal->border);
    const float bs = px(22);
    const float bx = at.x + w - px(10) - bs * 2 - px(2);
    if (!p.changes.empty()) {
        if (icon_button(s, "##rv-fprev", kChevronLeft, ImVec2(bx, cy - bs * 0.5f), bs, fpx(13),
                        with_chord(tr("review.prev_file"), style_chord_for(s, "review.prev_file")).c_str(),
                        g_pal->dim))
            run_command(s, "review.prev_file");
        if (icon_button(s, "##rv-fnext", ui::icon::kChevronRight, ImVec2(bx + bs + px(2), cy - bs * 0.5f), bs,
                        fpx(13),
                        with_chord(tr("review.next_file"), style_chord_for(s, "review.next_file")).c_str(),
                        g_pal->dim))
            run_command(s, "review.next_file");
    }
    if (!p.open_diff.empty())
        text_clipped(dl, s.fonts.ui_medium, fpx(12.5f), ImVec2(at.x + px(14), cy - fpx(12.5f) * 0.6f),
                     g_pal->text, p.open_diff, bx - at.x - px(24));
}

// What to say when there are no rows to show; "" says nothing.
std::string no_diff_text(const SidePanels& p) {
    const SidePanels::Change* open = nullptr;
    for (const auto& c : p.changes)
        if (c.path == p.open_diff)
            open = &c;
    if (open != nullptr && open->binary)
        return tr("review.binary_no_preview");
    if (p.diff_message.empty() && !p.changes.empty() && p.open_diff.empty())
        return tr("review.select_file");
    return p.diff_message;
}

// The columns of the rows, from a row's left edge: as wide as the longest number of the diff needs.
struct DiffColumns {
    float num_w = 0;   // the line numbers
    float text_x = 0;  // the text, after the number and the mark
};

// One row from `a` to `b`, its text at `ty`: line number (faint), the +/- mark, the text.
void draw_diff_row(App::State& s, ImDrawList* d, const SidePanels::DiffRow& r, const DiffColumns& cols,
                   ImVec2 a, ImVec2 b, float ty) {
    const float fs = fpx(12);
    if (r.kind == SidePanels::DiffRow::kHunk) {
        d->AddRectFilled(a, b, alpha(g_pal->info, 0x18));
        d->AddText(s.fonts.mono, fs, ImVec2(a.x + px(14), ty), g_pal->dim, r.text.c_str());
        return;
    }
    const char* mark = nullptr;
    ImU32 mark_col = 0;
    if (r.kind == SidePanels::DiffRow::kAdd) {
        d->AddRectFilled(a, b, alpha(g_pal->done, 0x1F));
        mark = "+";
        mark_col = g_pal->done;
    } else if (r.kind == SidePanels::DiffRow::kDel) {
        d->AddRectFilled(a, b, alpha(g_pal->needs_you, 0x1F));
        mark = "\xE2\x88\x92";
        mark_col = g_pal->needs_you;
    }
    if (r.kind != SidePanels::DiffRow::kOther && r.number > 0) {
        const std::string n = std::to_string(r.number);
        const float nw = s.fonts.mono->CalcTextSizeA(fs, FLT_MAX, 0, n.c_str()).x;
        d->AddText(s.fonts.mono, fs, ImVec2(a.x + px(6) + cols.num_w - px(6) - nw, ty), g_pal->faint,
                   n.c_str());
    }
    if (mark != nullptr)
        d->AddText(s.fonts.mono, fs, ImVec2(a.x + px(6) + cols.num_w + px(6), ty), mark_col, mark);
    d->AddText(s.fonts.mono, fs, ImVec2(a.x + cols.text_x, ty),
               r.kind == SidePanels::DiffRow::kOther ? g_pal->dim : g_pal->text, r.text.c_str());
}

// A title (30), then the rows in the terminal font at 12 (17 high); no wrapping, scrolls sideways.
void draw_diff_view(App::State& s, const SidePanels& p, ImVec2 at, ImVec2 size) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float hh = px(30);
    if (p.changes.empty() && !p.repo_top.empty() && !p.changes_loading && p.changes_error.empty()) {
        // Nothing changed: the "all done" drawing and one line, no file title.
        StateCard card;
        card.art = tok::Art::kAllDone;
        card.title = tr("review.nothing.title");
        card.title_size = ui::tokens::kTitle.size;
        card.hint = tr("review.nothing.hint");
        draw_state_card(s, at, size, card);
        return;
    }
    draw_diff_head(s, dl, p, at, size.x, hh);
    const ImVec2 body(at.x, at.y + hh + 1);
    const ImVec2 body_size(size.x, std::max(px(10), size.y - hh - 1));
    // Nothing to show: say why.
    if (p.diff.empty()) {
        const std::string msg = no_diff_text(p);
        if (!msg.empty())
            dl->AddText(s.fonts.ui, fpx(12.5f), ImVec2(body.x + px(14), body.y + px(10)), g_pal->faint,
                        msg.c_str());
        return;
    }
    ImGui::SetCursorScreenPos(body);
    ImGui::BeginChild("##rv-diff", body_size, ImGuiChildFlags_None,
                      ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoBackground);
    ImDrawList* d = ImGui::GetWindowDrawList();
    const float fs = fpx(12);
    const float rh = px(17);
    const float cw = s.fonts.mono->CalcTextSizeA(fs, FLT_MAX, 0, "0").x;
    int max_no = 0;
    int longest = 0;
    for (const auto& r : p.diff) {
        max_no = std::max(max_no, r.number);
        longest = std::max(longest, rv::display_width(r.text));
    }
    DiffColumns cols;
    cols.num_w = std::max(px(44), static_cast<float>(std::to_string(max_no).size()) * cw + px(16));
    cols.text_x = px(6) + cols.num_w + px(6) + cw + px(6);
    const bool truncated = p.diff.size() >= 1500;
    const int rows = static_cast<int>(p.diff.size()) + (truncated ? 1 : 0);
    const float width = std::max(body_size.x, cols.text_x + static_cast<float>(longest + 2) * cw);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
    ImGuiListClipper clip;
    clip.Begin(rows, rh);
    while (clip.Step()) {
        for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
            const ImVec2 a = ImGui::GetCursorScreenPos();
            ImGui::Dummy(ImVec2(width, rh));
            const ImVec2 b(a.x + width, a.y + rh);
            const float ty = a.y + (rh - fs) * 0.5f - px(1);
            if (i >= static_cast<int>(p.diff.size())) {
                d->AddText(s.fonts.ui, fpx(12), ImVec2(a.x + px(14), ty), g_pal->faint,
                           tr("review.diff_truncated"));
                continue;
            }
            draw_diff_row(s, d, p.diff[static_cast<std::size_t>(i)], cols, a, b, ty);
        }
    }
    ImGui::PopStyleVar();
    ImGui::EndChild();
}

// ---------------------------------------------------------------- review-changes
void draw_changes(App::State& s, ImVec2 pos, ImVec2 size) {
    update_target(s);
    auto& p = *s.panels;
    std::string machine;
    const std::string cwd = target_folder(s, &machine);
    if (cwd.empty()) {
        StateCard card;
        card.title = tr("review.empty.title");
        card.title_size = ui::tokens::kTitle.size;
        card.art = tok::Art::kChanges;
        card.hint = tr("review.empty.hint");
        card.buttons = {{tr("common.go_to"), "app.picker"}};
        draw_state_card(s, pos, size, card);
        return;
    }
    p.track_changes(cwd, machine);
    const bool unreachable = !machine.empty() && !s.machine_connected(machine);
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild(
        "##rv-changes", size, ImGuiChildFlags_None,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
    std::string picked;
    {
        std::unique_lock lock(p.mutex);
        if (p.not_repo) {
            lock.unlock();
            StateCard card;
            card.title = tr("common.not_a_git_repository");
            card.title_size = ui::tokens::kTitle.size;
            card.art = tok::Art::kFiles;
            card.hint = display_path(cwd);
            draw_state_card(s, pos, size, card);
            ImGui::EndChild();
            return;
        }
        if (!p.changes_error.empty() && p.changes.empty()) {
            const std::string err = p.changes_error;
            lock.unlock();
            StateCard card;
            card.kind = CardKind::kError;
            card.title = unreachable ? std::string(tr("common.machine_unreachable")) : err;
            card.title_size = 13.0f;
            card.buttons = {{tr("common.retry"), "review.refresh"}};
            draw_state_card(s, pos, size, card);
            ImGui::EndChild();
            return;
        }
        const rv::Split split = rv::review_split(size.x, size.y, g_scale, s.review.list_size);
        auto at = [&](const rv::Rect& r) { return ImVec2(pos.x + r.x, pos.y + r.y); };
        picked = draw_change_list(s, p, at(split.list), ImVec2(split.list.w, split.list.h), unreachable);
        draw_diff_view(s, p, at(split.diff), ImVec2(split.diff.w, split.diff.h));
        s.review.shown_diff = p.open_diff;
        // The splitter: a 1 px line in a 6 px handle the person can drag.
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 ha = at(split.splitter);
        const ImVec2 hb(ha.x + split.splitter.w, ha.y + split.splitter.h);
        ImGui::SetCursorScreenPos(ha);
        ImGui::InvisibleButton("##rv-split",
                               ImVec2(std::max(1.0f, split.splitter.w), std::max(1.0f, split.splitter.h)));
        const bool hot = ImGui::IsItemHovered() || ImGui::IsItemActive();
        if (hot)
            ImGui::SetMouseCursor(split.side_by_side ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS);
        if (ImGui::IsItemActive()) {
            const ImVec2 m = ImGui::GetIO().MousePos;
            s.review.list_size = split.side_by_side ? m.x - pos.x - split.splitter.w * 0.5f
                                                    : m.y - pos.y - split.splitter.h * 0.5f;
        }
        const ImU32 lc = hot ? g_pal->focus : g_pal->border;
        if (split.side_by_side) {
            const float x = ha.x + split.splitter.w * 0.5f;
            dl->AddLine(ImVec2(x, ha.y), ImVec2(x, hb.y), lc);
        } else {
            const float y = ha.y + split.splitter.h * 0.5f;
            dl->AddLine(ImVec2(ha.x, y), ImVec2(hb.x, y), lc);
        }
    }
    ImGui::EndChild();
    if (!picked.empty())
        p.select_change(picked);
}

// ---------------------------------------------------------------- review-commit (88 px)
// The message box and Commit (git add -A, git commit), and under them the outcome of the last
// commit or a warning while the agent is still working.
void draw_commit(App::State& s, ImVec2 pos, ImVec2 size) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddLine(pos, ImVec2(pos.x + size.x, pos.y), g_pal->border);
    auto& p = *s.panels;
    std::string machine;
    const std::string cwd = target_folder(s, &machine);
    const bool unreachable = !machine.empty() && !s.machine_connected(machine);
    const bool working = s.attention_of(s.review.target) == Attention::kWorking;
    std::unique_lock lock(p.mutex);
    const bool usable = !cwd.empty() && !p.not_repo;
    // The commit went through: say so until the folder changes or another starts.
    if (p.committing && !s.review.was_committing) {
        s.review.committing_msg = trimmed(p.commit_msg);
        s.review.committed.clear();
    }
    if (!p.committing && s.review.was_committing && p.commit_note.empty()) {
        std::string first = s.review.committing_msg.substr(0, s.review.committing_msg.find('\n'));
        // Only the message is kept; the sentence is built when drawn, in the language shown then.
        s.review.committed = first;
    }
    s.review.was_committing = p.committing;
    const float pad = px(12);
    const float bh = px(32);
    const char* label = p.committing ? tr("common.committing") : tr("common.commit");
    const float bw = s.fonts.ui_medium->CalcTextSizeA(fpx(13), FLT_MAX, 0, label).x + px(32);
    const ImVec2 in_a(pos.x + pad, pos.y + pad);
    const float in_w = size.x - pad * 2 - bw - px(8);
    ImGui::SetCursorScreenPos(in_a);
    ImGui::SetNextItemWidth(std::max(px(40), in_w));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(px(10), (bh - ImGui::GetFontSize()) * 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, px(6));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, v4(g_pal->card));
    ImGui::BeginDisabled(!usable || unreachable);
    bool commit = ImGui::InputTextWithHint("##rv-commitmsg", tr("common.commit_message"), p.commit_msg,
                                           sizeof p.commit_msg, ImGuiInputTextFlags_EnterReturnsTrue);
    const bool active = ImGui::IsItemActive();
    ImGui::EndDisabled();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
    dl->AddRect(in_a, ImVec2(in_a.x + std::max(px(40), in_w), in_a.y + bh),
                active ? g_pal->focus : g_pal->border, px(6));
    const std::string msg = p.commit_msg;
    const bool can = usable && !unreachable && !msg.empty() &&
                     msg.find_first_not_of(" \n") != std::string::npos && !p.repo_top.empty() &&
                     !p.committing && !p.changes_loading && !p.changes.empty();
    ImGui::SetCursorScreenPos(ImVec2(in_a.x + std::max(px(40), in_w) + px(8), in_a.y));
    ImGui::BeginDisabled(!can);
    if (can) {
        primary_button_style(true);
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, v4(raised_color()));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, v4(raised_color()));
        ImGui::PushStyleColor(ImGuiCol_Text, v4(g_pal->faint));
    }
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, px(6));
    ImGui::PushFont(s.fonts.ui_medium, 13);
    commit |= ImGui::Button((std::string(label) + "###rv-commit").c_str(), ImVec2(bw, bh));
    ImGui::PopFont();
    ImGui::PopStyleVar();
    if (can)
        primary_button_style(false);
    else
        ImGui::PopStyleColor(3);
    ImGui::EndDisabled();
    // The note row, 6 px under the box.
    std::string note;
    ImU32 col = g_pal->dim;
    if (unreachable) {
        note = tr("review.commit_off");
        col = g_pal->needs_you;
    } else if (working && usable && !p.changes.empty()) {
        note = tr("review.still_working");
        col = g_pal->working;
    } else if (!p.commit_note.empty()) {
        note = p.commit_note;
        col = g_pal->needs_you;
    } else if (!s.review.committed.empty()) {
        note = trf("review.committed", {s.review.committed});
        col = g_pal->done;
    }
    if (!note.empty()) {
        // One line (git's messages run to several); the whole text on hover.
        const ImVec2 na(in_a.x + px(2), in_a.y + bh + px(6));
        const auto nl = note.find_first_of("\r\n");
        const std::string line = nl == std::string::npos ? note : note.substr(0, nl) + " \xE2\x80\xA6";
        const float nw = text_clipped(dl, s.fonts.ui, fpx(12), na, col, line, size.x - pad * 2);
        if (line != note && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) &&
            ImGui::IsMouseHoveringRect(na, ImVec2(na.x + nw, na.y + fpx(12) * 1.3f)))
            ImGui::SetTooltip("%s", note.c_str());
    }
    lock.unlock();
    if (commit && can)
        p.commit();
}

}  // namespace

bool draw_review_block(App::State& s, const std::string& mod, ImVec2 pos, ImVec2 size) {
    if (mod == "review-head")
        draw_head(s, pos, size.x, size.y);
    else if (mod == "review-changes")
        draw_changes(s, pos, size);
    else if (mod == "review-commit")
        draw_commit(s, pos, size);
    else
        return false;
    return true;
}

std::optional<std::string> exec_review_command(App::State& s, const std::string& name,
                                               const std::string& arg) {
    if (name == "review.toggle")
        return toggle_layout(s, "review");
    if (name == "review.next_file" || name == "review.prev_file") {
        std::string to;
        {
            std::lock_guard lock(s.panels->mutex);
            std::vector<std::string> paths;
            for (const auto& c : s.panels->changes)
                paths.push_back(c.path);
            to = rv::next_change(paths, s.panels->open_diff, name == "review.next_file" ? 1 : -1);
            if (to == s.panels->open_diff)
                to.clear();  // one file, already open: selecting it again would close it
        }
        if (!to.empty())
            s.panels->select_change(to);
        return std::string();
    }
    if (name == "review.refresh") {
        s.panels->refresh_changes();
        std::string machine;
        if (const std::string cwd = target_folder(s, &machine); !cwd.empty())
            s.git.invalidate(cwd);
        return std::string();
    }
    if (name == "panel" && arg == "changes" && review_shows(s)) {
        s.toast(tr("review.changes_in_review"), "", "", g_pal->info, 3);
        return std::string();
    }
    return std::nullopt;
}

}  // namespace detail
}  // namespace agentdesk::desktop
