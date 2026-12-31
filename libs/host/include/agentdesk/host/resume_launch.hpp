#pragma once

// How a command reaches the program that starts it (design doc 7.12, ADR-49). agent-host writes it to
// a private file; the terminal's shell runs `agentctl __resume <file>`, which takes the file, deletes it
// and starts the command. So the command's words are never part of a shell's command line, and one
// file starts one program once.

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "agentdesk/host/program_resume.hpp"

namespace agentdesk::host {

struct ResumeLaunch {
    std::vector<std::string> argv;
    std::string cwd;
    std::vector<std::string> shell;  // what to run instead when the program was the whole terminal
};

// Writes `launch` into `dir` for one use and returns the file's name. Throws when it cannot.
std::string write_resume_launch(const std::filesystem::path& dir, const std::string& session_id,
                                const ResumeLaunch& launch);
// The other side: nullopt unless `file` is such a file, in a private folder, readable by us alone and
// not taken before. It is deleted either way once taken.
std::optional<ResumeLaunch> take_resume_launch(const std::filesystem::path& file);

// Deletes one file nobody took (an empty or foreign name does nothing), or every one of them.
void remove_resume_launch(const std::filesystem::path& dir, std::string_view name);
void remove_resume_launches(const std::filesystem::path& dir);

// The folder to start `command` in: the one it reported, which must exist, else its program's, else
// `fallback`. nullopt when the reported folder is gone: the command is about files in it.
std::optional<std::string> resume_folder(const ResumeCommand& command, const std::string& fallback);

// The commands of the kept terminals, by session id: written whole, in one step, readable by this
// account only, without a backup copy a cleared command would live on in. Nothing to keep: no file.
void save_resume_states(const std::filesystem::path& dir, const std::map<std::string, ResumeState>& states);
// What is readable of them; a damaged file or entry is as if it were not there.
std::map<std::string, ResumeState> load_resume_states(const std::filesystem::path& dir);

}  // namespace agentdesk::host
