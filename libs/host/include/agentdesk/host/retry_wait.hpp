#pragma once

#include <algorithm>
#include <chrono>
#include <iterator>
#include <optional>

namespace agentdesk::host {

// How long to wait before a kept terminal is started again (design doc 7.12): longer after each loss
// or failed start, and from the shortest again once a start has lasted.
class RetryWait {
public:
    using Clock = std::chrono::steady_clock;

    void started(Clock::time_point now) { started_ = now; }

    std::chrono::milliseconds next(Clock::time_point now) {
        // A failed start leaves started_ empty: that never counts as having lasted.
        const bool lasted = started_ && now - *started_ >= kLasted;
        started_.reset();
        const auto longer = std::upper_bound(std::begin(kWaits), std::end(kWaits), last_);
        last_ = lasted ? kWaits[0] : longer != std::end(kWaits) ? *longer : *std::rbegin(kWaits);
        return last_;
    }

private:
    static constexpr std::chrono::seconds kLasted{10};
    static constexpr std::chrono::milliseconds kWaits[] = {
        std::chrono::milliseconds(1500),  std::chrono::milliseconds(3000),  std::chrono::milliseconds(6000),
        std::chrono::milliseconds(12000), std::chrono::milliseconds(30000), std::chrono::milliseconds(60000)};
    std::optional<Clock::time_point> started_;
    std::chrono::milliseconds last_{0};
};

}  // namespace agentdesk::host
