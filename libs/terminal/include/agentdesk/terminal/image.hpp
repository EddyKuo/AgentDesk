#pragma once

// Images a program shows in its terminal (kitty graphics protocol): the data it sent, and where each
// one is on the grid.

#include <cstddef>
#include <cstdint>
#include <string>

namespace agentdesk::terminal {

// A cell with this character is one slot of an image (the protocol's Unicode placeholder), not text.
inline constexpr char32_t kImagePlaceholder = 0x10EEEE;

// Limits on what a program may send. Enough for a photo or a full-screen screenshot.
inline constexpr std::size_t kMaxImageBytes = 32u * 1024u * 1024u;   // one image, as sent
inline constexpr std::size_t kMaxImagesBytes = 64u * 1024u * 1024u;  // all of one terminal's
inline constexpr int kMaxImageSide = 10'000;                         // pixels
inline constexpr std::int64_t kMaxImagePixels = 40'000'000;

enum class ImageFormat : std::uint8_t { kRgb, kRgba, kPng };

// An image as the program sent it. PNG data stays encoded: whoever draws it decodes it, so a file
// made to crash a decoder never meets one in the process that keeps the terminals.
struct TerminalImage {
    std::uint64_t key = 0;  // its own in this terminal for good; new data gets a new key
    ImageFormat format = ImageFormat::kPng;
    int width = 0;  // pixels
    int height = 0;
    std::string data;
};

// Where (part of) an image shows. Pixels are those of ScreenSnapshot::cell_width x cell_height cells;
// a window whose cells have another size scales them.
struct ImagePlacement {
    std::uint64_t image = 0;  // TerminalImage::key
    // The cells it may paint. `row` counts from the screen's top; negative rows are in the history.
    int row = 0;
    int col = 0;
    int rows = 0;
    int cols = 0;
    // The drawn image, from the top left of those cells. It can start before them or end after them:
    // only what is inside shows.
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    // The part of the image that is drawn, in its own pixels.
    int src_x = 0;
    int src_y = 0;
    int src_width = 0;
    int src_height = 0;
    int z = 0;  // below 0: under the text
    friend bool operator==(const ImagePlacement&, const ImagePlacement&) = default;
};

// A file a program asks to show instead of sending its data (transmission medium f or t).
struct ImageFileRequest {
    std::string path;          // UTF-8, as the program wrote it
    std::uint64_t offset = 0;  // first byte
    std::uint64_t size = 0;    // bytes, 0: to the end
    bool temporary = false;    // made for this: to be deleted once read
    std::size_t max_bytes = kMaxImageBytes;
};

}  // namespace agentdesk::terminal
