// Commands: run_command / exec_command (palette, keys.json, mods, --run, clicks) and the commands about
// terminals, panes, tabs, spaces and agents. The other groups are in the *_commands.cpp files.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "commands_internal.hpp"

#include "agentdesk/ui/command_names.hpp"

namespace agentdesk::desktop {
namespace detail {

namespace {
// Every command name AgentDesk runs itself; telemetry counts only these.
bool builtin_command(std::string_view name) {
    return ui::is_builtin_command(name);
}

// A "<mod>.<command>" name whose mod folder exists in <data>\mods.
bool mod_folder_exists(std::string_view mod) {
    std::error_code ec;
    return std::filesystem::is_directory(data_dir() / L"mods" / platform::to_wide(std::string(mod)), ec);
}

}  // namespace

// The command names keys.json may bind; an unknown one is reported in keys.error. A
// "<mod>.<command>" action is accepted when that mod folder exists.
bool known_command(std::string_view name) {
    if (builtin_command(name))
        return true;
    const auto dot = name.find('.');
    return dot != std::string_view::npos && mod_folder_exists(name.substr(0, dot));
}

// Profile used for new spaces/tabs/splits: the configured one if it exists, else the first
// shell found (PowerShell 7, Windows PowerShell, Command Prompt; on macOS the login shell), else
// empty.
std::string pick_shell(const std::string& wanted,
                       const std::vector<std::pair<std::string, std::string>>& profiles) {
    const auto has = [&](const std::string& id) {
        return std::any_of(profiles.begin(), profiles.end(), [&](const auto& p) { return p.first == id; });
    };
    if (!wanted.empty() && has(wanted))
        return wanted;
    for (const char* id : {"pwsh", "powershell", "cmd"})
        if (has(id))
            return id;
    // Elsewhere (macOS) the host lists the login shell first among the shells it found.
    for (const auto& [id, name] : profiles)
        if (is_shell_profile(id))
            return id;
    return {};
}

// Text without surrounding whitespace (spaces, tabs, line ends).
std::string trimmed(const std::string& t) {
    const auto a = t.find_first_not_of(" \t\r\n");
    if (a == std::string::npos)
        return {};
    return t.substr(a, t.find_last_not_of(" \t\r\n") - a + 1);
}

void open_launcher(App::State& s, LaunchTarget target) {
    s.show_launcher = true;
    s.launch_machine = s.ws.active() != nullptr ? s.ws.active()->machine : std::string();
    if (target == LaunchTarget::kSplitRight || target == LaunchTarget::kSplitDown) {
        const auto f = s.ws.focused_session();
        if (s.machine_of.count(f))
            s.launch_machine = s.machine_of[f];
    }
    s.launch_target = target;
    s.launch_split_of = s.ws.focused_session();
    s.launch_error.clear();
    s.launch_name[0] = '\0';
    s.launcher_sel = 0;
    const auto cwd = s.focused_cwd();
    if (!cwd.empty())
        std::snprintf(s.launch_cwd, sizeof s.launch_cwd, "%s", cwd.c_str());
}

void open_rename(App::State& s, const std::string& kind, const std::string& target,
                 const std::string& current) {
    // A second rename press closes the open prompt instead of stacking another.
    if (s.rename_open) {
        s.rename_close = true;
        return;
    }
    s.show_rename = true;
    s.rename_kind = kind;
    s.rename_target = target;
    std::snprintf(s.rename_buf, sizeof s.rename_buf, "%s", current.c_str());
}

namespace {
// ------------------------------------------------------------------ command groups
std::shared_ptr<ui::RemoteSession> session_of(App::State& s, const std::string& id) {
    const auto it = s.by_id.find(id);
    return it == s.by_id.end() ? nullptr : it->second;
}

// Ends a terminal (forced: no wait for it to quit by itself).
void end_terminal(App::State& s, const std::string& id) {
    if (const auto r = session_of(s, id))
        r->stop(true);
}

// A new terminal next to what is focused: in the active space, on its machine.
Placement placement_here(App::State& s, const std::string& focused, LaunchTarget target) {
    Placement p;
    p.target = target;
    p.split_of = focused;
    p.space = s.ws.active_space;
    p.space_id = s.ws.active() != nullptr ? s.ws.active()->id : std::string();
    p.machine = s.ws.active() != nullptr ? s.ws.active()->machine : std::string();
    return p;
}

std::string machine_of_session(App::State& s, const std::string& id) {
    return s.machine_of.count(id) ? s.machine_of[id] : std::string();
}

// launch, tab.new / space.new / pane.split, agent.new, space.new_on, session.restart.
Outcome exec_launch_command(App::State& s, const Command& c) {
    if (c.name == "launch") {
        // "<target>:<profile>", target space, right, down or (anything else) tab.
        const auto c2 = c.arg.find(':');
        const std::string target = c.arg.substr(0, c2);
        const std::string profile = c2 == std::string::npos ? std::string() : c.arg.substr(c2 + 1);
        const Placement p = placement_here(s, c.focused,
                                           target == "space"   ? LaunchTarget::kSpace
                                           : target == "right" ? LaunchTarget::kSplitRight
                                           : target == "down"  ? LaunchTarget::kSplitDown
                                                               : LaunchTarget::kTab);
        const std::string cwd = s.focused_cwd().empty() ? std::string(s.launch_cwd) : s.focused_cwd();
        if (!profile.empty())
            create_session(s, profile, cwd, "", p);
    } else if (c.name == "tab.new" || c.name == "space.new" || c.name == "pane.split") {
        // New spaces, tabs and splits open a shell in the focused folder: cd there, then run
        // claude / codex yourself (the pane follows the program running in it).
        Placement p = placement_here(s, c.focused,
                                     c.name == "space.new"                      ? LaunchTarget::kSpace
                                     : c.name == "tab.new" || c.focused.empty() ? LaunchTarget::kTab
                                     : c.arg == "down"                          ? LaunchTarget::kSplitDown
                                                                                : LaunchTarget::kSplitRight);
        if (s.machine_of.count(c.focused) && p.target != LaunchTarget::kSpace)
            p.machine = s.machine_of[c.focused];
        ui::HostClient* h = s.host_for(p.machine);
        const std::string shell = pick_shell(s.settings.shell_profile, h->profiles());
        if (!h->connected() || shell.empty()) {
            open_launcher(s, p.target);
        } else {
            std::string cwd = s.focused_cwd();
            if (cwd.empty())
                cwd = s.launch_cwd;
            create_session(s, shell, cwd, "", p);
        }
    } else if (c.name == "agent.new") {
        open_launcher(s, !c.focused.empty() && c.arg == "space" ? LaunchTarget::kSpace : LaunchTarget::kTab);
    } else if (c.name == "space.new_on") {
        // A new space on machine `arg`, in its default folder.
        Placement p;
        p.target = LaunchTarget::kSpace;
        p.machine = c.arg;
        ui::HostClient* h = s.host_for(c.arg);
        const std::string shell = pick_shell(s.settings.shell_profile, h->profiles());
        if (h->connected() && !shell.empty())
            create_session(s, shell, "", "", p);
    } else if (c.name == "session.restart") {
        // A new session of the same profile in the same folder, in the old one's place.
        const auto it = s.views_by_id.find(c.focused);
        if (it != s.views_by_id.end()) {
            Placement p;
            p.replace = c.focused;
            p.machine = machine_of_session(s, c.focused);
            create_session(s, it->second.profile_id, it->second.cwd, it->second.name, p);
        }
    } else {
        return std::nullopt;
    }
    return kDone;
}

// The focused pane: close, park, zoom, move focus, swap, resize and rename.
Outcome exec_pane_command(App::State& s, const Command& c) {
    if (c.name == "pane.close") {
        // Ends the terminal; the tab's last pane closes the tab (which may ask about the space).
        if (c.focused.empty())
            return tr("command.error.no_pane_close");
        const auto* t = s.ws.active_tab();
        if (t != nullptr && s.ws.sessions_in(*t).size() == 1)
            return exec_command(s, "tab.close");
        end_terminal(s, c.focused);
        s.hidden.insert(c.focused);
        s.ws.remove(c.focused);
        s.focus_view(s.ws.focused_session());
    } else if (c.name == "pane.park") {
        // A sub-agent's pane goes away; it keeps running under its parent (agents list, peek).
        if (!c.focused.empty()) {
            s.hidden.insert(c.focused);
            s.ws.remove(c.focused);
            s.focus_view(s.ws.focused_session());
        }
    } else if (c.name == "pane.zoom") {
        s.ws.toggle_zoom();
    } else if (c.name == "pane.go") {
        if (s.ws.focus_dir(parse_dir(c.arg), s.pane_area)) {
            s.focus_view(s.ws.focused_session());
            s.floats.jump = true;
        }
    } else if (c.name == "pane.swap") {
        s.ws.swap_dir(parse_dir(c.arg), s.pane_area);
    } else if (c.name == "pane.resize") {
        s.ws.resize(parse_dir(c.arg), px(40), s.pane_area);
    } else if (c.name == "pane.rename") {
        if (c.focused.empty())
            return tr("command.error.no_pane_rename");
        open_rename(s, "pane", c.focused, s.pane_title(c.focused));
    } else {
        return std::nullopt;
    }
    return kDone;
}

// The focused terminal: end, search, clipboard, right-click mode, pin, interrupt and stop.
Outcome exec_terminal_command(App::State& s, const Command& c) {
    if (c.name == "terminal.kill") {
        // A terminal (default: the focused one) and its sub-agents.
        const std::string target = c.arg.empty() ? c.focused : c.arg;
        for (const auto& [id, v] : s.views_by_id)
            if (id == target || v.parent == target)
                end_terminal(s, id);
    } else if (c.name == "terminal.search") {
        if (!c.focused.empty())
            s.views[c.focused].view.open_search();
    } else if (c.name == "terminal.copy" || c.name == "terminal.paste" || c.name == "terminal.paste_image" ||
               c.name == "terminal.select_all" || c.name == "terminal.scroll") {
        // Run by the focused terminal on its next frame (palette, keys.json in global).
        if (!c.focused.empty())
            s.views[c.focused].view.request(c.cmd);
    } else if (c.name == "terminal.right_click") {
        // "program": right-clicks go to the program; anything else: AgentDesk's menu.
        if (!c.focused.empty()) {
            if (c.arg == "program")
                s.ws.right_click_program.insert(c.focused);
            else
                s.ws.right_click_program.erase(c.focused);
            s.doc_changed();
        }
    } else if (c.name == "terminal.pin") {
        // Pins the focused agent ("true" / "false"; no argument toggles).
        if (!c.focused.empty()) {
            if (c.arg == "false")
                s.ws.pinned.erase(c.focused);
            else if (c.arg == "true" || !s.ws.pinned.erase(c.focused))
                s.ws.pinned.insert(c.focused);
            s.doc_changed();
        }
    } else if (c.name == "session.interrupt") {
        if (const auto r = session_of(s, c.focused))
            r->send(host::RawInput{std::string("\x03", 1)});
    } else if (c.name == "session.stop" || c.name == "session.force_stop") {
        if (const auto r = session_of(s, c.focused))
            r->stop(c.name == "session.force_stop");
    } else {
        return std::nullopt;
    }
    return kDone;
}

// Closes the tab at `loc`; a space's last tab asks about closing the space instead.
void close_tab_at(App::State& s, ui::PaneLoc loc) {
    auto& sp = s.ws.spaces[static_cast<std::size_t>(loc.space)];
    if (sp.tabs.size() == 1) {
        confirm_close_space(s, loc.space);
        return;
    }
    for (const auto& id : s.ws.sessions_in(sp.tabs[static_cast<std::size_t>(loc.tab)])) {
        end_terminal(s, id);
        s.hidden.insert(id);
    }
    s.ws.close_tab(loc.space, loc.tab);
    s.focus_view(s.ws.focused_session());
}

// Tabs: rename, close, move, select, cycle and settle.
Outcome exec_tab_command(App::State& s, const Command& c) {
    const std::string& arg = c.arg;
    if (c.name == "tab.rename") {
        // The tab with id `arg` (default: the shown one), without selecting it.
        const auto loc = arg.empty() ? ui::PaneLoc{} : ui::find_tab(s.ws, arg);
        const ui::Tab* t = !arg.empty() ? (loc.space < 0 ? nullptr
                                                         : &s.ws.spaces[static_cast<std::size_t>(loc.space)]
                                                                .tabs[static_cast<std::size_t>(loc.tab)])
                                        : s.ws.active_tab();
        if (t == nullptr)
            return arg.empty() ? std::string(tr("command.error.no_tab_rename")) : trf("command.error.no_tab", {arg});
        open_rename(s, "tab", t->id, t->name);
    } else if (c.name == "tab.close") {
        // The tab with id `arg` (the shown tab and space stay shown), default the shown tab. Its
        // terminals end.
        ui::PaneLoc loc;
        if (arg.empty()) {
            if (s.ws.active_tab() != nullptr)
                loc = {s.ws.active_space, s.ws.active()->active_tab};
        } else {
            loc = ui::find_tab(s.ws, arg);
        }
        if (loc.space < 0)
            return arg.empty() ? std::string(tr("command.error.no_tab_close")) : trf("command.error.no_tab", {arg});
        close_tab_at(s, loc);
    } else if (c.name == "tab.goto" || c.name == "tab.close_at") {
        // "<space index>:<tab index>", both from 0.
        const auto colon = arg.find(':');
        const int sp = std::atoi(arg.substr(0, colon).c_str());
        const int t = colon == std::string::npos ? 0 : std::atoi(arg.substr(colon + 1).c_str());
        if (sp < 0 || sp >= static_cast<int>(s.ws.spaces.size()) || t < 0 ||
            t >= static_cast<int>(s.ws.spaces[static_cast<std::size_t>(sp)].tabs.size()))
            return tr("command.error.no_such_tab");
        if (c.name == "tab.close_at")  // by id, so the shown tab and space stay
            return exec_command(
                s, "tab.close:" +
                       s.ws.spaces[static_cast<std::size_t>(sp)].tabs[static_cast<std::size_t>(t)].id);
        s.ws.select_space(sp);
        s.ws.select_tab(t);
        s.focus_view(s.ws.focused_session());
    } else if (c.name == "tab.move") {
        if (auto* sp = s.ws.active())
            s.ws.move_tab(s.ws.active_space, sp->active_tab, sp->active_tab + (arg == "left" ? -1 : 1));
    } else if (c.name == "tab.settle" || c.name == "tab.unsettle") {
        // Settling puts a tab away (out of the bar, still running) until it is shown again or
        // needs the person.
        if (auto* sp = s.ws.active()) {
            if (c.name == "tab.unsettle") {
                for (int i = 0; i < static_cast<int>(sp->tabs.size()); ++i)
                    s.ws.unsettle_tab(s.ws.active_space, i);
            } else if (!s.ws.settle_tab(s.ws.active_space, sp->active_tab)) {
                s.toast(tr("command.settle.nothing"), tr("command.settle.nothing.body"), "", g_pal->info);
            }
            s.doc_changed();
            s.focus_view(s.ws.focused_session());
        }
    } else if (c.name == "tab.next" || c.name == "tab.prev") {
        s.ws.cycle_tab(c.name == "tab.next" ? 1 : -1);
        s.focus_view(s.ws.focused_session());
    } else if (c.name == "tab.select") {
        s.ws.select_shown_tab(std::atoi(arg.c_str()));
        s.focus_view(s.ws.focused_session());
    } else {
        return std::nullopt;
    }
    return kDone;
}

// Spaces: rename, close, move, select, cycle, and the panel each keeps.
Outcome exec_space_command(App::State& s, const Command& c) {
    const std::string& arg = c.arg;
    if (c.name == "space.rename") {
        auto* sp = s.ws.active();
        if (sp == nullptr)
            return tr("command.error.no_space_rename");
        open_rename(s, "space", sp->id, sp->name);
    } else if (c.name == "space.close") {
        // Asks first ("Close space?"); space.close_now does it.
        if (s.ws.active() == nullptr)
            return tr("command.error.no_space_close");
        confirm_close_space(s, s.ws.active_space);
    } else if (c.name == "space.close_now") {
        // The space with id `arg`, ending its terminals.
        for (int i = 0; i < static_cast<int>(s.ws.spaces.size()); ++i) {
            const auto& sp = s.ws.spaces[static_cast<std::size_t>(i)];
            if (sp.id != arg)
                continue;
            for (const auto& t : sp.tabs)
                for (const auto& id : s.ws.sessions_in(t))
                    end_terminal(s, id);
            s.ws.close_space(i);
            s.focus_view(s.ws.focused_session());
            break;
        }
    } else if (c.name == "space.move") {
        // Moves the active space to position `arg` (1 = first).
        const int to = std::atoi(arg.c_str()) - 1;
        if (to >= 0 && s.ws.move_space(s.ws.active_space, to))
            s.doc_changed();
    } else if (c.name == "space.next" || c.name == "space.prev") {
        s.ws.cycle_space(c.name == "space.next" ? 1 : -1);
        s.focus_view(s.ws.focused_session());
    } else if (c.name == "space.select") {
        s.ws.select_space(std::atoi(arg.c_str()) - 1);
        s.focus_view(s.ws.focused_session());
    } else if (c.name == "panel") {
        // The Files and Changes buttons: the panel `arg` (default files) for the active space,
        // or none when it is already showing.
        if (auto* sp = s.ws.active()) {
            const std::string which = arg.empty() ? std::string("files") : arg;
            sp->panel = sp->panel == which ? std::string() : which;
            s.doc_changed();
        }
    } else {
        return std::nullopt;
    }
    return kDone;
}

// Moving between agents, peeking at a sub-agent and giving it a pane.
Outcome exec_agent_command(App::State& s, const Command& c) {
    if (c.name == "agent.next" || c.name == "agent.prev") {
        if (!s.agent_order.empty()) {
            auto it = std::find(s.agent_order.begin(), s.agent_order.end(), c.focused);
            int i = it == s.agent_order.end() ? -1 : static_cast<int>(it - s.agent_order.begin());
            const int n = static_cast<int>(s.agent_order.size());
            i = c.name == "agent.next" ? (i + 1) % n : (i <= 0 ? n - 1 : i - 1);
            s.focus(s.agent_order[static_cast<std::size_t>(i)]);
        }
    } else if (c.name == "agent.select") {
        // The agent at a place in that same order, 1 = first; a place without one changes nothing.
        if (const int n = std::atoi(c.arg.c_str()); n >= 1 && n <= static_cast<int>(s.agent_order.size()))
            s.focus(s.agent_order[static_cast<std::size_t>(n - 1)]);
    } else if (c.name == "agent.focus" || c.name == "session.focus") {
        s.focus(c.arg);
    } else if (c.name == "agent.peek") {
        s.peek = c.arg;
        s.views[c.arg].focus_next = true;
    } else if (c.name == "agent.keep") {
        // Gives a sub-agent a pane: beside its parent when the parent is shown, else a new tab.
        const auto it = s.views_by_id.find(c.arg);
        if (it != s.views_by_id.end() && s.ws.find(c.arg).space < 0) {
            s.hidden.erase(c.arg);
            if (!it->second.parent.empty() && s.ws.find(it->second.parent).space >= 0)
                s.ws.split(it->second.parent, c.arg, Dir::kRight);
            else
                s.ws.add_tab(c.arg, s.space_for_cwd(it->second.cwd));
        }
        s.peek.clear();
        s.focus(c.arg);
    } else {
        return std::nullopt;
    }
    return kDone;
}
}  // namespace

// Runs a command and says why it failed ("" when it ran): an unknown command, a missing target,
// or a git step that failed.
std::string exec_command(App::State& s, const std::string& cmd) {
    const auto colon = cmd.find(':');
    const Command c{cmd, cmd.substr(0, colon),
                    colon == std::string::npos ? std::string() : cmd.substr(colon + 1),
                    s.ws.focused_session()};
    // Other spellings of commands AgentDesk has, so a keys.json written with them keeps working.
    // "app.quit" closes the window; the agents keep running.
    static const std::map<std::string, std::string> kCommandAliases = {{"terminal.park", "pane.park"},
                                                                       {"terminal.peek", "agent.peek"},
                                                                       {"terminal.open", "tab.new"},
                                                                       {"app.quit", "window.close"}};
    if (c.name == "layout.toggle" && c.arg.empty())  // the panel (AgentDesk's older spelling)
        return exec_command(s, "panel");
    if (auto r = layout_command(s, c.name, c.arg))
        return *r;
    if (auto r = stage_command(s, c.name, c.arg))  // stage_layout.cpp
        return *r;
    if (auto r = inbox_command(s, c.name, c.arg))  // inbox_layout.cpp
        return *r;
    if (auto r = exec_review_command(s, c.name, c.arg))  // review_layout.cpp
        return *r;
    if (auto r = exec_pair_command(s, c.name, c.arg))  // pair_layout.cpp
        return *r;
    if (auto r = exec_timeline_command(s, c.name, c.arg))  // timeline.cpp
        return *r;
    if (auto r = exec_tips_command(s, c.name, c.arg))  // layout.tips (layout_tips.cpp)
        return *r;
    if (const auto al = kCommandAliases.find(c.name); al != kCommandAliases.end())
        return exec_command(s, c.arg.empty() ? al->second : al->second + ":" + c.arg);
    if (c.name == "mod.open" && c.arg == "picker")
        return exec_command(s, "app.picker");
    if (auto r = exec_theme_command(s, c.name, c.arg))  // appearance:*, theme.* (theme_commands.cpp)
        return *r;
    if (auto r = exec_style_command(s, c.name, c.arg))  // Terminals' tools, Classic (style_layouts.cpp)
        return *r;
    for (const auto group :
         {exec_launch_command, exec_pane_command, exec_terminal_command, exec_tab_command, exec_space_command,
          exec_agent_command, exec_worktree_command, exec_window_command, exec_dialog_command,
          exec_look_command, exec_update_command, exec_layout_mod_command})
        if (auto r = group(s, c))
            return *r;
    // "<mod>.<command>": keys.json accepts it when that mod folder exists.
    if (const auto dot = c.name.find('.');
        dot != std::string::npos && mod_folder_exists(c.name.substr(0, dot))) {
        s.mods->run_command(c.name.substr(0, dot), c.name.substr(dot + 1));
        return {};
    }
    return trf("command.error.unknown", {c.name});
}

// A command run for the person (a click, a key, a menu, a mod) has nobody to read its answer, so
// a failure shows as an error toast "<command> failed".
void run_command(App::State& s, const std::string& cmd, bool person) {
    if (s.defer_commands) {
        s.deferred_commands.push_back({cmd, person, s.ws.focused_session()});
        return;
    }
    // Telemetry counts the commands the person ran, by name only.
    if (const std::string name = cmd.substr(0, cmd.find(':')); person && builtin_command(name))
        ui::telemetry::command(name);
    const std::string error = exec_command(s, cmd);
    if (!error.empty())
        s.toast(trf("command.failed", {cmd.substr(0, cmd.find(':'))}), error, "", g_pal->needs_you, 8);
}

// The commands draw_layout raised, now that nothing it drew is still referenced; each with the
// focus it was raised with (a pane's buttons focus that pane first).
void run_deferred_commands(App::State& s) {
    s.defer_commands = false;
    for (const auto& d : std::exchange(s.deferred_commands, {})) {
        if (!d.focused.empty() && d.focused != s.ws.focused_session() && s.ws.find(d.focused).space >= 0)
            s.ws.focus(d.focused);
        run_command(s, d.cmd, d.person);
    }
}
}  // namespace detail

}  // namespace agentdesk::desktop
