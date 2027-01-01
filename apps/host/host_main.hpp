#pragma once

// What agent-host does the same way on every system; main_win.cpp and main_posix.cpp are its entry
// points (ADR-30).

#include <filesystem>
#include <memory>
#include <string>
#include <system_error>

#include "agentdesk/host/handover.hpp"
#include "agentdesk/host/session_manager.hpp"
#include "agentdesk/ipc/pipe.hpp"

namespace agentdesk::host_main {

// One line in <data>/host.log. Diagnostics only: ids, event types, error codes, never input text or
// the environment (design doc 3.9).
void log_line(const std::filesystem::path& data_dir, const std::string& line);

// --data-dir when given, else platform::data_dir() (AGENTDESK_DATA_DIR, or the user's own folder).
std::filesystem::path resolve_data_dir(const std::filesystem::path& given);

// The instance lock of the host serving `pipe_name`: one per user, plus one per --pipe name.
std::string instance_lock_name(const std::string& pipe_name, bool custom_pipe);

// Serves `manager` on `pipe_name`. After a takeover the old host lets go of the name just before it
// says "go", so a name in use is tried again for 10 s; otherwise it throws std::system_error.
std::unique_ptr<ipc::PipeServer> serve(const std::string& pipe_name,
                                       const std::shared_ptr<host::SessionManager>& manager,
                                       bool after_takeover);

// The new host's side of host.update: adopts the old host's sessions and waits for its "go".
// nullptr when the takeover did not go through (logged); the old host then keeps everything.
std::shared_ptr<host::SessionManager> take_over(const host::HostConfig& cfg, host::OldHost& old_host);

// host.log's lines for a host that is up. `pty`: what it runs terminals in ("conpty=bundled"); `note`:
// the launcher's, or empty.
void log_started(const host::HostConfig& cfg, const host::SessionManager& manager, bool taken_over,
                 const std::string& pty, const std::string& note);

// Logs what ended the host; its exit code: 3 when another server owns the endpoint, else 1.
int log_fatal(const std::filesystem::path& data_dir, const std::exception& e);

}  // namespace agentdesk::host_main
