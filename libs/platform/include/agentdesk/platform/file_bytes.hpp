#pragma once

// A whole file as bytes.

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace agentdesk::platform {

// Empty when the file cannot be opened; `ok` (when given) tells that from an empty file.
inline std::string read_file(const std::filesystem::path& file, bool* ok = nullptr) {
    std::ifstream in(file, std::ios::binary);
    if (ok != nullptr)
        *ok = static_cast<bool>(in);
    std::stringstream bytes;
    bytes << in.rdbuf();
    return bytes.str();
}

}  // namespace agentdesk::platform
