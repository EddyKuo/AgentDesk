#pragma once

// Child processes that are not terminals (git, version checks, ssh bridges, starting agent-host):
// the platform-neutral interface (docs/design/platform-abstraction.md 5.2).

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace agentdesk::platform {

struct ProcessSpec {
    std::filesystem::path executable;                  // started directly, never through a shell
    std::vector<std::string> args;                     // UTF-8, argv[1..]
    std::filesystem::path cwd;                         // empty: inherit
    std::map<std::string, std::string> env_overrides;  // empty value removes the variable
    bool clean_environment = false;  // env_overrides is the whole environment: nothing of ours
    bool pipe_stdin = false;
    bool pipe_stdout = true;
    bool pipe_stderr = false;   // stderr in a pipe of its own (ssh, git explain failures there)
    bool merge_stderr = false;  // stderr into the stdout pipe (neither: to the null device)
    // ~Process ends it and what it started, and so does our own end (Windows: a kill-on-close job;
    // macOS: its own process group, ended by ~Process only). false: it may outlive us.
    bool end_with_parent = true;
    // kill() ends what it started too, even when that may outlive us. Always so with
    // end_with_parent; without either, kill() ends the child alone.
    bool kill_tree = false;
    // Away from the terminal we were started in, so nothing it runs can prompt there or be stopped
    // by it (macOS: a session of its own; Windows children never share our console).
    bool own_session = false;
};

// A child with optional pipes. It inherits nothing but the pipes it asked for.
class Process {
public:
    // Throws std::invalid_argument for an executable that cannot be started, std::system_error
    // otherwise.
    static std::unique_ptr<Process> spawn(const ProcessSpec& spec);
    ~Process();
    Process(const Process&) = delete;
    Process& operator=(const Process&) = delete;
    Process(Process&&) = delete;
    Process& operator=(Process&&) = delete;

    bool write(std::string_view bytes);  // false once the child stopped reading
    void close_stdin();
    // Up to `max` bytes of stdout, blocking until some arrive; nullopt at end of stream.
    std::optional<std::string> read_some(std::size_t max);
    std::optional<std::string> read_some_stderr(std::size_t max);  // the same for pipe_stderr
    // For after the child ended: from now on both give what is in the pipes at this moment, then
    // the end of the stream, reads in progress too. A program the child left running may hold the
    // pipes open for as long as it runs, and its output is not waited for.
    void finish_reading();

    // Exit code (or 128 + signal) when the child exited within `timeout`.
    std::optional<int> wait(std::chrono::milliseconds timeout);
    void kill();
    [[nodiscard]] std::uint32_t pid() const noexcept;

    struct Impl;
    [[nodiscard]] Impl& impl() noexcept { return *impl_; }

private:
    explicit Process(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

// Takes a child's stdout and stderr on threads of their own: a child blocked writing one would
// never finish the other. Keeps up to `max` bytes of each and drops the rest.
class OutputReader {
public:
    explicit OutputReader(Process& child, std::size_t max = static_cast<std::size_t>(-1));
    ~OutputReader();
    OutputReader(const OutputReader&) = delete;
    OutputReader& operator=(const OutputReader&) = delete;
    OutputReader(OutputReader&&) = delete;
    OutputReader& operator=(OutputReader&&) = delete;

    // For after the child ended: `out` and `err` hold all it wrote once this returns.
    void finish();

    std::string out;
    std::string err;

private:
    Process& child_;
    std::thread out_thread_;
    std::thread err_thread_;
};

struct RunResult {
    int exit_code = -1;
    std::string out;
    bool timed_out = false;
};
// Runs to completion and collects stdout; kills the child after `timeout`.
RunResult run_capture(const ProcessSpec& spec, std::chrono::milliseconds timeout);

struct DetachedResult {
    std::uint32_t pid = 0;
    bool dies_with_launcher = false;  // Windows only: breakaway from a kill-on-close job denied
};
// A background process that outlives its launcher (agent-host). Its stdio goes to the null device.
// `env_overrides` change its environment only (an empty value removes a variable), never ours.
DetachedResult spawn_detached(const std::filesystem::path& exe, const std::vector<std::string>& args,
                              const std::map<std::string, std::string>& env_overrides = {});
// The same with `environment` as the program's whole environment.
DetachedResult spawn_detached_with(const std::filesystem::path& exe, const std::vector<std::string>& args,
                                   const std::map<std::string, std::string>& environment);

// PATH lookup without running anything (Windows: SearchPathW, ".exe" added to a bare name). A name
// with a slash is checked as a path.
std::optional<std::filesystem::path> find_executable(std::string_view name);

// True when `path` names a file this platform can start directly.
bool is_launchable_file(const std::filesystem::path& path);

// A Windows batch file (.cmd, .bat): only cmd.exe runs it, with its own parsing rules. Never
// elsewhere.
bool is_batch_file(const std::filesystem::path& path);

}  // namespace agentdesk::platform
