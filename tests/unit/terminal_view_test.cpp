// TerminalView drawn without a window: what a mouse drag paints, and which keys reach the program.
#include "agentdesk/ui/terminal_view.hpp"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include <gtest/gtest.h>
#include <imgui.h>

#include "agentdesk/ui/imgui_adapter.hpp"

using namespace agentdesk;

namespace {

constexpr ImU32 kSelection = IM_COL32(1, 2, 3, 77);  // a colour nothing else is drawn in

class FixedScreen : public ui::TerminalSource {
public:
    explicit FixedScreen(const char* bytes) {
        terminal::VtEngineOptions o;
        o.rows = 4;
        o.cols = 20;
        terminal::VtEngine e(o);
        e.feed(bytes);
        snap_ = std::make_shared<const terminal::ScreenSnapshot>(e.snapshot());
    }
    [[nodiscard]] std::shared_ptr<const terminal::ScreenSnapshot> snapshot() const override { return snap_; }
    void send(host::InputEvent input) override { sent.push_back(std::move(input)); }
    void resize(int /*rows*/, int /*cols*/, int /*cell_width*/, int /*cell_height*/) override {}
    [[nodiscard]] bool can_input() const override { return true; }

    std::vector<host::InputEvent> sent;

private:
    std::shared_ptr<const terminal::ScreenSnapshot> snap_;
};

class TerminalViewDrag : public testing::Test {
protected:
    void SetUp() override {
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = ImVec2(800, 400);
        io.DeltaTime = 1.0f / 60.0f;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        fonts_.mono = io.Fonts->AddFontDefault();
        view_.theme.selection = kSelection;
        view_.copy_on_select = false;
        frame();
        frame();
    }
    void TearDown() override { ImGui::DestroyContext(); }

    void frame() {
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(window_);
        ImGui::Begin("t", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);
        origin_ = ImGui::GetCursorScreenPos();
        ImGui::PushFont(fonts_.mono, fonts_.mono_size);
        cell_w_ =
            std::max(1.0f, std::round(ImGui::GetFontBaked()->GetCharAdvance(static_cast<ImWchar>('M'))));
        ImGui::PopFont();
        view_.draw("##term", source_, fonts_, false);
        ImGui::End();
        ImGui::Render();
        for (ImTextureData* tex : *ImGui::GetDrawData()->Textures) {
            if (tex->Status == ImTextureStatus_WantCreate)
                tex->SetTexID(static_cast<ImTextureID>(1));
            if (tex->Status != ImTextureStatus_Destroyed)
                tex->SetStatus(tex->Status == ImTextureStatus_WantDestroy ? ImTextureStatus_Destroyed
                                                                          : ImTextureStatus_OK);
        }
    }
    void move_to(float col) {
        ImGui::GetIO().AddMousePosEvent(origin_.x + col * cell_w_, origin_.y + 4);
        frame();
    }
    // Drags from inside one cell of the first row to inside another; the mouse stays pressed.
    void drag(int from, int to) {
        move_to(static_cast<float>(from) + 0.5f);
        ImGui::GetIO().AddMouseButtonEvent(0, true);
        frame();
        move_to(static_cast<float>(to) + 0.5f);
        frame();
    }
    void release() {
        ImGui::GetIO().AddMouseButtonEvent(0, false);
        frame();
        for (int i = 0; i < 60; ++i)  // later than a double click
            frame();
    }
    // The painted selection as [first, end) columns; {-1, -1} when there is none.
    [[nodiscard]] std::pair<int, int> painted() const {
        float x0 = FLT_MAX;
        float x1 = -FLT_MAX;
        for (const ImDrawList* dl : ImGui::GetDrawData()->CmdLists)
            for (const ImDrawVert& v : dl->VtxBuffer)
                if (v.col == kSelection) {
                    x0 = std::min(x0, v.pos.x);
                    x1 = std::max(x1, v.pos.x);
                }
        if (x1 < x0)
            return {-1, -1};
        return {static_cast<int>(std::lround((x0 - origin_.x) / cell_w_)),
                static_cast<int>(std::lround((x1 - origin_.x) / cell_w_))};
    }

