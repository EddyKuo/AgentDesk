// Which system notifications can still be clicked (ui/posted_notices.hpp).
#include "agentdesk/ui/posted_notices.hpp"

#include <gtest/gtest.h>

using agentdesk::ui::PostedNotices;

namespace {
PostedNotices::Notice about(const char* session) {
    return {.title = "title", .session = session};
}
}  // namespace

TEST(PostedNotices, AClickLeadsToTheSessionOnce) {
    PostedNotices notices("run");
    const auto a = notices.post(about("one"));
    const auto b = notices.post(about(""));
    EXPECT_NE(a.tag, b.tag);
    EXPECT_EQ(notices.take(a.tag).value().session, "one");
    EXPECT_FALSE(notices.take(a.tag));
    EXPECT_EQ(notices.take(b.tag).value().session, "");  // about no terminal: AgentDesk only comes forward
}

TEST(PostedNotices, OneTheSystemRefusedComesBackWhole) {
    PostedNotices notices("run");
    const auto posted = notices.post({.title = "claude needs you",
                                      .body = "app / 1",
                                      .session = "one",
                                      .color = 0xff0000ffU,
                                      .seconds = 8});
    const auto back = notices.take(posted.tag).value();
    EXPECT_EQ(back.title, "claude needs you");
    EXPECT_EQ(back.body, "app / 1");
    EXPECT_EQ(back.session, "one");
    EXPECT_EQ(back.color, 0xff0000ffU);
    EXPECT_EQ(back.seconds, 8);
}

TEST(PostedNotices, AClickOnAnotherRunsNotificationIsNotOurs) {
    PostedNotices before("run1");
    PostedNotices now("run2");
    const auto old = before.post(about("one"));
    now.post(about("two"));
    EXPECT_FALSE(now.take(old.tag));
    EXPECT_EQ(now.size(), 1U);
}

TEST(PostedNotices, TheOldestGoesWhenFull) {
    PostedNotices notices("run");
    const auto first = notices.post(about("first"));
    for (std::size_t i = 1; i < PostedNotices::kMax; ++i)
        EXPECT_FALSE(notices.post(about("s")).expired);
    EXPECT_EQ(notices.post(about("last")).expired, first.tag);
    EXPECT_EQ(notices.size(), PostedNotices::kMax);
    EXPECT_FALSE(notices.take(first.tag));
}
