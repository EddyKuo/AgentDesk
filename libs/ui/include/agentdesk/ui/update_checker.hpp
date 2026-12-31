#pragma once

// When AgentDesk looks for its own update, and what it does with one it finds. Settings > Updates
// picks the mode; `Check now` and `Download` work in every mode. One background thread runs run();
// everything else may be called from any thread.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

#include "agentdesk/ui/updates.hpp"

namespace agentdesk::ui::updates {

class Checker {
public:
    struct Setup {
        std::optional<std::filesystem::path> app;  // the install folder; none: only agent-host is checked
        std::string manifest;                      // the address of the app's release manifest
        std::string running;                       // this build's version
        std::function<bool()> check_core;          // looks for a newer agent-host; false: it failed
        std::function<void()> wake;                // something changed: redraw
    };
    struct View {
        Mode mode = Mode::kAuto;
        std::optional<std::string> ready;      // staged, waiting for a restart
        std::optional<std::string> available;  // released and newer than what is staged
        bool downloading = false;
        std::optional<std::string> error;      // why the last download failed
        bool checks = false;                   // this build looks for updates at all
        bool checking = false;                 // looking now, or about to because someone asked
        std::optional<std::uint64_t> checked;  // unix seconds of the last successful check
        bool check_failed = false;

        // What is worth telling: not a version that is on its way by itself.
        [[nodiscard]] std::optional<std::string> to_announce() const {
            return mode == Mode::kAuto && downloading ? std::nullopt : available;
        }
    };
    enum class Answer { kStarted, kNoChecks, kNothing };

    [[nodiscard]] View view() const;
    // Leaving kOff, or switching between the other two, looks again at once.
    void set_mode(Mode mode);
    // This build looks for updates (before run()).
    void start(Setup setup);
    Answer check_now();
    Answer download();

    // The thread's loop: the first look `first` from now, then every kEvery (kRetry after a failed
    // one). In kOff it waits for check_now(), download() or another mode.
    [[noreturn]] void run(std::chrono::seconds first);

    // --- steps (public for the tests)
    // One look; the wait until the next. `manual`: someone asked, so it runs in kOff too.
    std::chrono::seconds check(bool manual);
    // What run() does next, if anything is due by `deadline`; waits until something is.
    struct Action {
        std::optional<Release> download;  // else: a check
        bool manual = false;
    };
    Action next_action(std::chrono::steady_clock::time_point deadline);
    // Puts `release` in place as the stage. `manual`: someone pressed Download, so a change of
    // mode does not stop it.
    bool stage(const Release& release, bool manual, std::string* error);
    // Re-reads what is staged (it may have been staged by an earlier run).
    std::optional<std::string> refresh_ready();
    // The stage was swapped in: nothing more is staged by this process.
    void set_applied();

private:
    struct State {
        Mode mode = Mode::kAuto;
        bool checks = false;
        bool checking = false;
        bool refresh = false;       // the mode changed: look now
        bool manual_check = false;  // Check now was pressed
        std::optional<std::uint64_t> checked;
        bool check_failed = false;
        std::optional<Release> offer;     // the newest release, when newer than this build
        std::optional<Release> download;  // Download was pressed: for run()
        std::optional<std::string> ready;
        bool applied = false;
        bool downloading = false;
        std::optional<std::string> error;
    };
    [[nodiscard]] static std::optional<std::string> available(const State& s);
    bool check_app(std::string* error);
    void changed() const;

    mutable std::mutex mutex_;
    std::condition_variable wake_;
    State state_;
    Setup setup_;  // set by start(), read-only after
};

}  // namespace agentdesk::ui::updates
