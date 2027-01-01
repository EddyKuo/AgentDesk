#pragma once

// SessionManager: the host side of IPC protocol v1. Owns the session table, answers requests,
// fans screen updates out to clients and persists session metadata.

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "agentdesk/host/program_resume.hpp"
#include "agentdesk/host/retry_wait.hpp"
#include "agentdesk/host/session.hpp"
#include "agentdesk/host/store.hpp"
#include "agentdesk/ipc/pipe.hpp"
#include "agentdesk/platform/ipc_transport.hpp"
#include "agentdesk/protocol/messages.hpp"

namespace agentdesk::host {

struct HostConfig {
    std::filesystem::path data_dir;     // profiles.json, sessions.json, resume/ (private)
    std::filesystem::path ctl_path;     // agentctl.exe advertised to children (AGENTDESK_CTL)
    std::string pipe_name;              // AGENTDESK_PIPE (UTF-8)
    std::string host_instance_id;       // changes on every host start (design doc 4.3)
    std::string host_version;           // agent-host's version, said in hello (Settings > Updates)
    std::function<void()> on_shutdown;  // host.shutdown accepted
    std::chrono::milliseconds request_dedupe_window{std::chrono::minutes(10)};  // design doc 3.7
    // ---- self-update (design doc 7.4 OQ-09, `agentctl update`)
    // Instance ids whose sessions this host took over, newest last (said in hello as
    // "succeeds", so a client keeps those sessions instead of calling them Lost).
    std::vector<std::string> succeeds;
    // host.update went through: the new host holds every session. main stops serving, waits for
    // the reply to leave, then calls finish_handover() and exits without stopping anything.
    std::function<void()> on_handed_over;
};

// The new host's side of a handover (receive_handover, await_handover_go) is declared in
// agentdesk/host/handover.hpp, which differs per system.

// Owns all sessions of one host and implements IPC protocol v1 (design doc 3.7).
//
// Locking rule: mutex_ guards the session table and subscribers. Session actor threads call
// back into the manager (snapshot/info listeners) and take mutex_, so while holding mutex_ we
// never call a blocking Session method (history(), wait_exit()) or destroy a Session.
// Code that uses a Session after releasing mutex_ copies Managed::session while holding it.
class SessionManager {
public:
    explicit SessionManager(HostConfig config);
    ~SessionManager();
    SessionManager(const SessionManager&) = delete;
    SessionManager& operator=(const SessionManager&) = delete;

    void on_open(const ipc::ConnectionPtr& conn);
    void on_message(const ipc::ConnectionPtr& conn, std::string payload);
    void on_close(const ipc::ConnectionPtr& conn);

    [[nodiscard]] std::size_t running_session_count() const;
    void stop_all();  // force stop every running session (host exit)
    // Releases Session objects of all but the newest exited sessions (not on actor threads).
    void prune_exited();

    // ---- self-update (design doc 7.4 OQ-09)
    // The new host: the takeover is final; sessions start reading, writing and watching.
    void start_adopted();
    // The new host: the takeover did not go through; let go of every adopted session without
    // ending it (the old host still owns them).
    void abandon_adopted();
    // The old host, after on_handed_over: let go of every session without ending it, then tell
    // the new host to go.
    void finish_handover();
    [[nodiscard]] bool handed_over() const noexcept { return handed_over_; }
    // False when another host has the data folder: this one brings nothing back and records nothing.
    [[nodiscard]] bool owns_data() const noexcept { return owns_data_; }

private:
    // receive_handover (handover.cpp, handover_posix.cpp) builds the manager through this.
    friend struct HandoverAccess;
    struct Adopting {};
    SessionManager(HostConfig config, Adopting);
    struct Subscriber {
        std::weak_ptr<ipc::Connection> conn;
        std::shared_ptr<const terminal::ScreenSnapshot> last;
        bool needs_snapshot = false;
    };
    struct Managed {
        SessionRecord record;
        // null for Lost records from a previous host. Shared: a request that uses it without
        // mutex_ (history, input, wait) copies it under mutex_, so prune_exited cannot destroy
        // it underneath; the last copy is always dropped outside mutex_.
        std::shared_ptr<Session> session;
        std::optional<std::uint64_t> controller;
        std::map<std::uint64_t, Subscriber> subscribers;
        std::string last_process_state;
        // First message for an agent (session.create "task"): sent once it reports Idle, or at
        // task_after when it reports nothing (see kTaskFallback in session_manager.cpp).
        std::string pending_task;
        std::chrono::steady_clock::time_point task_after{};
        // Reports from sub-agents, delivered when this agent is not busy (session.report).
        std::vector<std::string> pending_reports;
        // The state history kept once prune_exited released the Session (session.timeline shows
        // ended sessions for a day; the record itself is bounded with the others).
        Session::Timeline ended_timeline;

        // Which of its Session objects is current: a kept terminal gets another one when it is
        // started again, and what the old one still reports must not count.
        std::uint32_t run = 0;

