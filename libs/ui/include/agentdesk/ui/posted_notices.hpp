#pragma once

// The system notifications this run posted and where a click on each leads. The system only
// reports which one was clicked, by its tag, so what a click does is remembered here.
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
    // How many can still be clicked; the oldest is taken down for a newer one.
    static constexpr std::size_t kMax = 256;

    // `run` tells this run's tags from those of an earlier one still in the system's list.
    explicit PostedNotices(std::string run) : run_(std::move(run)) {}

    struct Posted {
        std::string tag;                     // the new notification's
        std::optional<std::string> expired;  // the tag to take down for it
    };
    // `session`: the terminal a click goes to ("" for none).
    Posted post(std::string session);
    // The clicked notification's session, which is then forgotten; nothing when this run did not
    // post it or it was already clicked.
    std::optional<std::string> take(std::string_view tag);
    [[nodiscard]] std::size_t size() const { return notices_.size(); }

private:
    struct Notice {
        std::string tag;
        std::string session;
    };
    std::string run_;
    std::uint64_t next_ = 1;
    std::deque<Notice> notices_;
};

}  // namespace agentdesk::ui
