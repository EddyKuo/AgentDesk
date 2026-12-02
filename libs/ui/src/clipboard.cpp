// What a terminal paste does with the clipboard's content, and where pasted pictures go.
#include "agentdesk/ui/clipboard.hpp"

#include <algorithm>
#include <string_view>
#include <system_error>

namespace agentdesk::ui {

namespace {

// Only whitespace and U+FFFC (the object replacement character office programs put for a picture).
bool blank(std::string_view s) {
    static constexpr std::string_view kObject = "\xEF\xBF\xBC";
    while (!s.empty()) {
        if (s.substr(0, kObject.size()) == kObject) {
            s.remove_prefix(kObject.size());
        } else if (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n') {
            s.remove_prefix(1);
        } else {
            return false;
        }
    }
    return true;
}

// One link and nothing else, possibly with surrounding whitespace.
bool only_a_link(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n'))
        s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n'))
        s.remove_suffix(1);
    const bool scheme = s.starts_with("http://") || s.starts_with("https://") || s.starts_with("file://") ||
                        s.starts_with("data:image/");
    return scheme && std::none_of(s.begin(), s.end(),
                                  [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; });
}

}  // namespace

PasteKind choose_paste(const ClipboardContent& clip) {
    if (!clip.files.empty())
        return PasteKind::kFiles;
    const bool text = clip.text && !clip.text->empty();
    if (clip.image && (!text || blank(*clip.text) || only_a_link(*clip.text)))
        return PasteKind::kImage;
    if (text)
        return PasteKind::kText;
    return PasteKind::kNothing;
}

std::filesystem::path pasted_image_dir() {
    std::error_code ec;
    auto tmp = std::filesystem::temp_directory_path(ec);
    if (ec)
        return {};
    return tmp / "AgentDesk" / "pastes";
}

std::string pasted_image_name(std::chrono::system_clock::time_point when) {
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(when.time_since_epoch()).count();
    return "image-" + std::to_string(ms) + ".png";
}

void prune_pasted_images(const std::filesystem::path& dir, std::filesystem::file_time_type now,
                         std::chrono::hours max_age) {
    std::error_code ec;
    std::filesystem::directory_iterator it(dir, ec);
    if (ec)
        return;
    for (const auto& entry : it) {
        const auto& p = entry.path();
        const auto name = p.filename().string();
        if (!name.starts_with("image-") || p.extension() != ".png" || !entry.is_regular_file(ec))
            continue;
        const auto written = entry.last_write_time(ec);
        if (!ec && now - written > max_age)
            std::filesystem::remove(p, ec);
    }
}

}  // namespace agentdesk::ui
