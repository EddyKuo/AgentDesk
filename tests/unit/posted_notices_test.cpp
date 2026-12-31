// Which system notifications can still be clicked (ui/posted_notices.hpp).
#include "agentdesk/ui/posted_notices.hpp"

#include <gtest/gtest.h>

using agentdesk::ui::PostedNotices;

TEST(PostedNotices, AClickLeadsToTheSessionOnce) {
    PostedNotices notices("run");
    const auto a = notices.post("one");
    const auto b = notices.post("");
    EXPECT_NE(a.tag, b.tag);
    EXPECT_EQ(notices.take(a.tag), "one");
    EXPECT_EQ(notices.take(a.tag), std::nullopt);
    EXPECT_EQ(notices.take(b.tag), "");  // about no terminal: AgentDesk only comes forward
}

TEST(PostedNotices, AClickOnAnotherRunsNotificationIsNotOurs) {
    PostedNotices before("run1");
    PostedNotices now("run2");
    const auto old = before.post("one");
    now.post("two");
    EXPECT_EQ(now.take(old.tag), std::nullopt);
    EXPECT_EQ(now.size(), 1U);
}

TEST(PostedNotices, TheOldestGoesWhenFull) {
    PostedNotices notices("run");
    const auto first = notices.post("first");
    for (std::size_t i = 1; i < PostedNotices::kMax; ++i)
        EXPECT_FALSE(notices.post("s").expired);
    EXPECT_EQ(notices.post("last").expired, first.tag);
    EXPECT_EQ(notices.size(), PostedNotices::kMax);
    EXPECT_EQ(notices.take(first.tag), std::nullopt);
}
