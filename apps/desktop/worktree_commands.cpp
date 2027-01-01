// The worktree.* commands: what removing one would lose, the list for the Open worktree dialog, and
// opening and removing them with git on the machine they are on.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "commands_internal.hpp"

namespace agentdesk::desktop {
namespace detail {

namespace {
// git in `cwd` on `machine` ("" = here); another machine runs it through its agent-host's git.run.
host::ToolResult git_at(App::State& s, const std::string& machine, const std::string& cwd,
                        std::vector<std::wstring> args,
                        std::chrono::seconds timeout = std::chrono::seconds(30)) {
    if (machine.empty()) {
        const std::filesystem::path p(platform::to_wide(cwd));
        args.insert(args.begin(), {L"git", L"-C", p.wstring()});
        return host::run_tool(args, p, timeout);
    }
    return remote_git(s.panels->remote, machine, cwd, args);
}

bool git_ok(const host::ToolResult& r) {
    return r.started && r.exit_code == 0;
}

// What removing a linked worktree would lose: uncommitted changes, and submodules with commits
// that exist nowhere else. Plain git, no shell.
struct WorktreeRisk {
    bool dirty = false;
    bool submodules = false;
    std::vector<std::string> unpushed;  // submodule paths
    // Compared when the removal is confirmed: a different signature means the risk changed.
    [[nodiscard]] std::string signature() const {
        std::string sig = std::string(dirty ? "d" : "-") + (submodules ? "s" : "-");
        for (const auto& u : unpushed)
            sig += "," + u;
        return sig;
    }
};

// Checked-out submodule paths ("<flag><sha> <path> (<describe>)"; '-' = never checked out).
std::vector<std::string> checked_out_submodules(App::State& s, const std::string& machine,
                                                const std::string& top) {
    const auto subs = git_at(s, machine, top, {L"submodule", L"status", L"--recursive"});
    std::stringstream ss(git_ok(subs) ? subs.output : std::string());
    std::vector<std::string> paths;
    for (std::string line; std::getline(ss, line);) {
        if (line.empty() || line[0] == '-')
            continue;
        std::stringstream ls(line.substr(1));
        std::string sha, path;
        ls >> sha >> path;
        if (!path.empty())
            paths.push_back(path);
    }
    return paths;
}

WorktreeRisk worktree_risk(App::State& s, const std::string& machine, const std::string& top) {
    WorktreeRisk r;
    const auto st = git_at(s, machine, top, {L"status", L"--porcelain"});
    r.dirty = git_ok(st) && !st.output.empty();
    const auto paths = checked_out_submodules(s, machine, top);
    for (const auto& path : paths) {
        r.submodules = true;
        // At risk: commits on no remote that are not the commit the parent pins either (git fetches
        // a pinned commit by hash, so it is often on no remote branch). The parent is the deepest
        // other submodule containing this one, else the checkout itself.
        std::string parent;
        for (const auto& other : paths) {
            if (other.size() > parent.size() && path.size() > other.size() &&
                path.compare(0, other.size(), other) == 0 && path[other.size()] == '/')
                parent = other;
        }
        const std::string parent_dir = ui::path_text::join(top, parent);
        const std::string inner = parent.empty() ? path : path.substr(parent.size() + 1);
        const auto pinned =
            git_at(s, machine, parent_dir, {L"rev-parse", L"HEAD:" + platform::to_wide(inner)});
        std::vector<std::wstring> args = {L"rev-list", L"-n1", L"--all", L"--not", L"--remotes"};
        const std::string pin = git_ok(pinned) ? trimmed(pinned.output) : std::string();
        if (!pin.empty())
            args.push_back(platform::to_wide(pin));
        const auto local = git_at(s, machine, ui::path_text::join(top, path), args);
        if (!git_ok(local) || !trimmed(local.output).empty())
            r.unpushed.push_back(path);  // a check that failed counts as at risk
    }
    return r;
}

std::string worktree_remove_text(const std::string& top, const WorktreeRisk& r) {
    std::string t = trf("worktree.remove.detail", {display_path(top)});
    if (r.dirty)
        t += std::string("\n\n") + tr("worktree.remove.dirty");
    if (!r.unpushed.empty()) {
        std::string list;
        for (std::size_t i = 0; i < r.unpushed.size(); ++i)
            list += (i ? ", " : "") + r.unpushed[i];
        t += "\n\n" + trf("worktree.remove.unpushed", {list});
    }
    return t;
}

// Each local branch's last commit time (unix seconds).
std::map<std::string, long long> branch_dates(App::State& s, const std::string& machine,
                                              const std::string& cwd) {
    std::map<std::string, long long> when;
    const auto refs =
        git_at(s, machine, cwd,
               {L"for-each-ref", L"--format=%(refname:short)%09%(committerdate:unix)", L"refs/heads"});
    std::stringstream rs(git_ok(refs) ? refs.output : std::string());
    for (std::string l; std::getline(rs, l);) {
        if (!l.empty() && l.back() == '\r')
            l.pop_back();
        const auto tab = l.find('\t');
        if (tab != std::string::npos)
            when[l.substr(0, tab)] = std::atoll(l.c_str() + tab + 1);
    }
    return when;
}

// "5m", "3h", "2d", "4mo": rounded to the nearest unit, at least one minute; "" without a time.
// In the shown language when the list is read (the Open worktree dialog reads it on opening).
std::string age_text(long long time) {
    if (time <= 0)
        return {};
    const double d = static_cast<double>(static_cast<long long>(std::time(nullptr)) - time);
    auto round_to = [](double v) { return std::to_string(static_cast<long long>(std::floor(v + 0.5))); };
    if (d < 3600.0)
        return trf("common.n_m",
                   {std::to_string(std::max(1LL, static_cast<long long>(std::floor(d / 60.0 + 0.5))))});
    if (d < 86400.0)
        return trf("common.n_h", {round_to(d / 3600.0)});
    if (d < 86400.0 * 60.0)
        return trf("common.n_d", {round_to(d / 86400.0)});
    return trf("time.short.mo", {round_to(d / 86400.0 / 30.0)});
}

// The repo's worktrees (git worktree list --porcelain; bare and prunable ones skipped): the main
// checkout first, then by their branch's last commit, newest first.
std::vector<WorktreeEntry> list_worktrees(App::State& s, const std::string& machine, const std::string& cwd) {
    std::vector<WorktreeEntry> list;
    const auto when = branch_dates(s, machine, cwd);
    const auto r = git_at(s, machine, cwd, {L"worktree", L"list", L"--porcelain"});
    std::stringstream ss(r.output + "\n");
    WorktreeEntry e;
    bool skip = false;
    for (std::string l; std::getline(ss, l);) {
        if (!l.empty() && l.back() == '\r')
            l.pop_back();
        if (l.rfind("worktree ", 0) == 0) {
            e = {};
            skip = false;
            e.path = ui::path_text::native(l.substr(9));
        } else if (l.rfind("branch ", 0) == 0) {
            e.branch = l.substr(7);
            if (e.branch.rfind("refs/heads/", 0) == 0)
                e.branch = e.branch.substr(11);
        } else if (l == "bare" || l.rfind("prunable", 0) == 0) {
            skip = true;
        } else if (l.empty() && !e.path.empty()) {
            if (!skip) {
                e.main = list.empty();  // git lists the main checkout first
                // A detached checkout has no branch, so no date and no age.
                const auto it = e.branch.empty() ? when.end() : when.find(e.branch);
                e.time = it != when.end() ? it->second : 0;
                e.age = age_text(e.time);
                list.push_back(e);
            }
            e = {};
        }
    }
    std::stable_sort(list.begin(), list.end(), [](const WorktreeEntry& a, const WorktreeEntry& b) {
        if (a.main != b.main)
            return a.main;
        return a.time > b.time;
    });
    return list;
}

// "<machine>|<rest>"; without a bar the whole text is <rest> on this computer.
std::pair<std::string, std::string> split_machine(const std::string& arg) {
    const auto bar = arg.find('|');
    if (bar == std::string::npos)
        return {std::string(), arg};
    return {arg.substr(0, bar), arg.substr(bar + 1)};
}

// worktree.remove_now / worktree.remove_force "<machine>|<top>" (an older "<top>" means this
// computer): ends the terminals of the spaces in that checkout (they hold the folder open), then
// git worktree remove from the main checkout.
std::string remove_worktree(App::State& s, const std::string& arg, bool force) {
    const auto [machine, top] = split_machine(arg);
    const auto g = s.git.get(top, machine);
    const std::string main = g.common_top.empty() ? top : g.common_top;
    for (int i = static_cast<int>(s.ws.spaces.size()) - 1; i >= 0; --i) {
        bool inside = false;
        for (const auto& t : s.ws.spaces[static_cast<std::size_t>(i)].tabs)
            for (const auto& id : s.ws.sessions_in(t))
                if (s.views_by_id.count(id) && s.machine_of[id] == machine &&
                    path_within(s.views_by_id[id].cwd, top))
                    inside = true;
        if (inside)
            run_command(s, "space.close_now:" + s.ws.spaces[static_cast<std::size_t>(i)].id);
    }
    std::vector<std::wstring> argv = {L"worktree", L"remove"};
    if (force)
        argv.push_back(L"--force");
    argv.push_back(platform::to_wide(top));
    // Removing a worktree with large submodules can take minutes.
    const auto r = git_at(s, machine, main, argv, std::chrono::seconds(600));
    s.git.invalidate(top);
    if (!git_ok(r))  // shown as "worktree.remove failed: ..."
        return r.started ? r.message() : std::string(tr("command.error.git_not_run"));
    return {};
}

// worktree.open: the focused repo's worktrees, in a dialog; outside git the dialog says so.
void show_worktree_list(App::State& s) {
    s.worktree_list.clear();
    s.worktree_not_repo.clear();
    const std::string cwd = s.focused_cwd();
    const std::string machine = s.machine_of[s.ws.focused_session()];
    s.worktree_machine = machine;
    s.git.get(cwd, machine);  // asks git about the folder now, if it has not yet
    if (!cwd.empty())
        s.worktree_list = list_worktrees(s, machine, cwd);
    if (s.worktree_list.empty())
        s.worktree_not_repo = cwd.empty() ? std::string(tr("worktree.this_folder")) : display_path(cwd);
    s.show_worktree_open = true;
}

// worktree.open_at "<machine>|<path>": a space on that machine already in the checkout, else a new one.
void open_worktree(App::State& s, const std::string& arg) {
    const auto [machine, path] = split_machine(arg);
    for (int i = 0; i < static_cast<int>(s.ws.spaces.size()); ++i) {
        const auto& sp = s.ws.spaces[static_cast<std::size_t>(i)];
        if (sp.machine != machine || sp.tabs.empty())
            continue;
        const auto ids = s.ws.sessions_in(sp.tabs.front());
        if (!ids.empty() && s.views_by_id.count(ids.front()) &&
            _stricmp(s.git.get(s.views_by_id[ids.front()].cwd, machine).top.c_str(), path.c_str()) == 0) {
            s.ws.select_space(i);
            s.focus_view(s.ws.focused_session());
            return;
        }
    }
    Placement p;
    p.target = LaunchTarget::kSpace;
    p.machine = machine;
    const std::string shell = pick_shell(s.settings.shell_profile, s.host_for(machine)->profiles());
    if (!shell.empty())
        create_session(s, shell, path, "", p);
}

// worktree.remove: asks first, saying what would be lost.
std::string ask_remove_worktree(App::State& s) {
    const std::string machine = s.machine_of[s.ws.focused_session()];
    const auto g = s.git.get(s.focused_cwd(), machine);
    if (!g.repo)
        return tr("command.error.not_git");
    if (!g.worktree)
        return tr("command.error.not_worktree");
    const auto risk = worktree_risk(s, machine, g.top);
    const auto loc = s.ws.find(s.ws.focused_session());
    open_confirm(s,
                 trf("worktree.remove.title_named",
                     {loc.space >= 0 ? s.ws.space_title(loc.space, s.session_cwds()) : g.top}),
                 worktree_remove_text(g.top, risk), tr("common.remove"),
                 "worktree.remove_checked:" + risk.signature() + "|" + machine + "|" + g.top);
    return {};
}

// worktree.remove_checked "<signature>|<machine>|<top>": confirmed. Checks again; a risk that appeared
// since the dialog opened asks once more ("Enter again removes it anyway").
std::string remove_checked_worktree(App::State& s, const std::string& arg) {
    const auto bar = arg.find('|');
    const auto bar2 = bar == std::string::npos ? std::string::npos : arg.find('|', bar + 1);
    const std::string seen = arg.substr(0, bar);
    const std::string machine =
        bar2 == std::string::npos ? std::string() : arg.substr(bar + 1, bar2 - bar - 1);
    const std::string top = bar2 == std::string::npos ? std::string() : arg.substr(bar2 + 1);
    const auto risk = worktree_risk(s, machine, top);
    const std::string remove =
        risk.dirty || risk.submodules ? "worktree.remove_force:" : "worktree.remove_now:";
    if (risk.signature() == seen)
        return exec_command(s, remove + machine + "|" + top);
    open_confirm(s, tr("worktree.remove.title"),
                 worktree_remove_text(top, risk) + "\n\n" + tr("worktree.remove.changed"),
                 tr("common.remove"), remove + machine + "|" + top);
    return {};
}
}  // namespace

// Creating, opening and removing git worktrees.
Outcome exec_worktree_command(App::State& s, const Command& c) {
    if (c.name == "worktree.new") {
        s.show_worktree = true;
        s.wt_error.clear();
        std::snprintf(s.wt_repo, sizeof s.wt_repo, "%s", s.focused_cwd().c_str());
        s.wt_branch[0] = '\0';
    } else if (c.name == "worktree.open") {
        show_worktree_list(s);
    } else if (c.name == "worktree.open_at") {
        open_worktree(s, c.arg);
    } else if (c.name == "worktree.remove") {
        return ask_remove_worktree(s);
    } else if (c.name == "worktree.remove_checked") {
        return remove_checked_worktree(s, c.arg);
    } else if (c.name == "worktree.remove_now" || c.name == "worktree.remove_force") {
        return remove_worktree(s, c.arg, c.name == "worktree.remove_force");
    } else {
        return std::nullopt;
    }
    return kDone;
}

}  // namespace detail
}  // namespace agentdesk::desktop
