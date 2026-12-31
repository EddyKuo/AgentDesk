// agentctl __resume: takes the command agent-host left for this terminal and becomes its program.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "resume.hpp"

#include <filesystem>
#include <iostream>
#include <string>

#include "agentdesk/host/resume_launch.hpp"
#include "agentdesk/platform/text.hpp"
#include "cli_os.hpp"

int agentdesk::cli::run_resume(int argc, wchar_t** argv) {
    const std::wstring_view flag = argc > 3 ? argv[3] : L"";
    if (argc < 3 || argc > 4 || (argc == 4 && flag != L"--first"))
        return 2;
    const std::filesystem::path file{std::wstring(argv[2])};
    const auto launch = host::take_resume_launch(file);
    if (launch)
        if (const auto code = os::run_program(launch->argv, launch->cwd))
            return *code;
    // Without the command's words: they may hold what the person would not want on a screen.
    std::cerr << "AgentDesk could not resume the program\n";
    if (launch && !flag.empty() && !launch->shell.empty())
        // The terminal was the program: rather a shell than a terminal that closes at once.
        if (const auto code = os::run_program(launch->shell, launch->cwd))
            return *code;
    return 1;
}
