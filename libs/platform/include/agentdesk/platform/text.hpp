#pragma once

// UTF-8 to and from the system's wide text (UTF-16 on Windows, UTF-32 elsewhere), and lower case for
// names and keywords.

#include <algorithm>
#include <string>
#include <string_view>

namespace agentdesk::platform {

// Invalid input throws (std::system_error on Windows, std::range_error elsewhere); nothing is
// replaced silently.
std::string to_utf8(std::wstring_view text);
std::wstring to_wide(std::string_view utf8);

// For std::filesystem::path::native(), which is narrow (UTF-8) on POSIX systems.
inline std::string to_utf8(const std::string& text) {
    return text;
}
inline std::string to_utf8(const char* text) {
    return text;
}

// ASCII letters in lower case; every other byte (UTF-8 sequences included) stays as it is, whatever the
// locale.
inline std::string ascii_lower(std::string_view text) {
    std::string out(text);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    return out;
}

}  // namespace agentdesk::platform
