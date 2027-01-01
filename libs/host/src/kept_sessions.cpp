// Kept terminals: SessionManager's part of bringing a terminal back after its processes were lost with
// the agent-host or the computer they ran on (design doc 7.12, ADR-49).
//
// What comes back is a new terminal with the same id in the same folder: a shell, which first starts the
// program again when that program had reported how (OSC 7577). Nothing else is ever run again: not the
// command the terminal was created with, and no process of an earlier agent-host is taken over.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include <algorithm>

#include "agentdesk/host/resume_launch.hpp"
#include "agentdesk/host/session_manager.hpp"
#include "agentdesk/platform/resume.hpp"
#include "agentdesk/platform/system.hpp"
#include "agentdesk/platform/text.hpp"
#include "host_os.hpp"

namespace agentdesk::host {

using protocol::ErrorCode;
using protocol::Request;
using protocol::Response;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

namespace {

constexpr auto kExitCheck = 500ms;
constexpr auto kCwdCheck = 2s;
// The programs of an agent-host that has just ended may take a moment to end with it.
constexpr auto kOwnersEnd = 2s;

std::int64_t wall_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

bool is_alive(const platform::ProcessIdentity& p) {
    const auto look = platform::look_at_process(p.pid);
    return look.presence == platform::ProcessLook::Presence::kAlive && look.identity == p;
}

// Whether the command may be used now: by the account that reported it, and not while its program is
// still there (it would run twice).
bool may_start(const ResumeState& s) {
    const ResumeCommand* c = s.choice();
    return c != nullptr && s.account == platform::resume_account() && !is_alive(c->owner);
}

std::string first_folder(std::initializer_list<std::string> candidates) {
    for (const auto& c : candidates) {
        std::error_code ec;
        if (!c.empty() && std::filesystem::is_directory(platform::to_wide(c), ec))
            return c;
    }
    return {};
}

}  // namespace

// Two hosts on one data folder (another pipe name, or another sign-in such as ssh) would each start the
// other's terminals again and write over its files. The first one has the folder until it ends.
bool SessionManager::own_data(std::chrono::milliseconds wait) {
    const auto deadline = Clock::now() + wait;
    for (;;) {
        try {
            data_lock_ = platform::InstanceLock::try_acquire_file(config_.data_dir / "host.lock");
        } catch (const std::exception&) {
            return true;  // this folder has no locks (some network drives)
        }
        if (data_lock_)
            return true;
        if (Clock::now() >= deadline)
            return false;
        std::this_thread::sleep_for(50ms);
    }
}

std::vector<Profile> SessionManager::shells_for_locked(const SessionRecord& record) const {
    std::vector<Profile> shells;
    for (const auto& p : profiles_) {
        if (!detail::is_plain_shell(p.executable, p.args) || validate_profile(p))
            continue;
        if (p.id == record.profile_id)
            return {p};
        shells.insert(p.id == record.shell ? shells.begin() : shells.end(), p);
    }
    return shells;
}

bool SessionManager::follows_folder_locked(const SessionRecord& record) const {
    const auto p = std::find_if(profiles_.begin(), profiles_.end(),
                                [&](const Profile& q) { return q.id == record.profile_id; });
    return p == profiles_.end() || detail::follows_folder(p->executable);
}

bool SessionManager::was_lost(const Managed& m, const SessionInfo& info) {
    if (!m.record.keep || m.ended_by_person)
        return false;
    // Ended by our own end or the computer's; or killed by a signal nobody here sent.
    return m.parked || platform::system_shutting_down() || (info.exit_signal && !info.stop_requested);
}

void SessionManager::schedule_locked(Managed& m) {
    const auto now = Clock::now();
    m.retry_at = now + m.retry.next(now);
}

void SessionManager::wait_to_start_locked(Managed& m, const SessionInfo& info) {
    if (m.waiting)
        return;
    m.waiting = true;
    m.bring_back.reset();
    if (m.resume) {
        m.bring_back = m.resume->state();
        // A signal that ended the first process itself, while all else is well, was meant for it.
        if (info.exit_signal && !m.parked && !platform::system_shutting_down())
            m.bring_back->lost(wall_ms(), platform::is_shutdown_signal(*info.exit_signal)
                                              ? std::nullopt
                                              : std::optional<std::uint32_t>(info.pid));
        m.resume.reset();
    }
    remove_resume_launch(resume_dir(), std::exchange(m.launch, {}));
    schedule_locked(m);
    save_commands_locked();
}

void SessionManager::forget_program_locked(Managed& m) {
    const bool had_any = m.resume || m.bring_back;
    m.resume.reset();
    m.bring_back.reset();
    m.waiting = false;
    remove_resume_launch(resume_dir(), std::exchange(m.launch, {}));
    if (had_any && m.record.keep)
        save_commands_locked();
}

void SessionManager::save_commands_locked() {
    if (handed_over_ || !owns_data_)
        return;  // another host's
    std::map<std::string, ResumeState> states;
    for (const auto& [id, m] : sessions_) {
        if (!m->record.keep)
            continue;
        ResumeState s = m->resume ? m->resume->state() : m->bring_back.value_or(ResumeState{});
        if (!s.empty())
            states[id] = std::move(s);
    }
    try {
        // Nothing is written where others could read or change it.
        if (!platform::is_private_folder(resume_dir()))
            states.clear();
        save_resume_states(resume_dir(), states);
    } catch (const std::exception&) {
        // Disk full or locked: those terminals come back with a shell, or an earlier command.
    }
}

bool SessionManager::load_kept() {
    const std::lock_guard lock(mutex_);
    bool any = false;
    for (const auto& [id, m] : sessions_) {
        // Starting: mark_orphans_lost() found it running, and kept.
        m->waiting = m->record.keep && m->record.process_state == "Starting";
        any |= m->waiting;
    }
    std::map<std::string, ResumeState> states;
    try {
        platform::create_private_folder(resume_dir());
        remove_resume_launches(resume_dir());  // the shells that were to take them are gone
        states = load_resume_states(resume_dir());
    } catch (const std::exception&) {
        // No commands then; the terminals still come back.
    }
    for (const auto& [id, m] : sessions_) {
        if (const auto it = states.find(id); m->waiting && it != states.end()) {
            it->second.lost(wall_ms(), std::nullopt);
            m->bring_back = std::move(it->second);
        }
    }
    return any;
}

void SessionManager::bring_back_all() {
    const std::lock_guard starting(starting_mutex_);
    std::vector<ManagedPtr> waiting;
    std::vector<platform::ProcessIdentity> owners;
    {
        const std::lock_guard lock(mutex_);
        for (const auto& [id, m] : sessions_) {
            if (!m->waiting)
                continue;
            waiting.push_back(m);
            if (const ResumeCommand* c = m->bring_back ? m->bring_back->choice() : nullptr)
                owners.push_back(c->owner);
        }
    }
    std::sort(waiting.begin(), waiting.end(),
              [](const auto& a, const auto& b) { return a->record.created_at < b->record.created_at; });
    const auto deadline = Clock::now() + kOwnersEnd;
    while (Clock::now() < deadline && !stopping_ && std::any_of(owners.begin(), owners.end(), is_alive))
        std::this_thread::sleep_for(50ms);
    for (const auto& m : waiting)
        start_again(m);
}

// One try at starting a waiting terminal again: what to start, then what came of it. Only the thread that
// runs start_again has it, so no lock guards it.
struct SessionManager::Restart {
    // Copied from the terminal under mutex_ (plan_restart).
    SessionRecord record;
    std::optional<ResumeState> saved;
    std::vector<Profile> shells;
    std::uint32_t run = 0;

