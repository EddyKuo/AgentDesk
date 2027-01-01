#pragma once

#include <optional>
#include <string>

#include "agentdesk/terminal/image.hpp"

namespace agentdesk::host {

// Reads a file a program in the terminal asked to show. Only ordinary files of this computer; nullopt
// for anything else, for one that cannot be read and for more than `max_bytes`. A temporary one is
// deleted, but only where the protocol allows it: in this system's folder for temporary files, with the
// protocol's name in its path.
std::optional<std::string> read_image_file(const terminal::ImageFileRequest& request);

}  // namespace agentdesk::host
