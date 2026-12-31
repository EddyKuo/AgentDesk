// OSC 7577 reports: finding them in the output, what counts as authentic, and what a valid one is.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include <filesystem>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "agentdesk/platform/system.hpp"
#include "agentdesk/terminal/resume_report.hpp"

using namespace agentdesk;
using terminal::ResumeReport;
using terminal::ResumeStream;
using Action = ResumeReport::Action;

namespace {

const std::string kToken = "dummy-token-replace-me";
constexpr std::uint64_t kTime = 1795543200;

std::optional<ResumeReport> read(const std::string& body, std::uint64_t now = kTime,
                                 const std::string& token = kToken) {
    return terminal::authenticate_resume_report(body, token, now, platform::sha256_hex);
}

std::string signed_body(const std::string& fields) {
    return fields + ":mac=" + terminal::resume_mac(fields, kToken, platform::sha256_hex);
}

// A report of pid 5 with a right mac.
std::optional<ResumeReport> authentic(const std::string& fields) {
    return read(signed_body("pid=5:time=" + std::to_string(kTime) + ":" + fields));
}

Action action_of(const std::string& fields) {
    const auto r = authentic(fields);
    EXPECT_TRUE(r) << fields;
    return r ? r->action : Action::kSet;
}

const std::string kEditor =
    "pid=74877:time=1795543200:argv=bnZpbQ==,LVM=,"
    "L2hvbWUvdXNlci8ubG9jYWwvc3RhdGUvbnZpbS9zZXNzaW9ucy84ZjJjMWQudmlt"
    ":mac=9dbb99bfb856749a87563839d7ce9062818d78cf25909db93f309e0cd3b1909b";
const std::string kGitTool =
    "pid=74877:time=1795543200:argv=bGF6eWdpdA==:cwd=L2hvbWUvdXNlci9zcmMvcHJvamVjdA=="
    ":mac=35cb909805c380336efd3689a125acc774a9dec8422a1d21492ebec06ca758e1";
const std::string kWrapped =
    "pid=90412:time=1795543200:argv=cmVzdW1lLXdyYXA=,c3No,ZGV2Ym94"
    ":mac=e76149d0ba54a83570ffab0583867dacdfa23928ba9d18604f0badea88b62b65";
const std::string kClear =
    "pid=74877:time=1795543200:clear=1:mac=c30603369f98fef581a4098be889175b0c74f0641e49f8b25f4326cb38f97c93";

}  // namespace

// The protocol's published examples, macs included.
TEST(ResumeReport, PublishedExamplesAreRead) {
    const auto editor = read(kEditor);
    ASSERT_TRUE(editor);
    EXPECT_EQ(editor->action, Action::kSet);
    EXPECT_EQ(editor->pid, 74877u);
    EXPECT_EQ(editor->time, kTime);
    EXPECT_EQ(editor->argv,
              (std::vector<std::string>{"nvim", "-S", "/home/user/.local/state/nvim/sessions/8f2c1d.vim"}));
    EXPECT_FALSE(editor->cwd);

    const auto wrapped = read(kWrapped);
    ASSERT_TRUE(wrapped);
    EXPECT_EQ(wrapped->argv, (std::vector<std::string>{"resume-wrap", "ssh", "devbox"}));

    const auto clear = read(kClear);
    ASSERT_TRUE(clear);
    EXPECT_EQ(clear->action, Action::kClear);

    // Its folder is absolute on one system only; the mac is right on both.
    const auto git = read(kGitTool);
    ASSERT_TRUE(git);
    if (std::filesystem::path("/home/user/src/project").is_absolute()) {
        EXPECT_EQ(git->action, Action::kSet);
        EXPECT_EQ(git->cwd, "/home/user/src/project");
    } else {
        EXPECT_EQ(git->action, Action::kRefuse);
    }
}

// Nothing without the terminal's own mac, or from another time, counts at all: not even as a refusal,
// which would take back what the program said before.
TEST(ResumeReport, AnythingUnauthenticIsNothing) {
    EXPECT_TRUE(read(kEditor, kTime + 60));
    EXPECT_TRUE(read(kEditor, kTime - 60));
    EXPECT_FALSE(read(kEditor, kTime + 61));
    EXPECT_FALSE(read(kEditor, kTime - 61));
    EXPECT_FALSE(read(kEditor, kTime, "another token"));
    EXPECT_FALSE(read(kEditor, kTime, ""));
    std::string changed = kEditor;
    changed.replace(changed.find("LVM="), 4, "LVN=");
    EXPECT_FALSE(read(changed));
    std::string upper = kClear;
    upper.replace(upper.find("mac=c"), 5, "mac=C");
    EXPECT_FALSE(read(upper)) << "the mac is lower-case hex";
    EXPECT_FALSE(read(kEditor.substr(0, kEditor.size() - 1)));
    EXPECT_FALSE(read(kEditor + "0"));
    EXPECT_FALSE(read(kClear.substr(0, kClear.find(":mac="))));
    EXPECT_FALSE(read(""));
    // One pid and one time, even when signed.
    EXPECT_FALSE(authentic("clear=1:pid=6"));
    EXPECT_FALSE(authentic("clear=1:time=99999999999999999999999"));
}