    ImVec2 window_{800, 400};
    // columns: a=0, two wide characters=1..2 and 3..4, b=5
    FixedScreen source_{
        "a\xE4\xB8\xAD\xE6\x96\x87"
        "b"};
    ui::TerminalView view_;
    ui::FontSet fonts_;
    ImVec2 origin_;
    float cell_w_ = 1;
};

// The keyboard as the Windows shell feeds it: each key-down message is noted, then ImGui's backend
// queues the key and, for a printable one, its character.
class TerminalViewKeys : public TerminalViewDrag {
protected:
    void SetUp() override {
        TerminalViewDrag::SetUp();
        drag(0, 0);  // a click: the terminal takes the keyboard
        release();
        source_.sent.clear();
    }
    static void message_down(ImGuiKey key, bool repeat, unsigned int character) {
        ui::adapter::note_key_down(key, repeat);
        if (key != ImGuiKey_None)
            ImGui::GetIO().AddKeyEvent(key, true);
        if (character != 0)
            ImGui::GetIO().AddInputCharacter(character);
    }
    static void message_up(ImGuiKey key) { ImGui::GetIO().AddKeyEvent(key, false); }
    void frames(int n) {
        for (int i = 0; i < n; ++i)
            frame();
    }
    // The loop draws nothing while idle: the next frame covers all of that time.
    void frame_after_idle(float seconds) {
        ImGui::GetIO().DeltaTime = seconds;
        frame();
        ImGui::GetIO().DeltaTime = 1.0f / 60.0f;
    }
    // Enter goes down and its key-up never arrives.
    void press_enter_and_lose_the_key_up() {
        message_down(ImGuiKey_Enter, false, '\r');
        frames(3);
        ASSERT_EQ(sent(), "<enter>");
    }
    [[nodiscard]] std::string sent() const {
        std::string out;
        for (const auto& input : source_.sent) {
            if (const auto* key = std::get_if<host::KeyInput>(&input))
                out += key->key == terminal::Key::kEnter ? "<enter>" : "<key>";
            else if (const auto* text = std::get_if<host::TextInput>(&input))
                for (const char32_t c : text->text)
                    out += c < 0x80 ? static_cast<char>(c) : '?';
        }
        return out;
    }
};

}  // namespace

TEST_F(TerminalViewDrag, WideCharactersArePaintedWholeWhicheverHalfTheDragEndsOn) {
    drag(2, 3);  // right half of the first to left half of the second
    EXPECT_EQ(painted(), (std::pair{1, 5}));
    release();
    drag(3, 2);  // the same, to the left
    EXPECT_EQ(painted(), (std::pair{1, 5}));
    release();
    drag(0, 1);
    EXPECT_EQ(painted(), (std::pair{0, 3}));
    release();
    drag(4, 5);
    EXPECT_EQ(painted(), (std::pair{3, 6}));
}

TEST_F(TerminalViewDrag, NarrowCharactersArePaintedCellByCell) {
    drag(5, 6);
    EXPECT_EQ(painted(), (std::pair{5, 7}));
}

TEST_F(TerminalViewDrag, ShiftClickMovesTheSelectionsEnd) {
    auto shift = [](bool down) { ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, down); };
    auto press_at = [&](int col) {
        move_to(static_cast<float>(col) + 0.5f);
        ImGui::GetIO().AddMouseButtonEvent(0, true);
        frame();
    };
    drag(5, 6);
    release();
    shift(true);
    press_at(8);
    EXPECT_EQ(painted(), (std::pair{5, 9}));
    release();
    press_at(0);  // before the start: the selection turns around it
    EXPECT_EQ(painted(), (std::pair{0, 6}));
    ImGui::GetIO().AddMouseButtonEvent(0, false);
    frame();
    shift(false);
    press_at(0);  // at once: not a double click, which would select the word
    EXPECT_EQ(painted(), (std::pair{-1, -1}));
}

TEST_F(TerminalViewKeys, AStuckEnterIsNotSentWithTheNextCharacter) {
    press_enter_and_lose_the_key_up();
    message_down(ImGuiKey_X, false, 'x');
    frame_after_idle(2.0f);
    frames(3);
    EXPECT_EQ(sent(), "<enter>x");
    EXPECT_FALSE(ImGui::IsKeyDown(ImGuiKey_Enter));  // dialogs' text fields see it released too
}

TEST_F(TerminalViewKeys, AStuckEnterIsNotSentWithInputMethodText) {
    press_enter_and_lose_the_key_up();
    message_down(ImGuiKey_None, false, 0);  // VK_PROCESSKEY: the input method took the key
    frame_after_idle(2.0f);
    ImGui::GetIO().AddInputCharacter(0x4E2D);  // the committed character
    frames(3);
    EXPECT_EQ(sent(), "<enter>?");
}

TEST_F(TerminalViewKeys, AStuckEnterIsNotRepeatedByRedraws) {
    press_enter_and_lose_the_key_up();
    for (int i = 0; i < 5; ++i)
        frame_after_idle(0.5f);  // the program's output wakes the window
    EXPECT_EQ(sent(), "<enter>");
}

