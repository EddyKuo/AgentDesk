// The commands a terminal's programs reported: who may report, which one is used, when it is
// forgotten, and the private files they go through.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <system_error>
#include <vector>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "agentdesk/host/program_resume.hpp"
#include "agentdesk/host/resume_launch.hpp"
#include "agentdesk/host/retry_wait.hpp"
#include "agentdesk/host/store.hpp"
#include "agentdesk/platform/ipc_transport.hpp"
#include "agentdesk/platform/resume.hpp"
#include "agentdesk/platform/system.hpp"
#include "agentdesk/platform/text.hpp"

using namespace agentdesk;
using host::ProgramResume;
using host::ResumeState;
using platform::ProcessLook;

namespace {

constexpr std::int64_t kNow = 1795543200;  // unix seconds
const std::string kToken = "dummy-token-replace-me";

// A terminal whose first process is pid 10, with made-up processes.
struct Terminal {
    std::map<std::uint32_t, ProcessLook> processes;
    bool folder_is_private = true;
    std::unique_ptr<ProgramResume> resume;

    Terminal() {
        add(10, 1);
        ProgramResume::System system;
        system.look = [this](std::uint32_t pid) {
            const auto it = processes.find(pid);
            ProcessLook gone;
            gone.presence = ProcessLook::Presence::kGone;
            return it == processes.end() ? gone : it->second;
        };
        system.folder = [](std::uint32_t pid) { return "folder of " + std::to_string(pid); };
        system.folder_is_private = [this] { return folder_is_private; };
        resume = std::make_unique<ProgramResume>("me", kToken, system);
    }
    // By default a process started later than any with a lower pid.
    void add(std::uint32_t pid, std::uint32_t parent, std::uint64_t started = 0) {
        ProcessLook p;
        p.presence = ProcessLook::Presence::kAlive;
        p.identity = {pid, started != 0 ? started : pid * 100ull};
        p.parent = parent;
        p.account = "me";
        processes[pid] = p;
    }
    bool print(const std::string& fields, std::int64_t at = kNow, const std::string& token = kToken) {
        const std::string mac = terminal::resume_mac(fields, token, platform::sha256_hex);
        return resume->feed(10, "\x1b]7577;" + fields + ":mac=" + mac + "\x07", at * 1000);
    }
    bool report(std::uint32_t pid, const std::string& argv, std::int64_t time = kNow) {
        return print("pid=" + std::to_string(pid) + ":time=" + std::to_string(time) + ":argv=" + argv, time);
    }
    bool clear(std::uint32_t pid, std::int64_t time = kNow) {
        return print("pid=" + std::to_string(pid) + ":time=" + std::to_string(time) + ":clear=1", time);
    }
    // The program that would be started; "" when there is none.
    [[nodiscard]] std::string choice() const {
        const auto s = resume->state();
        return s.choice() != nullptr ? s.choice()->argv.front() : "";
    }
};

// base64 of "a", "b", "c"
const char* const kA = "YQ==";
const char* const kB = "Yg==";
const char* const kC = "Yw==";

class PrivateFolder : public ::testing::Test {
protected:
    void SetUp() override {
        dir_ = std::filesystem::temp_directory_path() / ("agentdesk-resume-" + platform::new_uuid());
        platform::create_private_folder(dir_);
        if (!platform::is_private_folder(dir_))
            GTEST_SKIP() << "the temporary folder is not inside this account's profile";
    }
    void TearDown() override {
        std::error_code ec;
        std::filesystem::remove_all(dir_, ec);
    }
    [[nodiscard]] std::size_t files() const {
        std::size_t n = 0;
        for ([[maybe_unused]] const auto& entry : std::filesystem::directory_iterator(dir_))
            ++n;
        return n;
    }
    std::filesystem::path dir_;
    const std::string id_ = platform::new_uuid();
};

}  // namespace

TEST(ProgramResume, KeepsWhatAProgramOfTheTerminalReports) {
    Terminal t;
    t.add(11, 10);
    t.add(12, 11);
    EXPECT_TRUE(t.report(12, std::string(kA) + ",YiBj"));
    const auto state = t.resume->state();
    ASSERT_NE(state.choice(), nullptr);
    const auto& c = *state.choice();
    EXPECT_EQ(c.argv, (std::vector<std::string>{"a", "b c"}));
    EXPECT_EQ(c.owner, (platform::ProcessIdentity{12, 1200}));
    EXPECT_EQ(c.ancestors, (std::vector<platform::ProcessIdentity>{{11, 1100}, {10, 1000}}));
    EXPECT_EQ(c.owner_cwd, "folder of 12");
    EXPECT_FALSE(c.reported_cwd);
}

