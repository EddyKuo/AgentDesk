// When the window draws: what owes a frame, how long the loop sleeps, and that it does sleep.
#include "agentdesk/ui/frame_pacer.hpp"

#include <gtest/gtest.h>

using agentdesk::ui::FramePacer;

namespace {
constexpr long long kIdle = 1000;  // the interface wants nothing sooner

// Draws everything owed, as the main loop does: a wait of nothing always "runs out" in between.
int draw_all(FramePacer& p, long long next_ms) {
    int drawn = 0;
    while (p.wait_ms(next_ms) == 0 && drawn < 100) {
        p.timed_out();
        p.drew(false);
        ++drawn;
    }
    return drawn;
}

// A pacer that has drawn its first frames.
FramePacer settled() {
    FramePacer p;
    draw_all(p, kIdle);
    return p;
}
}  // namespace

TEST(FramePacer, ANewWindowDrawsThenSleeps) {
    FramePacer p;
    EXPECT_TRUE(p.due());
    EXPECT_EQ(draw_all(p, kIdle), 3);
    EXPECT_FALSE(p.due());
    EXPECT_EQ(p.wait_ms(kIdle), kIdle);
}

// The wait is zero while frames are owed, so it runs out at once: that must not owe another frame,
// or the window draws at the display's full rate for good.
TEST(FramePacer, AnOwedFrameNeverRenewsItself) {
    FramePacer p = settled();
    p.input();
    EXPECT_EQ(draw_all(p, kIdle), 3);
    p.woken();
    EXPECT_EQ(draw_all(p, kIdle), 1);
}

TEST(FramePacer, NewsDrawsAtOnceAndSettlesOnce) {
    FramePacer p = settled();
    p.woken();
    EXPECT_EQ(draw_all(p, kIdle), 1);
    const long long wait = p.wait_ms(kIdle);
    EXPECT_GT(wait, 0);
    EXPECT_LE(wait, 50);
    p.timed_out();
    EXPECT_EQ(draw_all(p, kIdle), 1);
    EXPECT_EQ(p.wait_ms(kIdle), kIdle);  // and nothing after it
}

TEST(FramePacer, ATurningMarkCostsItsOwnFramesOnly) {
    FramePacer p = settled();
    int drawn = 0;
    for (int i = 0; i < 20; ++i) {
        EXPECT_EQ(p.wait_ms(33), 33);
        p.timed_out();
        drawn += draw_all(p, 33);
    }
    EXPECT_EQ(drawn, 20);
    // It stops: its last frame is settled like any other.
    EXPECT_LE(p.wait_ms(kIdle), 50);
    p.timed_out();
    EXPECT_EQ(draw_all(p, kIdle), 1);
    EXPECT_EQ(p.wait_ms(kIdle), kIdle);
}

TEST(FramePacer, InputDrawsThreeFramesAndNoMore) {
    FramePacer p = settled();
    p.woken();
    p.input();
    EXPECT_EQ(draw_all(p, kIdle), 3);
    EXPECT_EQ(p.wait_ms(kIdle), kIdle);
}

TEST(FramePacer, QueuedInputAsksForOneMoreFrame) {
    FramePacer p = settled();
    p.woken();
    p.drew(true);
    EXPECT_TRUE(p.due());
    p.drew(false);
    EXPECT_FALSE(p.due());
}

TEST(FramePacer, AHiddenWindowOwesNothing) {
    FramePacer p = settled();
    p.woken();
    p.hidden();
    EXPECT_FALSE(p.due());
    EXPECT_EQ(p.wait_ms(kIdle), kIdle);
}

TEST(FramePacer, ADeadlineInThePastIsNow) {
    FramePacer p = settled();
    EXPECT_EQ(p.wait_ms(-5), 0);
    p.timed_out();  // it was due: the wait ran out with nothing owed
    EXPECT_TRUE(p.due());
}
