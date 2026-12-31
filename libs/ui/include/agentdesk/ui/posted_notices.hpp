#pragma once

// The system notifications this run posted. The system only reports by its tag which one was
// clicked or could not be shown, so what it said and where a click leads is remembered here.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace agentdesk::ui {

class PostedNotices {
public:
    struct Notice {
        std::string title;
        std::string body;
        std::string session;      // the terminal a click goes to ("" for none)
        std::uint32_t color = 0;  // for the corner, when the system can't show it
        int seconds = 0;
    };
    // How many can still be clicked; the oldest is taken down for a newer one.
    static constexpr std::size_t kMax = 256;

    // `run` tells this run's tags from those of an earlier one still in the system's list.
    explicit PostedNotices(std::string run) : run_(std::move(run)) {}

    struct Posted {
        std::string tag;                     // the new notification's
        std::optional<std::string> expired;  // the tag to take down for it
    };
    Posted post(Notice notice);
    // The notification with this tag, which is then forgotten; nothing when this run did not post
    // it or it was already taken.
    std::optional<Notice> take(std::string_view tag);
    [[nodiscard]] std::size_t size() const { return notices_.size(); }

private:
    std::string run_;
    std::uint64_t next_ = 1;
    std::deque<std::pair<std::string, Notice>> notices_;  // by tag, the oldest first
};

}  // namespace agentdesk::ui
