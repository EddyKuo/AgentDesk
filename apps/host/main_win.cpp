// agent-host.exe: per-user background process that owns every session (design doc 2.1, 2.2).
// Not a Windows Service; runs as the logged-in user. Exits on host.shutdown, or after handing
// every session to a newer agent-host (host.update, design doc 7.4 OQ-09).
//   agent-host.exe [--pipe NAME] [--data-dir DIR]
//   agent-host.exe --version                          "agent-host <version>" (agentctl update)
//   agent-host.exe --takeover IN,OUT,OLD [--pipe NAME] [--data-dir DIR]
//       started by a running host's host.update: adopts its sessions (handover.cpp)
#include <windows.h>
// shellapi.h needs windows.h first.
#include <chrono>
#include <filesystem>
#include <memory>
#include <string>
#include <system_error>
#include <thread>

#include <shellapi.h>

#include "agentdesk/host/handover.hpp"
#include "agentdesk/host/session_manager.hpp"
#include "agentdesk/host/store.hpp"
#include "agentdesk/ipc/host_launcher.hpp"
#include "agentdesk/ipc/pipe.hpp"
#include "agentdesk/platform/ipc_transport.hpp"
#include "agentdesk/platform/pty.hpp"
#include "agentdesk/platform/system.hpp"
#include "agentdesk/platform/win/error.hpp"
#include "agentdesk/platform/win/unique_handle.hpp"
#include "host_main.hpp"

namespace {

namespace win = agentdesk::platform::win;
namespace host = agentdesk::host;
namespace ipc = agentdesk::ipc;
namespace common = agentdesk::host_main;

struct HostArgs {
    std::string pipe_name;
    std::filesystem::path data_dir;
    std::wstring takeover;  // "IN,OUT,OLD" handle values from the old host, or empty
    std::string note;       // the launcher's, for host.log
    bool version = false;
};

HostArgs parse_command_line() {
    HostArgs a;
    int argc = 0;
    LPWSTR* argv = ::CommandLineToArgvW(::GetCommandLineW(), &argc);
    for (int i = 1; argv != nullptr && i < argc; ++i) {
        const std::wstring arg = argv[i];
        if (arg == L"--pipe" && i + 1 < argc)
            a.pipe_name = win::to_utf8(argv[++i]);
        else if (arg == L"--data-dir" && i + 1 < argc)
            a.data_dir = argv[++i];
        else if (arg == L"--takeover" && i + 1 < argc)
            a.takeover = argv[++i];
        else if (arg == L"--note" && i + 1 < argc)
            a.note = win::to_utf8(argv[++i]);
        else if (arg == L"--version")
            a.version = true;
    }
    ::LocalFree(argv);
    return a;
}

// Like agent-ui --version: written to the stdout handle it was given (no console of its own).
int print_version() {
    const std::string line = std::string("agent-host ") + AGENTDESK_VERSION_STRING + "\n";
    DWORD written = 0;
    ::WriteFile(::GetStdHandle(STD_OUTPUT_HANDLE), line.data(), static_cast<DWORD>(line.size()), &written,
                nullptr);
    return 0;
}

// The program file the old host ran from may have been moved aside as agent-host.exe.old
// (agentctl update); it can go once that host has exited.
void remove_old_exe_after(std::shared_ptr<host::OldHost> old_host) {
    std::thread([old = std::move(old_host)] {
        old->wait_exit(std::chrono::seconds(60));
        std::error_code ec;
        std::filesystem::remove(ipc::sibling_executable("agent-host").concat(".old"), ec);
    }).detach();
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    const HostArgs args = parse_command_line();
    if (args.version)
        return print_version();
    const bool custom_pipe = !args.pipe_name.empty();
    const std::string pipe_name = custom_pipe ? args.pipe_name : ipc::default_pipe_name();
    const std::filesystem::path data_dir = common::resolve_data_dir(args.data_dir);
    std::filesystem::create_directories(data_dir);
    const bool taking_over = !args.takeover.empty();

    // One host per user and logon session (design doc 2.2 step 2). A second one just exits;
    // its launcher then connects to the existing host. A host taking over from the running one
    // shares the name until that one exits.
    const std::string lock_name = common::instance_lock_name(pipe_name, custom_pipe);
    const auto instance = agentdesk::platform::InstanceLock::try_acquire(lock_name, taking_over);
    if (!instance)
        return 0;

    win::UniqueHandle shutdown(::CreateEventW(nullptr, TRUE, FALSE, nullptr));
    host::HostConfig cfg;
    const bool bundled_conpty = agentdesk::platform::pty_capabilities().answers_osc7501_query;
    cfg.data_dir = data_dir;
    cfg.ctl_path = ipc::sibling_executable("agentctl");
    cfg.pipe_name = pipe_name;
    cfg.host_instance_id = host::new_uuid();
    cfg.host_version = AGENTDESK_VERSION_STRING;
    cfg.on_shutdown = [ev = shutdown.get()] { ::SetEvent(ev); };
    cfg.on_handed_over = [ev = shutdown.get()] { ::SetEvent(ev); };

    try {
        std::shared_ptr<host::SessionManager> manager;
        std::shared_ptr<host::OldHost> old_host;
        if (taking_over) {
            old_host = host::OldHost::from_takeover(win::to_utf8(args.takeover));
            manager = common::take_over(cfg, *old_host);
            if (!manager)
                return 1;
        } else {
            manager = std::make_shared<host::SessionManager>(cfg);
        }
        auto server = common::serve(pipe_name, manager, taking_over);
        common::log_started(cfg, *manager, taking_over, bundled_conpty ? "conpty=bundled" : "conpty=inbox",
                            args.note);
        if (old_host)
            remove_old_exe_after(std::move(old_host));
        ::WaitForSingleObject(shutdown.get(), INFINITE);
        // Let the shutdown (or host.update) response reach the client before tearing down the pipe.
        ::Sleep(200);
        server->stop();
        if (manager->handed_over()) {
            // Every session belongs to the new host: let go without stopping anything.
            manager->finish_handover();
            common::log_line(data_dir, "handed over instance=" + cfg.host_instance_id);
            return 0;
        }
        manager->stop_all();
        common::log_line(data_dir, "stopped instance=" + cfg.host_instance_id);
    } catch (const std::exception& e) {
        return common::log_fatal(data_dir, e);
    }
    return 0;
}
