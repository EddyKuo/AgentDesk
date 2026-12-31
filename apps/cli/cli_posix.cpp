// cli_os.hpp on macOS (ADR-30), with the main entry point.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <csignal>
#include <thread>
#include <vector>

#include <sys/stat.h>
#include <unistd.h>

#include "agentdesk/ipc/pipe.hpp"
#include "agentdesk/platform/ipc_transport.hpp"
#include "agentdesk/platform/system.hpp"
#include "agentdesk/platform/text.hpp"
#include "cli_os.hpp"

// The arguments arrive as UTF-8; the shared code takes them as wide strings, as on Windows.
int main(int argc, char** argv_utf8) {
    std::signal(SIGPIPE, SIG_IGN);  // the bridge's ssh peer may go away: EPIPE, not death
    std::vector<std::wstring> wide;
    try {
        for (int i = 0; i < argc; ++i)
            wide.push_back(agentdesk::platform::to_wide(argv_utf8[i]));
    } catch (const std::exception&) {
        std::fputs("agentctl: an argument is not valid UTF-8\n", stderr);
        return 2;  // bad arguments
    }
    std::vector<wchar_t*> ptrs;
    for (auto& w : wide)
        ptrs.push_back(w.data());
    ptrs.push_back(nullptr);
    return agentdesk::cli::agentctl_main(argc, ptrs.data());
}

namespace agentdesk::cli::os {

using namespace std::chrono_literals;

std::string read_stdin(std::size_t max) {
    std::string input;
    char buf[4096];
    ssize_t n = 0;
    while (input.size() < max && (n = ::read(0, buf, sizeof buf)) > 0)
        input.append(buf, static_cast<std::size_t>(n));
    return input;
}

namespace {

// A bare name as a shell finds it, except in PATH entries that are not absolute: those would be read in
// the folder the program had reported, where anyone may have put a file of that name.
std::string find_program(const std::string& name) {
    if (name.find('/') != std::string::npos)
        return name;
    const std::string path = platform::env_var("PATH").value_or("/usr/bin:/bin:/usr/sbin:/sbin");
    for (std::size_t start = 0; start <= path.size();) {
        const auto end = std::min(path.find(':', start), path.size());
        const std::string entry = path.substr(start, end - start);
        start = end + 1;
        if (!entry.starts_with('/'))
            continue;
        const std::string file = entry + "/" + name;
        struct stat st{};
        if (::stat(file.c_str(), &st) == 0 && S_ISREG(st.st_mode) && ::access(file.c_str(), X_OK) == 0)
            return file;
    }
    return {};
}

}  // namespace

std::optional<int> run_program(const std::vector<std::string>& argv, const std::string& cwd) {
    const std::string program = find_program(argv.at(0));
    if (program.empty() || ::chdir(cwd.c_str()) != 0)
        return std::nullopt;
    ::setenv("PWD", cwd.c_str(), 1);
    std::vector<std::string> words = argv;
    std::vector<char*> ptrs;
    for (auto& w : words)
        ptrs.push_back(w.data());
    ptrs.push_back(nullptr);
    std::signal(SIGPIPE, SIG_DFL);  // ignored signals stay ignored in the program
    ::execv(program.c_str(), ptrs.data());
    return std::nullopt;
}

bool bridge_stdio(const std::string& pipe) {
    std::unique_ptr<platform::ByteStream> p = ipc::open_raw_pipe(pipe, 10s);
    if (!p)
        return false;
    std::thread up([&] {
        char buf[16384];
        for (;;) {
            const ssize_t n = ::read(0, buf, sizeof buf);
            if (n <= 0 || !p->write_all(std::string_view(buf, static_cast<std::size_t>(n))))
                break;
        }
        p->cancel();
    });
    std::array<char, 16384> buf{};
    for (;;) {
        const std::size_t n = p->read_some(buf);
        if (n == 0)
            break;
        std::size_t done = 0;
        while (done < n) {
            const ssize_t w = ::write(1, buf.data() + done, n - done);
            if (w <= 0)
                break;
            done += static_cast<std::size_t>(w);
        }
        if (done < n)
            break;
    }
    up.detach();  // may be blocked reading stdin; the process exit ends it
    std::_Exit(0);
}

}  // namespace agentdesk::cli::os
