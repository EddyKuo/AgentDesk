#pragma once

namespace agentdesk::cli {

// `agentctl __resume <file> [--first]`: agent-host has a terminal's shell run it to start a program again
// (host/resume_launch.hpp). It never talks to agent-host. Returns the program's exit code.
inline constexpr const wchar_t* kResumeCommand = L"__resume";
int run_resume(int argc, wchar_t** argv);

}  // namespace agentdesk::cli
