// Kept terminals: what comes back after agent-host, or the computer it ran on, is gone (design doc
// 7.12, ADR-49). A host that is ended the hard way takes every program with it, as a restart does.
#include <windows.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "agentdesk/ipc/pipe.hpp"
#include "agentdesk/platform/process.hpp"
#include "agentdesk/platform/resume.hpp"
#include "agentdesk/platform/win/command_line.hpp"
#include "agentdesk/platform/win/error.hpp"
#include "agentdesk/platform/win/job.hpp"
#include "agentdesk/platform/win/unique_handle.hpp"
#include "agentdesk/ui/host_client.hpp"

using namespace std::chrono_literals;
namespace fs = std::filesystem;
namespace win = agentdesk::platform::win;
namespace ipc = agentdesk::ipc;
namespace platform = agentdesk::platform;
using Json = nlohmann::json;

namespace {

std::string hex(std::string_view text) {
    std::ostringstream out;
    for (const char c : text)
        out << "0123456789abcdef"[static_cast<unsigned char>(c) >> 4]
            << "0123456789abcdef"[static_cast<unsigned char>(c) & 15];
    return out.str();
}

// What vt_probe prints when the command it reported is started again, every argument as it was.
const std::string kBack = "RESUME " + hex("back again") + " " + hex("it's;\"$x\"") + " IN ";

class KeptTerminals : public ::testing::Test {
protected:
    void SetUp() override {
        if (platform::resume_account().empty())
            GTEST_SKIP() << "elevated: nothing is ever brought back";
        static std::atomic<int> counter{0};
        const auto tag = std::to_wstring(::GetCurrentProcessId()) + L"-" + std::to_wstring(++counter);
        pipe_ = L"\\\\.\\pipe\\AgentDeskKeepTest-" + tag;
        // Nothing in a path may be read by a shell as its own: neither the program's folder nor where
        // agentctl and the data are. PowerShell takes \x2018 and \x2019 for quotes too.
        root_ = fs::temp_directory_path() / (L"agentdesk-keeptest-" + tag + L" it's \x2018$x\x2019 `;&");
        fs::remove_all(root_);
        folder_ = root_ / L"it's a $folder \x5C08\x6848";
        fs::create_directories(root_ / L"data");
        fs::create_directories(folder_ / L"sub");
        // As installed: agentctl and the bundled ConPTY next to agent-host.
        install(AGENTDESK_HOST_EXE, L"bin");
        install(AGENTDESK_HOST_NEXT_EXE, L"next");
        probe_ = root_ / L"probe" / L"vt_probe.exe";
        fs::create_directories(probe_.parent_path());
        fs::copy_file(AGENTDESK_VT_PROBE, probe_);
        write_profiles();
        start_host();
    }
    void TearDown() override {
        if (host_) {
            if (auto c = connect())
                c->call("host.shutdown", {{"stop_sessions", true}}, 5s);
            if (::WaitForSingleObject(host_.get(), 10000) != WAIT_OBJECT_0)
                ::TerminateProcess(host_.get(), 1);
        }
        std::error_code ec;
        fs::remove_all(root_, ec);
    }

