// What's new and Send feedback, the confirm prompt, the exit dialog and the close notice.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "float_window.hpp"
#include "overlay_kit.hpp"

namespace agentdesk::desktop {
namespace detail {

namespace {
// The release notes What's new shows (it opens once after an update), as table keys so they
// follow the interface language.
constexpr const char* kWhatsNew[] = {
    "notes.whats_new.git",         "notes.whats_new.review",
    "notes.whats_new.idle",        "notes.whats_new.images",
    "notes.whats_new.sheet",       "notes.whats_new.comes_back",
    "notes.whats_new.windows",     "notes.whats_new.system_alerts",
    "notes.whats_new.updates",     "notes.whats_new.enter",
    "notes.whats_new.environment", "notes.whats_new.panes",
    "notes.whats_new.goto",        "notes.whats_new.paste",
    "notes.whats_new.languages",   "notes.whats_new.1",
    "notes.whats_new.2",           "notes.whats_new.3",
    "notes.whats_new.4",           "notes.whats_new.5",
    "notes.whats_new.6",           "notes.whats_new.7",
};

// What's new: the title, one accent bullet per note, then "Got it". Returns true to close.
bool whats_new_body(App::State& s) {
    const std::string title = trf("notes.whats_new.title", {AGENTDESK_VERSION_STRING});
    bool close = overlay_title(s, title.c_str());
    // As high as the notes, up to most of the window; then they scroll.
    ImGui::SetNextWindowSizeConstraints(
        ImVec2(0, 0),
        ImVec2(FLT_MAX, std::max(px(60), ImGui::GetMainViewport()->WorkSize.y * 0.86f - px(130))));
    ImGui::BeginChild("##notes", ImVec2(0, 0), ImGuiChildFlags_AutoResizeY, ImGuiWindowFlags_NoBackground);
    for (const char* key : kWhatsNew) {
        ImGui::PushStyleColor(ImGuiCol_Text, v4(g_pal->focus));
        ImGui::TextUnformatted("\xE2\x80\xA2");
        ImGui::PopStyleColor();
        ImGui::SameLine();
        ImGui::TextWrapped("%s", tr(key));
        ImGui::Dummy(ImVec2(0, px(2)));
    }
    ImGui::EndChild();
    ImGui::Dummy(ImVec2(0, px(6)));
    const float bw = px(84);
    ImGui::SetCursorPosX(ImGui::GetWindowWidth() - bw - px(18));
    primary_button_style(true);
    close = ImGui::Button(trl("common.got_it"), ImVec2(bw, px(30))) || close;
    primary_button_style(false);
    return close;
}

// The feedback draft as it would be sent: the message, then a line naming the version, the
// Windows build and the layout.
std::string feedback_draft(const App::State& s) {
    const std::string about = std::string("AgentDesk ") + AGENTDESK_VERSION_STRING + ", " + os::os_version() +
                              ", layout " + s.settings.layout;
    return std::string(s.feedback_buf) + "\n\n-- " + about + "\n";
}

// Saves the draft as feedback-<date>-<time>.md in the feedback folder and opens the folder.
void save_feedback(const std::string& draft) {
    const auto dir = data_dir() / L"feedback";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    std::ofstream(dir / ("feedback-" + os::local_file_stamp() + ".md"), std::ios::binary) << draft;
    os::open_path(dir);
}

// The feedback body, scrolling between the title and the footer, 24 px in, 10 px gaps: the
// message field (14 px, 130 px high, rounded 7, bordered, with a placeholder) and the exact
// draft below it (11 px dim on 15 px lines, in a bordered box).
void feedback_fields(App::State& s, const std::string& draft, float x, float y, float w, float h) {
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(24), 0));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(px(10), 0));
    ImGui::BeginChild("##fb-body", ImVec2(w, h), ImGuiChildFlags_AlwaysUseWindowPadding,
                      ImGuiWindowFlags_NoBackground);
    ImDrawList* bd = ImGui::GetWindowDrawList();
    const float bw_full = ImGui::GetContentRegionAvail().x;
    auto label = [&](const char* text) {  // 13 px dim
        const ImVec2 p = ImGui::GetCursorScreenPos();
        bd->AddText(s.fonts.ui, fpx(13), p, g_pal->dim, text);
        ImGui::Dummy(ImVec2(bw_full, line_h(13) + px(10)));
    };
    label(tr("notes.feedback.message_label"));
    {
        if (ImGui::IsWindowAppearing())
            ImGui::SetKeyboardFocusHere();
        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::PushFont(s.fonts.ui, 14);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(px(10), px(10)));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, px(7));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, v4(g_pal->bg));
        ImGui::PushStyleColor(ImGuiCol_Border, v4(g_pal->border));
        ImGui::InputTextMultiline("##fb", s.feedback_buf, std::min<std::size_t>(sizeof s.feedback_buf, 4001),
                                  ImVec2(bw_full, px(130)));
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(3);
        ImGui::PopFont();
        if (s.feedback_buf[0] == '\0')
            bd->AddText(s.fonts.ui, fpx(14), ImVec2(p.x + px(10), p.y + px(10)), g_pal->faint,
                        tr("notes.feedback.placeholder"));
        ImGui::Dummy(ImVec2(0, px(10)));
    }
    label(tr("notes.feedback.draft_label"));
    {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        int lines = 1;
        for (const char ch : draft)
            lines += ch == '\n' ? 1 : 0;
        const float bh = px(10) * 2 + px(15) * static_cast<float>(lines);
        bd->AddRectFilled(p, ImVec2(p.x + bw_full, p.y + bh), g_pal->bg, px(7));
        bd->AddRect(p, ImVec2(p.x + bw_full, p.y + bh), g_pal->border, px(7));
        bd->PushClipRect(p, ImVec2(p.x + bw_full - px(10), p.y + bh), true);
        float ly = p.y + px(10);
        for (std::size_t at = 0; at <= draft.size();) {
            const auto nl = draft.find('\n', at);
            const std::string line = draft.substr(at, nl == std::string::npos ? std::string::npos : nl - at);
            bd->AddText(s.fonts.ui, fpx(11), ImVec2(p.x + px(10), ly + (px(15) - fpx(11)) * 0.5f),
                        g_pal->faint, line.empty() ? " " : line.c_str());
            ly += px(15);
            if (nl == std::string::npos)
                break;
            at = nl + 1;
        }
        bd->PopClipRect();
        ImGui::Dummy(ImVec2(bw_full, bh));
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
}

