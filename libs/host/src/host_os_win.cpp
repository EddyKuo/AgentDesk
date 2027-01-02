// host_os.hpp on Windows: system error text, the shells' folder hooks (PowerShell, cmd, WSL), and
// PowerShell running a program to bring back.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include <windows.h>

#include <algorithm>
#include <cwctype>
#include <initializer_list>
#include <memory>
#include <set>
#include <system_error>

#include "agentdesk/host/git_tools.hpp"
#include "agentdesk/platform/text.hpp"
#include "agentdesk/platform/win/error.hpp"
#include "agentdesk/terminal/cwd_uri.hpp"
#include "host_os.hpp"

namespace agentdesk::host::detail {

namespace win = platform::win;

std::string os_error_text(const std::exception& e, std::string what) {
    if (const auto* se = dynamic_cast<const std::system_error*>(&e);
        se != nullptr && se->code().category() == std::system_category()) {
        const std::string ansi = se->code().message();
        std::string prefix = what;
        if (what.size() >= ansi.size() + 2 && what.ends_with(ansi))
            prefix = what.substr(0, what.size() - ansi.size() - 2);
        wchar_t* text = nullptr;
        const DWORD n = ::FormatMessageW(
            FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
            nullptr, static_cast<DWORD>(se->code().value()), 0, reinterpret_cast<LPWSTR>(&text), 0, nullptr);
        const std::unique_ptr<wchar_t, decltype(&::LocalFree)> owned(text, &::LocalFree);
        std::string message;
        if (n > 0 && text != nullptr) {
            std::wstring_view w(text, n);
            while (!w.empty() &&
                   (w.back() == L'\r' || w.back() == L'\n' || w.back() == L' ' || w.back() == L'.'))
                w.remove_suffix(1);
            try {
                message = win::to_utf8(w);
            } catch (const std::exception&) {
            }
        }
        if (message.empty())
            message = "Windows error " + std::to_string(se->code().value());
        what = prefix.empty() ? message : prefix + ": " + message;
    }
    return what;
}

namespace {

// WSLENV names the variables that Linux programs get too.
void pass_into_wsl(platform::PtySpawnSpec& spec, std::initializer_list<std::string_view> names) {
    std::string wslenv;
    if (const auto it = spec.env_overrides.find("WSLENV"); it != spec.env_overrides.end()) {
        wslenv = it->second;
    } else {
        wchar_t buf[4096]{};
        const DWORD n = ::GetEnvironmentVariableW(L"WSLENV", buf, 4096);
        if (n > 0 && n < 4096)
            wslenv = win::to_utf8(std::wstring_view(buf, n));
    }
    for (const std::string_view name : names)
        if ((':' + wslenv + ':').find(':' + std::string(name) + '/') == std::string::npos)
            wslenv += (wslenv.empty() ? "" : ":") + std::string(name) + "/u";
    spec.env_overrides["WSLENV"] = wslenv;
}

// WSL: a Linux cd never reaches wsl.exe's Windows current folder. bash runs PROMPT_COMMAND
// before each prompt; set it (passed into Linux through WSLENV) to send OSC 7 with the distro
// as the host, which the session maps to \\wsl.localhost\<distro>\... or C:\... for /mnt/c.
// Only for an interactive shell: a profile that runs a command (-e, --exec, --) is left alone.
// A ~/.bashrc that assigns PROMPT_COMMAND, or zsh/fish, replaces it; then the folder is unknown.
void add_wsl_folder_hook(platform::PtySpawnSpec& spec) {
    for (const auto& a : spec.args)
        if (a == "-e" || a == "--exec" || a == "--")
            return;
    // OSC 133 A too: the prompt is back, so the program that ran before it (an agent) has ended.
    spec.env_overrides["PROMPT_COMMAND"] =
        "printf '\\033]133;A\\007\\033]7;file://%s%s\\007' \"$WSL_DISTRO_NAME\" \"$PWD\"";
    pass_into_wsl(spec, {"PROMPT_COMMAND"});
}

std::wstring to_lower(std::wstring s) {
    for (auto& c : s)
        c = static_cast<wchar_t>(std::towlower(c));
    return s;
}

// Before each prompt: OSC 133 A, and the process's own folder follows PowerShell's location.
constexpr const char* kPowerShellHook =
    "$global:__agentdesk_prompt = $function:prompt; "
    "function global:prompt { [Console]::Write([char]27 + ']133;A' + [char]7); "
    "$r = & $global:__agentdesk_prompt; "
    "try { $l = Get-Location; if ($l.Provider.Name -eq 'FileSystem') "
    "{ [Environment]::CurrentDirectory = $l.ProviderPath } } catch {}; $r }";

bool is_powershell(const std::filesystem::path& executable) {
    const std::wstring name = to_lower(executable.stem().native());
    return name == L"pwsh" || name == L"powershell";
}

// A PowerShell string literal: nothing in it is expanded, and every character PowerShell takes for a
// single quote (the four typographic ones too) is doubled.
std::string powershell_literal(const std::filesystem::path& path) {
    std::wstring out = L"'";
    for (const wchar_t c : path.native()) {
        if (c == L'\'' || (c >= L'\x2018' && c <= L'\x201B'))
            out += c;
        out += c;
    }
    return win::to_utf8(out + L"'");
}

}  // namespace

bool is_plain_shell(const std::filesystem::path& executable, const std::vector<std::string>& args) {
    const std::wstring name = to_lower(executable.stem().native());
    if (name == L"cmd")
        return args.empty();
    if (is_powershell(executable))
        return std::all_of(args.begin(), args.end(), [](const std::string& a) {
            const std::string l = platform::ascii_lower(a);
            return l == "-nologo" || l == "-noprofile" || l == "-noexit";
        });
    if (name != L"wsl")  // Git Bash and others
        return platform::is_shell_name(win::to_utf8(name)) &&
               std::all_of(args.begin(), args.end(), [](const std::string& a) {
                   return a == "-l" || a == "-i" || a == "-li" || a == "-il" || a == "--login";
               });
    // Which distribution and user, but nothing to run in it.
    for (std::size_t i = 0; i < args.size(); i += 2)
        if ((args[i] != "-d" && args[i] != "--distribution" && args[i] != "-u" && args[i] != "--user") ||
            i + 1 == args.size())
            return false;
    return true;
}

// cmd and the others have no quoting that keeps every path a literal.
bool can_run_helper(const std::filesystem::path& executable, const std::vector<std::string>& args) {
    return is_powershell(executable) && is_plain_shell(executable, args);
}

void run_helper_in_shell(platform::PtySpawnSpec& spec, const std::filesystem::path& helper,
                         const std::filesystem::path& file, bool whole_terminal) {
    std::string command = std::string(kPowerShellHook) + "; & " + powershell_literal(helper) + " __resume " +
                          powershell_literal(file);
    if (whole_terminal)
        command += " --first; exit $LASTEXITCODE";
    std::erase_if(spec.args, [](const std::string& a) { return platform::ascii_lower(a) == "-noexit"; });
    if (!whole_terminal)
        spec.args.push_back("-NoExit");
    spec.args.push_back("-Command");
    spec.args.push_back(std::move(command));
}

// PowerShell's cd (Set-Location) does not change the process's Windows current folder, which is
// what the host reads to follow the shell. So the prompt is wrapped: after the person's own
// prompt runs, the location is copied into [Environment]::CurrentDirectory. Only for an interactive
// PowerShell the profile starts without its own -Command/-File; cmd needs nothing.
void add_folder_hook(platform::PtySpawnSpec& spec) {
    const std::wstring exe = to_lower(spec.executable.filename().native());
    if (exe == L"wsl.exe") {
        pass_into_wsl(spec, {"TERM_PROGRAM", "TERM_PROGRAM_VERSION", "COLORTERM"});
        add_wsl_folder_hook(spec);
        return;
    }
    if (exe == L"cmd.exe") {
        // cmd's PROMPT can send escapes ($E): OSC 133 A before the person's own prompt (or the
        // default $P$G), so the host knows a program that ran before it (an agent) has ended.
        wchar_t buf[1024]{};
        const DWORD n = ::GetEnvironmentVariableW(L"PROMPT", buf, 1024);
        const std::wstring own = n > 0 && n < 1024 ? std::wstring(buf, n) : std::wstring(L"$P$G");
        if (own.find(L"]133;A") == std::wstring::npos)
            spec.env_overrides["PROMPT"] = "$E]133;A$E\\" + win::to_utf8(own);
        return;
    }
    if (exe != L"pwsh.exe" && exe != L"powershell.exe")
        return;
    for (const auto& a : spec.args) {
        const std::string l = platform::ascii_lower(a);
        if (l == "-command" || l == "-c" || l == "-file" || l == "-f" || l == "-encodedcommand" ||
            l == "-ec" || l == "-noninteractive")
            return;
    }
    spec.args.push_back("-NoExit");
    spec.args.push_back("-Command");
    spec.args.push_back(kPowerShellHook);
}

bool follows_folder(const std::filesystem::path& executable) {
    static const std::set<std::wstring> kOwnFolders = {L"wsl.exe", L"bash.exe", L"sh.exe", L"zsh.exe",
                                                       L"fish.exe"};
    return !kOwnFolders.contains(to_lower(executable.filename().native()));
}

std::optional<std::filesystem::path> find_tool(const std::string& name) {
    return platform::find_executable(name);
}

void prepare_tool(platform::ProcessSpec& spec) {
    // git may leave work behind that must finish (gc, hooks): no kill-on-close job. One that takes
    // too long is ended with everything it started: git.exe on PATH only starts the real git.
    spec.end_with_parent = false;
    spec.kill_tree = true;
    // Files inside WSL belong to the Linux user, so Git for Windows refuses the repository as
    // "dubious ownership". They are the person's own distribution: trust it for this one call.
    if (is_wsl_path(spec.cwd.native()) && to_lower(spec.executable.stem().native()) == L"git")
        spec.args.insert(spec.args.begin(), {"-c", "safe.directory=*"});
}

std::optional<std::filesystem::path> image_file_path(const std::string& name) {
    const auto on_a_drive = [](const std::wstring& p) {
        return p.size() > 3 && std::iswalpha(p[0]) != 0 && p[0] < 0x80 && p[1] == L':' &&
               (p[2] == L'\\' || p[2] == L'/');
    };
    const std::wstring wide = platform::to_wide(name);
    if (!on_a_drive(wide))
        return std::nullopt;
    // A name such as C:\x\CON is a device: the full path says so (\\.\CON).
    std::wstring full(32'768, L'\0');
    const DWORD n = ::GetFullPathNameW(wide.c_str(), static_cast<DWORD>(full.size()), full.data(), nullptr);
    if (n == 0 || n >= full.size())
        return std::nullopt;
    full.resize(n);
    if (!on_a_drive(full))
        return std::nullopt;
    return std::filesystem::path(full);
}

std::string local_path_from_cwd_uri(const std::string& uri) {
    static const std::string local = [] {
        char buf[MAX_COMPUTERNAME_LENGTH + 1]{};
        DWORD n = MAX_COMPUTERNAME_LENGTH + 1;
        return ::GetComputerNameA(buf, &n) ? std::string(buf, n) : std::string();
    }();
    return terminal::windows_path_from_cwd_uri(uri, local);
}

}  // namespace agentdesk::host::detail

namespace agentdesk::host {

bool is_wsl_path(const std::wstring& path) {
    std::wstring p = path.substr(0, 16);
    for (auto& c : p)
        c = static_cast<wchar_t>(std::towlower(c == L'/' ? L'\\' : c));
    return p.starts_with(L"\\\\wsl.localhost\\") || p.starts_with(L"\\\\wsl$\\");
}

}  // namespace agentdesk::host
