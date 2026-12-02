// What a terminal paste does with the clipboard's content, and the pasted pictures' folder.
#include "agentdesk/ui/clipboard.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>

#include <gtest/gtest.h>

namespace {

using agentdesk::ui::ClipboardContent;
using agentdesk::ui::PasteKind;

ClipboardContent content(std::vector<std::string> files, std::optional<std::string> text, bool image) {
    ClipboardContent c;
    c.files = std::move(files);
    c.text = std::move(text);
    c.image = image;
    return c;
}

TEST(ClipboardPaste, CopiedFilesComeFirst) {
    // Finder puts the file's name as text and its icon as a picture next to the file.
    EXPECT_EQ(choose_paste(content({"/tmp/a.png"}, "a.png", true)), PasteKind::kFiles);
}

TEST(ClipboardPaste, PictureAloneIsPastedAsImage) {
    EXPECT_EQ(choose_paste(content({}, std::nullopt, true)), PasteKind::kImage);
    EXPECT_EQ(choose_paste(content({}, "", true)), PasteKind::kImage);
}

TEST(ClipboardPaste, TextWinsOverItsPicture) {
    // A spreadsheet range or a slide copies as text and as a picture of it.
    EXPECT_EQ(choose_paste(content({}, "a\tb\n1\t2", true)), PasteKind::kText);
    EXPECT_EQ(choose_paste(content({}, "hello", false)), PasteKind::kText);
}

TEST(ClipboardPaste, PictureWinsOverALinkOrBlankText) {
    EXPECT_EQ(choose_paste(content({}, "https://example.com/cat.png", true)), PasteKind::kImage);
    EXPECT_EQ(choose_paste(content({}, " file:///tmp/x.png\n", true)), PasteKind::kImage);
    EXPECT_EQ(choose_paste(content({}, " \n\xEF\xBF\xBC ", true)), PasteKind::kImage);
    // A sentence that has a link in it is text.
    EXPECT_EQ(choose_paste(content({}, "see https://example.com", true)), PasteKind::kText);
    // Without a picture a link is plain text.
    EXPECT_EQ(choose_paste(content({}, "https://example.com", false)), PasteKind::kText);
}

TEST(ClipboardPaste, NothingUsable) {
    EXPECT_EQ(choose_paste(content({}, std::nullopt, false)), PasteKind::kNothing);
    EXPECT_EQ(choose_paste(content({}, "", false)), PasteKind::kNothing);
}

TEST(ClipboardPaste, ImageNameIsUniquePerMillisecond) {
    const std::chrono::system_clock::time_point t{std::chrono::milliseconds(1764660000123)};
    EXPECT_EQ(agentdesk::ui::pasted_image_name(t), "image-1764660000123.png");
    EXPECT_NE(agentdesk::ui::pasted_image_name(t + std::chrono::milliseconds(1)),
              agentdesk::ui::pasted_image_name(t));
}

TEST(ClipboardPaste, PruneRemovesOnlyOldPastedImages) {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "agentdesk_clipboard_test";
    fs::remove_all(dir);
    fs::create_directories(dir);
    for (const char* name : {"image-1.png", "image-2.png", "notes.png", "image-3.txt"})
        std::ofstream(dir / name) << "x";
    const auto now = fs::file_time_type::clock::now();
    fs::last_write_time(dir / "image-1.png", now - std::chrono::hours(24 * 8));
    fs::last_write_time(dir / "notes.png", now - std::chrono::hours(24 * 8));
    fs::last_write_time(dir / "image-3.txt", now - std::chrono::hours(24 * 8));

    agentdesk::ui::prune_pasted_images(dir, now, std::chrono::hours(24 * 7));

    EXPECT_FALSE(fs::exists(dir / "image-1.png"));
    EXPECT_TRUE(fs::exists(dir / "image-2.png"));  // recent
    EXPECT_TRUE(fs::exists(dir / "notes.png"));    // not ours
    EXPECT_TRUE(fs::exists(dir / "image-3.txt"));
    fs::remove_all(dir);
}

TEST(ClipboardPaste, PrunedFolderMayBeMissing) {
    agentdesk::ui::prune_pasted_images(std::filesystem::temp_directory_path() / "agentdesk_no_such_dir",
                                       std::filesystem::file_time_type::clock::now(), std::chrono::hours(1));
}

}  // namespace
