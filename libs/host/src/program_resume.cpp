// ProgramResume: which program reported, what holds now, and when a command is forgotten.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "agentdesk/host/program_resume.hpp"

#include <algorithm>
#include <array>
#include <cstddef>

#include "agentdesk/platform/system.hpp"

namespace agentdesk::host {

using nlohmann::json;
using platform::ProcessIdentity;
using platform::ProcessLook;
using terminal::ResumeReport;

namespace {

json identity_json(const ProcessIdentity& p) {
    return {{"pid", p.pid}, {"started", p.started}};
}

ProcessIdentity identity_from(const json& j) {
    return {j.at("pid").get<std::uint32_t>(), j.at("started").get<std::uint64_t>()};
}

json word_json(std::uint32_t pid, const ResumeState::Word& w) {
    json j{{"pid", pid}, {"time", w.time}, {"offset", w.offset}};
    if (!w.command)
        return j;
    const ResumeCommand& c = *w.command;
    json ancestors = json::array();
    for (const auto& a : c.ancestors)
        ancestors.push_back(identity_json(a));
    json command{{"owner", identity_json(c.owner)}, {"ancestors", ancestors}, {"argv", c.argv}};
    if (c.reported_cwd)
        command["cwd"] = *c.reported_cwd;
    if (!c.owner_cwd.empty())
        command["owner_cwd"] = c.owner_cwd;
    if (c.gone_since_ms)
        command["gone_since_ms"] = *c.gone_since_ms;
    j["command"] = std::move(command);
    return j;
}

ResumeState::Word word_from(const json& j) {
    ResumeState::Word w{j.at("time").get<std::uint64_t>(), j.at("offset").get<std::uint64_t>(), std::nullopt};
    const auto it = j.find("command");
    if (it == j.end())
        return w;
    ResumeCommand c;
    c.owner = identity_from(it->at("owner"));
    for (const auto& a : it->at("ancestors"))
        c.ancestors.push_back(identity_from(a));
    c.argv = it->at("argv").get<std::vector<std::string>>();
    if (const auto cwd = it->find("cwd"); cwd != it->end())
        c.reported_cwd = cwd->get<std::string>();
    c.owner_cwd = it->value("owner_cwd", std::string());
    if (const auto gone = it->find("gone_since_ms"); gone != it->end())
        c.gone_since_ms = gone->get<std::int64_t>();
    if (!c.argv.empty())
        w.command = std::move(c);
    return w;
}

ResumeState state_from(const json& j) {
    ResumeState s;
    s.account = j.at("account").get<std::string>();
    if (const auto at = j.find("resumed_ms"); at != j.end())
        s.resumed_ms = at->get<std::int64_t>();
    for (const auto& w : j.at("words"))
        s.words[w.at("pid").get<std::uint32_t>()] = word_from(w);
    return s;
}

json state_json(const ResumeState& s, bool commands_only) {
    json words = json::array();
    for (const auto& [pid, w] : s.words)
        if (w.command || !commands_only)
            words.push_back(word_json(pid, w));
    json j{{"account", s.account}, {"words", std::move(words)}};
    if (s.resumed_ms)
        j["resumed_ms"] = *s.resumed_ms;
    return j;
}

std::string random_hex() {
    std::array<std::byte, 16> bytes{};
    platform::random_bytes(bytes);
    static constexpr char kDigits[] = "0123456789abcdef";
    std::string out;
    for (const auto b : bytes) {
        out += kDigits[std::to_integer<unsigned>(b) >> 4];
        out += kDigits[std::to_integer<unsigned>(b) & 15];
    }
    return out;
}

ProgramResume::System system_for(const std::filesystem::path& dir) {
    ProgramResume::System system;
    system.folder_is_private = [dir] { return platform::is_private_folder(dir); };
    return system;
}

}  // namespace

// ------------------------------------------------------------------ ResumeState

const ResumeCommand* ResumeState::choice() const {
    const auto inside_another = [&](const ResumeCommand& c) {
        return std::any_of(words.begin(), words.end(), [&](const auto& w) {
            return w.second.command && std::find(c.ancestors.begin(), c.ancestors.end(),
                                                 w.second.command->owner) != c.ancestors.end();
        });
    };
    const Word* best = nullptr;
    for (const auto& [pid, w] : words)
        if (w.command && !inside_another(*w.command) && (best == nullptr || w.offset > best->offset))
            best = &w;
    return best != nullptr ? &*best->command : nullptr;
}

void ResumeState::lost(std::int64_t now_ms, std::optional<std::uint32_t> root) {
    if (resumed_ms && now_ms - *resumed_ms < kShortLifeMs)
        words.clear();
    else if (root)
        words.erase(*root);
}

json to_json(const ResumeState& s) {
    return state_json(s, true);
}

ResumeState resume_state_from_json(const json& j) {
    return state_from(j);
}

// ------------------------------------------------------------------ ProgramResume

ProgramResume::ProgramResume(std::string account, std::string token, System system)
    : token_(std::move(token)), system_(std::move(system)) {
    state_.account = std::move(account);
}

std::shared_ptr<ProgramResume> ProgramResume::create(const std::filesystem::path& dir) {
    std::string account = platform::resume_account();
    if (account.empty() || !platform::is_private_folder(dir))
        return nullptr;
    return std::make_shared<ProgramResume>(std::move(account), random_hex(), system_for(dir));
}

// The program a report names must be one of this terminal's own: alive, of this account, and
// descended from the terminal's first process. A pid whose "parent" started later than itself has
// lost its real parent and shows somebody else's, so it does not count.
std::optional<ResumeCommand> ProgramResume::owner_of(std::uint32_t pid) const {
    if (!root_)
        return std::nullopt;
    ProcessLook p = system_.look(pid);
    if (p.presence != ProcessLook::Presence::kAlive || p.account != state_.account)
        return std::nullopt;
    ResumeCommand out;
    out.owner = p.identity;
    while (p.identity != *root_) {
        if (p.identity.pid == root_->pid || p.parent == 0 || out.ancestors.size() == kMaxAncestors)
            return std::nullopt;
        ProcessLook next = system_.look(p.parent);
        if (next.presence != ProcessLook::Presence::kAlive || next.identity.started > p.identity.started ||
            next.identity.pid == p.identity.pid)
            return std::nullopt;
        out.ancestors.push_back(next.identity);
        p = std::move(next);
    }
    out.owner_cwd = system_.folder(pid);
    return out;
}

bool ProgramResume::apply(std::uint64_t offset, ResumeReport report, std::uint64_t now) {
    auto& words = state_.words;
    // Words without a command only matter while an older report could still be authentic.
    const bool pruned = std::erase_if(words, [&](const auto& w) {
                            return !w.second.command && now > w.second.time + terminal::kResumeTimeWindow;
                        }) > 0;
    const auto previous = words.find(report.pid);
    if (previous == words.end() ? words.size() >= kMaxWords
                                : offset <= previous->second.offset || report.time < previous->second.time)
        return pruned;
    std::optional<ResumeCommand> command;
    if (report.action == ResumeReport::Action::kSet) {
        command = owner_of(report.pid);
        if (command) {
            command->argv = std::move(report.argv);
            command->reported_cwd = std::move(report.cwd);
        }
    }
    // A refused report takes back what the program said before, but only an accepted one moves the
    // time later reports are compared with.
    const bool accepted = command.has_value() || report.action == ResumeReport::Action::kClear;
    const std::uint64_t time = accepted ? report.time : previous != words.end() ? previous->second.time : 0;
    words[report.pid] = {time, offset, std::move(command)};
    return true;
}

bool ProgramResume::feed(std::uint32_t root_pid, std::string_view bytes, std::int64_t now_ms) {
    const std::lock_guard lock(mutex_);
    if (disabled_)
        return false;
    bool changed = false;
    const auto now = static_cast<std::uint64_t>(std::max<std::int64_t>(now_ms, 0) / 1000);
    for (const auto& body : stream_.feed(bytes)) {
        auto report = terminal::authenticate_resume_report(body.text, token_, now, platform::sha256_hex);
        if (!report)
            continue;
        if (!system_.folder_is_private()) {
            disabled_ = true;
            state_.words.clear();
            return true;
        }
        if (!root_) {
            const ProcessLook root = system_.look(root_pid);
            if (root.presence == ProcessLook::Presence::kAlive && root.account == state_.account)
                root_ = root.identity;
        }
        changed |= apply(body.offset, std::move(*report), now);
    }
    return changed;
}

bool ProgramResume::check_exits(std::int64_t now_ms) {
    const std::lock_guard lock(mutex_);
    bool changed = false;
    for (auto& [pid, word] : state_.words) {
        if (!word.command)
            continue;
        const ProcessLook p = system_.look(pid);
        if (p.presence == ProcessLook::Presence::kUnknown)
            continue;
        const bool gone = p.presence == ProcessLook::Presence::kGone || p.identity != word.command->owner;
        auto& since = word.command->gone_since_ms;
        if (gone && since && now_ms - *since >= kExitGraceMs)
            word.command.reset();
        else if (gone && !since)
            since = now_ms;
        else if (!gone && since)
            since.reset();
        else
            continue;
        changed = true;
    }
    return changed;
}

ResumeState ProgramResume::state() const {
    const std::lock_guard lock(mutex_);
    return state_;
}

void ProgramResume::mark_resumed(std::int64_t now_ms) {
    const std::lock_guard lock(mutex_);
    state_.resumed_ms = now_ms;
}

json ProgramResume::handover() const {
    const std::lock_guard lock(mutex_);
    json j{{"token", token_}, {"offset", stream_.offset()}, {"state", state_json(state_, false)}};
    if (root_)
        j["root"] = identity_json(*root_);
    if (disabled_)
        j["disabled"] = true;
    return j;
}

std::shared_ptr<ProgramResume> ProgramResume::adopt(const json& handed, const std::filesystem::path& dir) {
    auto state = state_from(handed.at("state"));
    auto out = std::make_shared<ProgramResume>(state.account, handed.at("token").get<std::string>(),
                                               system_for(dir));
    out->disabled_ = handed.value("disabled", false) || platform::resume_account() != state.account ||
                     !platform::is_private_folder(dir);
    if (out->disabled_)
        state.words.clear();
    out->state_ = std::move(state);
    if (const auto root = handed.find("root"); root != handed.end())
        out->root_ = identity_from(*root);
    out->stream_ = terminal::ResumeStream(handed.at("offset").get<std::uint64_t>());
    return out;
}

}  // namespace agentdesk::host
