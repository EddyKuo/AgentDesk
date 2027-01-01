#pragma once

// Developer options of agent-ui, for automated checks:
//   --start <profile id> [--exit-after-ms N] [--report file] [--pipe NAME] [--run "cmd;cmd"]
//   [--input script] [--lang code] [--screenshot png]

#include <filesystem>
#include <string>
#include <vector>

namespace agentdesk::desktop {

struct DevOptions {
    std::string start_profile;
    long long exit_after_ms = 0;
    std::filesystem::path report;
    std::string pipe;
    std::vector<std::string> run;
    std::string input;
    std::filesystem::path screenshot;  // the last frame, written at exit (macOS only)
    std::string language;              // this run's interface language
};

// `args`: UTF-8, without the program's own name. What is not one of these options is skipped.
DevOptions parse_dev_options(const std::vector<std::string>& args);

}  // namespace agentdesk::desktop
