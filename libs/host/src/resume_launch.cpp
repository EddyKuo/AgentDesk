// The files a command to bring back goes through.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "agentdesk/host/resume_launch.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <stdexcept>

#include "agentdesk/platform/system.hpp"
#include "agentdesk/platform/text.hpp"

namespace agentdesk::host {

using nlohmann::json;

namespace {

constexpr std::string_view kPrefix = "resume-";
constexpr std::string_view kSuffix = ".json";
constexpr std::size_t kNonceLength = 32;
constexpr std::uintmax_t kMaxLaunchBytes = 128u * 1024u;
constexpr const char* kStatesFile = "programs.json";

bool is_dir(const std::string& utf8) {
    std::error_code ec;
    return !utf8.empty() && std::filesystem::is_directory(platform::to_wide(utf8), ec);
}

// resume-<session id>-<32 hex digits>.json
bool is_launch_name(std::string_view name) {
    if (!name.starts_with(kPrefix) || !name.ends_with(kSuffix) ||
        name.size() <= kPrefix.size() + kSuffix.size() + kNonceLength + 1)
        return false;
    name.remove_prefix(kPrefix.size());
    name.remove_suffix(kSuffix.size());
    const auto hex = [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); };
    const auto nonce = name.substr(name.size() - kNonceLength);
    const auto id = name.substr(0, name.size() - kNonceLength - 1);
    return name[id.size()] == '-' && std::all_of(nonce.begin(), nonce.end(), hex) &&
           std::all_of(id.begin(), id.end(), [&](char c) { return hex(c) || c == '-'; });
}

std::string name_of(const std::filesystem::path& file) {
    return platform::to_utf8(file.filename().native());
}

std::filesystem::path taken(const std::filesystem::path& file) {
    return std::filesystem::path(file).replace_extension(".taken");
}

// A file's text; nullopt when unreadable or longer than `max`.
std::optional<std::string> read_text(const std::filesystem::path& file, std::uintmax_t max) {
    std::ifstream in(file, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (!in || text.size() > max)
        return std::nullopt;
    return text;
}

}  // namespace

std::string write_resume_launch(const std::filesystem::path& dir, const std::string& session_id,
                                const ResumeLaunch& launch) {
    if (!platform::is_private_folder(dir))
        throw std::runtime_error("the folder for commands is not private");
    std::string nonce = platform::new_uuid();
    std::erase(nonce, '-');
    std::string name(kPrefix);
    name.append(session_id).append("-").append(nonce).append(kSuffix);
    if (!is_launch_name(name))
        throw std::invalid_argument("not a session id");
    const json doc{{"argv", launch.argv}, {"cwd", launch.cwd}, {"shell", launch.shell}};
    platform::write_private_file(dir / name, doc.dump());
    return name;
}

std::optional<ResumeLaunch> take_resume_launch(const std::filesystem::path& file) {
    if (!file.is_absolute() || !is_launch_name(name_of(file)) ||
        !platform::is_private_folder(file.parent_path()))
        return std::nullopt;
    // The rename decides who has it: a second caller finds nothing to rename.
    const auto mine = taken(file);
    if (!platform::rename_without_replacing(file, mine))
        return std::nullopt;
    std::optional<std::string> text;
    std::error_code ec;
    if (platform::is_private_file(mine) && std::filesystem::file_size(mine, ec) <= kMaxLaunchBytes && !ec)
        text = read_text(mine, kMaxLaunchBytes);
    if (!std::filesystem::remove(mine, ec) || !text)
        return std::nullopt;
    try {
        const json doc = json::parse(*text);
        ResumeLaunch out{doc.at("argv").get<std::vector<std::string>>(), doc.at("cwd").get<std::string>(),
                         doc.at("shell").get<std::vector<std::string>>()};
        if (out.argv.empty())
            return std::nullopt;
        return out;
    } catch (const json::exception&) {
        return std::nullopt;
    }
}

void remove_resume_launch(const std::filesystem::path& dir, std::string_view name) {
    if (!is_launch_name(name))
        return;
    std::error_code ec;
    std::filesystem::remove(dir / name, ec);
    std::filesystem::remove(taken(dir / name), ec);
}

void remove_resume_launches(const std::filesystem::path& dir) {
    std::error_code ec;
    std::vector<std::string> names;
    for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        names.push_back(name_of(std::filesystem::path(it->path()).replace_extension(".json")));
    for (const auto& name : names)
        remove_resume_launch(dir, name);
}

std::optional<std::string> resume_folder(const ResumeCommand& command, const std::string& fallback) {
    if (command.reported_cwd)
        return is_dir(*command.reported_cwd) ? command.reported_cwd : std::nullopt;
    return is_dir(command.owner_cwd) ? command.owner_cwd : fallback;
}

void save_resume_states(const std::filesystem::path& dir, const std::map<std::string, ResumeState>& states) {
    const auto file = dir / kStatesFile;
    const auto temp = dir / "programs.json.tmp";
    std::error_code ec;
    if (states.empty()) {
        std::filesystem::remove(file, ec);
        return;
    }
    json sessions = json::object();
    for (const auto& [id, state] : states)
        sessions[id] = to_json(state);
    std::filesystem::remove(temp, ec);  // from a host that ended while writing
    platform::write_private_file(temp, json{{"schema_version", 1}, {"sessions", std::move(sessions)}}.dump());
    platform::replace_file_atomically(temp, file);
}

std::map<std::string, ResumeState> load_resume_states(const std::filesystem::path& dir) {
    std::map<std::string, ResumeState> out;
    const auto file = dir / kStatesFile;
    if (!platform::is_private_folder(dir) || !platform::is_private_file(file))
        return out;
    const auto text = read_text(file, 64u * 1024u * 1024u);
    const json doc = text ? json::parse(*text, nullptr, false) : json();
    if (!doc.is_object() || doc.value("schema_version", json()) != 1)
        return out;
    const auto sessions = doc.find("sessions");
    if (sessions == doc.end() || !sessions->is_object())
        return out;
    for (const auto& [id, state] : sessions->items()) {
        try {
            out[id] = resume_state_from_json(state);
        } catch (const json::exception&) {
            // This terminal gets a shell.
        }
    }
    return out;
}

}  // namespace agentdesk::host
