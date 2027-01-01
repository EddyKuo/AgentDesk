// What the files behind exec_command share: one parsed command, what a group of commands answers, and the
// groups themselves (commands.cpp, worktree_commands.cpp, layout_commands.cpp, app_commands.cpp).
#pragma once

#include <optional>
#include <string>

#include "app_internal.hpp"

namespace agentdesk::desktop::detail {

// One command, split into its name and its argument ("name:arg").
struct Command {
    const std::string& cmd;
    std::string name;
    std::string arg;
    std::string focused;  // the focused session when it started
};

// What a command group answers: nullopt when the name is not one of its commands, else "" when
// it ran or why it failed.
using Outcome = std::optional<std::string>;
inline const Outcome kDone = std::string();

// Runs a command and says why it failed ("" when it ran): an unknown command, a missing target,
// or a git step that failed.
std::string exec_command(App::State& s, const std::string& cmd);

// worktree_commands.cpp
Outcome exec_worktree_command(App::State& s, const Command& c);

// layout_commands.cpp
// layout.toggle, show, hide, resize and select, by name and argument.
Outcome layout_command(App::State& s, const std::string& name, const std::string& arg);
Outcome exec_layout_mod_command(App::State& s, const Command& c);

// app_commands.cpp
Outcome exec_window_command(App::State& s, const Command& c);
Outcome exec_dialog_command(App::State& s, const Command& c);
Outcome exec_look_command(App::State& s, const Command& c);
Outcome exec_update_command(App::State& s, const Command& c);

}  // namespace agentdesk::desktop::detail
