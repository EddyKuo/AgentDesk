// platform::Process on Windows: pipes, exit codes, timeouts and who ends whom.
#include "agentdesk/platform/process.hpp"

#include <windows.h>

#include <chrono>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "agentdesk/platform/system.hpp"

using namespace std::chrono_literals;
namespace ap = agentdesk::platform;

namespace {

ap::ProcessSpec cmd(std::string line) {
    ap::ProcessSpec s;
    s.executable = ap::find_executable("cmd").value();
    s.args = {"/d", "/c", std::move(line)};
    return s;
}

// Both streams are read while the child runs.
std::string read_all(ap::Process& p, bool err) {
    std::string out;
    while (auto chunk = err ? p.read_some_stderr(4096) : p.read_some(4096))
        out += *chunk;
    return out;
}

bool running(std::uint32_t pid) {
    HANDLE h = ::OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (h == nullptr)
        return false;
    const bool alive = ::WaitForSingleObject(h, 0) == WAIT_TIMEOUT;
    ::CloseHandle(h);
    return alive;
}

bool ends(std::uint32_t pid) {
    for (int i = 0; i < 250 && running(pid); ++i)
        std::this_thread::sleep_for(20ms);
    return !running(pid);
}

// What a program killed halfway through starting another leaves behind: a process made by `parent`,
// holding the pipes `parent` has, whose first instruction never runs.
std::uint32_t start_suspended_child_of(std::uint32_t parent) {
    HANDLE h = ::OpenProcess(PROCESS_CREATE_PROCESS, FALSE, parent);
    if (h == nullptr)
        return 0;
    SIZE_T size = 0;
    ::InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    std::vector<std::byte> attrs(size);
    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof(si);
    si.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attrs.data());
    PROCESS_INFORMATION pi{};
    const std::wstring exe = ap::find_executable("ping").value().native();
    const bool ok = ::InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &size) &&
                    ::UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_PARENT_PROCESS,
                                                &h, sizeof(h), nullptr, nullptr) &&
                    ::CreateProcessW(exe.c_str(), nullptr, nullptr, nullptr, TRUE,
                                     CREATE_SUSPENDED | CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT,
                                     nullptr, nullptr, &si.StartupInfo, &pi) != FALSE;
    ::DeleteProcThreadAttributeList(si.lpAttributeList);
    ::CloseHandle(h);
    if (!ok)
        return 0;
    ::CloseHandle(pi.hThread);
    ::CloseHandle(pi.hProcess);
    return pi.dwProcessId;
}

void terminate(std::uint32_t pid) {
    if (HANDLE h = ::OpenProcess(PROCESS_TERMINATE, FALSE, pid); h != nullptr) {
        ::TerminateProcess(h, 1);
        ::CloseHandle(h);
    }
}

}  // namespace

TEST(Process, RunCaptureCollectsOutputAndExitCode) {
    const auto r = ap::run_capture(cmd("echo hello& exit 3"), 10s);
    EXPECT_FALSE(r.timed_out);
    EXPECT_EQ(r.exit_code, 3);
    EXPECT_EQ(r.out, "hello\r\n");
}

TEST(Process, ACleanEnvironmentHoldsOnlyWhatWasGiven) {
    ::SetEnvironmentVariableW(L"AGENTDESK_PROCESS_TEST", L"ours");
    auto s = cmd("echo [%AGENTDESK_PROCESS_TEST%] [%GIVEN%]");
    s.env_overrides = {{"GIVEN", "yes"}, {"SystemRoot", ap::env_var("SystemRoot").value()}};
    EXPECT_EQ(ap::run_capture(s, 10s).out, "[ours] [yes]\r\n");
    s.clean_environment = true;
    EXPECT_EQ(ap::run_capture(s, 10s).out, "[%AGENTDESK_PROCESS_TEST%] [yes]\r\n");
    ap::unset_env_var("AGENTDESK_PROCESS_TEST");
}

TEST(Process, RunCaptureEndsTheTreeAfterTheTimeout) {
    const auto start = std::chrono::steady_clock::now();
    const auto r = ap::run_capture(cmd("ping -n 60 127.0.0.1"), 500ms);
    EXPECT_TRUE(r.timed_out);
    EXPECT_LT(std::chrono::steady_clock::now() - start, 10s) << "ping still held the pipe";
}

TEST(Process, StandardErrorHasItsOwnPipe) {
    auto s = cmd("echo out& echo err 1>&2");
    s.pipe_stderr = true;
    auto p = ap::Process::spawn(s);
    std::string err;
    std::thread t([&] { err = read_all(*p, true); });
    const std::string out = read_all(*p, false);
    t.join();
    EXPECT_EQ(out, "out\r\n");
    EXPECT_NE(err.find("err"), std::string::npos);
    EXPECT_EQ(p->wait(5s), 0);
}

TEST(Process, MergedErrorsShareThePipe) {
    auto s = cmd("echo out& echo err 1>&2");
    s.merge_stderr = true;
    const auto r = ap::run_capture(s, 10s);
    EXPECT_NE(r.out.find("out"), std::string::npos);
    EXPECT_NE(r.out.find("err"), std::string::npos);
}

