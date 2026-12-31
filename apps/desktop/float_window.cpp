// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "float_window.hpp"

#include "agentdesk/ui/imgui_adapter.hpp"

namespace agentdesk::desktop::detail {

namespace fw = ui::float_window;

namespace {
std::filesystem::path places_path() {
    return data_dir() / L"windows.json";
}

std::string read_places() {
    std::ifstream in(places_path(), std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

void remember_place(App::State& s, const std::string& key, fw::Point at) {
    s.floats.places[key] = at;
    const auto path = places_path();
    const auto tmp = std::filesystem::path(path).concat(L".tmp");
    const std::string text = fw::with_place(read_places(), key, at);
    std::ofstream(tmp, std::ios::binary | std::ios::trunc) << text;
    std::error_code ec;
    if (!replace_file(tmp, path, &ec))
        std::filesystem::remove(tmp, ec);  // only the place is lost: the window opens centred
}

// The pointer relative to the work area, at 100 % DPI like every place.
fw::Point pointer(const App::State& s) {
    const ImVec2 origin = ImGui::GetMainViewport()->WorkPos;
    const ImVec2 at = ImGui::GetIO().MousePos;
    return {(at.x - origin.x) / s.dpi, (at.y - origin.y) / s.dpi};
}

// Follows the drag in progress; a release leaves the window where it is.
std::optional<fw::Point> follow_drag(App::State& s, const FloatSpec& spec) {
    auto& f = s.floats;
    if (f.drag.key() != spec.key)
        return std::nullopt;
    if (ImGui::IsMouseDown(ImGuiMouseButton_Left))
        return f.drag.move(pointer(s));
    const auto dropped = f.drag.release();
    if (dropped && spec.remembered)
        remember_place(s, spec.key, *dropped);
    else if (dropped)
        f.places[spec.key] = *dropped;
    return dropped;
}
}  // namespace

void raise_float(App::State& s, const char* key) {
    s.floats.raise = key;
    s.floats.jump = false;
    s.peek.clear();  // a dialog, which would open again over the window
}

bool float_focused(const App::State& s) {
    const int now = ImGui::GetFrameCount();
    return std::ranges::any_of(s.floats.shown,
                               [&](const auto& w) { return w.second.focused && w.second.frame >= now - 1; });
}

void settle_keyboard(App::State& s) {
    auto& f = s.floats;
    f.close_asked = f.close_asked && float_focused(s);
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows))
        f.held.hold("");
    if (std::exchange(f.jump, false))
        f.raise.clear();
    else if (float_focused(s) || !f.raise.empty())
        for (auto& [id, view] : s.views)
            view.focus_next = false;
    f.due = f.raise;
}

void keyboard_after_click(App::State& s) {
    const bool menu = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
    bool down = false, clicked = false;
    for (int b = ImGuiMouseButton_Left; b <= ImGuiMouseButton_Middle; ++b) {
        down = down || ImGui::IsMouseDown(b);
        clicked = clicked || ImGui::IsMouseClicked(b);
    }
    // A text field and a terminal are active items; the file preview and the Inbox's queue only
    // listen; every other window (Settings, the find bar) has the focus itself.
    const bool taken = ImGui::IsAnyItemActive() || !s.floats.raise.empty() ||
                       !ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) ||
                       s.floats.preview_keys == ImGui::GetFrameCount() ||
                       (s.layout().style == "inbox" && s.inbox.queue_focus);
    if (!s.floats.handback.step(clicked || menu, down || menu, taken))
        return;
    // One that isn't on screen would keep the request and take the keyboard whenever it shows up.
    if (const std::string id = s.ws.focused_session(); s.visible_sessions.contains(id))
        s.focus_view(id);
}

void floats_drawn(App::State& s) {
    if (!s.floats.due.empty() && s.floats.raise == s.floats.due)
        s.floats.raise.clear();  // it closed before it could come up
}

void return_keyboard(App::State& s) {
    const std::string to = s.floats.held.latest();
    const auto it = s.floats.shown.find(to);
    if (it != s.floats.shown.end() && it->second.frame >= ImGui::GetFrameCount() - 1)
        s.floats.raise = to;
    else if (s.layout().style != "inbox" || !s.inbox.queue_focus)  // the Inbox's queue keeps its keys
        s.focus_view(s.ws.focused_session());
}

