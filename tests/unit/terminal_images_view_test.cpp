// Images in a terminal's window: decoding and scaling them, and where the view draws them.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <gtest/gtest.h>
#include <imgui.h>

#include "agentdesk/terminal/base64.hpp"
#include "agentdesk/ui/terminal_images.hpp"
#include "agentdesk/ui/terminal_view.hpp"

namespace ui = agentdesk::ui;
namespace terminal = agentdesk::terminal;
namespace host = agentdesk::host;
using namespace std::chrono_literals;

namespace {

terminal::TerminalImage raw(terminal::ImageFormat format, int width, int height, std::string data) {
    terminal::TerminalImage out;
    out.format = format;
    out.width = width;
    out.height = height;
    out.data = std::move(data);
    return out;
}

// 2 x 2: red, green / blue, half-transparent white.
terminal::TerminalImage small_png() {
    std::string file;
    EXPECT_TRUE(terminal::base64_append_decoded(
        file,
        "iVBORw0KGgoAAAANSUhEUgAAAAIAAAACCAYAAABytg0kAAAAE0lEQVR42mP4z8DwHwyBNAg0AABJSQl4"
        "nFEXkgAAAABJRU5ErkJggg=="));
    return raw(terminal::ImageFormat::kPng, 2, 2, file);
}

using Rgba = std::vector<unsigned char>;

}  // namespace

TEST(TerminalImages, ShrinksByWholeNumbersAndNeverBelowWhatIsDrawn) {
    EXPECT_EQ(ui::shrink_for(3.0), 1);
    EXPECT_EQ(ui::shrink_for(1.0), 1);
    EXPECT_EQ(ui::shrink_for(0.51), 1);
    EXPECT_EQ(ui::shrink_for(0.5), 2);
    EXPECT_EQ(ui::shrink_for(0.1), 10);
    EXPECT_EQ(ui::shrink_for(0.0), 1);
    EXPECT_EQ(ui::shrink_for(1e-12), terminal::kMaxImageSide);
    EXPECT_EQ(ui::shrink_for(std::nan("")), 1);
}

TEST(TerminalImages, DecodesEveryFormat) {
    const auto png = ui::decode_terminal_image(small_png(), 1);
    ASSERT_TRUE(png.has_value());
    EXPECT_EQ(png->rgba, (Rgba{255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 128}));
    const auto rgb = ui::decode_terminal_image(raw(terminal::ImageFormat::kRgb, 1, 2, "\x01\x02\x03\x04\x05\x06"), 1);
    ASSERT_TRUE(rgb.has_value());
    EXPECT_EQ(rgb->rgba, (Rgba{1, 2, 3, 255, 4, 5, 6, 255}));
    const auto rgba = ui::decode_terminal_image(
        raw(terminal::ImageFormat::kRgba, 2, 1, std::string("\xFF\x00\x00\xFF\x00\xFF\x00\x00", 8)), 1);
    ASSERT_TRUE(rgba.has_value());
    EXPECT_EQ(rgba->rgba, (Rgba{255, 0, 0, 255, 0, 0, 0, 0}));
}

TEST(TerminalImages, AveragesWithoutLettingTransparentPixelsDarken) {
    const auto half = ui::decode_terminal_image(
        raw(terminal::ImageFormat::kRgba, 2, 1, std::string("\xFF\x00\x00\xFF\x00\xFF\x00\x00", 8)), 2);
    ASSERT_TRUE(half.has_value());
    EXPECT_EQ(half->width, 1);
    EXPECT_EQ(half->rgba, (Rgba{255, 0, 0, 128}));
    // 5 x 3 in blocks of 2: the last column and row have fewer pixels, and their own average.
    std::string grey;
    for (int i = 0; i < 15; ++i)
        grey.append(3, static_cast<char>(i * 10));
    const auto blocks = ui::decode_terminal_image(raw(terminal::ImageFormat::kRgb, 5, 3, grey), 2);
    ASSERT_TRUE(blocks.has_value());
    EXPECT_EQ(blocks->width, 3);
    EXPECT_EQ(blocks->height, 2);
    EXPECT_EQ(blocks->shrunk, 2);
    const auto at = [&](int x, int y) { return blocks->rgba[static_cast<std::size_t>((y * 3 + x) * 4)]; };
    EXPECT_EQ(at(0, 0), 30);   // 0 10 50 60
    EXPECT_EQ(at(2, 0), 65);   // 40 90
    EXPECT_EQ(at(0, 1), 105);  // 100 110
    EXPECT_EQ(at(2, 1), 140);
}