        // ---- kept terminals (record.keep; kept_sessions.cpp, design doc 7.12)
        // What its programs report to come back with. null once it ended for good, and when this
        // account or the data folder does not qualify.
        std::shared_ptr<ProgramResume> resume;
        // Its process is gone but the terminal is not: a new one is started at retry_at.
        // `session` is then null or the ended one.
        bool waiting = false;
        std::optional<ResumeState> bring_back;  // while waiting: what to start instead of a shell
        std::chrono::steady_clock::time_point retry_at{};
        RetryWait retry;
        std::string launch;                     // the file its shell was told to take the command from
        bool parked = false;                    // this host is stopping, and ends it only for that
        bool ended_by_person = false;           // force-stopped on request: not a loss
        std::uint64_t cwd_checked_at_byte = 0;  // bytes_from_program when last_cwd was read
    };
    using ManagedPtr = std::shared_ptr<Managed>;

    protocol::Response dispatch(const ipc::ConnectionPtr& conn, const protocol::Request& req);
    protocol::Response do_hello(const protocol::Request& req);
    protocol::Response do_profile_list(const protocol::Request& req);
    protocol::Response do_create(const protocol::Request& req);
    protocol::Response do_list(const protocol::Request& req);
    protocol::Response do_get(const protocol::Request& req);
    protocol::Response do_attach(const ipc::ConnectionPtr& conn, const protocol::Request& req);
    protocol::Response do_detach(const ipc::ConnectionPtr& conn, const protocol::Request& req);
    protocol::Response do_input(const ipc::ConnectionPtr& conn, const protocol::Request& req);
    protocol::Response do_resize(const ipc::ConnectionPtr& conn, const protocol::Request& req);
    protocol::Response do_stop(const protocol::Request& req);
    protocol::Response do_snapshot(const ipc::ConnectionPtr& conn, const protocol::Request& req);
    protocol::Response do_history(const protocol::Request& req);
    protocol::Response do_image(const protocol::Request& req);
    protocol::Response do_state_report(const protocol::Request& req);
    protocol::Response do_shutdown(const protocol::Request& req);
    protocol::Response do_ui_state_get(const ipc::ConnectionPtr& conn, const protocol::Request& req);
    protocol::Response do_ui_state_set(const ipc::ConnectionPtr& conn, const protocol::Request& req);
    protocol::Response do_worktree_add(const protocol::Request& req);
    protocol::Response do_fs_list(const protocol::Request& req);
    protocol::Response do_fs_read(const protocol::Request& req);
    protocol::Response do_git_run(const protocol::Request& req);
    protocol::Response do_wait(const protocol::Request& req);
    protocol::Response do_label(const protocol::Request& req);
    protocol::Response do_report(const protocol::Request& req);
    // session.keep {session, keep, shell?}: whether the terminal comes back (kept_sessions.cpp).
    protocol::Response do_keep(const protocol::Request& req);
    // session.timeline {session?, since_ms?}: when each session's agent and process states
    // changed (times and states only).
    protocol::Response do_timeline(const protocol::Request& req);
    // host.update {exe}: hands every session to a new agent-host (handover.cpp).
    protocol::Response do_update(const protocol::Request& req);
    // `kept`: terminals the last agent-host left are to be started (bring_back_all).
    void start_maintenance(bool kept);
    // Delivers due tasks and reports (maintenance thread, every 200 ms).
    void deliver_pending();

    // Resolves "session" (UUID or unique name). Sets `error` on failure. Takes mutex_.
    ManagedPtr resolve(const protocol::Request& req, std::optional<protocol::Response>& error);
    protocol::Json describe(const Managed& m) const;  // mutex_ held
    // The callbacks a session `id` reports through (fanout, on_session_info, `resume`); `run` is
    // Managed::run.
    SessionListener listener_for(const std::string& id, std::uint32_t run,
                                 std::shared_ptr<ProgramResume> resume);
    // Why a request that needs the program of `m` cannot have it: Lost, or not started again yet.
    [[nodiscard]] static protocol::Response no_session(const protocol::Request& req, const Managed& m);
    // How a session's program starts, without the folder hook: the profile's program and arguments
    // plus `extra`, the size, and the variables that let it reach agentctl and report a command.
    [[nodiscard]] SessionConfig session_config(const Profile& profile, const std::vector<std::string>& extra,
                                               const std::string& session_id, const std::string& cwd,
                                               int cols, int rows, const ProgramResume* resume) const;
    void fanout_locked(const std::string& id, Managed& m,
                       const std::shared_ptr<const terminal::ScreenSnapshot>& snap);
    void on_session_info_locked(const std::string& id, Managed& m, const SessionInfo& info);
    // Sends a full snapshot as chunked "screen.snapshot" events. mutex_ held.
    bool send_snapshot(ipc::Connection& conn, const std::string& session_id,
                       const terminal::ScreenSnapshot& snap, bool droppable, std::string& snapshot_id);
    void persist_locked();

