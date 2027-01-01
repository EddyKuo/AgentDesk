// agent-host on macOS (ADR-30): the per-user background process that owns every session (design
// doc 2.1, 2.2). Runs as the logged-in user in its own session, detached from whoever started it.
// Exits on host.shutdown, or after handing every session to a newer agent-host (host.update).
//   agent-host [--pipe PATH] [--data-dir DIR]
//   agent-host --version                          "agent-host <version>" (agentctl update)
//   agent-host --print-environment                its environment, NUL-terminated entries
//                                                 (platform::login_environment)
//   agent-host --takeover OLD_PID [--pipe PATH] [--data-dir DIR]
//       started by a running host's host.update with the handover channel as fd 3
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <system_error>
#include <thread>

#include <unistd.h>

extern char** environ;  // NOLINT(readability-redundant-declaration): not declared by unistd.h on macOS

#include "agentdesk/host/handover.hpp"
#include "agentdesk/host/session_manager.hpp"
#include "agentdesk/host/store.hpp"
#include "agentdesk/ipc/host_launcher.hpp"
#include "agentdesk/ipc/pipe.hpp"
#include "agentdesk/platform/ipc_transport.hpp"
#include "agentdesk/platform/system.hpp"
#include "host_main.hpp"

namespace {

namespace host = agentdesk::host;
namespace ipc = agentdesk::ipc;
namespace common = agentdesk::host_main;
namespace platform = agentdesk::platform;

struct HostArgs {
    std::string pipe_name;
    std::filesystem::path data_dir;
    std::string takeover;  // the old host's pid, when taking over
    std::string note;      // the launcher's, for host.log
    bool version = false;
    bool print_environment = false;
};

HostArgs parse_command_line(int argc, char** argv) {
    HostArgs a;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--pipe" && i + 1 < argc)
            a.pipe_name = argv[++i];
        else if (arg == "--data-dir" && i + 1 < argc)
            a.data_dir = argv[++i];
        else if (arg == "--takeover" && i + 1 < argc)
            a.takeover = argv[++i];
        else if (arg == "--note" && i + 1 < argc)
            a.note = argv[++i];
        else if (arg == "--print-environment")
            a.print_environment = true;
        else if (arg == "--version")
            a.version = true;
    }
    return a;
}

int print_environment() {
    for (char** e = environ; e != nullptr && *e != nullptr; ++e)
        std::fwrite(*e, 1, std::strlen(*e) + 1, stdout);
    return std::fflush(stdout) == 0 ? 0 : 1;
}

// Set by host.shutdown / host.update or a signal; main waits for it.
struct Shutdown {
    std::mutex mutex;
    std::condition_variable cv;
    bool requested = false;
    void request() {
        {
            std::lock_guard lock(mutex);
            requested = true;
        }
        cv.notify_all();
    }
    void wait() {
        std::unique_lock lock(mutex);
        cv.wait(lock, [&] { return requested; });
    }
};

}  // namespace

int main(int argc, char** argv) {
    const HostArgs args = parse_command_line(argc, argv);
    if (args.version) {
        std::printf("agent-host %s\n", AGENTDESK_VERSION_STRING);
        return 0;
    }
    if (args.print_environment)
        return print_environment();
    // A client that goes away mid-write must not kill the host; sockets also use SO_NOSIGPIPE.
    std::signal(SIGPIPE, SIG_IGN);
    // Started from a terminal (developers): a hang-up there must not end the sessions.
    std::signal(SIGHUP, SIG_IGN);

    const bool custom_pipe = !args.pipe_name.empty();
    const std::string pipe_name = custom_pipe ? args.pipe_name : ipc::default_pipe_name();
    const std::filesystem::path data_dir = common::resolve_data_dir(args.data_dir);
    std::filesystem::create_directories(data_dir);
    const bool taking_over = !args.takeover.empty();

    // One host per user (design doc 2.2 step 2). A second one just exits; its launcher then
    // connects to the existing host. A host taking over from the running one waits for its lock.
    const std::string lock_name = common::instance_lock_name(pipe_name, custom_pipe);
    std::unique_ptr<platform::InstanceLock> instance = platform::InstanceLock::try_acquire(lock_name);
    if (!instance && !taking_over)
        return 0;

    Shutdown shutdown;
    host::HostConfig cfg;
    cfg.data_dir = data_dir;
    cfg.ctl_path = ipc::sibling_executable("agentctl");
    cfg.pipe_name = pipe_name;
    cfg.host_instance_id = host::new_uuid();
    cfg.host_version = AGENTDESK_VERSION_STRING;
    cfg.on_shutdown = [&shutdown] { shutdown.request(); };
    cfg.on_handed_over = [&shutdown] { shutdown.request(); };

    try {
        std::shared_ptr<host::SessionManager> manager;
        if (taking_over) {
            const auto old_host = host::OldHost::from_takeover(args.takeover);
            manager = common::take_over(cfg, *old_host);
            if (!manager)
                return 1;
            // The old host has exited or is about to: its lock becomes ours.
            for (int i = 0; i < 100 && !instance; ++i) {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                instance = platform::InstanceLock::try_acquire(lock_name);
            }
        } else {
            manager = std::make_shared<host::SessionManager>(cfg);
        }
        auto server = common::serve(pipe_name, manager, taking_over);
        common::log_started(cfg, *manager, taking_over, "pty=posix", args.note);
        if (taking_over) {
            std::error_code ec;
            std::filesystem::remove(ipc::sibling_executable("agent-host").concat(".old"), ec);
        }
        shutdown.wait();
        // Let the shutdown (or host.update) response reach the client before tearing down the socket.
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        if (manager->handed_over()) {
            // The new host listens on the same path once we let go: do not unlink it under it.
            server->stop();
            manager->finish_handover();
            common::log_line(data_dir, "handed over instance=" + cfg.host_instance_id);
            server.release();  // NOLINT: its destructor would remove the new host's socket file
            return 0;
        }
        server->stop();
        manager->stop_all();
        common::log_line(data_dir, "stopped instance=" + cfg.host_instance_id);
    } catch (const std::exception& e) {
        return common::log_fatal(data_dir, e);
    }
    return 0;
}