TEST(ProgramResume, OtherProcessesCannotReport) {
    Terminal t;
    t.add(20, 1);  // elsewhere on the computer
    EXPECT_TRUE(t.report(20, kA)) << "remembered as refused";
    EXPECT_EQ(t.choice(), "");
    t.report(99, kA);  // not running
    EXPECT_EQ(t.choice(), "");
    t.add(21, 10);
    t.processes[21].account = "somebody else";
    t.report(21, kA);
    EXPECT_EQ(t.choice(), "");
    // Its parent ended and the pid went to a newer process: that one is not its ancestor.
    t.add(30, 10, 5000);
    t.add(22, 30, 2200);
    t.report(22, kA);
    EXPECT_EQ(t.choice(), "");
    // The first process's pid, but another process.
    Terminal reused;
    reused.add(11, 10);
    reused.report(11, kA);
    EXPECT_EQ(reused.choice(), "a");
    reused.add(10, 1, 9000);
    reused.add(12, 10, 9100);
    reused.report(12, kB);
    EXPECT_EQ(reused.choice(), "a");
}

// Text without the terminal's token (a file, a log, another machine) sets, replaces and clears nothing.
TEST(ProgramResume, UnauthenticatedOutputChangesNothing) {
    Terminal t;
    t.add(11, 10);
    const std::string planted = "pid=11:time=" + std::to_string(kNow) + ":argv=" + kB;
    EXPECT_FALSE(t.print(planted, kNow, "a guess"));
    EXPECT_EQ(t.choice(), "");
    t.report(11, kA);
    const auto before = to_json(t.resume->state()).dump();
    EXPECT_FALSE(t.print(planted, kNow, "a guess"));
    EXPECT_FALSE(t.print("pid=11:time=" + std::to_string(kNow) + ":clear=1", kNow, "a guess"));
    EXPECT_FALSE(t.print(planted, kNow + 61)) << "too old";
    EXPECT_FALSE(t.resume->feed(10, "\x1b]7577;" + planted + "\x07", kNow * 1000)) << "no mac";
    EXPECT_EQ(to_json(t.resume->state()).dump(), before);
}

TEST(ProgramResume, TheLatestReportWinsAndARefusalTakesBack) {
    Terminal t;
    t.add(11, 10);
    t.add(12, 10);
    t.report(11, kA);
    t.report(12, kB);
    EXPECT_EQ(t.choice(), "b");
    t.report(11, kC);  // the same second is fine: it came later in the output
    EXPECT_EQ(t.choice(), "c");
    EXPECT_FALSE(t.report(11, kA, kNow - 1)) << "an older report printed again";
    EXPECT_EQ(t.choice(), "c");
    t.report(11, "Li9h");  // "./a": authentic, not allowed
    EXPECT_EQ(t.choice(), "b");
}

TEST(ProgramResume, AClearedCommandStaysCleared) {
    Terminal t;
    t.add(11, 10);
    t.report(11, kA, kNow);
    EXPECT_TRUE(t.clear(11, kNow + 5));
    EXPECT_EQ(t.choice(), "");
    // The first report is still authentic for a while; showing it again brings nothing back.
    EXPECT_FALSE(t.print("pid=11:time=" + std::to_string(kNow) + ":argv=" + kA, kNow + 10));
    EXPECT_EQ(t.choice(), "");
    t.report(11, kB, kNow + 5);
    EXPECT_EQ(t.choice(), "b");
    // Once nothing older can be authentic any more, the reminder goes.
    t.clear(11, kNow + 6);
    t.add(12, 10);
    t.report(12, kC, kNow + 200);
    EXPECT_FALSE(t.resume->state().words.contains(11));
}

// A shell-like program that reports and starts another one that does too: they come back as one.
TEST(ProgramResume, AProgramInsideAReportingOneIsPartOfIt) {
    Terminal t;
    t.add(11, 10);
    t.add(12, 11);
    t.add(13, 12);
    t.report(11, kA);
    t.report(13, kB);
    EXPECT_EQ(t.choice(), "a");
    t.clear(11);
    EXPECT_EQ(t.choice(), "b");
}