    // ---- kept terminals (kept_sessions.cpp, design doc 7.12, ADR-49). None of these takes over a
    // process: a kept terminal always gets new ones.
    [[nodiscard]] std::filesystem::path resume_dir() const { return config_.data_dir / "resume"; }
    // Whether this host is the one whose terminals sessions.json and resume/ are about, waiting `wait`
    // for the host before it to end. Another host's are neither brought back nor written.
    [[nodiscard]] bool own_data(std::chrono::milliseconds wait);
    // Constructor: marks the kept terminals the last agent-host left (record state Starting) as waiting
    // and reads their commands. True when there are any.
    bool load_kept();
    // Maintenance thread, first thing: starts them.
    void bring_back_all();
    // Starts a waiting terminal's shell again, with its program when it has a command, or schedules
    // the next try. Not under mutex_; starting_mutex_ held.
    void start_again(const ManagedPtr& m);
    // ---- its steps, in order; starting_mutex_ held throughout
    struct Restart;
    // Copies what the start needs; false when the terminal is not to be started (any more). Takes mutex_.
    [[nodiscard]] bool plan_restart(const ManagedPtr& m, Restart& r);
    // Starts its program in a shell, else the shell alone; `r.session` stays null when neither starts.
    // Not under mutex_.
    void launch_restart(Restart& r);
    // nullptr when there is no program to start or nothing to do it; throws when the start fails. Not
    // under mutex_.
    [[nodiscard]] std::unique_ptr<Session> start_with_program(Restart& r);
    // Throws when the start fails. Not under mutex_.
    [[nodiscard]] std::unique_ptr<Session> start_shell_only(Restart& r);
    // Makes the new session the terminal's, or schedules the next try. Takes mutex_.
    void settle_restart(const ManagedPtr& m, Restart& r);
    // The shells a kept terminal can come back with, best first: its own profile alone when that is
    // one, else the one its client asked for, then the others. mutex_ held.
    [[nodiscard]] std::vector<Profile> shells_for_locked(const SessionRecord& record) const;
    // Whether the terminal's process itself is in the folder its shell shows (host_os.hpp). mutex_ held.
    [[nodiscard]] bool follows_folder_locked(const SessionRecord& record) const;
    // Whether a kept terminal whose process ended this way was lost rather than finished. mutex_ held.
    [[nodiscard]] static bool was_lost(const Managed& m, const SessionInfo& info);
    void wait_to_start_locked(Managed& m, const SessionInfo& info);
    static void schedule_locked(Managed& m);
    // The terminal ended for good: its command goes. mutex_ held.
    void forget_program_locked(Managed& m);
    // Writes the kept terminals' commands to resume/. mutex_ held.
    void save_commands_locked();
    // Maintenance thread: programs that ended, folders that changed, terminals waiting to start.
    void look_after_kept();
    void load_profiles();
    void save_profiles(const std::filesystem::path& file);

    HostConfig config_;
    std::unique_ptr<platform::InstanceLock> data_lock_;
    bool owns_data_ = false;  // set before the maintenance thread starts
    mutable std::mutex mutex_;
    std::map<std::string, ManagedPtr> sessions_;
    std::vector<Profile> profiles_;
    std::set<std::string> detected_profiles_;  // profiles.json "detected"
    struct Dedupe {
        std::chrono::steady_clock::time_point at;
        protocol::Response response;
    };
    std::map<std::string, Dedupe> dedupe_;
    std::uint64_t next_snapshot_id_ = 1;
    // Shared UI document (spaces, tabs, splits): opaque to the host, newest write wins, every
    // watching client gets "ui.state" when it changes. It lives in the host so that every window
    // and every reconnect sees the same layout.
    nlohmann::json ui_state_ = nlohmann::json::object();
    std::uint64_t ui_state_rev_ = 0;
    bool ui_state_loaded_ = false;
    std::map<std::uint64_t, std::weak_ptr<ipc::Connection>> ui_watchers_;
    std::atomic<bool> stopping_{false};
    std::atomic<bool> stopping_sessions_{false};  // stop_all() ran: nothing is started any more
    std::thread maintenance_;
    std::promise<void> brought_back_;                          // bring_back_all is through
    std::chrono::steady_clock::time_point next_exit_check_{};  // maintenance thread
    std::chrono::steady_clock::time_point next_cwd_check_{};   // maintenance thread
    // Held while waiting terminals are started, so a handover never sees half of it.
    std::mutex starting_mutex_;

    // ---- self-update (design doc 7.4 OQ-09)
    // An update is under way: requests that change anything wait it out (kOverloaded,
    // retryable), nothing is delivered, nothing pruned.
    std::atomic<bool> updating_{false};
    std::atomic<bool> handed_over_{false};
    std::mutex update_mutex_;  // one host.update at a time
    // The new host and the sessions it was handed; the handles it is reached by differ per system
    // (handover.cpp, handover_posix.cpp).
    struct Successor;
    struct SuccessorDeleter {
        void operator()(Successor* p) const noexcept;
    };
    std::unique_ptr<Successor, SuccessorDeleter> successor_;
};

}  // namespace agentdesk::host
