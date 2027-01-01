// SidePanels: the Files and Changes panels' data (listing, preview, git status and diffs),
// loaded on one worker thread.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "app_internal.hpp"

namespace agentdesk::desktop {
namespace detail {

namespace {
using DiffRow = SidePanels::DiffRow;

// Folders first, then by name (case-insensitive).
void sort_entries(std::vector<SidePanels::FileEntry>& entries) {
    std::sort(entries.begin(), entries.end(),
              [](const SidePanels::FileEntry& a, const SidePanels::FileEntry& b) {
                  if (a.dir != b.dir)
                      return a.dir;
                  return _stricmp(a.name.c_str(), b.name.c_str()) < 0;
              });
}

// What `git diff --numstat` says of each path: the lines added and removed, or that it is binary.
struct Numstat {
    std::map<std::string, std::pair<int, int>> lines;
    std::set<std::string> binary;
};

// Adds one `git diff --numstat -z` output to `n`: "added\tremoved\tpath\0"; binary files say "-".
void add_numstat(const std::string& out, Numstat& n) {
    std::size_t i = 0;
    while (i < out.size()) {
        const std::size_t z = out.find('\0', i);
        if (z == std::string::npos)
            break;
        const std::string rec = out.substr(i, z - i);
        i = z + 1;
        std::stringstream ss(rec);
        std::string a, d, p;
        std::getline(ss, a, '\t');
        std::getline(ss, d, '\t');
        std::getline(ss, p);
        if (a == "-") {
            n.binary.insert(p);
            continue;
        }
        n.lines[p].first += std::atoi(a.c_str());
        n.lines[p].second += std::atoi(d.c_str());
    }
}

// The change to show the diff of: keep the open one; the first file when nothing is open and the user
// did not close it.
std::optional<SidePanels::Change> change_to_open(const std::vector<SidePanels::Change>& list,
                                                 const std::string& open, bool closed) {
    std::optional<SidePanels::Change> found;
    if (!open.empty()) {
        for (const auto& c : list)
            if (c.path == open)
                found = c;
    } else if (!closed && !list.empty()) {
        found = list.front();
    }
    return found;
}

// A file git does not know yet: one hunk in which every line is added (the first 1500).
std::vector<DiffRow> new_file_rows(std::string text) {
    if (text.size() > 400000)
        text.resize(400000);
    std::stringstream ss(text);
    int n = 0;
    std::vector<std::string> lines;
    for (std::string l; std::getline(ss, l) && lines.size() < 1500;)
        lines.push_back(l);
    std::vector<DiffRow> rows;
    rows.push_back({DiffRow::kHunk, 0, "@@ -0,0 +1," + std::to_string(lines.size()) + " @@"});
    for (auto& l : lines) {
        if (!l.empty() && l.back() == '\r')
            l.pop_back();
        rows.push_back({DiffRow::kAdd, ++n, l});
    }
    return rows;
}

// The rows of `git diff`'s output for one file (the first 1500), without the lines before the first hunk.
std::vector<DiffRow> diff_rows(const std::string& out) {
    std::vector<DiffRow> rows;
    std::stringstream ss(out);
    bool body = false;
    int old_n = 0, new_n = 0;
    for (std::string l; std::getline(ss, l) && rows.size() < 1500;) {
        if (!l.empty() && l.back() == '\r')
            l.pop_back();
        if (l.rfind("@@", 0) == 0) {
            body = true;
            int a = 0, b2 = 0;
            sscanf_s(l.c_str(), "@@ -%d%*[^+]+%d", &a, &b2);
            old_n = a;
            new_n = b2;
            rows.push_back({DiffRow::kHunk, 0, l});
            continue;
        }
        if (!body)
            continue;
        if (!l.empty() && l[0] == '+')
            rows.push_back({DiffRow::kAdd, new_n++, l.substr(1)});
        else if (!l.empty() && l[0] == '-')
            rows.push_back({DiffRow::kDel, old_n++, l.substr(1)});
        else if (!l.empty() && l[0] == ' ') {
            rows.push_back({DiffRow::kContext, new_n++, l.substr(1)});
            ++old_n;
        } else
            rows.push_back({DiffRow::kOther, 0, l});
    }
    return rows;
}

}  // namespace

SidePanels::~SidePanels() {
    worker_.request_stop();
    cv_.notify_all();
}

void SidePanels::track_files(const std::string& root, const std::string& machine) {
    std::lock_guard lock(mutex);
    const auto now = Clock::now();
    const bool opened = shown(files_shown_);
    if (opened)
        files_at_ = {};  // nobody watched the folder while it was closed
    const bool moved = root != files_root || machine != files_machine;
    if (moved) {
        files_contexts_[files_machine + "|" + files_root] = {expanded, preview_path};
        files_root = root;
        files_machine = machine;
        const auto it = files_contexts_.find(machine + "|" + root);
        expanded = it != files_contexts_.end() ? it->second.first : std::set<std::string>{""};
        expanded.insert("");
        preview_path = it != files_contexts_.end() ? it->second.second : std::string();
        listing.clear();
        marks.clear();
        files_error.clear();
        files_at_ = {};
    }
    if (opened || moved)
        watch(machine.empty() ? root : std::string());  // remote folders refresh every 10 s
    if (!files_loading && due(files_at_, files_changed_)) {
        files_loading = true;
        files_at_ = now;
        post(Panel::kFiles, [this, mc = machine, root, folders = expanded, preview = preview_path] {
            load_files(mc, root, folders, preview);
        });
    }
}

void SidePanels::track_changes(const std::string& cwd, const std::string& machine) {
    std::lock_guard lock(mutex);
    const auto now = Clock::now();
    const bool opened = shown(changes_shown_);
    if (opened)
        changes_at_ = {};
    const bool moved = cwd != changes_cwd || machine != changes_machine;
    if (moved) {
        changes_cwd = cwd;
        changes_machine = machine;
        repo_top.clear();
        not_repo = false;
        changes.clear();
        open_diff.clear();
        user_closed = false;
        diff.clear();
        diff_message.clear();
        commit_note.clear();
        commit_msg[0] = 0;
        changes_at_ = {};
    }
    if (opened || moved)
        watch(machine.empty() ? cwd : std::string());
    if (!changes_loading && !committing && due(changes_at_, changes_changed_)) {
        changes_loading = true;
        changes_at_ = now;
        post(Panel::kChanges, [this, mc = machine, cwd, open = open_diff, closed = user_closed] {
            load_changes(mc, cwd, open, closed);
        });
    }
}

void SidePanels::toggle_folder(const std::string& rel) {
    std::lock_guard lock(mutex);
    if (expanded.contains(rel)) {
        // Collapse it and every expanded folder below it; drop their listings.
        for (auto it = expanded.begin(); it != expanded.end();) {
            if (*it == rel || it->rfind(rel + "/", 0) == 0) {
                listing.erase(*it);
                it = expanded.erase(it);
            } else {
                ++it;
            }
        }
        return;
    }
    expanded.insert(rel);
    post(Panel::kFiles, [this, mc = files_machine, root = files_root, rel] {
        auto entries = list_folder(mc, root, rel);
        std::lock_guard l(mutex);
        if (root == files_root && mc == files_machine)
            listing[rel] = std::move(entries.first);
    });
}

void SidePanels::open_file(const std::string& rel) {
    std::lock_guard lock(mutex);
    preview_path = rel;
    preview_text.clear();
    preview_message = tr("files.loading_file");  // UI thread; replaced once the load finishes
    sel_line_a = sel_line_b = -1;
    sel_dragging = false;
    post(Panel::kFiles, [this, mc = files_machine, root = files_root, rel] { load_preview(mc, root, rel); });
}

void SidePanels::close_preview() {
    std::lock_guard lock(mutex);
    preview_path.clear();
}

void SidePanels::select_change(const std::string& path) {
    std::lock_guard lock(mutex);
    if (open_diff == path) {
        open_diff.clear();
        user_closed = true;
        diff.clear();
        diff_message.clear();
        return;
    }
    open_diff = path;
    user_closed = false;
    diff.clear();
    diff_message = tr("common.loading");  // UI thread; replaced once the diff loads
    Change c;
    for (const auto& x : changes)
        if (x.path == path)
            c = x;
    post(Panel::kChanges, [this, mc = changes_machine, top = repo_top, c] { load_diff(mc, top, c); });
}

void SidePanels::commit() {
    std::lock_guard lock(mutex);
    const std::string msg = trimmed(commit_msg);
    if (msg.empty() || repo_top.empty() || committing || changes_loading)
        return;
    committing = true;
    commit_note.clear();
    post(Panel::kChanges, [this, mc = changes_machine, top = repo_top, msg] {
        auto r = git_run(mc, top, {L"add", L"-A"});
        if (r.started && r.exit_code == 0)
            r = git_run(mc, top, {L"commit", L"-m", platform::to_wide(msg)});
        std::lock_guard l(mutex);
        committing = false;
        if (r.started && r.exit_code == 0) {
            commit_msg[0] = 0;
        } else {
            // git's own message: stderr, else stdout, trimmed
            commit_note = "Commit failed: " + (r.started ? r.message() : std::string("git not found"));
        }
        changes_at_ = {};
    });
}

std::pair<std::vector<SidePanels::FileEntry>, bool> SidePanels::list_folder(const std::string& mc,
                                                                            const std::string& root,
                                                                            const std::string& rel,
                                                                            bool* failed) {
    std::vector<FileEntry> out;
    bool more = false;
    if (!mc.empty()) {
        const auto r = remote ? remote(mc, "fs.list",
                                       Json{{"path", ui::path_text::join(root, rel)}, {"max", kPerFolder}})
                              : std::nullopt;
        if (!r) {
            if (failed != nullptr)
                *failed = true;
            return {out, false};
        }
        if (const Json* entries = safe::field(*r, "entries"); entries != nullptr && entries->is_array())
            for (const auto& e : *entries)
                if (const std::string name = safe::string_or(e, "name"); !name.empty())
                    out.push_back({name, safe::bool_or(e, "dir", false)});
        more = safe::bool_or(*r, "more", false);
        sort_entries(out);
        return {out, more};
    }
    std::error_code ec;
    std::filesystem::directory_iterator it(platform::to_wide(ui::path_text::join(root, rel)),
                                           std::filesystem::directory_options::skip_permission_denied, ec);
    for (; !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
        const std::string name = safe::utf8_lossy(it->path().filename().wstring());
        if (name == ".git")
            continue;
        if (out.size() >= kPerFolder) {
            more = true;
            break;
        }
        std::error_code e2;
        out.push_back({name, it->is_directory(e2)});
    }
    sort_entries(out);
    return {out, more};
}

host::ToolResult SidePanels::git_run(const std::string& mc, const std::string& cwd,
                                     std::vector<std::wstring> args) {
    if (!mc.empty())
        return remote_git(remote, mc, cwd, args);
    const std::filesystem::path p(platform::to_wide(cwd));
    args.insert(args.begin(), {L"git", L"--no-optional-locks", L"-c", L"core.fsmonitor=false", L"-c",
                               L"diff.autoRefreshIndex=false", L"-C", p.wstring()});
    return host::run_tool(args, p, std::chrono::seconds(60));
}

std::string SidePanels::git_out(const std::string& mc, const std::string& cwd, std::vector<std::wstring> args,
                                bool* ok) {
    const auto r = git_run(mc, cwd, std::move(args));
    if (ok != nullptr)
        *ok = r.started && r.exit_code == 0;
    return r.output;
}

std::string SidePanels::top_of(const std::string& mc, const std::string& cwd) {
    bool ok = false;
    std::string out = git_out(mc, cwd, {L"rev-parse", L"--show-toplevel"}, &ok);
    if (!ok)
        return {};
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r'))
        out.pop_back();
    return ui::path_text::native(out);
}

std::vector<std::pair<std::string, std::string>> SidePanels::status(const std::string& mc,
                                                                    const std::string& top, bool* ok) {
    const std::string out = git_out(
        mc, top, {L"status", L"--porcelain=v1", L"-z", L"--no-renames", L"--untracked-files=all"}, ok);
    std::vector<std::pair<std::string, std::string>> r;
    std::size_t i = 0;
    while (i + 3 < out.size()) {
        const std::size_t z = out.find('\0', i);
        if (z == std::string::npos)
            break;
        r.emplace_back(out.substr(i, 2), out.substr(i + 3, z - i - 3));
        i = z + 1;
    }
    return r;
}

char SidePanels::letter_of(const std::string& xy) {
    if (xy.find('U') != std::string::npos || xy == "AA" || xy == "DD")
        return 'U';
    if (xy.find('D') != std::string::npos)
        return 'D';
    if (xy == "??" || xy.find('A') != std::string::npos)
        return 'A';
    return 'M';
}

char SidePanels::file_mark_of(const std::string& xy) {
    if (xy == "??" || xy.find('A') != std::string::npos)
        return 'A';
    if (xy.find('U') != std::string::npos)
        return 'U';
    if (xy.find('D') != std::string::npos)
        return 'D';
    return 'M';
}

void SidePanels::load_files(const std::string& mc, const std::string& root, std::set<std::string> folders,
                            const std::string& preview) {
    std::map<std::string, std::vector<FileEntry>> got;
    std::string error;
    bool limited = false;
    std::size_t total = 0;
    for (const auto& rel : folders) {
        bool failed = false;
        auto [entries, more] = list_folder(mc, root, rel, &failed);
        if (rel.empty() && entries.empty()) {
            std::error_code ec;
            if (failed || (mc.empty() && !std::filesystem::is_directory(platform::to_wide(root), ec)))
                error = mc.empty() ? "Cannot list this folder" : "Cannot list this folder on " + mc;
        }
        limited = limited || more || total + entries.size() > kTotal;
        if (total + entries.size() > kTotal)
            entries.resize(kTotal - std::min(total, kTotal));
        total += entries.size();
        got[rel] = std::move(entries);
    }
    // Git marks, keyed by the lower-case path relative to `root` with '/' separators: git reports
    // paths relative to the repo top, which may be above `root`.
    std::map<std::string, char> m;
    const std::string top = top_of(mc, root);
    if (!top.empty()) {
        bool ok = false;
        const auto st = status(mc, top, &ok);
        std::string prefix =
            platform::ascii_lower(root.size() > top.size() ? root.substr(top.size() + 1) : std::string());
        for (auto& c : prefix)
            if (c == '\\')
                c = '/';
        std::size_t n = 0;
        for (const auto& [xy, path] : st) {
            if (++n > 5000)
                break;
            std::string rel = platform::ascii_lower(path);
            if (!prefix.empty()) {
                if (rel.rfind(prefix + "/", 0) != 0)
                    continue;
                rel = rel.substr(prefix.size() + 1);
            }
            m[rel] = file_mark_of(xy);
        }
    }
    std::lock_guard lock(mutex);
    if (root != files_root || mc != files_machine) {
        files_loading = false;
        return;
    }
    for (auto& [rel, entries] : got)
        if (expanded.contains(rel))
            listing[rel] = std::move(entries);
    marks = std::move(m);
    files_error = error;
    files_limited = limited;
    files_loading = false;
    if (!preview.empty() && preview == preview_path && preview_text.empty())
        post(Panel::kFiles, [this, mc, root, preview] { load_preview(mc, root, preview); });
}

bool SidePanels::read_text(const std::string& mc, const std::string& path, std::string& out,
                           std::string& message) {
    if (!mc.empty()) {
        const auto r = remote ? remote(mc, "fs.read", Json{{"path", path}}) : std::nullopt;
        if (!r || safe::bool_or(*r, "missing", false)) {
            message = r ? "This file is no longer available" : "No answer from " + mc;
            return false;
        }
        if (safe::bool_or(*r, "too_large", false)) {
            message = "Cannot preview this file (binary, too large, or unreadable)";
            return false;
        }
        if (safe::bool_or(*r, "binary", false)) {
            message = "Binary file \xC2\xB7 no text preview";
            return false;
        }
        out = safe::string_or(*r, "text");
        return true;
    }
    std::error_code ec;
    const auto size = std::filesystem::file_size(platform::to_wide(path), ec);
    if (ec) {
        message = "This file is no longer available";
        return false;
    }
    if (size > 1024 * 1024) {
        message = "Cannot preview this file (binary, too large, or unreadable)";
        return false;
    }
    std::ifstream in(std::filesystem::path(platform::to_wide(path)), std::ios::binary);
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    if (out.find('\0') != std::string::npos) {
        message = "Binary file \xC2\xB7 no text preview";
        return false;
    }
    return true;
}

void SidePanels::load_preview(const std::string& mc, const std::string& root, const std::string& rel) {
    std::string text, message;
    if (read_text(mc, ui::path_text::join(root, rel), text, message) && text.size() > 400000) {
        text.resize(400000);
        text += "\n\xE2\x80\xA6 (file truncated)";
    }
    std::lock_guard lock(mutex);
    if (root == files_root && mc == files_machine && rel == preview_path) {
        preview_text = std::move(text);
        preview_message = std::move(message);
    }
}

void SidePanels::load_changes(const std::string& mc, const std::string& cwd, std::string open, bool closed) {
    const std::string top = top_of(mc, cwd);
    if (top.empty()) {
        std::lock_guard lock(mutex);
        if (cwd == changes_cwd && mc == changes_machine) {
            not_repo = true;
            repo_top.clear();
            changes.clear();
        }
        changes_loading = false;  // also when the folder changed meanwhile: the next load may start
        return;
    }
    bool ok = false;
    const auto st = status(mc, top, &ok);
    std::string error = ok ? std::string() : std::string("git status failed");
    bool has_head = false;
    git_out(mc, top, {L"rev-parse", L"--verify", L"HEAD"}, &has_head);
    Numstat counts;
    auto numstat = [&](std::vector<std::wstring> args) {
        add_numstat(git_out(mc, top, std::move(args)), counts);
    };
    if (has_head) {
        numstat({L"diff", L"HEAD", L"--numstat", L"-z", L"--no-renames"});
    } else {
        numstat({L"diff", L"--cached", L"--numstat", L"-z", L"--no-renames"});
        numstat({L"diff", L"--numstat", L"-z", L"--no-renames"});
    }
    std::vector<Change> list;
    bool more = false;
    for (const auto& [xy, path] : st) {
        if (list.size() >= 1000) {
            more = true;
            break;
        }
        Change c;
        c.letter = letter_of(xy);
        c.path = path;
        c.binary = counts.binary.contains(path);
        c.untracked = xy == "??" || (!has_head && xy.find('A') != std::string::npos);
        if (c.untracked) {
            std::string text, msg;
            if (read_text(mc, ui::path_text::join(top, path), text, msg))
                c.add = static_cast<int>(std::count(text.begin(), text.end(), '\n') +
                                         (!text.empty() && text.back() != '\n' ? 1 : 0));
        } else if (const auto it = counts.lines.find(path); it != counts.lines.end()) {
            c.add = it->second.first;
            c.del = it->second.second;
        }
        list.push_back(std::move(c));
    }
    const std::optional<Change> to_open = change_to_open(list, open, closed);
    {
        std::lock_guard lock(mutex);
        if (cwd != changes_cwd || mc != changes_machine) {
            changes_loading = false;
            return;
        }
        repo_top = top;
        not_repo = false;
        changes = std::move(list);
        changes_more = more;
        changes_error = error;
        changes_loading = false;
        if (!to_open) {
            if (!open.empty()) {
                open_diff.clear();
                diff.clear();
                diff_message.clear();
            }
            return;
        }
        open_diff = to_open->path;
    }
    load_diff(mc, top, *to_open);
}

std::string SidePanels::untab(const std::string& s) {
    std::string out;
    int col = 0;
    for (const char c : s) {
        if (c == '\t') {
            do {
                out += ' ';
                ++col;
            } while (col % 4 != 0);
        } else {
            out += c;
            if ((static_cast<unsigned char>(c) & 0xC0) != 0x80)
                ++col;
        }
    }
    return out.empty() ? std::string(" ") : out;
}

std::string SidePanels::cut(std::string s) {
    if (s.size() > 4000) {
        s.resize(4000);
        s += "\xE2\x80\xA6 (line truncated)";
    }
    return s;
}

void SidePanels::load_diff(const std::string& mc, const std::string& top, const Change& c) {
    std::vector<DiffRow> rows;
    std::string message;
    if (c.binary) {
        message = "Binary file changed";
    } else if (c.untracked) {
        std::string text, msg;
        if (!read_text(mc, ui::path_text::join(top, c.path), text, msg)) {
            message = msg.find("Binary") != std::string::npos ? "Binary file \xC2\xB7 no text diff" : msg;
        } else {
            rows = new_file_rows(std::move(text));
        }
    } else {
        bool ok = false;
        bool has_head = false;
        git_out(mc, top, {L"rev-parse", L"--verify", L"HEAD"}, &has_head);
        std::vector<std::wstring> args = {L"diff"};
        if (has_head)
            args.push_back(L"HEAD");
        for (const wchar_t* a : {L"--no-ext-diff", L"--no-textconv", L"--no-color", L"--"})
            args.push_back(a);
        args.push_back(platform::to_wide(c.path));
        const std::string out = git_out(mc, top, args, &ok);
        if (!ok) {
            message = "Cannot preview this diff (too large or unreadable)";
        } else {
            rows = diff_rows(out);
            if (rows.empty())
                message = "No text diff available";
        }
    }
    // The file's own text as it can be drawn: tabs as spaces, a long line cut. Git's lines stay as they are.
    for (DiffRow& r : rows)
        if (r.kind == DiffRow::kAdd || r.kind == DiffRow::kDel || r.kind == DiffRow::kContext)
            r.text = cut(untab(r.text));
    std::lock_guard lock(mutex);
    if (top == repo_top && c.path == open_diff) {
        diff = std::move(rows);
        diff_message = std::move(message);
    }
}

void SidePanels::watch(const std::string& dir) {
    watch_dir_ = dir;
    cv_.notify_all();
}

bool SidePanels::shown(Clock::time_point& last) {
    const auto now = Clock::now();
    const bool opened = now - last > kShownLately;
    last = now;
    watched_until_ = now + kShownLately;
    return opened;
}

std::string SidePanels::to_watch() const {
    return Clock::now() <= watched_until_ ? watch_dir_ : std::string();
}

// The first time, every 10 s, and when something in the folder changed, but for that not more than
// once a second however often it does (a build writes all the time).
bool SidePanels::due(Clock::time_point last, std::atomic<bool>& changed) {
    const auto since = Clock::now() - last;
    if (last != Clock::time_point{} && since <= std::chrono::seconds(10) &&
        (since <= std::chrono::seconds(1) || !changed))
        return false;
    changed = false;
    return true;
}

void SidePanels::folder_changed() {
    // Said once: the panel that has not read since then is going to.
    const bool files_new = !files_changed_.exchange(true);
    const bool changes_new = !changes_changed_.exchange(true);
    if ((files_new || changes_new) && wake)
        wake();  // the panel asks for what changed in its next frame
}

void SidePanels::post(Panel panel, std::function<void()> fn) {
    tasks_.push_back({panel, std::move(fn)});
    cv_.notify_all();
}

void SidePanels::task_failed(Panel panel, const char* what) {
    std::lock_guard lock(mutex);
    const std::string note = std::string("Could not read this folder: ") + what;
    if (panel == Panel::kFiles) {
        files_loading = false;
        files_error = note;
        if (!preview_path.empty() && preview_text.empty())
            preview_message = note;
    } else {
        changes_loading = false;
        committing = false;
        changes_error = note;
        if (!open_diff.empty() && diff.empty())
            diff_message = note;
    }
}

}  // namespace detail

}  // namespace agentdesk::desktop
