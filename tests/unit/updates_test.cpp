// Updater tests that need no child process: version order, hashes, paths, the recorded time.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "agentdesk/ui/update_checker.hpp"
#include "agentdesk/ui/updates.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>

#include <gtest/gtest.h>

#include "test_util.hpp"

namespace fs = std::filesystem;
namespace up = agentdesk::ui::updates;

namespace {

fs::path temp_dir(const wchar_t* name) {
    return fs::temp_directory_path() / (fs::path(name).string() + "-" + agentdesk::test::unique_suffix());
}

std::string read(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

}  // namespace

TEST(Updates, VersionsCompareLikeSemver) {
    EXPECT_TRUE(up::newer("0.2.0", "0.1.9"));
    EXPECT_TRUE(up::newer("0.10.0", "0.9.0"));
    EXPECT_TRUE(up::newer("1.0.0", "1.0.0-rc.1"));
    EXPECT_FALSE(up::newer("1.0.0-rc.1", "1.0.0"));
    EXPECT_FALSE(up::newer("0.1.0", "0.1.0"));
    EXPECT_FALSE(up::newer("0.0.9", "0.1.0"));
}

// SemVer 11.4: prerelease identifiers compare one by one, numeric ones as numbers.
TEST(Updates, PrereleaseIdentifiersCompareLikeSemver) {
    EXPECT_TRUE(up::newer("1.0.0-rc.10", "1.0.0-rc.9"));
    EXPECT_FALSE(up::newer("1.0.0-rc.9", "1.0.0-rc.10"));
    EXPECT_TRUE(up::newer("1.0.0-rc.2", "1.0.0-rc.1"));
    EXPECT_FALSE(up::newer("1.0.0-rc.1", "1.0.0-rc.1"));
    EXPECT_FALSE(up::newer("1.0.0-rc.01", "1.0.0-rc.1"));  // equal numbers
    // The SemVer 11 example order: each is newer than the one before it.
    const char* order[] = {"1.0.0-alpha",  "1.0.0-alpha.1", "1.0.0-alpha.beta", "1.0.0-beta",
                           "1.0.0-beta.2", "1.0.0-beta.11", "1.0.0-rc.1",       "1.0.0"};
    for (std::size_t i = 1; i < std::size(order); ++i) {
        EXPECT_TRUE(up::newer(order[i], order[i - 1])) << order[i] << " > " << order[i - 1];
        EXPECT_FALSE(up::newer(order[i - 1], order[i])) << order[i - 1] << " < " << order[i];
    }
    EXPECT_TRUE(up::newer("1.0.0-rc.100000000000000000000001", "1.0.0-rc.99999999999999999999999"));
    EXPECT_FALSE(up::newer("1.0.0+build.2", "1.0.0+build.1"));  // build metadata does not count
}

TEST(Updates, Sha256IsHex) {
    EXPECT_EQ(up::sha256("abc"), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

// The recorded time of the last check (the request half is an integration test).
TEST(Updates, FailedCheckClearsSuccessAndRecoveryRecordsANewTime) {
    auto checked = up::checked_at(true, 100);
    EXPECT_EQ(checked, 100u);
    checked = up::checked_at(false, 200);
    EXPECT_FALSE(checked.has_value());
    checked = up::checked_at(true, 300);
    EXPECT_EQ(checked, 300u);
}

TEST(Updates, ModesAreReadAndWrittenByName) {
    for (const auto mode : {up::Mode::kAuto, up::Mode::kNotify, up::Mode::kOff})
        EXPECT_EQ(up::mode_from(up::mode_name(mode)), mode);
    EXPECT_EQ(up::mode_name(up::Mode::kNotify), "notify");
    EXPECT_FALSE(up::mode_from("Auto").has_value());
    EXPECT_FALSE(up::mode_from("").has_value());
}

TEST(Updates, TheEnvironmentSwitchTakesWhatPackageManagersSet) {
    EXPECT_FALSE(up::env_disables(std::nullopt));
    for (const wchar_t* v : {L"", L"0", L"false", L"False", L"FALSE"})
        EXPECT_FALSE(up::env_disables(std::wstring(v)));
    for (const wchar_t* v : {L"1", L"true", L"yes", L"winget", L"no"})
        EXPECT_TRUE(up::env_disables(std::wstring(v)));
}

TEST(Updates, ABuildThatDoesNotCheckSaysSo) {
    up::Checker checker;
    EXPECT_EQ(checker.check_now(), up::Checker::Answer::kNoChecks);
    EXPECT_EQ(checker.download(), up::Checker::Answer::kNoChecks);
    checker.start({});
    EXPECT_EQ(checker.download(), up::Checker::Answer::kNothing);
    EXPECT_EQ(checker.check_now(), up::Checker::Answer::kStarted);
    EXPECT_TRUE(checker.view().checking) << "from the press on, not from when the thread wakes";
}

TEST(Updates, ADownloadThatRunsByItselfIsNotAnnounced) {
    up::Checker::View v;
    v.available = "99.0.0";
    v.downloading = true;
    EXPECT_EQ(v.to_announce(), std::nullopt);
    v.mode = up::Mode::kNotify;
    EXPECT_EQ(v.to_announce(), std::optional<std::string>("99.0.0"));
    v.mode = up::Mode::kAuto;
    v.downloading = false;  // it failed
    EXPECT_EQ(v.to_announce(), std::optional<std::string>("99.0.0"));
}

// Off: the schedule stands still, a check someone asks for still runs, and leaving Off looks at once.
TEST(Updates, OffWaitsForThePersonAndLeavingItLooksAtOnce) {
    using Clock = std::chrono::steady_clock;
    up::Checker checker;
    checker.start({});
    checker.set_mode(up::Mode::kOff);
    std::thread later([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        checker.check_now();
    });
    const auto from = Clock::now();
    EXPECT_TRUE(checker.next_action(from).manual) << "the deadline had passed, but only the press counts";
    EXPECT_GE(Clock::now() - from, std::chrono::milliseconds(100));
    later.join();
    EXPECT_EQ(checker.check(true), up::kEvery);
    EXPECT_TRUE(checker.view().checked.has_value());
    checker.set_mode(up::Mode::kNotify);
    EXPECT_FALSE(checker.next_action(Clock::now() + std::chrono::hours(1)).manual);
}

TEST(Updates, AFailedCheckIsRetriedSoonerAndForgetsTheTime) {
    bool works = true;
    up::Checker checker;
    up::Checker::Setup setup;
    setup.check_core = [&] { return works; };
    checker.start(std::move(setup));
    EXPECT_EQ(checker.check(false), up::kEvery);
    works = false;
    EXPECT_EQ(checker.check(false), up::kRetry);
    EXPECT_TRUE(checker.view().check_failed);
    EXPECT_FALSE(checker.view().checked.has_value());
    works = true;
    checker.check(false);
    EXPECT_FALSE(checker.view().check_failed);
}

TEST(Updates, OnlyAnInstalledCopyOrANamedServerIsAsked) {
    const auto server = up::source_for(std::string("http://localhost:1"), false);
    ASSERT_TRUE(server.has_value());
    EXPECT_EQ(server->app, "http://localhost:1/app/latest.json");
    EXPECT_EQ(server->core, std::optional<std::string>("http://localhost:1/core/latest.json"));
    EXPECT_EQ(up::source_for(std::string("http://localhost:1"), true), server);

    EXPECT_FALSE(up::source_for(std::nullopt, false).has_value()) << "a build from source asks nobody";
    const auto github = up::source_for(std::nullopt, true);
    ASSERT_TRUE(github.has_value());
    EXPECT_TRUE(github->app.starts_with("https://")) << github->app;
    EXPECT_TRUE(github->app.ends_with("/releases/latest/download/latest.json")) << github->app;
    EXPECT_FALSE(github->core.has_value()) << "agent-host comes with the app's zip";
}

TEST(Updates, StartupAppliesOnlyANewerVersionAndNeverRelaunchesTwice) {
    EXPECT_EQ(up::startup_target("0.1.7", std::string("0.1.8"), std::nullopt),
              std::optional<std::string>("0.1.8"));
    for (const auto& staged : {std::optional<std::string>(), std::optional<std::string>("0.1.6"),
                               std::optional<std::string>("0.1.7")})
        EXPECT_FALSE(up::startup_target("0.1.7", staged, std::nullopt).has_value());
    for (const char* expected : {"0.1.7", "0.1.8", "0.1.9"})
        EXPECT_FALSE(up::startup_target("0.1.7", std::string("0.1.8"), std::string(expected)).has_value());
}

TEST(Updates, FailedInstallRestoresThePreviousVersion) {
    const fs::path work = temp_dir(L"agentdesk-update-rollback");
    fs::remove_all(work);
    const fs::path root = work / L"AgentDesk-0.1.0-win-x64";
    fs::create_directories(root);
    std::ofstream(root / L"previous", std::ios::binary) << "keep me";
    // The missing stage fails only after the installed folder was moved.
    std::string error;
    EXPECT_FALSE(up::swap(root, &error));
    EXPECT_FALSE(error.empty());
    EXPECT_EQ(read(root / L"previous"), "keep me");
    EXPECT_FALSE(fs::exists(up::beside(root, L".old")));
    fs::remove_all(work);
}

// The install's place and file names per system: win/updates_win_test.cpp, posix/updates_posix_test.cpp.