// Send feedback, 680 x 650 with no padding of its own. AgentDesk has no server: Copy and Save to
// file stand in for Send, and a line under the title says so. Returns true to close.
bool feedback_body(App::State& s) {
    const ImVec2 wp = ImGui::GetWindowPos();
    const float ww = ImGui::GetWindowWidth();
    const float wh = ImGui::GetWindowHeight();
    ImDrawList* d = ImGui::GetWindowDrawList();
    // The title: 24 px in, 18 px above and below, 19 px semibold.
    const float title_h = px(18) + line_h(19) + px(18);
    d->AddText(s.fonts.ui_bold, fpx(19), ImVec2(wp.x + px(24), wp.y + px(18)), g_pal->text,
               tr("cmd.app.feedback"));
    // Then the note, 13 px accent, wrapped, 12 px below.
    const char* kNoServer = tr("notes.feedback.no_server");
    float y = wp.y + title_h;
    for_each_wrapped_line(
        s.fonts.ui, fpx(13), kNoServer, ww - px(48),
        [&](const char* a, const char* b) {
            d->AddText(s.fonts.ui, fpx(13), ImVec2(wp.x + px(24), y), g_pal->focus, a, b);
            y += line_h(13);
        },
        false);
    y += px(12);
    const std::string draft = feedback_draft(s);
    // The footer, 24 px in and 16 px off the bottom, right-aligned 10 px apart: Cancel, Save to
    // file and Copy (the primary). Buttons: 14 x 7 px padding, rounded 7, a border; raised and
    // dim, or accent for an enabled primary.
    const float btn_h = px(7) + line_h(13) + px(7) + 2.0f;
    const float foot_y = wp.y + wh - px(16) - btn_h;
    const float note_h = s.feedback_note.empty() ? 0.0f : px(10) + line_h(13);
    feedback_fields(s, draft, wp.x, y, ww, std::max(px(40), foot_y - px(16) - note_h - y));
    // After Copy or Save: a 13 px accent note over the footer. feedback_note holds which one
    // ("saved" or "copied"), so the note follows a language change.
    if (!s.feedback_note.empty())
        d->AddText(s.fonts.ui, fpx(13), ImVec2(wp.x + px(24), foot_y - px(16) - line_h(13)), g_pal->focus,
                   s.feedback_note == "saved" ? tr("notes.feedback.saved") : tr("notes.feedback.copied"));
    const bool empty = s.feedback_buf[0] == '\0';
    auto width_of = [&](const char* text) {
        return s.fonts.ui->CalcTextSizeA(fpx(13), FLT_MAX, 0, text).x + px(28) + 2.0f;
    };
    auto button = [&](const char* id, const char* text, bool primary, bool disabled, float x) {
        const ImVec2 t = s.fonts.ui->CalcTextSizeA(fpx(13), FLT_MAX, 0, text);
        const ImVec2 a(x, foot_y);
        const ImVec2 sz(t.x + px(28) + 2.0f, btn_h);
        ImGui::SetCursorScreenPos(a);
        const bool hit = ImGui::InvisibleButton(id, sz) && !disabled;
        const bool on = primary && !disabled;
        d->AddRectFilled(a, ImVec2(a.x + sz.x, a.y + sz.y), on ? g_pal->focus : raised_color(), px(7));
        d->AddRect(a, ImVec2(a.x + sz.x, a.y + sz.y), g_pal->border, px(7));
        d->AddText(s.fonts.ui, fpx(13), ImVec2(a.x + px(14) + 1.0f, a.y + (sz.y - t.y) * 0.5f),
                   on ? accent_foreground() : g_pal->dim, text);
        return hit;
    };
    const char* copy = tr("common.copy");
    const char* save = tr("notes.feedback.save_to_file");
    const char* cancel = tr("common.cancel");
    const float copy_x = wp.x + ww - px(24) - width_of(copy);
    const float save_x = copy_x - (px(10) + width_of(save));
    const float cancel_x = save_x - (px(10) + width_of(cancel));
    const bool close = button("##fb-cancel", cancel, false, false, cancel_x);
    if (button("##fb-save", save, false, empty, save_x)) {
        save_feedback(draft);
        s.feedback_note = "saved";
    }
    if (button("##fb-copy", copy, true, empty, copy_x)) {
        ImGui::SetClipboardText(draft.c_str());
        s.feedback_note = "copied";
    }
    return close;
}

}  // namespace

