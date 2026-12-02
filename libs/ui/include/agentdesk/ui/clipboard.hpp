#pragma once

// What the clipboard holds, for the terminal's paste: copied files, text, or an image.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.

#include <chrono>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace agentdesk::ui {

struct ClipboardContent {
    std::vector<std::string> files;   // files copied in Explorer / Finder, UTF-8 paths
    std::optional<std::string> text;  // plain text (macOS: or rich text as plain), UTF-8
    bool image = false;               // a picture: a screenshot, an image copied in a browser or viewer
};

// Platform part (clipboard_win.cpp, macos/clipboard_macos.mm).
ClipboardContent read_clipboard();
// Writes the clipboard's picture to `file` as PNG. False when there is none or it can't be written.
bool save_clipboard_image(const std::filesystem::path& file);

// What a paste puts into the terminal.
enum class PasteKind {
    kFiles,    // the copied files' paths, as if dropped
    kText,     // the text
    kImage,    // the picture, saved as a PNG; its path is pasted (agent CLIs attach image paths)
    kNothing,  // nothing usable
};
// Files first, then text, then a picture. A picture beats text that is only a link (what browsers
// put next to a copied image) or blank (an object placeholder from an office program); any other
// text wins, since programs that copy a table or a drawing as text also add a picture of it.
PasteKind choose_paste(const ClipboardContent& clip);

// Where pasted pictures are kept: <temp>/AgentDesk/pastes.
std::filesystem::path pasted_image_dir();
// image-<milliseconds since 1970>.png
std::string pasted_image_name(std::chrono::system_clock::time_point when);
// Removes this folder's pasted pictures older than `max_age` (the agent has read them long since).
void prune_pasted_images(const std::filesystem::path& dir, std::filesystem::file_time_type now,
                         std::chrono::hours max_age);

}  // namespace agentdesk::ui
