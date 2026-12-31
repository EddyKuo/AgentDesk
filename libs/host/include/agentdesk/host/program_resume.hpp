#pragma once

// Which command brings back the program of one terminal, as its programs reported it (OSC 7577,
// terminal/resume_report.hpp; design doc 7.12, ADR-49). A report is only remembered: nothing is started
// because of one while the terminal runs.
//
// Commands and tokens are private to this account. They are never logged, never part of an IPC message
// and never in sessions.json.

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "agentdesk/platform/resume.hpp"
#include "agentdesk/terminal/resume_report.hpp"

namespace agentdesk::host {

// One program's command and who reported it.
struct ResumeCommand {
    platform::ProcessIdentity owner;
    // From the owner's parent up to the terminal's first process; empty when the owner is that process.
    std::vector<platform::ProcessIdentity> ancestors;
    std::vector<std::string> argv;
    std::optional<std::string> reported_cwd;
    std::string owner_cwd;  // the owner's folder when it reported; may be empty
    std::optional<std::int64_t> gone_since_ms;
};

// Everything the reports of one terminal add up to.
struct ResumeState {
    // The last word of one pid. Kept without a command for a while after a clear or a refusal, so an
    // older report cannot bring the command back.
    struct Word {
        std::uint64_t time = 0;    // the report's own, unix seconds
        std::uint64_t offset = 0;  // its place in the terminal's output
        std::optional<ResumeCommand> command;
    };
    std::string account;  // resume_account() when the terminal started
    std::map<std::uint32_t, Word> words;
    // When the terminal was itself started from such a command (ms since 1970).
    std::optional<std::int64_t> resumed_ms;

    // The command to use: a program started by another reporting one counts as part of it, and among
    // the rest the latest report wins. nullptr when nothing is to be brought back.
    [[nodiscard]] const ResumeCommand* choice() const;
    [[nodiscard]] bool empty() const { return choice() == nullptr; }

    // The terminal went away without its programs having ended by themselves. A brought back program
    // that did not last 10 seconds is not tried again, so nothing can loop. `root` is the terminal's
    // first process when it was that one that died (its own command goes with it).
    void lost(std::int64_t now_ms, std::optional<std::uint32_t> root);

    static constexpr std::int64_t kShortLifeMs = 10'000;
};

// Only words that hold a command: what an agent-host started later needs.
nlohmann::json to_json(const ResumeState& s);
ResumeState resume_state_from_json(const nlohmann::json& j);  // throws nlohmann::json::exception

// The reading side of one terminal: its token and its reports. Thread safe; takes no other lock.
class ProgramResume {
public:
    // How it asks about processes and its folder; tests replace them.
    struct System {
        std::function<platform::ProcessLook(std::uint32_t)> look = platform::look_at_process;
        std::function<std::string(std::uint32_t)> folder = platform::process_folder;
        std::function<bool()> folder_is_private = [] { return true; };
    };

    // For a new terminal, with a new token. nullptr when this account or `dir`, where the commands are
    // kept, does not qualify; programs then get no token and cannot report.
    static std::shared_ptr<ProgramResume> create(const std::filesystem::path& dir);
    ProgramResume(std::string account, std::string token, System system);

    [[nodiscard]] const std::string& token() const noexcept { return token_; }

    // The terminal's output, in order; `root_pid` is its first process. True when what is remembered
    // changed (save it).
    bool feed(std::uint32_t root_pid, std::string_view bytes, std::int64_t now_ms);
    // Forgets the commands of programs that have been gone for 2 seconds; shorter than that may be the
    // computer or the terminal going away, which is what a command is remembered for. True as above.
    bool check_exits(std::int64_t now_ms);

    [[nodiscard]] ResumeState state() const;
    void mark_resumed(std::int64_t now_ms);  // the terminal starts from a command

    // For the agent-host that takes a running terminal over: its programs keep their token.
    [[nodiscard]] nlohmann::json handover() const;
    static std::shared_ptr<ProgramResume> adopt(const nlohmann::json& handed,
                                                const std::filesystem::path& dir);

    static constexpr std::int64_t kExitGraceMs = 2000;
    static constexpr std::size_t kMaxWords = 256;
    static constexpr std::size_t kMaxAncestors = 128;

private:
    std::optional<ResumeCommand> owner_of(std::uint32_t pid) const;
    bool apply(std::uint64_t offset, terminal::ResumeReport report, std::uint64_t now);

    const std::string token_;
    const System system_;
    mutable std::mutex mutex_;
    ResumeState state_;
    std::optional<platform::ProcessIdentity> root_;
    terminal::ResumeStream stream_;
    bool disabled_ = false;  // the folder stopped being private: nothing is read or kept any more
};

}  // namespace agentdesk::host
