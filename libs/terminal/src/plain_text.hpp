#pragma once

#include <string_view>

namespace agentdesk::terminal::detail {

// Well-formed UTF-8 (no overlong forms, no surrogates) without any control character. Whatever a
// program printed must pass before it is kept or put into JSON, which refuses anything else.
bool plain_text(std::string_view s);

}  // namespace agentdesk::terminal::detail
