#include "image_file.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <system_error>

#include "host_os.hpp"

namespace agentdesk::host {

namespace {

bool may_delete(const std::filesystem::path& path) {
    std::error_code ec;
    const auto temp = std::filesystem::canonical(std::filesystem::temp_directory_path(ec), ec);
    if (ec)
        return false;
    const auto file = std::filesystem::canonical(path, ec);
    if (ec || file.generic_u8string().find(u8"tty-graphics-protocol") == std::u8string::npos)
        return false;
    // canonical() leaves no dots, so an element-wise prefix is the folder itself.
    const auto [end, rest] = std::mismatch(temp.begin(), temp.end(), file.begin(), file.end());
    return end == temp.end() && rest != file.end();
}

std::optional<std::string> read(const terminal::ImageFileRequest& request) {
    const auto path = detail::image_file_path(request.path);
    if (!path)
        return std::nullopt;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(*path, ec) || ec)
        return std::nullopt;
    const std::uint64_t length = std::filesystem::file_size(*path, ec);
    if (ec || request.offset >= length)
        return std::nullopt;
    const std::uint64_t wanted =
        request.size == 0 ? length - request.offset : std::min(request.size, length - request.offset);
    if (wanted > request.max_bytes)
        return std::nullopt;
    std::string bytes(static_cast<std::size_t>(wanted), '\0');
    {
        std::ifstream in(*path, std::ios::binary);
        in.seekg(static_cast<std::streamoff>(request.offset));
        in.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        if (!in)
            return std::nullopt;
    }
    if (request.temporary && may_delete(*path))
        std::filesystem::remove(*path, ec);  // left behind if it cannot be: the image shows all the same
    return bytes;
}

}  // namespace

std::optional<std::string> read_image_file(const terminal::ImageFileRequest& request) {
    try {
        return read(request);
    } catch (const std::exception&) {
        return std::nullopt;  // a name that is no text, a file system error: nothing to show
    }
}

}  // namespace agentdesk::host
