#pragma once

// Walking UTF-8 that is known to be valid (titles, terminal text already decoded once).

#include <cstddef>
#include <string_view>

namespace agentdesk::ui {

// How many bytes the character starting with `lead` takes.
constexpr std::size_t char_len(char lead) {
    const auto b = static_cast<unsigned char>(lead);
    return b >= 0xF0 ? 4 : b >= 0xE0 ? 3 : b >= 0xC0 ? 2 : 1;
}

// The character at byte `i` of `s`; `i` moves past it, never past the end.
inline std::string_view next_char(std::string_view s, std::size_t& i) {
    const std::string_view one = s.substr(i, char_len(s[i]));
    i += one.size();
    return one;
}

// The same as a code point.
inline char32_t next_cp(std::string_view s, std::size_t& i) {
    const std::string_view one = next_char(s, i);
    const auto lead = static_cast<unsigned char>(one[0]);
    const std::size_t len = char_len(one[0]);
    char32_t cp = len == 1 ? lead : len == 2 ? (lead & 0x1Fu) : len == 3 ? (lead & 0x0Fu) : (lead & 0x07u);
    for (const char c : one.substr(1))
        cp = (cp << 6) | (static_cast<unsigned char>(c) & 0x3Fu);
    return cp;
}

}  // namespace agentdesk::ui