    void install(const fs::path& host, const wchar_t* name) {
        const auto dir = root_ / name;
        fs::create_directories(dir);
        fs::copy_file(host, dir / L"agent-host.exe");
        fs::copy_file(AGENTDESK_CTL_EXE, dir / L"agentctl.exe");
        fs::copy(fs::path(AGENTDESK_BUNDLED_CONPTY_DIR) / L"conpty", dir / L"conpty",
                 fs::copy_options::recursive);
    }
    void write_profiles() {
        wchar_t sys[MAX_PATH]{};
        const fs::path system(std::wstring(sys, ::GetSystemDirectoryW(sys, MAX_PATH)));
        const Json profiles = Json::array(
            {{{"id", "cmd"},
              {"name", "cmd"},
              {"executable", win::to_utf8((system / L"cmd.exe").native())},
              {"args", Json::array()}},
             {{"id", "powershell"},
              {"name", "Windows PowerShell"},
              {"executable",
               win::to_utf8((system / L"WindowsPowerShell" / L"v1.0" / L"powershell.exe").native())},
              {"args", {"-NoLogo", "-NoProfile"}}},
             {{"id", "probe"},
              {"name", "probe"},
              {"executable", win::to_utf8(probe_.native())},
              {"args", {"resume", "first", "run"}}}});
        std::ofstream(data(L"profiles.json"))
            << Json{{"schema_version", 1}, {"detected", Json::array()}, {"profiles", profiles}}.dump(2);
    }
    void start_host() {
        host_ = launch_host(pipe_);
        ASSERT_TRUE(host_);
        ASSERT_NE(connect(), nullptr) << "host did not come up";
    }
    win::UniqueHandle launch_host(const std::wstring& pipe) {
        ::SetEnvironmentVariableW(L"AGENTDESK_DATA_DIR", (root_ / L"data").c_str());
        // As inside another AgentDesk terminal: its token is not for these.
        ::SetEnvironmentVariableW(L"OSC7577_TOKEN", L"outer-token");
        const fs::path exe = root_ / L"bin" / L"agent-host.exe";
        std::wstring cmd = win::build_command_line(exe.native(), {L"--pipe", pipe});
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};
        const BOOL ok = ::CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, DETACHED_PROCESS,
                                         nullptr, nullptr, &si, &pi);
        ::SetEnvironmentVariableW(L"OSC7577_TOKEN", nullptr);
        if (!ok)
            return {};
        ::CloseHandle(pi.hThread);
        job_.assign(pi.hProcess);
        return win::UniqueHandle(pi.hProcess);
    }
    // Moves every terminal to the other agent-host program.
    void update() {
        const Json updated =
            call("host.update", {{"exe", win::to_utf8((root_ / L"next" / L"agent-host.exe").native())}}, 60s);
        ASSERT_TRUE(updated.contains("host_instance_id")) << updated;
        ASSERT_EQ(::WaitForSingleObject(host_.get(), 15000), WAIT_OBJECT_0);
        const Json hello = call("hello", {{"version", 1}});
        ASSERT_EQ(hello.value("host_instance_id", ""), updated.value("host_instance_id", ""));
        host_.reset(::OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, hello.value("host_pid", 0u)));
        ASSERT_TRUE(host_);
    }
    // What sessions.json says about one terminal.
    Json saved(const std::string& id) {
        const Json doc = Json::parse(text_of(data(L"sessions.json")), nullptr, false);
        if (doc.is_object())
            for (const auto& r : doc.value("sessions", Json::array()))
                if (r.value("id", "") == id)
                    return r;
        return Json::object();
    }
    // The host and every terminal in it end at once, without a word.
    void end_host() {
        ::TerminateProcess(host_.get(), 1);
        ASSERT_EQ(::WaitForSingleObject(host_.get(), 10000), WAIT_OBJECT_0);
        host_.reset();
    }
    void restart() {
        end_host();
        start_host();
    }

    [[nodiscard]] fs::path data(const wchar_t* name) const { return root_ / L"data" / name; }
    [[nodiscard]] fs::path commands() const { return root_ / L"data" / L"resume" / L"programs.json"; }
    static std::string text_of(const fs::path& file) {
        std::ifstream in(file, std::ios::binary);
        return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    }
    std::unique_ptr<ipc::PipeClient> connect() { return ipc::PipeClient::connect(win::to_utf8(pipe_), 10s); }
    // A result, or {"error": ...}.
    Json call(const std::string& method, const Json& params, std::chrono::milliseconds timeout = 10s) {
        auto c = connect();
        const auto r = c ? c->call(method, params, timeout) : std::nullopt;
        if (!r)
            return {{"error", "no answer"}};
        return r->result ? *r->result : Json{{"error", r->error_message}};
    }
    std::string create(const std::string& profile, const Json& more = {{"keep", true}}) {
        Json params{{"profile_id", profile}, {"cwd", win::to_utf8(folder_.native())}, {"cols", 200}};
        params.update(more);
        const Json r = call("session.create", params);
        EXPECT_TRUE(r.contains("session_id")) << r;
        return r.value("session_id", "");
    }
    Json session(const std::string& id) { return call("session.get", {{"session", id}}); }
    std::string state(const std::string& id) { return session(id).value("process_state", ""); }
    // The terminal's text, as agentctl shows it.
    std::string text(const std::string& id) {
        platform::ProcessSpec ctl;
        ctl.executable = AGENTDESK_CTL_EXE;
        ctl.args = {"--pipe", win::to_utf8(pipe_), "--no-start", "read", id, "--lines", "200"};
        return platform::run_capture(ctl, 20s).out;
    }
    void type(const std::string& id, const std::string& words) {
        call("session.input", {{"session", id}, {"kind", "text"}, {"text", words}});
        call("session.input", {{"session", id}, {"kind", "key"}, {"key", "enter"}});
    }
    // Types a line for vt_probe and waits until it has done it.
    void tell(const std::string& id, const std::string& word) {
        ASSERT_TRUE(shows(id, "RESUME ")) << text(id);
        const auto count = occurrences(text(id), "DID " + word);
        type(id, word);
        ASSERT_TRUE(wait_until([&] { return occurrences(text(id), "DID " + word) > count; })) << text(id);
    }
    bool shows(const std::string& id, const std::string& what) {
        return wait_until([&] { return text(id).find(what) != std::string::npos; });
    }
    static std::size_t occurrences(const std::string& in, const std::string& what) {
        std::size_t n = 0;
        for (auto at = in.find(what); at != std::string::npos; at = in.find(what, at + 1))
            ++n;
        return n;
    }
    template <typename Pred>
    static bool wait_until(Pred p, std::chrono::milliseconds t = 20s) {
        const auto deadline = std::chrono::steady_clock::now() + t;
        while (std::chrono::steady_clock::now() < deadline) {
            if (p())
                return true;
            std::this_thread::sleep_for(100ms);
        }
        return p();
    }

    std::wstring pipe_;
    fs::path root_;
    fs::path folder_;
    fs::path probe_;
    win::UniqueHandle host_;
    win::KillOnCloseJob job_;
};

}  // namespace

