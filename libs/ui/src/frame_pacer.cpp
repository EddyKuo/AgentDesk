// When the window draws; see frame_pacer.hpp.
#include "agentdesk/ui/frame_pacer.hpp"

#include <algorithm>

namespace agentdesk::ui {
namespace {
constexpr int kInputFrames = 3;
constexpr long long kSettleAfterMs = 30;
// A next frame within this settles the layout as well: a turning mark costs its own frames only.
constexpr long long kSoonMs = 100;
}  // namespace

void FramePacer::owe(int frames) {
    owed_ = std::max(owed_, frames);
}

void FramePacer::input() {
    owe(kInputFrames);
    settle_ = false;  // these frames settle whatever came before them
}

void FramePacer::woken() {
    owe(1);
    settle_ = true;
}

void FramePacer::timed_out() {
    if (owed_ > 0)
        return;
    owe(1);
    settle_ = !settling_;
}

void FramePacer::hidden() {
    owed_ = 0;
    settle_ = false;
}

void FramePacer::drew(bool more_input) {
    owed_ = std::max(0, owed_ - 1);
    if (more_input)
        owe(1);
}

long long FramePacer::wait_ms(long long next_ms) {
    settling_ = false;
    if (owed_ > 0)
        return 0;
    next_ms = std::max(0LL, next_ms);
    settling_ = settle_ && next_ms > kSoonMs;
    return settling_ ? kSettleAfterMs : next_ms;
}

}  // namespace agentdesk::ui