TEST_F(TerminalViewKeys, EnterWorksAgainAfterItsKeyUpWasLost) {
    press_enter_and_lose_the_key_up();
    message_down(ImGuiKey_Enter, false, '\r');
    frame_after_idle(2.0f);
    frames(3);
    EXPECT_EQ(sent(), "<enter><enter>");
}

TEST_F(TerminalViewKeys, AHeldKeyRepeatsWhenTheSystemSaysSo) {
    message_down(ImGuiKey_Enter, false, '\r');
    frames(3);
    for (int i = 0; i < 3; ++i) {
        message_down(ImGuiKey_Enter, true, '\r');
        frames(2);
    }
    message_up(ImGuiKey_Enter);
    frames(3);
    EXPECT_EQ(sent(), "<enter><enter><enter><enter>");
}

TEST_F(TerminalViewKeys, FastTypingKeepsEveryKeyInOrder) {
    // Keys overlap (the next goes down before the last is up) and arrive in one go.
    message_down(ImGuiKey_A, false, 'a');
    message_down(ImGuiKey_B, false, 'b');
    message_up(ImGuiKey_A);
    message_up(ImGuiKey_B);
    message_down(ImGuiKey_Enter, false, '\r');
    message_up(ImGuiKey_Enter);
    message_down(ImGuiKey_C, false, 'c');
    message_up(ImGuiKey_C);
    int n = 0;
    while (ui::adapter::input_pending() && n < 50) {
        frame();
        ++n;
    }
    EXPECT_LT(n, 50);
    EXPECT_EQ(sent(), "ab<enter>c");
}

TEST_F(TerminalViewKeys, HeldModifiersSurviveOtherKeyPresses) {
    message_down(ImGuiKey_LeftShift, false, 0);
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, true);
    message_down(ImGuiKey_X, false, 'X');
    frames(3);
    EXPECT_TRUE(ImGui::IsKeyDown(ImGuiKey_LeftShift));
    EXPECT_TRUE(ImGui::GetIO().KeyShift);
    EXPECT_EQ(sent(), "X");
}

// Waiting to send a new size sets a deadline. Left behind by another tab, it would stay in the past
// and keep the window drawing for good.
TEST_F(TerminalViewDrag, OnlyADrawnTerminalHasADeadline) {
    // A size seen for the first time always waits, however slow the frames before it were.
    window_.x = 600;
    frame();
    EXPECT_TRUE(view_.next_deadline().has_value());
    ImGui::NewFrame();
    ImGui::Render();
    EXPECT_FALSE(view_.next_deadline().has_value());
    window_.x = 400;
    frame();
    EXPECT_TRUE(view_.next_deadline().has_value());
}

// What Dear ImGui animates by itself has to ask for its frames too.
TEST_F(TerminalViewDrag, ATextCursorBlinksAndADialogFadesWithoutInput) {
    constexpr long long kNothing = 100000;
    EXPECT_GT(ui::adapter::next_change_ms(), kNothing);
    char text[16] = "";
    auto with_box = [&](bool focus) {
        ImGui::NewFrame();
        ImGui::Begin("box");
        if (focus)
            ImGui::SetKeyboardFocusHere();
        ImGui::InputText("##text", text, sizeof text);
        ImGui::End();
        ImGui::Render();
    };
    for (int i = 0; i < 4; ++i)
        with_box(i == 0);
    long long longest = 0;
    for (int i = 0; i < 200; ++i) {  // more than two blinks
        const long long ms = ui::adapter::next_change_ms();
        EXPECT_GT(ms, 0);
        longest = std::max(longest, ms);
        with_box(false);
    }
    EXPECT_LE(longest, 1150);  // right after a key the cursor stays 0.3 s longer
    frame();                   // the box is gone
    EXPECT_GT(ui::adapter::next_change_ms(), kNothing);

    auto with_dialog = [&] {
        ImGui::NewFrame();
        if (!ImGui::IsPopupOpen("dialog"))
            ImGui::OpenPopup("dialog");
        if (ImGui::BeginPopupModal("dialog")) {
            ImGui::TextUnformatted("?");
            ImGui::EndPopup();
        }
        ImGui::Render();
    };
    for (int i = 0; i < 4; ++i)
        with_dialog();
    EXPECT_LE(ui::adapter::next_change_ms(), 20);  // its backdrop is still darkening
    for (int i = 0; i < 60; ++i)
        with_dialog();
    EXPECT_GT(ui::adapter::next_change_ms(), kNothing);
}
