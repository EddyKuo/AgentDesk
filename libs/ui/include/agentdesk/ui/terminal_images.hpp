#pragma once
// The images programs show in their terminals, as ImGui textures. An image is fetched from agent-host
// when it is first drawn, decoded and scaled down on a thread of its own, and let go a while after it
// was last drawn.
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <imgui.h>

#include "agentdesk/terminal/image.hpp"
#include "agentdesk/ui/terminal_source.hpp"

namespace agentdesk::ui {

// Straight RGBA, one pixel for each `shrunk` x `shrunk` of the image's (fewer at its right and bottom
// edges).
struct DecodedImage {
    int width = 0;
    int height = 0;
    int shrunk = 1;
    std::vector<unsigned char> rgba;
};

// How many pixels of an image, across and down, one texture pixel may stand for when each pixel of the
// image is drawn `scale` screen pixels large: linear filtering then never skips any.
int shrink_for(double scale);

// nullopt when the data is not an image of the size it says, or larger than a terminal takes.
std::optional<DecodedImage> decode_terminal_image(const terminal::TerminalImage& image, int shrink);

// UI thread only. Must outlive the ImGui context's last frame.
class TerminalImages {
public:
    struct Picture {
        ImTextureRef tex;
        float width = 0.0f;  // the image's pixels that the whole texture spans
        float height = 0.0f;
        [[nodiscard]] bool ok() const { return width > 0.0f; }
    };

    // `wake` is called from other threads when a picture is ready to be drawn.
    explicit TerminalImages(std::function<void()> wake);
    ~TerminalImages();
    TerminalImages(const TerminalImages&) = delete;
    TerminalImages& operator=(const TerminalImages&) = delete;

    // An image of `source`'s screen, drawn `scale` screen pixels per pixel; !ok() until it is here.
    Picture get(TerminalSource& source, std::uint64_t key, double scale);
    // Once per frame, after everything is drawn.
    void end_frame();

private:
    struct Shared;  // with the decoding thread
    struct Slot;    // a picture on its way
    struct Entry {
        std::shared_ptr<Slot> coming;
        std::unique_ptr<ImTextureData> texture;
        int shrunk = 1;
        double used_at = 0.0;
        double retry_at = 0.0;
    };
    void retire(std::unique_ptr<ImTextureData> texture);

    std::shared_ptr<Shared> shared_;
    std::thread decoder_;
    std::map<std::pair<std::string, std::uint64_t>, Entry> entries_;
    std::vector<std::unique_ptr<ImTextureData>> retired_;  // until the renderer has let go of them
};

}  // namespace agentdesk::ui
