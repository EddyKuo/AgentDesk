#include "agentdesk/terminal/base64.hpp"

#include <algorithm>
#include <array>
#include <cstdint>

namespace agentdesk::terminal {

namespace {

constexpr std::string_view kDigits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

constexpr std::array<std::int8_t, 256> kValues = [] {
    std::array<std::int8_t, 256> out{};
    out.fill(-1);
    for (std::size_t i = 0; i < kDigits.size(); ++i)
        out[static_cast<unsigned char>(kDigits[i])] = static_cast<std::int8_t>(i);
    return out;
}();

}  // namespace

std::string base64_encode(std::string_view bytes) {
    std::string out;
    out.reserve((bytes.size() + 2) / 3 * 4);
    for (std::size_t i = 0; i < bytes.size(); i += 3) {
        const std::size_t n = std::min<std::size_t>(3, bytes.size() - i);
        std::uint32_t v = 0;
        for (std::size_t k = 0; k < 3; ++k)
            v = (v << 8) | (k < n ? static_cast<unsigned char>(bytes[i + k]) : 0u);
        for (std::size_t k = 0; k < 4; ++k)
            out.push_back(k <= n ? kDigits[(v >> (18 - 6 * k)) & 63u] : '=');
    }
    return out;
}

bool base64_append_decoded(std::string& out, std::string_view text) {
    while (!text.empty() && text.back() == '=')
        text.remove_suffix(1);
    std::uint32_t held = 0;
    int bits = 0;
    for (const char c : text) {
        const int v = kValues[static_cast<unsigned char>(c)];
        if (v < 0)
            return false;
        held = (held << 6) | static_cast<std::uint32_t>(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<char>((held >> bits) & 0xFFu));
        }
    }
    return bits != 6;  // a single left-over character is no byte
}

}  // namespace agentdesk::terminal
