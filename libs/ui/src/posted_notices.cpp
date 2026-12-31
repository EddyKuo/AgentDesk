// Which system notifications can still be clicked, and where each leads.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "agentdesk/ui/posted_notices.hpp"

#include <algorithm>

namespace agentdesk::ui {

PostedNotices::Posted PostedNotices::post(std::string session) {
    Posted out{run_ + "/" + std::to_string(next_++), std::nullopt};
    if (notices_.size() == kMax) {
        out.expired = std::move(notices_.front().tag);
        notices_.pop_front();
    }
    notices_.push_back({out.tag, std::move(session)});
    return out;
}

std::optional<std::string> PostedNotices::take(std::string_view tag) {
    const auto it = std::ranges::find(notices_, tag, &Notice::tag);
    if (it == notices_.end())
        return std::nullopt;
    std::string session = std::move(it->session);
    notices_.erase(it);
    return session;
}

}  // namespace agentdesk::ui