TEST_F(KeptTerminals, AReportingProgramComesBackInItsFolderWithItsCommand) {
    const auto id = create("probe", {{"keep", true}, {"name", "kept"}, {"labels", {{"role", "x"}}}});
    ASSERT_TRUE(shows(id, "RESUME " + hex("first") + " " + hex("run")));
    tell(id, "set");
    ASSERT_TRUE(wait_until([&] { return fs::exists(commands()); }));
    const auto before = session(id);
    EXPECT_EQ(before.value("keep", false), true);

    restart();
    ASSERT_TRUE(shows(id, kBack + win::to_utf8(folder_.filename().native()))) << text(id) << session(id);
    const auto after = session(id);
    EXPECT_EQ(after.value("process_state", ""), "Running");
    EXPECT_NE(after.value("pid", 0), before.value("pid", 0));
    EXPECT_EQ(after.value("name", ""), "kept");
    EXPECT_EQ(after.value("cols", 0), 200);
    EXPECT_EQ(after["labels"], before["labels"]);
    EXPECT_EQ(after.value("program", ""), "vt_probe") << "agentctl only waits for it";
    // The file its shell took the command from is gone, and so is the command until it reports again.
    EXPECT_TRUE(fs::is_empty(data(L"resume")));
    // The program was the whole terminal, so the terminal ends with it, and that is final.
    type(id, "quit");
    ASSERT_TRUE(wait_until([&] { return state(id) == "Exited"; })) << session(id);
    restart();
    EXPECT_EQ(state(id), "Exited");
}

TEST_F(KeptTerminals, AProgramStartedInAShellLeavesTheShell) {
    const auto id = create("powershell");
    ASSERT_TRUE(shows(id, "PS "));
    call("session.input",
         {{"session", id}, {"kind", "text"}, {"text", "& (gi -li ..\\probe\\vt_probe.exe) "}});
    type(id, "resume one two");
    tell(id, "set");
    ASSERT_TRUE(wait_until([&] { return fs::exists(commands()); }));
    restart();
    ASSERT_TRUE(shows(id, kBack)) << text(id);
    type(id, "quit");
    ASSERT_TRUE(shows(id, "PS ")) << text(id);
    type(id, "echo ('still' + 'here')");
    EXPECT_TRUE(shows(id, "stillhere")) << text(id);
    // It ended by itself: the next restart brings the shell alone.
    restart();
    ASSERT_TRUE(shows(id, "PS "));
    EXPECT_EQ(text(id).find("RESUME"), std::string::npos) << text(id);
}

