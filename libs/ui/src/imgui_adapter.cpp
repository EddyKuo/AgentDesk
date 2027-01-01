// The only file that uses imgui_internal.h; see imgui_adapter.hpp.
#include "agentdesk/ui/imgui_adapter.hpp"

#include <array>
#include <cmath>

#include <imgui_internal.h>

namespace agentdesk::ui::adapter {

namespace {

constexpr int kKeyboardKeys = ImGuiKey_GamepadStart - ImGuiKey_NamedKey_BEGIN;

// What the shell's key-down messages say about repeats (note_key_down). UI thread only.
struct SystemKeys {
    bool reported = false;                          // this shell calls note_key_down
    std::array<int, kKeyboardKeys> repeat_frame{};  // the frame that takes the key's last repeat
} g_system_keys;

// The key's state once everything in ImGui's queue is handled.
bool down_after_queue(const ImGuiContext& g, ImGuiKey key) {
    for (int i = g.InputEventsQueue.Size - 1; i >= 0; --i)
        if (const ImGuiInputEvent& e = g.InputEventsQueue[i];
            e.Type == ImGuiInputEventType_Key && e.Key.Key == key)
            return e.Key.Down;
    return ImGui::IsKeyDown(key);
}

}  // namespace

GridItem grid_item(const char* str_id, ImVec2 min, ImVec2 max, bool request_focus) {
    GridItem out;
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    const ImGuiID id = window->GetID(str_id);
    const ImRect bb(min, max);
    ImGui::ItemSize(bb);
    if (!ImGui::ItemAdd(bb, id, nullptr, ImGuiItemFlags_Inputable)) {
        return out;
    }
    out.visible = true;
    ImGuiContext& g = *ImGui::GetCurrentContext();
    out.hovered = ImGui::ItemHoverable(bb, id, ImGuiItemFlags_None);
    out.clicked = out.hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    if (out.clicked || request_focus) {
        ImGui::SetActiveID(id, window);
        ImGui::SetFocusID(id, window);
        ImGui::FocusWindow(window);
    } else if (g.ActiveId == id && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !out.hovered) {
        ImGui::ClearActiveID();  // click elsewhere: lose focus
    }
    out.active = g.ActiveId == id;
    if (out.active) {
        // Keep the item active across frames (InputText does the same) and keep Tab/arrows
        // from being consumed by keyboard navigation.
        g.ActiveIdNoClearOnFocusLoss = true;
        ImGui::KeepAliveID(id);
        ImGui::SetActiveIdUsingAllKeyboardKeys();
        // Active only to own the keyboard: other items stay hoverable, so the first click on a
        // button elsewhere works and right-click menus (tabs, spaces) open. A selection drag that
        // started in the grid keeps the mouse to itself.
        g.ActiveIdAllowOverlap = !(ImGui::IsMouseDown(ImGuiMouseButton_Left) &&
                                   bb.Contains(g.IO.MouseClickedPos[ImGuiMouseButton_Left]));
    }
    return out;
}

void set_ime_caret(ImVec2 caret_top_left, float line_height) {
    ImGuiContext& g = *ImGui::GetCurrentContext();
    g.PlatformImeData.WantVisible = true;  // Win32 backend only delivers IME text when visible
    g.PlatformImeData.WantTextInput = true;
    g.PlatformImeData.InputPos = caret_top_left;
    g.PlatformImeData.InputLineHeight = line_height;
    g.PlatformImeData.ViewportId = ImGui::GetWindowViewport()->ID;
}

void note_key_down(ImGuiKey key, bool repeat) {
    g_system_keys.reported = true;
    const ImGuiContext& g = *ImGui::GetCurrentContext();
    for (int i = 0; i < kKeyboardKeys; ++i) {
        const auto k = static_cast<ImGuiKey>(ImGuiKey_NamedKey_BEGIN + i);
        if (k >= ImGuiKey_LeftCtrl && k <= ImGuiKey_RightSuper)
            continue;  // modifiers stay held while other keys are pressed
        if (!down_after_queue(g, k))
            continue;
        if (k == key && repeat)
            g_system_keys.repeat_frame[static_cast<std::size_t>(i)] = g.FrameCount + 1;
        else
            ImGui::GetIO().AddKeyEvent(k, false);
    }
}

bool input_pending() {
    return ImGui::GetCurrentContext()->InputEventsQueue.Size > 0;
}

long long next_change_ms() {
    const ImGuiContext& g = *ImGui::GetCurrentContext();
    if (g.DimBgRatio > 0.0f && g.DimBgRatio < 1.0f)
        return 16;
    if (g.ActiveId != 0 && g.ActiveId == g.InputTextState.ID && g.IO.ConfigInputTextCursorBlink) {
        // ImGui's blink: shown for 0.8 s (longer right after a key), gone for 0.4 s.
        constexpr float kShown = 0.8f, kPeriod = 1.2f;
        const float at = g.InputTextState.CursorAnim;
        const float into = at > 0.0f ? std::fmod(at, kPeriod) : at;
        const float left = into <= kShown ? kShown - into : kPeriod - into;
        return static_cast<long long>(left * 1000.0f) + 10;
    }
    return 1000000;
}

bool key_pressed_owned(ImGuiKey key, const char* str_id) {
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    const ImGuiID id = window->GetID(str_id);
    if (!g_system_keys.reported)
        return ImGui::IsKeyPressed(key, ImGuiInputFlags_Repeat, id);
    if (ImGui::IsKeyPressed(key, ImGuiInputFlags_None, id))
        return true;
    const int i = key - ImGuiKey_NamedKey_BEGIN;
    return i >= 0 && i < kKeyboardKeys &&
           g_system_keys.repeat_frame[static_cast<std::size_t>(i)] == ImGui::GetFrameCount() &&
           ImGui::IsKeyDown(key) && ImGui::TestKeyOwner(key, id);
}

void release_keyboard() {
    ImGuiContext& g = *ImGui::GetCurrentContext();
    ImGuiWindow* here = ImGui::GetCurrentWindow();
    if (g.ActiveId != 0 && g.ActiveIdWindow != nullptr && here != nullptr &&
        g.ActiveIdWindow->RootWindow != here->RootWindow)
        ImGui::ClearActiveID();
}

void clear_keyboard() {
    if (ImGui::GetCurrentContext()->ActiveId != 0)
        ImGui::ClearActiveID();
}

bool topmost_modal(WindowBox& out) {
    ImGuiWindow* w = ImGui::GetTopMostAndVisiblePopupModal();
    if (w == nullptr || w->Hidden || w->SkipItems || w->DrawList == nullptr)
        return false;
    out.min = w->Pos;
    out.max = ImVec2(w->Pos.x + w->Size.x, w->Pos.y + w->Size.y);
    out.rounding = w->WindowRounding;
    out.draw_list = w->DrawList;
    return true;
}

bool pointer_elsewhere() {
    const ImGuiContext& g = *ImGui::GetCurrentContext();
    const ImGuiWindow* here = ImGui::GetCurrentWindowRead();
    return g.HoveredWindow != nullptr && here != nullptr && g.HoveredWindow->RootWindow != here->RootWindow;
}

void keep_window_on_top() {
    ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
}

bool close_popups_here() {
    ImGuiContext& g = *ImGui::GetCurrentContext();
    if (g.OpenPopupStack.Size <= g.BeginPopupStack.Size)
        return false;
    ImGui::ClosePopupToLevel(g.BeginPopupStack.Size, true);
    return true;
}

void disable_nav_windowing() {
    ImGuiContext& g = *ImGui::GetCurrentContext();
    g.ConfigNavWindowingKeyNext = 0;
    g.ConfigNavWindowingKeyPrev = 0;
}

void register_texture(ImTextureData* tex) {
    ImGui::RegisterUserTexture(tex);
}

void unregister_texture(ImTextureData* tex) {
    if (ImGui::GetCurrentContext() != nullptr)
        ImGui::UnregisterUserTexture(tex);
}

bool retire_texture(ImTextureData* tex) {
    if (tex->TexID == ImTextureID_Invalid) {  // destroyed, or never created
        unregister_texture(tex);
        return true;
    }
    tex->WantDestroyNextFrame = true;  // else ImGui takes "destroyed" for a lost device and creates it again
    tex->UnusedFrames = 1;             // renderers wait for this
    tex->SetStatus(ImTextureStatus_WantDestroy);
    return false;
}

}  // namespace agentdesk::ui::adapter
