// Which system notifications can still be clicked, and where each leads.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "agentdesk/ui/posted_notices.hpp"

#include <algorithm>

namespace agentdesk::ui {

PostedNotices::Posted PostedNotices::post(Notice notice) {
    Posted out{run_ + "/" + std::to_string(next_++), std::nullopt};
    if (notices_.size() == kMax) {
        out.expired = std::move(notices_.front().first);
        notices_.pop_front();
    }
    notices_.emplace_back(out.tag, std::move(notice));
    return out;
}

std::optional<PostedNotices::Notice> PostedNotices::take(std::string_view tag) {
    const auto it =
        std::ranges::find(notices_, tag, [](const auto& n) -> std::string_view { return n.first; });
    if (it == notices_.end())
        return std::nullopt;
    Notice notice = std::move(it->second);
    notices_.erase(it);
    return notice;
}

}  // namespace agentdesk::ui