// Without a report nothing is run again, not even the command the terminal was created with.
TEST_F(KeptTerminals, WithoutAReportANewShellOpensInTheLastFolder) {
    const auto shell = create("powershell");
    const auto program = create("probe");
    ASSERT_TRUE(shows(shell, "PS "));
    ASSERT_TRUE(shows(program, "RESUME "));
    type(shell, "cd sub");
    const auto sub = win::to_utf8((folder_ / L"sub").native());
    ASSERT_TRUE(wait_until([&] {
        return Json::parse(text_of(data(L"sessions.json")), nullptr, false).dump().find(Json(sub).dump()) !=
               std::string::npos;
    })) << text_of(data(L"sessions.json"));
    EXPECT_FALSE(fs::exists(commands()));

    restart();
    ASSERT_TRUE(shows(shell, "PS "));
    EXPECT_TRUE(wait_until([&] { return session(shell).value("live_cwd", "") == sub; })) << session(shell);
    ASSERT_TRUE(shows(program, ">")) << text(program);
    EXPECT_EQ(text(program).find("RESUME"), std::string::npos) << text(program);
    EXPECT_EQ(session(program).value("live_cwd", ""), win::to_utf8(folder_.native()));
}

TEST_F(KeptTerminals, AProgramThatCannotStartLeavesAShell) {
    const auto id = create("probe");
    tell(id, "set");
    ASSERT_TRUE(wait_until([&] { return fs::exists(commands()); }));
    end_host();
    ASSERT_TRUE(wait_until([&] {
        std::error_code ec;
        return fs::remove(probe_, ec);
    }));
    start_host();
    ASSERT_TRUE(shows(id, "could not resume the program")) << text(id);
    ASSERT_TRUE(shows(id, "PS ")) << text(id);
    EXPECT_EQ(state(id), "Running");
}

TEST_F(KeptTerminals, OutputWithoutTheTerminalsMacChangesNothing) {
    const auto id = create("probe");
    tell(id, "bad");
    EXPECT_FALSE(fs::exists(commands()));
    tell(id, "set");
    ASSERT_TRUE(wait_until([&] { return fs::exists(commands()); }));
    const auto saved = text_of(commands());
    tell(id, "bad");
    // Printed by another program in the same terminal: the very bytes, without a mac of its own.
    std::this_thread::sleep_for(500ms);
    EXPECT_EQ(text_of(commands()), saved);
    restart();
    EXPECT_TRUE(shows(id, kBack)) << text(id);
}

TEST_F(KeptTerminals, AClearedCommandDoesNotComeBack) {
    const auto id = create("probe");
    tell(id, "set");
    ASSERT_TRUE(wait_until([&] { return fs::exists(commands()); }));
    tell(id, "clear");
    ASSERT_TRUE(wait_until([&] { return !fs::exists(commands()); }));
    restart();
    ASSERT_TRUE(wait_until([&] { return state(id) == "Running"; }));
    std::this_thread::sleep_for(1s);
    EXPECT_EQ(text(id).find("RESUME"), std::string::npos) << text(id);
}

// Only a kept terminal comes back; the rule for the others is unchanged: Lost, never run again.
TEST_F(KeptTerminals, OthersAreLostAsBefore) {
    const auto plain = create("probe", Json::object());
    const auto later = create("probe", Json::object());
    const auto no_more = create("probe");
    for (const auto& id : {plain, later, no_more})
        tell(id, "set");
    ASSERT_TRUE(wait_until([&] { return fs::exists(commands()); }));
    EXPECT_EQ(Json::parse(text_of(commands()))["sessions"].size(), 1u)
        << "only the kept one's is written down";
    EXPECT_EQ(call("session.keep", {{"session", later}, {"keep", true}}), (Json{{"keep", true}}));
    EXPECT_EQ(call("session.keep", {{"session", no_more}, {"keep", false}}), (Json{{"keep", false}}));
    EXPECT_TRUE(call("session.keep", {{"session", later}}).contains("error"));
    const auto saved = Json::parse(text_of(commands()))["sessions"];
    EXPECT_EQ(saved.size(), 1u);
    EXPECT_TRUE(saved.contains(later));

    restart();
    EXPECT_TRUE(shows(later, kBack)) << "it had reported before it was kept";
    for (const auto& id : {plain, no_more}) {
        EXPECT_EQ(state(id), "Lost");
        EXPECT_TRUE(session(id).value("history_only", false));
    }
}

