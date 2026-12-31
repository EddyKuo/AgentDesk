// The OSC 7577 reader: framing, authentication and the body's rules.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "agentdesk/terminal/resume_report.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <filesystem>
#include <set>

namespace agentdesk::terminal {

namespace {

constexpr std::string_view kOpen = "\x1b]7577;";
constexpr char kEsc = '\x1b';
constexpr char kBel = '\x07';
constexpr char kCan = '\x18';
constexpr char kSub = '\x1a';
constexpr std::size_t kMacHexLength = 64;

bool aborts(char c) {
    return c == kCan || c == kSub;
}

std::vector<std::string_view> split(std::string_view text, char at) {
    std::vector<std::string_view> out;
    for (;;) {
        const auto pos = text.find(at);
        out.push_back(text.substr(0, pos));
        if (pos == std::string_view::npos)
            return out;
        text.remove_prefix(pos + 1);
    }
}

// A decimal number without a sign, spaces or leading zeros; nullopt when it does not fit.
template <class T>
std::optional<T> number(std::string_view s) {
    if (s.empty() || s.front() < '1' || s.front() > '9')
        return std::nullopt;
    T value{};
    const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), value);
    if (error != std::errc() || end != s.data() + s.size())
        return std::nullopt;
    return value;
}

// The value of a key that decides whether the report counts at all (pid, time). Repeats are allowed
// here only when they agree, so nobody can disagree about which one was meant.
std::optional<std::string_view> envelope(std::string_view body, std::string_view key) {
    std::optional<std::string_view> found;
    for (const auto pair : split(body, ':')) {
        if (!pair.starts_with(key))
            continue;
        const auto value = pair.substr(key.size());
        if (found && *found != value)
            return std::nullopt;
        found = value;
    }
    return found;
}

int base64_digit(char c) {
    if (c >= 'A' && c <= 'Z')
        return c - 'A';
    if (c >= 'a' && c <= 'z')
        return c - 'a' + 26;
    if (c >= '0' && c <= '9')
        return c - '0' + 52;
    if (c == '+')
        return 62;
    return c == '/' ? 63 : -1;
}

// Base64 with exactly one spelling per value: full padding or none, and no stray bits at the end.
std::optional<std::string> base64(std::string_view text) {
    const auto digits = text.substr(0, text.find('='));
    const std::size_t padding = text.size() - digits.size();
    if (digits.size() % 4 == 1 || text.find_first_not_of('=', digits.size()) != std::string_view::npos ||
        (padding != 0 && (padding > 2 || text.size() % 4 != 0)))
        return std::nullopt;
    std::string out;
    std::uint32_t bits = 0;
    int held = 0;
    for (const char c : digits) {
        const int d = base64_digit(c);
        if (d < 0)
            return std::nullopt;
        bits = (bits << 6) | static_cast<std::uint32_t>(d);
        held += 6;
        if (held >= 8) {
            held -= 8;
            out.push_back(static_cast<char>((bits >> held) & 0xFF));
        }
    }
    if ((bits & ((1u << held) - 1)) != 0)
        return std::nullopt;
    return out;
}

// Well-formed UTF-8 (no overlong forms, no surrogates) without any control character.
bool plain_text(std::string_view s) {
    std::size_t i = 0;
    while (i < s.size()) {
        const auto lead = static_cast<unsigned char>(s[i]);
        const std::size_t n = lead < 0x80           ? 1
                              : (lead >> 5) == 0x6  ? 2
                              : (lead >> 4) == 0xE  ? 3
                              : (lead >> 3) == 0x1E ? 4
                                                    : 0;
        if (n == 0 || i + n > s.size())
            return false;
        char32_t cp = n == 1 ? lead : lead & (0x7Fu >> n);
        for (std::size_t k = 1; k < n; ++k) {
            const auto c = static_cast<unsigned char>(s[i + k]);
            if ((c & 0xC0) != 0x80)
                return false;
            cp = (cp << 6) | (c & 0x3Fu);
        }
        static constexpr std::array<char32_t, 5> kSmallest = {0, 0, 0x80, 0x800, 0x10000};
        if (cp < kSmallest[n] || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
            return false;
        if (cp < 0x20 || (cp >= 0x7F && cp < 0xA0))
            return false;
        i += n;
    }
    return true;
}

std::optional<std::string> decode(std::string_view text) {
    auto out = base64(text);
    if (!out || !plain_text(*out))
        return std::nullopt;
    return out;
}

std::filesystem::path as_path(const std::string& utf8) {
    return {std::u8string(utf8.begin(), utf8.end())};
}

// What may be started: a program by its full path, or by a plain name to look up on PATH. A relative
// path would mean something else in every folder.
bool valid_program(const std::string& text) {
    const auto path = as_path(text);
    if (path.is_absolute())
        return true;
    return !text.empty() && text.front() != '-' && !path.has_root_path() && !path.has_parent_path() &&
           path != "." && path != "..";
}

bool valid_key(std::string_view key) {
    return !key.empty() && std::all_of(key.begin(), key.end(), [](char c) { return c >= 'a' && c <= 'z'; });
}

bool valid_value(std::string_view value) {
    return std::all_of(value.begin(), value.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
               std::string_view("_.,+/=-").find(c) != std::string_view::npos;
    });
}

std::optional<std::vector<std::string>> arguments(std::string_view value) {
    const auto words = split(value, ',');
    if (words.size() > kMaxResumeArguments)
        return std::nullopt;
    std::vector<std::string> argv;
    for (const auto word : words) {
        auto text = decode(word);
        if (!text)
            return std::nullopt;
        argv.push_back(std::move(*text));
    }
    if (!valid_program(argv.front()))
        return std::nullopt;
    return argv;
}

