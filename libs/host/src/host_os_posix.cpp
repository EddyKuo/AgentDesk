// host_os.hpp on macOS (ADR-30): the terminal environment, the zsh and bash prompt hooks, and a shell
// running a program to bring back.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <string_view>

#include <unistd.h>

#include "agentdesk/host/git_tools.hpp"
#include "agentdesk/platform/system.hpp"
#include "agentdesk/terminal/cwd_uri.hpp"
#include "host_os.hpp"

namespace agentdesk::host::detail {

std::string os_error_text(const std::exception& /*e*/, std::string what) {
    return what;
}

namespace {

// macOS (ADR-30): every shell gets a UTF-8 locale (apps started from the Finder have none), and the common
// shells report each prompt: OSC 133 A (the program before it, an agent, has ended) and OSC 7 (the folder).
// zsh reads startup files from $ZDOTDIR: ours restores the person's ZDOTDIR, sources their .zshenv and adds a
// precmd hook; their other files load as usual. bash gets PROMPT_COMMAND, which a profile that assigns it
// replaces.
std::filesystem::path zsh_hook_dir() {
    const auto dir = platform::runtime_dir() / "zsh";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    const auto file = dir / ".zshenv";
    static constexpr const char* kZshenv =
        "# Written by AgentDesk: reports each prompt (OSC 133 A, OSC 7), then gets out of the way.\n"
        "if [[ -n \"${AGENTDESK_USER_ZDOTDIR+x}\" ]]; then ZDOTDIR=\"$AGENTDESK_USER_ZDOTDIR\"; "
        "else unset ZDOTDIR; fi\n"
        "unset AGENTDESK_USER_ZDOTDIR\n"
        "[[ -f \"${ZDOTDIR:-$HOME}/.zshenv\" ]] && source \"${ZDOTDIR:-$HOME}/.zshenv\"\n"
        "if [[ -o interactive ]]; then\n"
        "  __agentdesk_precmd() { printf '\\e]133;A\\a\\e]7;file://%s%s\\a' \"${HOST%%.*}\" \"${PWD// "
        "/%20}\"; }\n"
        "  autoload -Uz add-zsh-hook && add-zsh-hook precmd __agentdesk_precmd\n"
        "fi\n";
    std::ofstream(file, std::ios::trunc) << kZshenv;
    return dir;
}

}  // namespace

void add_folder_hook(platform::PtySpawnSpec& spec) {
    // Programs the person installed (claude, node, git) are on the login shell's PATH, not on the
    // minimal one an app started from the Finder gets.
    if (const std::string path = platform::login_path();
        !path.empty() && !spec.env_overrides.contains("PATH"))
        spec.env_overrides["PATH"] = path;
    const char* lang = std::getenv("LANG");
    if (lang == nullptr || std::string_view(lang).find("UTF-8") == std::string_view::npos)
        spec.env_overrides["LANG"] = "en_US.UTF-8";
    const std::string exe = spec.executable.filename().string();
    if (exe == "zsh") {
        if (const char* own = std::getenv("ZDOTDIR"); own != nullptr)
            spec.env_overrides["AGENTDESK_USER_ZDOTDIR"] = own;
        try {
            spec.env_overrides["ZDOTDIR"] = zsh_hook_dir().string();
        } catch (const std::exception&) {
            // No hook: the folder and the end of a program are then unknown, nothing else breaks.
        }
    } else if (exe == "bash") {
        spec.env_overrides["PROMPT_COMMAND"] =
            "printf '\\033]133;A\\007\\033]7;file://%s%s\\007' \"${HOSTNAME%%.*}\" \"${PWD// /%20}\"";
    }
}

bool is_plain_shell(const std::filesystem::path& executable, const std::vector<std::string>& args) {
    return platform::is_shell_name(executable.filename().string()) &&
           std::all_of(args.begin(), args.end(), [](const std::string& a) {
               return a == "-l" || a == "-i" || a == "-li" || a == "-il" || a == "--login";
           });
}

bool can_run_helper(const std::filesystem::path& executable, const std::vector<std::string>& args) {
    return is_plain_shell(executable, args);
}

// The shell starts once as the person's login shell (their PATH), runs the helper and is replaced by a
// fresh one. Paths and the shell itself are positional parameters, never text of the script.
void run_helper_in_shell(platform::PtySpawnSpec& spec, const std::filesystem::path& helper,
                         const std::filesystem::path& file, bool whole_terminal) {
    const std::string shell = spec.executable.string();
    const std::string name = spec.executable.filename().string();
    add_folder_hook(spec);
    if (name == "fish") {
        spec.args = {"-lic",
                     whole_terminal ? "exec \"$argv[1]\" __resume \"$argv[2]\" --first"
                                    : "\"$argv[1]\" __resume \"$argv[2]\"; exec \"$argv[3]\" -li",
                     helper.string(), file.string(), shell};
        return;
    }
    if (name != "zsh" && name != "bash" && name != "sh" && name != "dash") {
        // A shell whose syntax we do not know: sh runs the helper, then starts it as it was.
        std::vector<std::string> args = {"-c",
                                         whole_terminal ? "exec \"$1\" __resume \"$2\" --first"
                                                        : "\"$1\" __resume \"$2\"; shift 2; exec \"$@\"",
                                         "sh",
                                         helper.string(),
                                         file.string(),
                                         shell};
        args.insert(args.end(), spec.args.begin(), spec.args.end());
        spec.executable = "/bin/sh";
        spec.args = std::move(args);
        return;
    }
    std::string script = "exec \"$1\" __resume \"$2\" --first";
    std::vector<std::string> parameters = {shell, helper.string(), file.string()};
    if (!whole_terminal) {
        script = "\"$1\" __resume \"$2\"; ";
        // Our zsh hook gave ZDOTDIR back to the person when this shell started: the next one needs it too.
        if (const auto hook = spec.env_overrides.find("ZDOTDIR");
            name == "zsh" && hook != spec.env_overrides.end()) {
            script +=
                "if [[ -n \"${ZDOTDIR+x}\" ]]; then export AGENTDESK_USER_ZDOTDIR=\"$ZDOTDIR\"; fi; "
                "export ZDOTDIR=\"$3\"; ";
            parameters.push_back(hook->second);
        }
        script += "exec \"$0\" -li";
    }
    spec.args = {"-lic", script};
    spec.args.insert(spec.args.end(), parameters.begin(), parameters.end());
}

// The login shell's PATH has what the person installed (git from Homebrew).
bool follows_folder(const std::filesystem::path& /*executable*/) {
    return true;
}

std::optional<std::filesystem::path> find_tool(const std::string& name) {
    return name.find('/') != std::string::npos ? platform::find_executable(name)
                                               : platform::find_on_login_path(name);
}

void prepare_tool(platform::ProcessSpec& spec) {
    if (spec.executable.filename() == "git")
        spec.args.insert(spec.args.begin(), {"-c", "safe.directory=*"});
    if (const std::string path = platform::login_path(); !path.empty())
        spec.env_overrides["PATH"] = path;
}

std::optional<std::filesystem::path> image_file_path(const std::string& name) {
    if (name.empty() || name.front() != '/' || name.find('\0') != std::string::npos)
        return std::nullopt;
    // Not through a link either: /dev/fd names what this process has open.
    std::error_code ec;
    auto path = std::filesystem::canonical(name, ec);
    if (ec || path.native().starts_with("/dev/"))
        return std::nullopt;
    return path;
}

std::string local_path_from_cwd_uri(const std::string& uri) {
    static const std::string local = [] {
        char buf[256]{};
        return ::gethostname(buf, sizeof(buf) - 1) == 0 ? std::string(buf) : std::string();
    }();
    return terminal::posix_path_from_cwd_uri(uri, local);
}

}  // namespace agentdesk::host::detail

namespace agentdesk::host {

// No WSL on macOS.
bool is_wsl_path(const std::wstring& /*path*/) {
    return false;
}

}  // namespace agentdesk::host