    std::string folder;  // where its shell starts; empty when there is none

    // Written while it starts, so that they are right also when the start throws halfway.
    std::string launch;
    std::string cwd;
    std::string shell;   // the profile used
    bool tried = false;  // the program's command was used
    std::shared_ptr<ProgramResume> resume;
    std::shared_ptr<Session> session;
};

// starting_mutex_ is held by the caller all the way; mutex_ only inside the first and the last step.
void SessionManager::start_again(const ManagedPtr& m) {
    Restart r;
    if (!plan_restart(m, r))
        return;
    // Not under mutex_: a folder on a network drive may take a while to answer.
    r.folder =
        first_folder({r.record.last_cwd, r.record.cwd, platform::to_utf8(platform::home_dir().native())});
    if (!r.shells.empty() && !r.folder.empty())
        launch_restart(r);
    settle_restart(m, r);
}

// Takes mutex_ for all of it: the copies belong together.
bool SessionManager::plan_restart(const ManagedPtr& m, Restart& r) {
    const std::lock_guard lock(mutex_);
    if (!m->waiting || stopping_ || stopping_sessions_)
        return false;
    r.record = m->record;
    r.saved = m->bring_back;
    r.shells = shells_for_locked(r.record);
    r.run = m->run + 1;
    return true;
}

// Not under mutex_: starting a process takes time, and the new session's threads already report to the
// manager, which takes mutex_.
void SessionManager::launch_restart(Restart& r) {
    const auto dir = resume_dir();
    try {
        r.resume = ProgramResume::create(dir);
        r.session = start_with_program(r);
    } catch (const std::exception&) {
        // The program does not start: its shell may.
    }
    if (r.session)
        return;
    remove_resume_launch(dir, std::exchange(r.launch, {}));
    try {
        r.resume = ProgramResume::create(dir);
        r.session = start_shell_only(r);
    } catch (const std::exception&) {
        // Tried again later.
    }
}

// Not under mutex_ (launch_restart).
std::unique_ptr<Session> SessionManager::start_with_program(Restart& r) {
    const ResumeCommand* command = r.resume && r.saved && may_start(*r.saved) ? r.saved->choice() : nullptr;
    const auto wanted = command != nullptr ? resume_folder(*command, r.folder) : std::nullopt;
    const auto able = std::find_if(r.shells.begin(), r.shells.end(), [](const Profile& p) {
        return detail::can_run_helper(p.executable, p.args);
    });
    std::error_code ec;
    if (!wanted || able == r.shells.end() || !std::filesystem::is_regular_file(config_.ctl_path, ec))
        return nullptr;
    r.shell = able->id;
    r.cwd = *wanted;
    SessionConfig sc =
        session_config(*able, {}, r.record.id, r.cwd, r.record.cols, r.record.rows, r.resume.get());
    ResumeLaunch content{command->argv, r.cwd, {platform::to_utf8(able->executable.native())}};
    content.shell.insert(content.shell.end(), able->args.begin(), able->args.end());
    const auto dir = resume_dir();
    r.launch = write_resume_launch(dir, r.record.id, content);
    detail::run_helper_in_shell(sc.spec, config_.ctl_path, std::filesystem::absolute(dir) / r.launch,
                                command->ancestors.empty());
    // Higher than any of the terminal before it, so clients take its first screen as a new one.
    sc.engine.first_generation = static_cast<std::uint64_t>(wall_ms() / 1000);
    r.resume->mark_resumed(wall_ms());
    r.tried = true;
    return Session::start(std::move(sc), listener_for(r.record.id, r.run, r.resume));
}

// Not under mutex_ (launch_restart).
std::unique_ptr<Session> SessionManager::start_shell_only(Restart& r) {
    r.shell = r.shells.front().id;
    r.cwd = r.folder;
    SessionConfig sc = session_config(r.shells.front(), {}, r.record.id, r.cwd, r.record.cols, r.record.rows,
                                      r.resume.get());
    sc.engine.first_generation = static_cast<std::uint64_t>(wall_ms() / 1000);
    detail::add_folder_hook(sc.spec);
    return Session::start(std::move(sc), listener_for(r.record.id, r.run, r.resume));
}

// Takes mutex_ for all of it, and looks at `waiting` again: the terminal may have been ended meanwhile.
void SessionManager::settle_restart(const ManagedPtr& m, Restart& r) {
    std::shared_ptr<Session> unused;  // released outside mutex_
    const std::lock_guard lock(mutex_);
    if (!m->waiting || stopping_sessions_) {
        // Ended for good, or everything is stopping: this one never was.
        unused = std::move(r.session);
        remove_resume_launch(resume_dir(), r.launch);
        return;
    }
    if (!r.session) {
        // A command that nothing could be started for stays for the next try.
        if (r.tried)
            m->bring_back.reset();
        schedule_locked(*m);
        save_commands_locked();
        return;
    }
    unused = std::exchange(m->session, r.session);
    m->run = r.run;
    m->resume = std::move(r.resume);
    m->waiting = false;
    m->bring_back.reset();
    m->launch = r.launch;
    m->retry.started(Clock::now());
    m->cwd_checked_at_byte = 0;
    m->pending_task.clear();
    m->pending_reports.clear();
    m->record.cwd = r.cwd;
    m->record.profile_id = r.shell;
    m->record.exit_code.reset();
    // Everything it reported so far found the terminal still waiting.
    on_session_info_locked(r.record.id, *m, r.session->info());
    fanout_locked(r.record.id, *m, r.session->snapshot());
    persist_locked();
    save_commands_locked();
}

void SessionManager::look_after_kept() {
    const std::lock_guard starting(starting_mutex_);
    if (updating_ || handed_over_ || stopping_sessions_ || platform::system_shutting_down())
        return;
    const auto now = Clock::now();
    struct Look {
        ManagedPtr managed;
        std::shared_ptr<Session> session;
        std::shared_ptr<ProgramResume> resume;
        std::uint64_t bytes = 0;
        bool cwd = false;
        bool own_folder = false;
    };
    std::vector<Look> running;
    std::vector<ManagedPtr> due;
    const bool exits = now >= next_exit_check_;
    const bool folders = now >= next_cwd_check_;
    {
        std::lock_guard lock(mutex_);
        for (const auto& [id, m] : sessions_) {
            if (m->waiting) {
                if (now >= m->retry_at)
                    due.push_back(m);
                continue;
            }
            if (!m->session || (!exits && !folders))
                continue;
            const auto info = m->session->info();
            // A folder changes only by something that also prints: a prompt at least.
            if (info.process_state == ProcessState::kRunning || info.process_state == ProcessState::kStopping)
                running.push_back(
                    {m, m->session, m->resume, info.bytes_from_program,
                     folders && m->record.keep && info.bytes_from_program != m->cwd_checked_at_byte,
                     follows_folder_locked(m->record)});
        }
    }
    if (exits)
        next_exit_check_ = now + kExitCheck;
    if (folders)
        next_cwd_check_ = now + kCwdCheck;
    // Processes are looked at without mutex_: that takes a moment each.
    bool commands_changed = false;
    bool records_changed = false;
    for (auto& r : running) {
        if (exits && r.resume)
            commands_changed |= r.resume->check_exits(wall_ms());
        if (!r.cwd)
            continue;
        const std::string cwd = r.session->folder(!r.own_folder);
        const auto snapshot = r.session->snapshot();
        std::lock_guard lock(mutex_);
        r.managed->cwd_checked_at_byte = r.bytes;
        SessionRecord& record = r.managed->record;
        if ((!cwd.empty() && cwd != record.last_cwd) || snapshot->cols != record.cols ||
            snapshot->rows != record.rows) {
            if (!cwd.empty())
                record.last_cwd = cwd;
            record.cols = snapshot->cols;
            record.rows = snapshot->rows;
            records_changed = true;
        }
    }
    for (const auto& m : due) {
        try {
            start_again(m);
        } catch (const std::exception&) {
            // One that cannot be started must not hold up the others.
            const std::lock_guard lock(mutex_);
            schedule_locked(*m);
        }
    }
    if (commands_changed || records_changed) {
        std::lock_guard lock(mutex_);
        if (commands_changed)
            save_commands_locked();
        if (records_changed)
            persist_locked();
    }
}

Response SessionManager::do_keep(const Request& req) {
    std::optional<Response> err;
    const auto m = resolve(req, err);
    if (!m)
        return *err;
    const auto keep = req.params.find("keep");
    if (keep == req.params.end() || !keep->is_boolean())
        return protocol::fail(req.id, ErrorCode::kBadRequest, "keep must be true or false");
    std::lock_guard lock(mutex_);
    if (m->ended_by_person ||
        (!m->waiting && (!m->session || m->session->info().process_state == ProcessState::kExited)))
        return protocol::fail(req.id, ErrorCode::kNotFound, "session has ended");
    m->record.keep = keep->get<bool>();
    m->record.shell = req.params.value("shell", m->record.shell);
    m->cwd_checked_at_byte = 0;  // its folder is looked up soon
    if (!m->record.keep && m->waiting) {
        m->record.process_state = m->last_process_state = "Lost";
        forget_program_locked(*m);
    }
    save_commands_locked();
    persist_locked();
    return protocol::ok(req.id, {{"keep", m->record.keep}});
}

}  // namespace agentdesk::host