TEST(Process, InputReachesTheChildAndCloseEndsIt) {
    auto s = cmd("sort");
    s.pipe_stdin = true;
    auto p = ap::Process::spawn(s);
    EXPECT_TRUE(p->write("b\r\na\r\n"));
    p->close_stdin();
    EXPECT_EQ(read_all(*p, false), "a\r\nb\r\n");
    EXPECT_EQ(p->wait(5s), 0);
    EXPECT_FALSE(p->write("x"));
}

TEST(Process, EnvironmentAndFolderAreTheChildsOnly) {
    auto s = cmd("echo [%AGENTDESK_PROCESS_TEST%]& cd");
    s.env_overrides = {{"AGENTDESK_PROCESS_TEST", "v-1"}};
    s.cwd = std::filesystem::path(L"C:\\Windows");
    const auto r = ap::run_capture(s, 10s);
    EXPECT_NE(r.out.find("[v-1]"), std::string::npos);
    EXPECT_NE(r.out.find("C:\\Windows"), std::string::npos);
    wchar_t buf[8]{};
    EXPECT_EQ(::GetEnvironmentVariableW(L"AGENTDESK_PROCESS_TEST", buf, 8), 0u);
}

TEST(Process, EndsWithItsOwnerOnlyWhenAsked) {
    std::uint32_t owned = 0;
    std::uint32_t free_child = 0;
    {
        auto p = ap::Process::spawn(cmd("ping -n 30 127.0.0.1"));
        owned = p->pid();
        auto s = cmd("ping -n 30 127.0.0.1");
        s.end_with_parent = false;
        s.pipe_stdout = false;
        auto q = ap::Process::spawn(s);
        free_child = q->pid();
        EXPECT_TRUE(running(owned));
    }
    EXPECT_TRUE(ends(owned));
    EXPECT_TRUE(running(free_child));
    terminate(free_child);
}

TEST(Process, KillTreeEndsWhatTheChildWasStarting) {
    for (const bool tree : {true, false}) {
        auto s = cmd("ping -n 10 127.0.0.1");
        s.end_with_parent = false;
        s.kill_tree = tree;
        auto p = ap::Process::spawn(s);
        ap::OutputReader output(*p);
        const auto grandchild = start_suspended_child_of(p->pid());
        ASSERT_NE(grandchild, 0u);
        p->kill();
        EXPECT_EQ(p->wait(5s), 1);
        if (tree) {
            EXPECT_TRUE(ends(grandchild));
        } else {
            // It holds the pipe and never ends; reading stops all the same.
            EXPECT_TRUE(running(grandchild));
        }
        const auto start = std::chrono::steady_clock::now();
        output.finish();
        EXPECT_LT(std::chrono::steady_clock::now() - start, 5s);
        terminate(grandchild);
    }
}

TEST(Process, KillTreeAloneDoesNotTieTheChildToItsOwner) {
    std::uint32_t child = 0;
    {
        auto s = cmd("ping -n 10 127.0.0.1");
        s.end_with_parent = false;
        s.kill_tree = true;
        s.pipe_stdout = false;
        child = ap::Process::spawn(s)->pid();
    }
    std::this_thread::sleep_for(200ms);
    EXPECT_TRUE(running(child));
    terminate(child);
}

// What the child wrote is complete; what it left running is neither waited for nor ended.
TEST(Process, ReadingEndsWithTheChildNotWithWhatItLeftRunning) {
    auto s = cmd("(for /l %i in (1,1,300) do @echo 0123456789)& start /b ping -n 30 127.0.0.1");
    s.pipe_stderr = true;
    s.end_with_parent = false;
    s.kill_tree = true;
    auto p = ap::Process::spawn(s);
    ap::OutputReader output(*p);
    EXPECT_EQ(p->wait(20s), 0);
    const auto start = std::chrono::steady_clock::now();
    output.finish();
    EXPECT_LT(std::chrono::steady_clock::now() - start, 5s) << "waited for ping";
    ASSERT_GE(output.out.size(), 300u * 12u);
    EXPECT_EQ(output.out.substr(299u * 12u, 12u), "0123456789\r\n");
    EXPECT_FALSE(p->read_some(16).has_value());
    p->kill();  // ping
}

TEST(Process, OutputReaderKeepsOnlyUpToItsLimit) {
    auto p = ap::Process::spawn(cmd("for /l %i in (1,1,300) do @echo 0123456789"));
    ap::OutputReader output(*p, 25);
    EXPECT_EQ(p->wait(20s), 0);
    output.finish();
    EXPECT_EQ(output.out, "0123456789\r\n0123456789\r\n0");
}

TEST(Process, BatchFilesAndMissingProgramsAreRefused) {
    ap::ProcessSpec s;
    s.executable = L"C:\\nowhere\\run.cmd";
    EXPECT_THROW(ap::Process::spawn(s), std::invalid_argument);
    s.executable = L"C:\\nowhere\\run.exe";
    EXPECT_THROW(ap::Process::spawn(s), std::system_error);
    EXPECT_FALSE(ap::find_executable("agentdesk-no-such-program").has_value());
}
