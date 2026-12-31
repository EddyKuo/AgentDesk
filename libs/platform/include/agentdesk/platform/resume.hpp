#pragma once

// What bringing programs back after a restart needs from the system (design doc 7.12, ADR-49): who a
// process is, whether this account may use the feature, files nobody else can read, and whether the
// computer is going down. One implementation per platform is compiled in.

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace agentdesk::platform {

// One process, for as long as it lives: a pid alone is soon another program's.
struct ProcessIdentity {
    std::uint32_t pid = 0;
    std::uint64_t started = 0;  // the system's own unit; larger is later
    bool operator==(const ProcessIdentity&) const = default;
};

struct ProcessLook {
    enum class Presence {
        kUnknown,  // it may be there; we could not look
        kGone,     // no such process, or it has ended
        kAlive,
    };
    Presence presence = Presence::kUnknown;
    // The rest only when alive.
    ProcessIdentity identity;
    std::uint32_t parent = 0;  // the pid that started it, whoever has that pid now
    std::string account;       // compares with resume_account()
};
ProcessLook look_at_process(std::uint32_t pid);
// The process's current folder (UTF-8); empty when unreadable.
std::string process_folder(std::uint32_t pid);

// The account programs may be brought back for: this process's own. Empty when it has more rights than
// the person's ordinary programs (Windows: elevated; macOS: root or set-uid), where starting a
// command from a file would hand those rights to whoever wrote the file.
std::string resume_account();

// Creates `dir` (its parent must exist) for this account alone. Throws std::system_error.
void create_private_folder(const std::filesystem::path& dir);
// Whether only this account can change what is in `dir`. Windows: a real folder (no link or junction)
// inside the account's profile folder, whose permissions it inherits; the profile is the one the
// system names, not a variable. macOS: ours, with no access for anyone else.
bool is_private_folder(const std::filesystem::path& dir);
// Writes a new file only this account can read; never over an existing one. Throws std::system_error,
// leaving no file.
void write_private_file(const std::filesystem::path& file, std::string_view contents);
// Whether `file` is an ordinary file of ours that write_private_file could have made.
bool is_private_file(const std::filesystem::path& file);
// Renames, failing when `to` exists: of several callers exactly one succeeds.
bool rename_without_replacing(const std::filesystem::path& from, const std::filesystem::path& to);

// The computer is shutting down or restarting (Windows: or the person is signing out): programs that
// end now were ended by it. Call watch_for_shutdown() once at start; without it macOS never says so.
void watch_for_shutdown();
bool system_shutting_down();
// Whether a program ended by `signal` was probably ended by the system going down rather than by
// itself (macOS: SIGTERM, SIGHUP). Always false on Windows, which has no signals.
bool is_shutdown_signal(int signal);

}  // namespace agentdesk::platform