// What's new (560 wide, as high as its notes) and Send feedback (680 x 650): windows beside the
// work, not over it, so what they talk about can be tried while they are open.
void draw_notes(App::State& s) {
    if (s.whats_new_open) {
        begin_float(s, {.key = "whats-new",
                        .size = ImVec2(dialog_size(px(560), 0).x, 0),
                        .padding = ImVec2(px(18), px(18))});
        if (whats_new_body(s) || float_escape(s))
            s.whats_new_open = false;
        end_float(s);
        if (!s.whats_new_open)
            float_closed(s, "whats-new");
    }
    if (s.feedback_open) {
        begin_float(s, {.key = "feedback", .size = dialog_size(px(680), px(650)), .remembered = true});
        if (feedback_body(s) || float_escape(s))
            s.feedback_open = false;
        end_float(s);
        if (!s.feedback_open)
            float_closed(s, "feedback");
    }
}

// A yes/no prompt for a command (confirm_command): 380 wide, the title with a plain "Esc", the
// detail, Cancel and Confirm.
void draw_confirm(App::State& s) {
    if (s.show_confirm) {
        ImGui::OpenPopup("##confirm");
        s.show_confirm = false;
    }
    center_next(px(380), 0.24f);
    push_overlay_style();
    const bool open =
        ImGui::BeginPopupModal("##confirm", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize);
    pop_overlay_style();
    if (!open)
        return;
    bool cancel = overlay_title(s, s.confirm_title.c_str(), EscChip::kPlain);
    if (!s.confirm_detail.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, v4(g_pal->dim));
        ImGui::TextWrapped("%s", s.confirm_detail.c_str());
        ImGui::PopStyleColor();
    }
    ImGui::Dummy(ImVec2(0, px(8)));
    const float bw = px(84);
    ImGui::SetCursorPosX(ImGui::GetWindowWidth() - bw * 2 - px(26));
    ImGui::PushStyleColor(ImGuiCol_Button, v4(raised_color()));
    cancel = ImGui::Button(trl("common.cancel"), ImVec2(bw, px(30))) || cancel ||
             ImGui::IsKeyPressed(ImGuiKey_Escape) || dialog_outside_click();
    ImGui::PopStyleColor();
    ImGui::SameLine();
    primary_button_style(true);
    const bool ok = ImGui::Button(trl("notes.confirm.confirm"), ImVec2(bw, px(30))) ||
                    ImGui::IsKeyPressed(ImGuiKey_Enter, false);
    primary_button_style(false);
    if (cancel)
        ImGui::CloseCurrentPopup();
    if (ok) {
        ImGui::CloseCurrentPopup();
        run_command(s, s.confirm_command);
    }
    ImGui::EndPopup();
}

