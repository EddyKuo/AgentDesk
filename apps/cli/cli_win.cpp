// cli_os.hpp on Windows, with the wmain entry point.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include <windows.h>

#include <array>
#include <chrono>
#include <filesystem>
#include <sstream>
#include <thread>

#include "agentdesk/ipc/pipe.hpp"
#include "agentdesk/platform/ipc_transport.hpp"
#include "agentdesk/platform/system.hpp"
#include "agentdesk/platform/win/command_line.hpp"
#include "agentdesk/platform/win/error.hpp"
#include "agentdesk/platform/win/unique_handle.hpp"
#include "cli_os.hpp"
#include "resume.hpp"

int wmain(int argc, wchar_t** argv) {
    // The code page is the console's, not ours: a program brought back must find it as it was.
    if (argc < 2 || std::wstring_view(argv[1]) != agentdesk::cli::kResumeCommand)
        ::SetConsoleOutputCP(CP_UTF8);
    return agentdesk::cli::agentctl_main(argc, argv);
}

namespace agentdesk::cli::os {

namespace win = platform::win;
using namespace std::chrono_literals;

namespace {

bool is_file(const std::filesystem::path& p) {
    const DWORD a = ::GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

std::vector<std::wstring> split_list(const std::wstring& text) {
    std::vector<std::wstring> out;
    std::wstringstream in(text);
    for (std::wstring part; std::getline(in, part, L';');) {
        std::erase(part, L'"');
        if (!part.empty())
            out.push_back(part);
    }
    return out;
}

// The file `name` starts, as a shell would find it; empty when there is none. SearchPathW would look in
// the current folder first, which is a project's: a program planted there must not run.
std::filesystem::path find_program(const std::wstring& name) {
    const auto variable = [](const char* key) { return win::to_wide(platform::env_var(key).value_or("")); };
    std::wstring extensions = variable("PATHEXT");
    if (extensions.empty())
        extensions = L".COM;.EXE;.BAT;.CMD";
    const auto in_place = [&](const std::filesystem::path& file) -> std::filesystem::path {
        if (file.has_extension() && is_file(file))
            return file;
        for (const auto& extension : split_list(extensions))
            if (auto candidate = file.native() + extension; is_file(candidate))
                return candidate;
        return {};
    };
    if (const std::filesystem::path path(name); path.is_absolute())
        return in_place(path);
    if (name.find_first_of(L"\\/:") != std::wstring::npos)
        return {};
    for (const auto& entry : split_list(variable("PATH"))) {
        const std::filesystem::path folder(entry);
        if (!folder.is_absolute())
            continue;
        if (auto found = in_place(folder / name); !found.empty())
            return found;
    }
    return {};
}

// Ctrl+C and Ctrl+Break are for the program, which shares this console; it decides what they do.
BOOL WINAPI leave_to_program(DWORD event) {
    return event == CTRL_C_EVENT || event == CTRL_BREAK_EVENT;
}

}  // namespace

std::optional<int> run_program(const std::vector<std::string>& argv, const std::string& cwd) {
    const std::filesystem::path program = find_program(win::to_wide(argv.at(0)));
    // A batch file's arguments would be read by cmd.exe by its own rules.
    if (program.empty() || win::is_batch_file(program.native()))
        return std::nullopt;
    std::vector<std::wstring> args;
    for (std::size_t i = 1; i < argv.size(); ++i)
        args.push_back(win::to_wide(argv[i]));
    std::wstring line = win::build_command_line(program.native(), args);
    const std::wstring folder = win::to_wide(cwd);
    ::SetEnvironmentVariableW(L"PWD", folder.c_str());
    ::SetConsoleCtrlHandler(leave_to_program, TRUE);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (!::CreateProcessW(program.c_str(), line.data(), nullptr, nullptr, TRUE, 0, nullptr, folder.c_str(),
                          &si, &pi))
        return std::nullopt;
    const win::UniqueHandle process(pi.hProcess);
    const win::UniqueHandle thread(pi.hThread);
    ::WaitForSingleObject(process.get(), INFINITE);
    DWORD code = 1;
    ::GetExitCodeProcess(process.get(), &code);
    return static_cast<int>(code);
}

std::string read_stdin(std::size_t max) {
    std::string input;
    HANDLE in = ::GetStdHandle(STD_INPUT_HANDLE);
    char buf[4096];
    DWORD n = 0;
    while (input.size() < max && in != nullptr && in != INVALID_HANDLE_VALUE &&
           ::ReadFile(in, buf, sizeof buf, &n, nullptr) && n > 0)
        input.append(buf, n);
    return input;
}

bool bridge_stdio(const std::string& pipe) {
    const std::unique_ptr<platform::ByteStream> p = ipc::open_raw_pipe(pipe, 10s);
    if (!p)
        return false;
    HANDLE in = ::GetStdHandle(STD_INPUT_HANDLE);
    HANDLE out = ::GetStdHandle(STD_OUTPUT_HANDLE);
    std::thread up([&] {
        std::array<char, 16384> buf{};
        DWORD n = 0;
        while (::ReadFile(in, buf.data(), static_cast<DWORD>(buf.size()), &n, nullptr) && n > 0)
            if (!p->write_all(std::string_view(buf.data(), n)))
                break;
        p->cancel();
    });
    std::array<char, 16384> buf{};
    while (const std::size_t n = p->read_some(buf)) {
        DWORD w = 0;
        if (!::WriteFile(out, buf.data(), static_cast<DWORD>(n), &w, nullptr) || w != n)
            break;
    }
    up.detach();  // may be blocked reading stdin; the process exit ends it
    ::ExitProcess(0);
}

}  // namespace agentdesk::cli::os
