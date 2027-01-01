#include "host_main.hpp"

#include <chrono>
#include <fstream>
#include <functional>
#include <thread>
#include <utility>

#include "agentdesk/host/store.hpp"
#include "agentdesk/platform/ipc_transport.hpp"
#include "agentdesk/platform/system.hpp"

namespace agentdesk::host_main {

namespace {
ipc::ServerHandlers handlers_for(const std::shared_ptr<host::SessionManager>& manager) {
    ipc::ServerHandlers handlers;
    handlers.on_open = [manager](const ipc::ConnectionPtr& c) { manager->on_open(c); };
    handlers.on_message = [manager](const ipc::ConnectionPtr& c, std::string p) {
        manager->on_message(c, std::move(p));
    };
    handlers.on_close = [manager](const ipc::ConnectionPtr& c) { manager->on_close(c); };
    return handlers;
}
}  // namespace

void log_line(const std::filesystem::path& data_dir, const std::string& line) {
    std::ofstream(data_dir / "host.log", std::ios::app)
        << host::iso8601_now() << " pid=" << platform::current_pid() << ' ' << line << '\n';
}

std::filesystem::path resolve_data_dir(const std::filesystem::path& given) {
    return given.empty() ? platform::data_dir() : given;
}

std::string instance_lock_name(const std::string& pipe_name, bool custom_pipe) {
    return custom_pipe ? "host-test-" + std::to_string(std::hash<std::string>{}(pipe_name)) : "host";
}

std::unique_ptr<ipc::PipeServer> serve(const std::string& pipe_name,
                                       const std::shared_ptr<host::SessionManager>& manager,
                                       bool after_takeover) {
    const ipc::ServerHandlers handlers = handlers_for(manager);
    for (int attempt = 0;; ++attempt) {
        try {
            return std::make_unique<ipc::PipeServer>(pipe_name, handlers);
        } catch (const std::system_error& e) {
            if (!after_takeover || !platform::endpoint_in_use(e) || attempt >= 100)
                throw;
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
}

std::shared_ptr<host::SessionManager> take_over(const host::HostConfig& cfg, host::OldHost& old_host) {
    std::shared_ptr<host::SessionManager> manager;
    try {
        manager = host::receive_handover(cfg, old_host);
    } catch (const std::exception& e) {
        log_line(cfg.data_dir, std::string("takeover refused: ") + e.what());
        return nullptr;
    }
    if (!host::await_handover_go(old_host)) {
        manager->abandon_adopted();
        log_line(cfg.data_dir, "takeover abandoned: the old host kept its sessions");
        return nullptr;
    }
    manager->start_adopted();
    return manager;
}

void log_started(const host::HostConfig& cfg, const host::SessionManager& manager, bool taken_over,
                 const std::string& pty, const std::string& note) {
    log_line(cfg.data_dir, std::string(taken_over ? "took over" : "started") +
                               " instance=" + cfg.host_instance_id + " " + pty);
    if (!manager.owns_data())
        log_line(cfg.data_dir,
                 "another agent-host has this data folder: terminals are neither brought back "
                 "nor recorded instance=" +
                     cfg.host_instance_id);
    if (!note.empty())
        log_line(cfg.data_dir, note);
}

int log_fatal(const std::filesystem::path& data_dir, const std::exception& e) {
    log_line(data_dir, std::string("fatal: ") + e.what());
    const auto* os_error = dynamic_cast<const std::system_error*>(&e);
    return os_error != nullptr && platform::endpoint_in_use(*os_error) ? 3 : 1;
}

}  // namespace agentdesk::host_main