namespace {
// Lists the sessions that are running (or starting or stopping), one bullet each.
void list_running_sessions(App::State& s) {
    int running = 0;
    for (const auto& sess : s.sessions) {
        const auto& v = s.views_by_id[sess->id()];
        if (v.process_state != "Running" && v.process_state != "Stopping" && v.process_state != "Starting")
            continue;
        ++running;
        ImGui::BulletText("%s  (%s)  %s", s.pane_title(sess->id()).c_str(), v.process_state.c_str(),
                          display_path(v.cwd).c_str());
    }
    if (running == 0)
        ImGui::TextDisabled("%s", tr("notes.exit.no_running"));
}

// Asks agent-host to stop every session and exit. The answer comes on a HostClient thread:
// success sets exit_now, a failure sets exit_error (under placements_mutex); either wakes the UI.
void request_host_shutdown(App::State& s) {
    {
        std::lock_guard lock(s.placements_mutex);
        s.exit_pending = true;
        s.exit_error.clear();
    }
    s.host->shutdown_host(true, [st = &s, wake = s.config.wake](std::string e) {
        {
            std::lock_guard lock(st->placements_mutex);
            st->exit_pending = false;
            if (!e.empty())
                st->exit_error = e;
        }
        if (e.empty())
            st->exit_now = true;
        if (wake)
            wake();
    });
}

}  // namespace

// "Exit and stop all sessions": lists what will be stopped; one request at a time.
void draw_exit(App::State& s) {
    if (s.show_exit) {
        ImGui::OpenPopup("##exit");
        s.show_exit = false;
    }
    center_next(px(520), 0.2f);
    if (!ImGui::BeginPopupModal("##exit", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize))
        return;
    heading(s, tr("cmd.app.exit_all"));
    ImGui::TextDisabled("%s", tr("notes.exit.text"));
    list_running_sessions(s);
    std::string error;
    bool pending = false;
    {
        std::lock_guard lock(s.placements_mutex);
        error = s.exit_error;
        pending = s.exit_pending;
    }
    if (!error.empty())
        ImGui::TextColored(v4(g_pal->needs_you), "%s", error.c_str());
    ImGui::PushStyleColor(ImGuiCol_Button, v4(alpha(g_pal->needs_you, 210)));
    ImGui::PushStyleColor(ImGuiCol_Text, v4(IM_COL32(255, 255, 255, 255)));
    ImGui::BeginDisabled(pending);
    if (ImGui::Button(pending ? trl("notes.exit.stopping") : trl("notes.exit.stop_all")))
        request_host_shutdown(s);
    ImGui::EndDisabled();
    ImGui::PopStyleColor(2);
    ImGui::SameLine();
    if (ImGui::Button(trl("common.cancel")) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

// Shown the first time the window is closed: closing only detaches.
void draw_close_notice(App::State& s) {
    if (s.show_close_notice) {
        ImGui::OpenPopup("##closenotice");
        s.show_close_notice = false;
    }
    center_next(px(520), 0.25f);
    if (!ImGui::BeginPopupModal("##closenotice", nullptr,
                                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize))
        return;
    heading(s, tr("notes.close_notice.title"));
    ImGui::TextWrapped("%s", tr("notes.close_notice.text"));
    primary_button_style(true);
    if (ImGui::Button(trl("common.close_window"))) {
        s.settings.close_notice_shown = true;  // shown once (design doc 4.3)
        save_settings(s.settings);
        s.exit_now = true;
    }
    primary_button_style(false);
    ImGui::SameLine();
    if (ImGui::Button(trl("common.cancel")))
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}
}  // namespace detail

}  // namespace agentdesk::desktop