void begin_float(App::State& s, const FloatSpec& spec) {
    auto& f = s.floats;
    if (!std::exchange(f.places_read, true))
        for (const auto& [key, at] : fw::parse_places(read_places()))
            f.places.emplace(key, at);
    const auto dragged = follow_drag(s, spec);
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    auto& seen = f.shown[spec.key];
    const float h = spec.size.y > 0 ? spec.size.y : seen.height;
    const auto place = f.places.find(spec.key);
    const fw::Point at =
        fw::shown_at(dragged ? dragged : place != f.places.end() ? std::optional(place->second) : std::nullopt,
                     {spec.size.x / s.dpi, h / s.dpi}, {vp->WorkSize.x / s.dpi, vp->WorkSize.y / s.dpi});
    ImGui::SetNextWindowPos(ImVec2(std::round(vp->WorkPos.x + at.x * s.dpi), std::round(vp->WorkPos.y + at.y * s.dpi)));
    ImGui::SetNextWindowSize(spec.size);
    if (f.raise == spec.key) {
        f.raise.clear();
        ImGui::SetNextWindowFocus();
        ui::adapter::clear_keyboard();  // a terminal keeps the keys until it is told
        for (auto& [id, view] : s.views)
            view.focus_next = false;
    }
    push_overlay_style();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, spec.padding);
    const std::string name = std::string("##float-") + spec.key;
    ImGui::Begin(name.c_str(), nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoScrollWithMouse |
                     (spec.size.y > 0 ? 0 : ImGuiWindowFlags_AlwaysAutoResize));
    ImGui::PopStyleVar();
    pop_overlay_style();
    seen.frame = ImGui::GetFrameCount();
    seen.height = ImGui::GetWindowHeight();
    const bool had =
        std::exchange(seen.focused, ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows));
    seen.takes_keys = had && seen.focused;
    if (seen.focused)
        f.held.hold(spec.key);
    f.current = spec.key;
    const ImVec2 a = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    tok::window_shadow(ImGui::GetWindowDrawList(), a, ImVec2(a.x + size.x, a.y + size.y), px(8), 2);
}

void end_float(App::State& s) {
    auto& f = s.floats;
    // A command run from this window (another layout, a theme) hands the keyboard to a terminal;
    // the window it was run from keeps it.
    if (f.shown[f.current].focused && !f.jump)
        for (auto& [id, view] : s.views)
            view.focus_next = false;
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsAnyItemHovered() &&
        ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_NoPopupHierarchy)) {
        const ImVec2 a = ImGui::GetWindowPos();
        const ImVec2 origin = ImGui::GetMainViewport()->WorkPos;
        f.drag.press(f.current, pointer(s), {(a.x - origin.x) / s.dpi, (a.y - origin.y) / s.dpi});
    }
    f.current.clear();
    ImGui::End();
}

bool float_takes_keys(const App::State& s) {
    const auto it = s.floats.shown.find(s.floats.current);
    return it != s.floats.shown.end() && it->second.takes_keys;
}

bool float_escape(App::State& s) {
    if (!float_takes_keys(s))
        return false;
    if (std::exchange(s.floats.close_asked, false))
        return true;
    if (!ImGui::IsKeyPressed(ImGuiKey_Escape, false))
        return false;
    return !ui::adapter::close_popups_here() && !ImGui::GetIO().WantTextInput;
}

void float_closed(App::State& s, const char* key) {
    const auto it = s.floats.shown.find(key);
    if (it == s.floats.shown.end())
        return;
    // Its height stays known, for where it opens next.
    const bool focused = std::exchange(it->second.focused, false);
    it->second.frame = -1;
    s.floats.held.leave(key);
    if (focused)
        return_keyboard(s);
}

bool any_float(const App::State& s) {
    const int now = ImGui::GetFrameCount();
    return std::any_of(s.floats.shown.begin(), s.floats.shown.end(),
                       [&](const auto& w) { return w.second.frame >= now - 1; });
}

}  // namespace agentdesk::desktop::detail