TEST(ProgramResume, AtMost256ProgramsAreRemembered) {
    Terminal t;
    for (std::uint32_t pid = 100; pid < 100 + 256; ++pid) {
        t.add(pid, 10);
        EXPECT_TRUE(t.report(pid, kA));
    }
    t.add(1000, 10);
    EXPECT_FALSE(t.report(1000, kB));
    EXPECT_EQ(t.choice(), "a");
    EXPECT_TRUE(t.report(100, kC)) << "one of them may still change its own";
    EXPECT_EQ(t.choice(), "c");
}

// A program that ended by itself is not started again; one that ended moments before the terminal did
// probably ended for the same reason.
TEST(ProgramResume, AnEndedProgramIsForgottenAfterTwoSeconds) {
    Terminal t;
    t.add(11, 10);
    t.report(11, kA);
    EXPECT_FALSE(t.resume->check_exits(59'000));
    const auto look = t.processes[11];
    t.processes.erase(11);
    EXPECT_TRUE(t.resume->check_exits(60'000));
    EXPECT_FALSE(t.resume->check_exits(61'999));
    EXPECT_EQ(t.choice(), "a");
    // It was only a moment that it could not be seen.
    t.processes[11] = look;
    EXPECT_TRUE(t.resume->check_exits(61'999));
    t.processes[11].presence = ProcessLook::Presence::kUnknown;
    EXPECT_FALSE(t.resume->check_exits(90'000)) << "not known to be gone";
    // The pid now belongs to another process: the program is gone.
    t.add(11, 10, 7777);
    EXPECT_TRUE(t.resume->check_exits(100'000));
    EXPECT_TRUE(t.resume->check_exits(102'000));
    EXPECT_EQ(t.choice(), "");
}

// A program that fails as soon as it is brought back must not be started for ever.
TEST(ProgramResume, AShortLivedResumedProgramIsNotTriedAgain) {
    const auto lost_after = [](std::int64_t ms, bool resumed) {
        Terminal t;
        t.add(11, 10);
        t.report(11, kA);
        if (resumed)
            t.resume->mark_resumed(60'000);
        ResumeState s = t.resume->state();
        s.lost(60'000 + ms, std::nullopt);
        return !s.empty();
    };
    EXPECT_FALSE(lost_after(9'999, true));
    EXPECT_TRUE(lost_after(10'000, true));
    EXPECT_TRUE(lost_after(0, false));
}

// The terminal's first process was killed on its own: its command goes, one of its children's stays.
TEST(ProgramResume, AKilledFirstProcessTakesItsOwnCommandWithIt) {
    Terminal t;
    t.report(10, kA);
    ResumeState s = t.resume->state();
    EXPECT_TRUE(s.choice()->ancestors.empty());
    s.lost(0, 10);
    EXPECT_TRUE(s.empty());
    Terminal with_child;
    with_child.add(11, 10);
    with_child.report(11, kA);
    s = with_child.resume->state();
    s.lost(0, 10);
    EXPECT_FALSE(s.empty());
}

// Once others could read the folder the commands are kept in, nothing is kept any more.
TEST(ProgramResume, NothingIsKeptInAFolderThatIsNotPrivate) {
    Terminal t;
    t.add(11, 10);
    t.report(11, kA);
    t.folder_is_private = false;
    EXPECT_TRUE(t.report(11, kB));
    EXPECT_EQ(t.choice(), "");
    t.folder_is_private = true;
    EXPECT_FALSE(t.report(11, kB));
    EXPECT_EQ(t.choice(), "");
}

TEST(ProgramResume, SavedStateHasCommandsButNoToken) {
    Terminal t;
    t.add(11, 10);
    t.print("pid=11:time=" + std::to_string(kNow) + ":argv=YQ==,YiBj");
    t.add(12, 10);
    t.clear(12);
    t.resume->mark_resumed(5);
    const auto j = to_json(t.resume->state());
    EXPECT_EQ(j.dump().find(kToken), std::string::npos);
    EXPECT_EQ(j["words"].size(), 1u) << "only what holds a command";
    const ResumeState back = host::resume_state_from_json(j);
    ASSERT_NE(back.choice(), nullptr);
    EXPECT_EQ(back.choice()->argv, (std::vector<std::string>{"a", "b c"}));
    EXPECT_EQ(back.resumed_ms, 5);
    EXPECT_EQ(back.account, "me");
    EXPECT_EQ(to_json(back), j);
}

TEST_F(PrivateFolder, HandoverKeepsTokenAndPlaceInTheOutput) {
    const auto old = ProgramResume::create(dir_);
    if (!old)
        GTEST_SKIP() << "elevated";
    EXPECT_EQ(old->token().size(), 32u);
    EXPECT_NE(old->token(), ProgramResume::create(dir_)->token());
    old->feed(1, "12345", 0);
    const auto handed = old->handover();
    const auto next = ProgramResume::adopt(handed, dir_);
    EXPECT_EQ(next->token(), old->token());
    EXPECT_EQ(next->handover(), handed);
}

TEST_F(PrivateFolder, ALaunchFileIsTakenOnce) {
    const host::ResumeLaunch launch{{"program", "with \"quotes\"", "$x"}, "folder", {"shell", "-NoLogo"}};
    const auto name = host::write_resume_launch(dir_, id_, launch);
    const auto file = dir_ / name;
    EXPECT_EQ(files(), 1u);
    const auto taken = host::take_resume_launch(file);
    ASSERT_TRUE(taken);
    EXPECT_EQ(taken->argv, launch.argv);
    EXPECT_EQ(taken->cwd, launch.cwd);
    EXPECT_EQ(taken->shell, launch.shell);
    EXPECT_FALSE(host::take_resume_launch(file));
    EXPECT_EQ(files(), 0u);
}

TEST_F(PrivateFolder, OnlyLaunchFilesAreTakenOrRemoved) {
    // As the host writes them: on macOS a file others could read is refused whatever its name.
    const auto write = [&](const std::filesystem::path& p, const std::string& text) {
        platform::write_private_file(p, text);
        return p;
    };
    const std::string good = R"({"argv":["a"],"cwd":"b","shell":[]})";
    const std::string nonce(32, 'a');
    EXPECT_FALSE(host::take_resume_launch(write(dir_ / "resume.json", good)));
    EXPECT_FALSE(host::take_resume_launch(write(dir_ / ("resume-" + id_ + "-short.json"), good)));
    EXPECT_FALSE(host::take_resume_launch("resume-" + id_ + "-" + nonce + ".json")) << "not absolute";
    host::remove_resume_launch(dir_, "resume.json");
    host::remove_resume_launch(dir_, "../resume-" + id_ + "-" + nonce + ".json");
    EXPECT_EQ(files(), 2u);

    const auto name = "resume-" + id_ + "-" + nonce + ".json";
    EXPECT_FALSE(host::take_resume_launch(write(dir_ / name, "{}")));
    EXPECT_FALSE(host::take_resume_launch(write(dir_ / name, R"({"argv":[],"cwd":"b","shell":[]})")));
    EXPECT_FALSE(host::take_resume_launch(write(dir_ / name, good + std::string(128 * 1024, ' '))));
    EXPECT_EQ(files(), 2u) << "each was deleted";
    EXPECT_TRUE(host::take_resume_launch(write(dir_ / name, good)));
    // Left behind by a host that ended: whole and half taken ones go, other files stay.
    write(dir_ / name, good);
    write((dir_ / name).replace_extension(".taken"), good);
    host::remove_resume_launches(dir_);
    EXPECT_EQ(files(), 2u);
}

TEST_F(PrivateFolder, CommandsAreSavedWholeAndWithoutACopy) {
    Terminal t;
    t.add(11, 10);
    t.report(11, kA);
    host::save_resume_states(dir_, {{id_, t.resume->state()}});
    host::save_resume_states(dir_, {{id_, t.resume->state()}});
    EXPECT_EQ(files(), 1u);
    const auto loaded = host::load_resume_states(dir_);
    ASSERT_EQ(loaded.size(), 1u);
    EXPECT_EQ(loaded.at(id_).choice()->argv.front(), "a");
    host::save_resume_states(dir_, {});
    EXPECT_EQ(files(), 0u);
    EXPECT_TRUE(host::load_resume_states(dir_).empty());
    std::ofstream(dir_ / "programs.json") << R"({"schema_version":1,"sessions":{"x":{"words":3}}})";
    EXPECT_TRUE(host::load_resume_states(dir_).empty());
    std::ofstream(dir_ / "programs.json") << "{";
    EXPECT_TRUE(host::load_resume_states(dir_).empty());
}

TEST_F(PrivateFolder, TheFolderTheProgramNamedMustExist) {
    const std::string here = platform::to_utf8(dir_.native());
    host::ResumeCommand c;
    EXPECT_EQ(host::resume_folder(c, "fallback"), "fallback");
    c.owner_cwd = here;
    EXPECT_EQ(host::resume_folder(c, "fallback"), here);
    c.reported_cwd = here;
    c.owner_cwd.clear();
    EXPECT_EQ(host::resume_folder(c, "fallback"), here);
    c.reported_cwd = here + "/gone";
    EXPECT_FALSE(host::resume_folder(c, "fallback"));
}

// A real process, looked at through the system's own functions.
TEST(ProcessLook, KnowsThisProcess) {
    const auto me = platform::look_at_process(platform::current_pid());
    EXPECT_EQ(me.presence, ProcessLook::Presence::kAlive);
    EXPECT_EQ(me.identity.pid, platform::current_pid());
    EXPECT_NE(me.identity.started, 0u);
    EXPECT_NE(me.parent, 0u);
    EXPECT_FALSE(me.account.empty());
    EXPECT_EQ(me.identity, platform::look_at_process(platform::current_pid()).identity);
    std::error_code ec;
    EXPECT_TRUE(
        std::filesystem::equivalent(platform::to_wide(platform::process_folder(platform::current_pid())),
                                    std::filesystem::current_path(), ec));
}

TEST(PrivateFolders, OutsideTheProfileIsNotPrivate) {
    EXPECT_FALSE(platform::is_private_folder(std::filesystem::current_path().root_path()));
    EXPECT_FALSE(platform::is_private_folder(platform::home_dir()));
    EXPECT_FALSE(platform::is_private_folder(platform::home_dir() / "agentdesk-no-such-folder"));
}

// What a host finds of the one before it: a kept terminal waits for new processes, any other is Lost.
TEST(RetryWait, GrowsUntilAStartHasLasted) {
    using std::chrono::milliseconds;
    using std::chrono::seconds;
    agentdesk::host::RetryWait wait;
    auto now = agentdesk::host::RetryWait::Clock::now();
    for (const int ms : {1500, 3000, 6000, 12000, 30000, 60000, 60000})  // nothing ever started
        EXPECT_EQ(wait.next(now += seconds(100)), milliseconds(ms));
    wait.started(now);
    EXPECT_EQ(wait.next(now + seconds(9)), milliseconds(60000)) << "lost again at once";
    wait.started(now);
    EXPECT_EQ(wait.next(now += seconds(10)), milliseconds(1500));
    EXPECT_EQ(wait.next(now += seconds(100)), milliseconds(3000)) << "that start did not work";
}

TEST(DataFolderLock, HasOneHolderAtATime) {
    using agentdesk::platform::InstanceLock;
    const auto file = std::filesystem::temp_directory_path() /
                      ("agentdesk-lock-" + std::to_string(std::random_device{}()) + ".lock");
    auto first = InstanceLock::try_acquire_file(file);
    ASSERT_NE(first, nullptr);
    EXPECT_EQ(InstanceLock::try_acquire_file(file), nullptr);
    std::ifstream(file).peek();  // read by someone else: no holder
    first.reset();
    EXPECT_NE(InstanceLock::try_acquire_file(file), nullptr);
    std::error_code ec;
    std::filesystem::remove(file, ec);
    EXPECT_THROW((void)InstanceLock::try_acquire_file(file / "missing" / "x.lock"), std::system_error);
}

TEST(SessionRecords, OnlyKeptOnesAreStartedAgain) {
    host::SessionRecord r;
    r.id = "a";
    r.process_state = "Running";
    r.keep = true;
    r.shell = "pwsh";
    r.last_cwd = "somewhere";
    r.cols = 100;
    r.rows = 30;
    const auto back = host::session_record_from_json(to_json(r));
    EXPECT_TRUE(back.keep);
    EXPECT_EQ(back.shell, "pwsh");
    EXPECT_EQ(back.last_cwd, "somewhere");
    EXPECT_EQ(back.cols, 100);
    EXPECT_EQ(back.rows, 30);
    // Written before there were kept terminals.
    const auto old = host::session_record_from_json({{"id", "b"}, {"process_state", "Running"}});
    EXPECT_FALSE(old.keep);
    auto ended = back;
    ended.process_state = "Exited";
    const auto after = host::mark_orphans_lost({back, old, ended});
    EXPECT_EQ(after[0].process_state, "Starting");
    EXPECT_EQ(after[1].process_state, "Lost");
    EXPECT_EQ(after[2].process_state, "Exited");
}