TEST_F(KeptTerminals, AForcedStopIsFinalAndStoppingTheHostIsNot) {
    const auto stopped = create("probe");
    const auto parked = create("probe");
    tell(stopped, "set");
    tell(parked, "set");
    call("session.stop", {{"session", stopped}, {"mode", "force"}});
    // Already when the answer comes: the host may end before the terminal has.
    EXPECT_FALSE(saved(stopped).value("keep", true));
    EXPECT_FALSE(Json::parse(text_of(commands()))["sessions"].contains(stopped));
    ASSERT_TRUE(wait_until([&] { return state(stopped) == "Exited"; }));
    // "Stop agent-host and end every terminal": those that were running are there next time.
    call("host.shutdown", {{"stop_sessions", true}});
    ASSERT_EQ(::WaitForSingleObject(host_.get(), 15000), WAIT_OBJECT_0);
    start_host();
    EXPECT_TRUE(shows(parked, kBack)) << session(parked);
    EXPECT_EQ(state(stopped), "Exited");
}

// Commands and tokens are for the terminal and the private folder only.
TEST_F(KeptTerminals, CommandsAndTokensAppearNowhereElse) {
    const auto id = create("probe");
    tell(id, "token");
    const auto screen = text(id);
    const auto at = screen.find("TOKEN ") + 6;
    const std::string token = screen.substr(at, 32);
    ASSERT_EQ(token.find_first_not_of("0123456789abcdef"), std::string::npos) << token;
    tell(id, "set");
    ASSERT_TRUE(wait_until([&] { return fs::exists(commands()); }));
    EXPECT_NE(text_of(commands()).find("back again"), std::string::npos);
    EXPECT_EQ(text_of(commands()).find(token), std::string::npos);
    const auto elsewhere = [&] {
        return text_of(data(L"sessions.json")) + text_of(data(L"host.log")) +
               call("session.list", Json::object()).dump() + call("ui.state.get", Json::object()).dump();
    };
    EXPECT_EQ(elsewhere().find(token), std::string::npos);
    EXPECT_EQ(elsewhere().find("back again"), std::string::npos);
    restart();
    ASSERT_TRUE(shows(id, kBack));
    tell(id, "token");
    EXPECT_EQ(text(id).find(token), std::string::npos) << "a new terminal, a new token";
    EXPECT_EQ(elsewhere().find(token), std::string::npos);
}

// Terminals that move to a newer agent-host keep running, and their programs keep reporting to it.
TEST_F(KeptTerminals, AnUpdatedHostGoesOnWhereTheOldOneStopped) {
    const auto id = create("probe");
    tell(id, "set");
    ASSERT_TRUE(wait_until([&] { return fs::exists(commands()); }));
    const auto pid = session(id).value("pid", 0);
    ASSERT_NO_FATAL_FAILURE(update());
    EXPECT_EQ(session(id).value("pid", 0), pid);
    EXPECT_NE(text_of(commands()).find("back again"), std::string::npos);
    tell(id, "clear");
    ASSERT_TRUE(wait_until([&] { return !fs::exists(commands()); })) << "its token no longer counted";
    tell(id, "set");
    ASSERT_TRUE(wait_until([&] { return fs::exists(commands()); }));
    restart();
    EXPECT_TRUE(shows(id, kBack)) << text(id);
}

// A file that is only shown must not choose where a shell opens next, nor stop anything from being saved
// or handed over.
TEST_F(KeptTerminals, PrintedFoldersAreNotBelieved) {
    const auto id = create("powershell");
    ASSERT_TRUE(shows(id, "PS "));
    const auto print = [&](const std::string& path) {
        type(id, "[Console]::Write([char]27 + ']7;file:///" + path + "' + [char]7); 'sh' + 'own'");
    };
    print("C:/Windows");
    ASSERT_TRUE(shows(id, "shown"));
    type(id, "cd sub");
    const auto sub = win::to_utf8((folder_ / L"sub").native());
    ASSERT_TRUE(wait_until([&] { return saved(id).value("last_cwd", "") == sub; })) << saved(id);
    print("C:/%FF");
    type(id, "'al' + 'so'");
    ASSERT_TRUE(shows(id, "also"));
    std::this_thread::sleep_for(3s);  // the folder is looked up every 2 s
    const auto later = create("cmd");
    EXPECT_EQ(saved(later).value("process_state", ""), "Running") << "nothing is saved any more";
    ASSERT_NO_FATAL_FAILURE(update());
    EXPECT_EQ(state(id), "Running");
    type(id, "'mo' + 'ved'");
    EXPECT_TRUE(shows(id, "moved")) << text(id);
    restart();
    EXPECT_TRUE(wait_until([&] { return session(id).value("live_cwd", "") == sub; })) << session(id);
}

