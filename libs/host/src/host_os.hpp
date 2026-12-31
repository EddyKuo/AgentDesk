#pragma once

// What the host does differently per system, behind one interface: host_os_win.cpp on Windows,
// host_os_posix.cpp on macOS. CMake builds one of them.

#include <cstdint>
#include <exception>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "agentdesk/platform/process.hpp"
#include "agentdesk/platform/pty.hpp"

namespace agentdesk::host::detail {

// `what` (an exception's text) made readable for a reply: Windows describes system errors in the
// ANSI code page, so they are described again in UTF-8; elsewhere `what` as it is.
std::string os_error_text(const std::exception& e, std::string what);

// The environment and arguments that make a shell report its prompt (OSC 133 A) and folder
// (OSC 7), plus what every terminal needs on this system.
void add_folder_hook(platform::PtySpawnSpec& spec);

// Whether this program's own process is always in the folder it shows. Shells inside WSL and MSYS are
// not: only what they print (OSC 7) tells their folder.
bool follows_folder(const std::filesystem::path& executable);

// Whether a program with these arguments is a shell waiting for the person to type: one that was given a
// command or a script is not.
bool is_plain_shell(const std::filesystem::path& executable, const std::vector<std::string>& args);

// Whether run_helper_in_shell can be used with this shell: a plain one, and on Windows PowerShell only.
bool can_run_helper(const std::filesystem::path& executable, const std::vector<std::string>& args);

// Changes `spec`, such a shell without the folder hook, into that shell (with the hook) running
// `helper __resume file` first (agentctl, design doc 7.12). Afterwards the shell is at its prompt; with
// `whole_terminal` the terminal ends with the program instead. Both paths are passed as literals.
void run_helper_in_shell(platform::PtySpawnSpec& spec, const std::filesystem::path& helper,
                         const std::filesystem::path& file, bool whole_terminal);

// The program run_tool starts for `name`, found the way this system's shells do; nullopt when it is
// not installed.
std::optional<std::filesystem::path> find_tool(const std::string& name);
// What this system's helper programs need: environment, git's ownership check, process tree.
void prepare_tool(platform::ProcessSpec& spec);

// The file an image command names (UTF-8), when it is on this computer's own drives: not a device, and
// on Windows not \\server\share, which would send the person's sign-in to whoever the output names.
std::optional<std::filesystem::path> image_file_path(const std::string& name);

// The local folder an OSC 7 URI names, or "" when it is another machine's.
std::string local_path_from_cwd_uri(const std::string& uri);

}  // namespace agentdesk::host::detail
