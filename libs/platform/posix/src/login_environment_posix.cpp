// login_environment on macOS: what the person's login shell exports.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <optional>
#include <stdexcept>
#include <string_view>

#include <poll.h>
#include <pwd.h>
#include <unistd.h>

#include "agentdesk/platform/system.hpp"
#include "process_impl.hpp"

namespace agentdesk::platform {

namespace {

using Vars = std::map<std::string, std::string>;
using std::string_view_literals::operator""sv;

constexpr auto kTimeout = std::chrono::seconds(5);
constexpr std::size_t kMaxOutput = 1u << 20;
constexpr std::string_view kSystemPath = "/usr/bin:/bin:/usr/sbin:/sbin";
constexpr const char* kPrinterVar = "AGENTDESK_ENV_PRINTER";
// A profile may print things before and after: only what stands between the marks counts.
constexpr auto kBegin = "\0AGENTDESK_LOGIN_ENV\0"sv;
constexpr auto kEnd = "\0AGENTDESK_LOGIN_END\0"sv;
constexpr const char* kScript =
    "printf '\\0AGENTDESK_LOGIN_ENV\\0'; \"$AGENTDESK_ENV_PRINTER\" --print-environment; "
    "printf '\\0AGENTDESK_LOGIN_END\\0'";
// Where a connection over ssh came from: programs ask to know that no desktop is at hand.
constexpr std::array kSsh = {"SSH_CONNECTION", "SSH_CLIENT", "SSH_TTY"};

void copy_ours(Vars& vars, const std::string& name) {
    if (const auto value = env_var(name); value && !value->empty())
        vars[name] = *value;
}

// What the login shell itself starts with: who the person is and the desktop session they are in.
Vars seed() {
    Vars vars;
    for (const char* name : {"HOME", "USER", "LOGNAME", "SHELL", "LANG", "LC_ALL", "LC_CTYPE", "LC_COLLATE",
                             "LC_MESSAGES", "LC_MONETARY", "LC_NUMERIC", "LC_TIME", "DISPLAY",
                             "WAYLAND_DISPLAY", "XAUTHORITY", "DBUS_SESSION_BUS_ADDRESS", "SSH_AUTH_SOCK"})
        copy_ours(vars, name);
    for (const char* name : kSsh)
        copy_ours(vars, name);
    std::array<char, 4096> buf{};
    passwd pw{};
    passwd* account = nullptr;
    if (::getpwuid_r(::geteuid(), &pw, buf.data(), buf.size(), &account) == 0 && account != nullptr) {
        vars.emplace("USER", account->pw_name);
        vars.emplace("LOGNAME", account->pw_name);
    }
    vars.emplace("HOME", home_dir().string());
    if (const std::string shell = posix::login_shell(); !shell.empty())
        vars["SHELL"] = shell;
    vars["TMPDIR"] = posix::user_temp_dir().string();
    vars["PATH"] = kSystemPath;
    return vars;
}

// The shell's output up to the end mark. Not up to the end of the stream: what a profile leaves
// running in the background keeps that open.
std::string output_of(Process& shell) {
    const int fd = shell.impl().out_read.get();
    const auto deadline = std::chrono::steady_clock::now() + kTimeout;
    std::string out;
    std::array<char, 16 * 1024> buf{};
    while (out.find(kEnd) == std::string::npos) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now());
        pollfd p{fd, POLLIN, 0};
        const int ready = left.count() <= 0 ? 0 : ::poll(&p, 1, static_cast<int>(left.count()));
        if (ready == 0)
            throw std::runtime_error("the profile took more than 5 seconds");
        const ssize_t n = ready < 0 ? -1 : ::read(fd, buf.data(), buf.size());
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            throw std::runtime_error("the shell ended without printing its environment");
        out.append(buf.data(), static_cast<std::size_t>(n));
        if (out.size() > kMaxOutput)
            throw std::runtime_error("the profile printed more than 1 MiB");
    }
    return out;
}

Vars parse(std::string_view out) {
    const auto begin = out.find(kBegin);
    const auto end = begin == std::string_view::npos ? begin : out.find(kEnd, begin + kBegin.size());
    if (end == std::string_view::npos)
        throw std::runtime_error("the shell did not print its environment");
    std::string_view rest = out.substr(begin + kBegin.size(), end - begin - kBegin.size());
    Vars vars;
    while (!rest.empty()) {
        const auto stop = rest.find('\0');
        const std::string_view entry = rest.substr(0, stop);
        rest = stop == std::string_view::npos ? std::string_view() : rest.substr(stop + 1);
        if (const auto eq = entry.find('='); eq != std::string_view::npos && eq > 0)
            vars[std::string(entry.substr(0, eq))] = entry.substr(eq + 1);
    }
    if (vars.empty())
        throw std::runtime_error("the shell printed no environment");
    return vars;
}

Vars exported_by(const std::filesystem::path& shell, const Vars& start,
                 const std::filesystem::path& printer) {
    ProcessSpec spec;
    spec.executable = shell;
    spec.args = {"-l", "-c", kScript};
    const std::string name = shell.filename().string();
    if (name == "csh" || name == "tcsh") {
        // These take -l only on its own; a leading "-" in their name makes them login shells too.
        spec.executable = "/bin/bash";
        spec.args = {"-c", "exec -a \"$0\" \"$1\" -c \"$2\"", "-" + name, shell.string(), kScript};
    }
    spec.env_overrides = start;
    spec.env_overrides[kPrinterVar] = printer.string();
    spec.clean_environment = true;
    spec.own_session = true;
    spec.cwd = start.at("HOME");
    auto child = Process::spawn(spec);
    Vars vars = parse(output_of(*child));
    // The shell's own bookkeeping, and what we gave it.
    for (const char* own : {kPrinterVar, "_", "SHLVL", "PWD", "OLDPWD"})
        vars.erase(own);
    return vars;
}

// The login shell's folders first, then those only we have.
std::string joined_path(const std::string& login, const std::string& ours) {
    std::string out;
    std::vector<std::string_view> seen;
    const auto add = [&](std::string_view path) {
        while (!path.empty()) {
            const auto stop = path.find(':');
            const std::string_view dir = path.substr(0, stop);
            path = stop == std::string_view::npos ? std::string_view() : path.substr(stop + 1);
            if (dir.empty() || std::find(seen.begin(), seen.end(), dir) != seen.end())
                continue;
            seen.push_back(dir);
            if (!out.empty())
                out += ':';
            out += dir;
        }
    };
    add(login);
    if (out.empty())
        add(kSystemPath);
    add(ours);
    return out;
}

}  // namespace

LoginEnvironment login_environment(const std::filesystem::path& printer,
                                   const std::vector<std::string>& keep) {
    LoginEnvironment out;
    const Vars start = seed();
    try {
        const auto shell = start.find("SHELL");
        out.vars = exported_by(shell != start.end() ? shell->second : "/bin/sh", start, printer);
    } catch (const std::exception& e) {
        out.error = e.what();
        out.vars = start;
    }
    for (const char* name : {"HOME", "SSH_CONNECTION", "SSH_CLIENT", "SSH_TTY"})
        copy_ours(out.vars, name);
    for (const auto& name : keep)
        copy_ours(out.vars, name);
    out.vars["PATH"] = joined_path(out.vars["PATH"], env_var("PATH").value_or(""));
    return out;
}

}  // namespace agentdesk::platform