// Another agent-host on the same data folder, as with `agentctl --pipe` or over ssh.
TEST_F(KeptTerminals, ASecondHostLeavesTheFirstOnesTerminalsAlone) {
    const auto id = create("probe");
    tell(id, "set");
    ASSERT_TRUE(wait_until([&] { return fs::exists(commands()); }));
    const auto pid = session(id).value("pid", 0);
    const auto programs = text_of(commands());

    const auto first_pipe = pipe_;
    pipe_ += L"-second";
    const auto second = launch_host(pipe_);
    ASSERT_NE(connect(), nullptr);
    EXPECT_EQ(call("session.list", Json::object())["sessions"], Json::array());
    const auto own = create("probe");
    tell(own, "set");
    call("host.shutdown", {{"stop_sessions", true}});
    ASSERT_EQ(::WaitForSingleObject(second.get(), 15000), WAIT_OBJECT_0);
    pipe_ = first_pipe;

    EXPECT_EQ(saved(id).value("process_state", ""), "Running");
    EXPECT_EQ(saved(own), Json::object()) << "the first host's file, not the second's";
    EXPECT_EQ(text_of(commands()), programs);
    EXPECT_EQ(session(id).value("pid", 0), pid);
    // The folder stays with the terminals: also when they move to a newer host.
    ASSERT_NO_FATAL_FAILURE(update());
    pipe_ += L"-third";
    const auto third = launch_host(pipe_);
    ASSERT_NE(connect(), nullptr);
    EXPECT_EQ(call("session.list", Json::object())["sessions"], Json::array());
    ::TerminateProcess(third.get(), 1);
    pipe_ = first_pipe;
    restart();
    EXPECT_TRUE(shows(id, kBack)) << text(id);
}

// The window's side: a terminal that came back is the same one with a new screen; the others are Lost.
TEST_F(KeptTerminals, AnOpenWindowShowsWhatCameBack) {
    namespace ui = agentdesk::ui;
    const auto kept = create("powershell");
    const auto other = create("powershell", Json::object());
    ui::HostClientOptions options;
    options.host_exe = root_ / L"bin" / L"agent-host.exe";
    options.pipe_name = win::to_utf8(pipe_);
    ui::HostClient window(options);
    const auto find = [&](const std::string& id) -> std::shared_ptr<ui::RemoteSession> {
        for (const auto& s : window.sessions())
            if (s->id() == id)
                return s;
        return nullptr;
    };
    const auto screen = [&](const std::string& id) {
        std::string out;
        if (const auto s = find(id))
            if (const auto snap = s->snapshot())
                for (int r = 0; r < snap->rows; ++r)
                    out += snap->row_text(r) + "\n";
        return out;
    };
    ASSERT_TRUE(wait_until([&] { return screen(kept).find("PS ") != std::string::npos; }));
    EXPECT_EQ(find(kept)->view().keep, true);
    EXPECT_EQ(find(other)->view().keep, false);
    // Enough output that the old screen's place in it is far ahead of the new one's.
    find(kept)->send(agentdesk::host::RawInput{"1..300 | % { \"line $_\" }\r"});
    ASSERT_TRUE(wait_until([&] { return screen(kept).find("line 300") != std::string::npos; }));
    const auto pid = find(kept)->view().pid;
    const auto instance = window.host_instance_id();

    end_host();
    ASSERT_TRUE(wait_until([&] { return !window.connected(); }));
    EXPECT_FALSE(find(kept)->view().lost) << "not known yet";
    start_host();
    window.request_start_host();
    ASSERT_TRUE(wait_until([&] { return window.connected() && window.host_instance_id() != instance; }));
    ASSERT_TRUE(wait_until([&] { return find(other)->view().lost; }));
    ASSERT_TRUE(wait_until([&] {
        const auto text = screen(kept);
        return text.find("PS ") != std::string::npos && text.find("line 300") == std::string::npos;
    })) << screen(kept);
    const auto v = find(kept)->view();
    EXPECT_FALSE(v.lost);
    EXPECT_TRUE(v.is_controller);
    EXPECT_EQ(v.process_state, "Running");
    EXPECT_NE(v.pid, pid);
    find(kept)->send(agentdesk::host::RawInput{"echo ('typed' + 'here')\r"});
    EXPECT_TRUE(wait_until([&] { return screen(kept).find("typedhere") != std::string::npos; }))
        << screen(kept);
}
