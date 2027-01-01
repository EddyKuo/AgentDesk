#pragma once

// Base64 (RFC 4648, the standard alphabet), as image data travels in: from programs to their terminal,
// and from agent-host to the windows.

#include <string>
#include <string_view>

namespace agentdesk::terminal {

std::string base64_encode(std::string_view bytes);
// Appends the decoded text; padding is optional. False on any other character: `out` is then useless.
bool base64_append_decoded(std::string& out, std::string_view text);

}  // namespace agentdesk::terminal
