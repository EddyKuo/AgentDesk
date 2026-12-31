#pragma once

// OSC 7577: a program says which command brings it back, so its terminal can start it again after a
// restart of the computer. A report is `ESC ] 7577 ; <body> BEL` (or ST) with a body of key=value
// pairs separated by colons:
//
//   pid=<n>:time=<unix seconds>:argv=<base64>,<base64>...[:cwd=<base64>][:need=<keys>]:mac=<hex>
//   pid=<n>:time=<unix seconds>:clear=1:mac=<hex>
//
// mac is SHA-256 over "<everything before :mac=>:<token>", where the token is a secret only programs
// started in this terminal have (OSC7577_TOKEN in their environment). Text a program merely prints (a
// file, a log, another machine's output) cannot know it, so it cannot set, replace or clear anything.
// Pure logic: no I/O, no clock, no process lookups.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace agentdesk::terminal {

// The variable a terminal's programs find their token in.
inline constexpr const char* kResumeTokenVariable = "OSC7577_TOKEN";
// The whole sequence, introducer and terminator included; longer ones are ignored.
inline constexpr std::size_t kMaxResumeSequence = 8192;
// How far a report's time may be from ours, either way, in seconds.
inline constexpr std::uint64_t kResumeTimeWindow = 60;
inline constexpr std::size_t kMaxResumeArguments = 64;

// Finds the reports in a terminal's output, whatever way the bytes are cut into reads.
class ResumeStream {
public:
    struct Body {
        std::uint64_t offset = 0;  // bytes of output up to and including the terminator
        std::string text;          // between "7577;" and the terminator
    };

    ResumeStream() = default;
    // Goes on counting from `offset` (a terminal taken over from another agent-host).
    explicit ResumeStream(std::uint64_t offset) : offset_(offset) {}

    std::vector<Body> feed(std::string_view bytes);
    [[nodiscard]] std::uint64_t offset() const noexcept { return offset_; }

private:
    enum class Where {
        kGround,
        kEscape,        // after ESC
        kReportEscape,  // after an ESC inside a report: "\" ends it
        kIntroducer,    // inside "]7577;", matched_ bytes of it seen
        kBody,
        kOtherOsc,     // another OSC, or a report that is too long: BEL ends it too
        kOtherString,  // DCS, SOS, PM, APC: only ESC, CAN and SUB leave it
    };
    Where next(char c);

    std::uint64_t offset_ = 0;
    Where where_ = Where::kGround;
    std::size_t matched_ = 0;
    std::string body_;
};

struct ResumeReport {
    enum class Action {
        kRefuse,  // authentic, but what it says is not valid: what the program said before no longer holds
        kClear,
        kSet,
    };
    std::uint32_t pid = 0;
    std::uint64_t time = 0;  // unix seconds
    Action action = Action::kRefuse;
    std::vector<std::string> argv;   // kSet: never empty
    std::optional<std::string> cwd;  // kSet: an absolute path
};

// Lower-case hex SHA-256 (platform::sha256_hex).
using Sha256Hex = std::string (*)(std::string_view);

// The value of a report's mac field: `signed_part` is everything before ":mac=".
std::string resume_mac(std::string_view signed_part, std::string_view token, Sha256Hex sha256);

// nullopt unless the body carries the terminal's own mac and a time within kResumeTimeWindow of
// `now` (unix seconds); such a body must change nothing at all.
std::optional<ResumeReport> authenticate_resume_report(std::string_view body, std::string_view token,
                                                       std::uint64_t now, Sha256Hex sha256);

}  // namespace agentdesk::terminal