TEST(TerminalImages, RefusesWhatIsNotTheImageItSays) {
    using F = terminal::ImageFormat;
    EXPECT_FALSE(ui::decode_terminal_image(raw(F::kRgb, 2, 2, "too short"), 1));
    EXPECT_FALSE(ui::decode_terminal_image(raw(F::kRgb, 0, 2, ""), 1));
    EXPECT_FALSE(ui::decode_terminal_image(raw(F::kRgba, 20000, 1, std::string(80000, 'x')), 1));
    EXPECT_FALSE(ui::decode_terminal_image(raw(F::kRgba, 10000, 10000, "x"), 1));
    auto png = small_png();
    png.width = 3;
    EXPECT_FALSE(ui::decode_terminal_image(png, 1)) << "another size than its header's";
    png = small_png();
    png.data.resize(40);
    EXPECT_FALSE(ui::decode_terminal_image(png, 1)) << "cut short";
    // Larger than a texture may be: scaled down however large it is drawn.
    const auto wide = ui::decode_terminal_image(raw(F::kRgba, 9000, 1, std::string(36000, 'x')), 1);
    ASSERT_TRUE(wide.has_value());
    EXPECT_EQ(wide->width, 4500);
}

namespace {

// A terminal whose engine the test feeds, and that hands out its images at once.
class LiveScreen : public ui::TerminalSource {
public:
    LiveScreen() : engine_(options()) {}
    static terminal::VtEngineOptions options() {
        terminal::VtEngineOptions o;
        o.rows = 6;
        o.cols = 30;
        return o;
    }
    void feed(std::string_view bytes) { engine_.feed(bytes); }
    [[nodiscard]] std::shared_ptr<const terminal::ScreenSnapshot> snapshot() const override {
        return std::make_shared<const terminal::ScreenSnapshot>(engine_.snapshot());
    }
    void send(host::InputEvent /*input*/) override {}
    void resize(int /*rows*/, int /*cols*/, int cell_width, int cell_height) override {
        engine_.resize(6, 30, cell_width, cell_height);
        ++resizes;
    }
    [[nodiscard]] bool can_input() const override { return true; }
    [[nodiscard]] std::shared_ptr<const std::vector<ui::HistoryLineText>> history() const override {
        return history_;
    }
    void fetch_history() {
        auto out = std::make_shared<std::vector<ui::HistoryLineText>>();
        for (const auto& l : engine_.history())
            out->push_back({l.line_id, "line", false});
        history_ = std::move(out);
    }
    void request_image(std::uint64_t key,
                       std::function<void(std::shared_ptr<const terminal::TerminalImage>)> done) override {
        ++requests;
        done(broken ? nullptr : engine_.image(key));
    }
    int resizes = 0;
    int requests = 0;
    bool broken = false;

private:
    terminal::VtEngine engine_;
    std::shared_ptr<const std::vector<ui::HistoryLineText>> history_;
};

class TerminalImagesView : public testing::Test {
protected:
    void SetUp() override {
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = ImVec2(800, 600);
        io.DeltaTime = 1.0f / 60.0f;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        fonts_.mono = io.Fonts->AddFontDefault();
        images_ = std::make_unique<ui::TerminalImages>([this] { ++woken_; });
        view_.images = images_.get();
        frame();
        // The view tells the terminal its cells' size once that has settled.
        ASSERT_TRUE(frames_until([&] { return source_.resizes > 0; }));
    }
    void TearDown() override {
        images_.reset();
        ImGui::DestroyContext();
    }
    void frame() {
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImVec2(800, 600));
        ImGui::Begin("t", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);
        origin_ = ImGui::GetCursorScreenPos();
        const auto cell = ui::cell_size(fonts_, 1.0f, 1.0f);
        cell_ = ImVec2(cell.w, cell.h);
        view_.draw("##term", source_, fonts_, false);
        ImGui::End();
        images_->end_frame();
        ImGui::Render();
        textures_ = 0;
        for (ImTextureData* tex : *ImGui::GetDrawData()->Textures) {
            if (tex->Status == ImTextureStatus_WantCreate)
                tex->SetTexID(static_cast<ImTextureID>(tex->Width * 100000 + tex->Height));
            if (tex->Status == ImTextureStatus_WantDestroy) {
                tex->SetTexID(ImTextureID_Invalid);
                tex->SetStatus(ImTextureStatus_Destroyed);
            } else if (tex->Status != ImTextureStatus_Destroyed) {
                tex->SetStatus(ImTextureStatus_OK);
                ++textures_;
            }
        }
    }
    template <typename Pred>
    bool frames_until(Pred p) {
        const auto end = std::chrono::steady_clock::now() + 5s;
        while (std::chrono::steady_clock::now() < end) {
            frame();
            if (p())
                return true;
            std::this_thread::sleep_for(5ms);
        }
        return false;
    }
    // What is drawn with a texture of `width` x `height`: its corners and clip in cells.
    struct Drawn {
        ImVec2 min, max, clip_min, clip_max, uv_min, uv_max;
    };
    [[nodiscard]] std::vector<Drawn> drawn(int width, int height) const {
        std::vector<Drawn> out;
        const auto cells = [&](float x, float y) {
            return ImVec2((x - origin_.x) / cell_.x, (y - origin_.y) / cell_.y);
        };
        for (const ImDrawList* dl : ImGui::GetDrawData()->CmdLists)
            for (const ImDrawCmd& cmd : dl->CmdBuffer) {
                if (cmd.ElemCount == 0 || cmd.GetTexID() != static_cast<ImTextureID>(width * 100000 + height))
                    continue;
                for (unsigned i = 0; i < cmd.ElemCount; i += 6) {
                    const auto vtx = [&](unsigned k) {
                        return dl->VtxBuffer[static_cast<int>(dl->IdxBuffer[static_cast<int>(cmd.IdxOffset + k)] +
                                                              cmd.VtxOffset)];
                    };
                    const ImDrawVert a = vtx(i), b = vtx(i + 2);
                    out.push_back({cells(a.pos.x, a.pos.y), cells(b.pos.x, b.pos.y),
                                   cells(cmd.ClipRect.x, cmd.ClipRect.y), cells(cmd.ClipRect.z, cmd.ClipRect.w), a.uv,
                                   b.uv});
                }
            }
        return out;
    }
    // An image of `cols` x `rows` cells exactly, `keys` more of its command.
    std::string show(int cols, int rows, const std::string& keys = "C=1") {
        const int w = cols * static_cast<int>(cell_.x), h = rows * static_cast<int>(cell_.y);
        width_ = w;
        height_ = h;
        return "\x1b_Ga=T,f=24,s=" + std::to_string(w) + ",v=" + std::to_string(h) + "," + keys + ";" +
               terminal::base64_encode(std::string(static_cast<std::size_t>(w * h * 3), 'x')) + "\x1b\\";
    }
    static void near(const ImVec2& v, float x, float y) {
        EXPECT_NEAR(v.x, x, 0.02f);
        EXPECT_NEAR(v.y, y, 0.02f);
    }