// Fills in what the pairs before the mac ask for; false when any of them breaks a rule. Unknown keys
// are allowed (a later revision may add some) unless the report itself says it needs them.
bool read_pairs(std::string_view body, ResumeReport& r) {
    static const std::set<std::string_view> kKnown = {"pid", "time", "mac", "argv", "cwd", "clear", "need"};
    std::set<std::string_view> seen = {"mac"};
    bool clear = false;
    for (const auto pair : split(body, ':')) {
        const auto eq = pair.find('=');
        if (eq == std::string_view::npos)
            return false;
        const auto key = pair.substr(0, eq);
        const auto value = pair.substr(eq + 1);
        if (!valid_key(key) || !seen.insert(key).second || !valid_value(value))
            return false;
        if (key == "argv") {
            auto argv = arguments(value);
            if (!argv)
                return false;
            r.argv = std::move(*argv);
        } else if (key == "cwd") {
            auto dir = decode(value);
            if (!dir || !as_path(*dir).is_absolute())
                return false;
            r.cwd = std::move(*dir);
        } else if (key == "clear") {
            if (value != "1")
                return false;
            clear = true;
        } else if (key == "need") {
            for (const auto needed : split(value, ','))
                if (!kKnown.contains(needed))
                    return false;
        }
    }
    if (clear == !r.argv.empty())
        return false;  // exactly one of the two
    r.action = clear ? ResumeReport::Action::kClear : ResumeReport::Action::kSet;
    return true;
}

}  // namespace

ResumeStream::Where ResumeStream::next(char c) {
    if (c == kEsc)
        return where_ == Where::kBody ? Where::kReportEscape : Where::kEscape;
    if (where_ == Where::kEscape || where_ == Where::kReportEscape) {
        if (c == ']') {
            matched_ = 2;
            return Where::kIntroducer;
        }
        return c == 'P' || c == 'X' || c == '^' || c == '_' ? Where::kOtherString : Where::kGround;
    }
    if (where_ == Where::kGround || aborts(c))
        return Where::kGround;
    if (where_ == Where::kOtherString)
        return where_;
    if (c == kBel)
        return Where::kGround;
    if (where_ == Where::kIntroducer && c == kOpen[matched_])
        return ++matched_ == kOpen.size() ? Where::kBody : Where::kIntroducer;
    // Room is left for the shortest terminator.
    if (where_ == Where::kBody && kOpen.size() + body_.size() + 1 < kMaxResumeSequence) {
        body_.push_back(c);
        return where_;
    }
    return Where::kOtherOsc;
}

std::vector<ResumeStream::Body> ResumeStream::feed(std::string_view bytes) {
    std::vector<Body> out;
    while (!bytes.empty()) {
        if (where_ == Where::kGround) {
            // Nearly all output is here: go straight to the next ESC.
            const auto skip = std::min(bytes.find(kEsc), bytes.size());
            offset_ += skip;
            bytes.remove_prefix(skip);
            if (bytes.empty())
                break;
        }
        const char c = bytes.front();
        bytes.remove_prefix(1);
        ++offset_;
        const bool bel = where_ == Where::kBody && c == kBel;
        if (bel || (where_ == Where::kReportEscape && c == '\\')) {
            if (kOpen.size() + body_.size() + (bel ? 1 : 2) <= kMaxResumeSequence)
                out.push_back({offset_, std::move(body_)});
            body_.clear();
            where_ = Where::kGround;
            continue;
        }
        const Where from = where_;
        where_ = next(c);
        // The text of an unfinished report survives only the ESC that may be its terminator's.
        if (where_ != Where::kBody && !(from == Where::kBody && where_ == Where::kReportEscape))
            body_.clear();
    }
    return out;
}

std::string resume_mac(std::string_view signed_part, std::string_view token, Sha256Hex sha256) {
    std::string text(signed_part);
    text += ':';
    text += token;
    return sha256(text);
}

std::optional<ResumeReport> authenticate_resume_report(std::string_view body, std::string_view token,
                                                       std::uint64_t now, Sha256Hex sha256) {
    static constexpr std::string_view kMac = ":mac=";
    if (token.empty() || body.size() < kMac.size() + kMacHexLength)
        return std::nullopt;
    const auto signed_part = body.substr(0, body.size() - kMac.size() - kMacHexLength);
    const auto suffix = body.substr(signed_part.size());
    if (!suffix.starts_with(kMac))
        return std::nullopt;
    const auto sent = suffix.substr(kMac.size());
    const std::string expected = resume_mac(signed_part, token, sha256);
    if (expected.size() != kMacHexLength)
        return std::nullopt;
    // Every byte is looked at whatever the earlier ones were.
    unsigned difference = 0;
    for (std::size_t i = 0; i < kMacHexLength; ++i)
        difference |= static_cast<unsigned char>(sent[i]) ^ static_cast<unsigned char>(expected[i]);
    if (difference != 0)
        return std::nullopt;

    const auto time_text = envelope(signed_part, "time=");
    const auto time = time_text ? number<std::uint64_t>(*time_text) : std::nullopt;
    if (!time || (now > *time ? now - *time : *time - now) > kResumeTimeWindow)
        return std::nullopt;
    const auto pid_text = envelope(signed_part, "pid=");
    const auto pid = pid_text ? number<std::uint32_t>(*pid_text) : std::nullopt;
    if (!pid)
        return std::nullopt;

    ResumeReport r{*pid, *time, ResumeReport::Action::kRefuse, {}, std::nullopt};
    if (!read_pairs(signed_part, r))
        return ResumeReport{*pid, *time, ResumeReport::Action::kRefuse, {}, std::nullopt};
    return r;
}

}  // namespace agentdesk::terminal