TEST(ResumeReport, AuthenticButInvalidIsARefusal) {
    for (const char* fields :
         {"argv=Yg==:argv=Yg==", "argv=Yg==:clear=1", "argv=Yg==:need=later", "argv=Yg==:Tag=x",
          "argv=Yg==:unknown=!", "argv=Yg==:need=", "argv=Yg=", "argv=Yh==", "argv=Yg===",
          "argv=Yg==,wqA=,AA==", "argv=Yg==,f4A=", "argv=Yg==,woA=", "argv=", "argv=Li9h",
          "argv=LWE=", "argv=Yg==:cwd=cmVs", "clear=0", "clear=1:pid=5"})
        EXPECT_EQ(action_of(fields), Action::kRefuse) << fields;
}

TEST(ResumeReport, UnpaddedAndEmptyArgumentsAndUnknownFieldsAreFine) {
    const auto r = authentic("argv=Yg,LA==,:unused=abc");
    ASSERT_TRUE(r);
    EXPECT_EQ(r->action, Action::kSet);
    EXPECT_EQ(r->argv, (std::vector<std::string>{"b", ",", ""}));
}

TEST(ResumeReport, AtMost64Arguments) {
    std::string argv = "argv=Yg";
    for (int i = 0; i < 63; ++i)
        argv += ",YQ";
    const auto most = authentic(argv);
    ASSERT_TRUE(most);
    EXPECT_EQ(most->argv.size(), 64u);
    EXPECT_EQ(action_of(argv + ",YQ"), Action::kRefuse);
}

TEST(ResumeStream, FindsAReportHoweverItIsCut) {
    for (const std::string end : {"\x07", "\x1b\\"}) {
        const std::string frame = "\x1b]7577;" + kClear + end;
        for (std::size_t cut = 0; cut <= frame.size(); ++cut) {
            ResumeStream s;
            auto found = s.feed(frame.substr(0, cut));
            for (auto& b : s.feed(frame.substr(cut)))
                found.push_back(std::move(b));
            ASSERT_EQ(found.size(), 1u) << cut;
            EXPECT_EQ(found[0].text, kClear);
            EXPECT_EQ(found[0].offset, frame.size());
        }
    }
}

TEST(ResumeStream, StartsOverAfterOtherSequences) {
    const std::string frame = "\x1b]7577;x\x07";
    const auto found_after = [&](const std::string& before) {
        return ResumeStream().feed(before + frame).size();
    };
    EXPECT_EQ(found_after("output\x1b]0;"), 1u) << "an unfinished title";
    EXPECT_EQ(found_after("\x1b[31mred\x1b[0m"), 1u);
    EXPECT_EQ(found_after("\x1b]0;title\x07"), 1u);
    // Inside another program's string it is that string's text.
    EXPECT_EQ(ResumeStream().feed("\x1bPq]7577;x\x07").size(), 0u);
    // CAN drops what has begun.
    EXPECT_EQ(ResumeStream().feed("\x1b]7577;x\x18y\x07").size(), 0u);
    EXPECT_EQ(ResumeStream().feed("\x1b]75771;x\x07\x1b]757;x\x07\x1b]7501;x\x07").size(), 0u);
}

TEST(ResumeStream, WholeSequenceIsAtMost8192Bytes) {
    for (const std::string end : {"\x07", "\x1b\\"}) {
        const std::size_t most = terminal::kMaxResumeSequence - std::string("\x1b]7577;").size() - end.size();
        EXPECT_EQ(ResumeStream().feed("\x1b]7577;" + std::string(most, 'a') + end).size(), 1u);
        ResumeStream s;
        EXPECT_EQ(s.feed("\x1b]7577;" + std::string(most + 1, 'a') + end).size(), 0u);
        EXPECT_EQ(s.feed("\x1b]7577;next" + end).size(), 1u) << "and the next one is read again";
    }
}

TEST(ResumeStream, OffsetsGoOnAfterAHandover) {
    ResumeStream s(1000);
    const auto found = s.feed("ab\x1b]7577;x\x07");
    ASSERT_EQ(found.size(), 1u);
    EXPECT_EQ(found[0].offset, 1011u);
    EXPECT_EQ(s.offset(), 1011u);
}
