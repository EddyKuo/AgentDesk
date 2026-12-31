#pragma once

// Decompresses the zlib format (RFC 1950 and 1951), for image data a program sends compressed.

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace agentdesk::terminal {

// The decompressed data, or nullopt when `in` is damaged, ends early, or holds more than `max_out` bytes.
std::optional<std::string> inflate_zlib(std::string_view in, std::size_t max_out);

}  // namespace agentdesk::terminal