    LiveScreen source_;
    ui::TerminalView view_;
    ui::FontSet fonts_;
    std::unique_ptr<ui::TerminalImages> images_;
    std::atomic<int> woken_{0};
    ImVec2 origin_;
    ImVec2 cell_;
    int textures_ = 0;
    int width_ = 0;
    int height_ = 0;
};

}  // namespace

TEST_F(TerminalImagesView, IsDrawnOverItsCells) {
    source_.feed("\x1b[2;4H" + show(5, 3));
    frame();
    EXPECT_TRUE(drawn(width_, height_).empty()) << "not here yet, and the frame did not wait";
    ASSERT_TRUE(frames_until([&] { return !drawn(width_, height_).empty(); }));
    EXPECT_GE(woken_, 1);
    const auto d = drawn(width_, height_);
    ASSERT_EQ(d.size(), 1u);
    near(d[0].min, 3, 1);
    near(d[0].max, 8, 4);
    near(d[0].uv_min, 0, 0);
    near(d[0].uv_max, 1, 1);
    for (int i = 0; i < 5; ++i)
        frame();
    EXPECT_EQ(source_.requests, 1) << "fetched once";
}

TEST_F(TerminalImagesView, OnlyItsPartOfTheImageAndOnlyInItsCells) {
    // The right half of the image, 3 pixels into its cell.
    source_.feed("\x1b[1;1H" + show(6, 2, "C=1,x=" + std::to_string(3 * static_cast<int>(cell_.x)) + ",X=3"));
    ASSERT_TRUE(frames_until([&] { return !drawn(width_, height_).empty(); }));
    const auto d = drawn(width_, height_);
    ASSERT_EQ(d.size(), 1u);
    near(d[0].min, 3 / cell_.x, 0);
    near(d[0].uv_min, 0.5f, 0);
    near(d[0].uv_max, 1, 1);
    near(d[0].clip_max, 4, 2);
}

// Below the text's background, between it and the text, and above the text.
TEST_F(TerminalImagesView, LayersGoAroundTheText) {
    const auto order = [&](const std::string& z) {
        source_.feed("\x1b[2J\x1b[1;1H" + show(3, 1, "i=1,C=1,z=" + z) + "\x1b[48;2;1;2;3mabc\x1b[m");
        EXPECT_TRUE(frames_until([&] { return !drawn(width_, height_).empty(); }));
        // The first place each is drawn, counted over the window's vertices.
        int background = -1, image = -1, text = -1, at = 0;
        for (const ImDrawList* dl : ImGui::GetDrawData()->CmdLists)
            for (const ImDrawCmd& cmd : dl->CmdBuffer)
                for (unsigned i = 0; i < cmd.ElemCount; i += 6, ++at) {
                    const auto& v = dl->VtxBuffer[static_cast<int>(
                        dl->IdxBuffer[static_cast<int>(cmd.IdxOffset + i)] + cmd.VtxOffset)];
                    const auto& w = dl->VtxBuffer[static_cast<int>(
                        dl->IdxBuffer[static_cast<int>(cmd.IdxOffset + i + 2)] + cmd.VtxOffset)];
                    if (cmd.GetTexID() == static_cast<ImTextureID>(width_ * 100000 + height_))
                        image = image < 0 ? at : image;
                    else if (v.col == IM_COL32(1, 2, 3, 255))
                        background = background < 0 ? at : background;
                    else if (background >= 0 && v.uv.x != w.uv.x && v.uv.y != w.uv.y)
                        text = text < 0 ? at : text;
                }
        EXPECT_GE(background, 0);
        EXPECT_GT(text, background);
        return image < background ? "under the background" : image < text ? "under the text" : "over the text";
    };
    EXPECT_STREQ(order("-2000000000"), "under the background");
    EXPECT_STREQ(order("-1"), "under the text");
    EXPECT_STREQ(order("0"), "over the text");
}

TEST_F(TerminalImagesView, ALargeImageDrawnSmallIsScaledDownAndFetchedAgainWhenLarger) {
    source_.feed("\x1b[1;1H" + show(12, 4, "C=1,i=1,p=1,c=3,r=1"));
    ASSERT_TRUE(frames_until([&] { return !drawn(width_ / 4, height_ / 4).empty(); }));
    near(drawn(width_ / 4, height_ / 4)[0].max, 3, 1);
    source_.feed("\x1b_Ga=p,i=1,p=1,c=12,r=4,C=1\x1b\\");
    frame();
    EXPECT_FALSE(drawn(width_ / 4, height_ / 4).empty()) << "the small one until the large one is here";
    ASSERT_TRUE(frames_until([&] { return !drawn(width_, height_).empty(); }));
    near(drawn(width_, height_)[0].max, 12, 4);
    EXPECT_EQ(source_.requests, 2);
    frame();
    frame();
    EXPECT_EQ(textures_, 2) << "the font's and the image's: the small one is gone";
}

TEST_F(TerminalImagesView, ItsTextureIsLetGoOnceItIsNoLongerShown) {
    source_.feed(show(2, 1));
    ASSERT_TRUE(frames_until([&] { return !drawn(width_, height_).empty(); }));
    EXPECT_EQ(textures_, 2);
    source_.feed("\x1b[2J");
    ImGui::GetIO().DeltaTime = 11.0f;
    frame();
    ImGui::GetIO().DeltaTime = 1.0f / 60.0f;
    for (int i = 0; i < 3; ++i)
        frame();
    EXPECT_EQ(textures_, 1);
}

TEST_F(TerminalImagesView, OneThatCannotBeHadIsAskedForAgainLater) {
    source_.broken = true;
    source_.feed(show(2, 1));
    ASSERT_TRUE(frames_until([&] { return woken_ > 0; }));
    for (int i = 0; i < 10; ++i)
        frame();
    EXPECT_EQ(source_.requests, 1) << "not once a frame";
    source_.broken = false;
    ImGui::GetIO().DeltaTime = 2.5f;
    frame();
    ImGui::GetIO().DeltaTime = 1.0f / 60.0f;
    EXPECT_TRUE(frames_until([&] { return !drawn(width_, height_).empty(); }));
}

TEST_F(TerminalImagesView, InTheHistoryItStaysBesideItsLines) {
    source_.feed(show(2, 1) + "\x1b[6;1H\n\n\n");
    source_.fetch_history();
    frame();
    EXPECT_EQ(source_.requests, 0) << "above the window";
    ImGui::GetIO().AddMousePosEvent(origin_.x + 20, origin_.y + 20);
    frame();
    ImGui::GetIO().AddMouseWheelEvent(0, 1);
    ASSERT_TRUE(frames_until([&] { return view_.scroll_offset() > 0; }));
    ASSERT_TRUE(frames_until([&] { return !drawn(width_, height_).empty(); }));
    ASSERT_EQ(view_.scroll_offset(), 3);
    near(drawn(width_, height_)[0].min, 0, 0);
    // Two more lines, which the view has not fetched yet: its first line is still the image's.
    source_.feed("\n\n");
    frame();
    near(drawn(width_, height_)[0].min, 0, 0);
}
