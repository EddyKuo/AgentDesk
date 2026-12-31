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
    seen.focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
    f.current = spec.key;
    const ImVec2 a = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    tok::window_shadow(ImGui::GetWindowDrawList(), a, ImVec2(a.x + size.x, a.y + size.y), px(8), 2);
}

void end_float(App::State& s) {
    auto& f = s.floats;
    // A command run from this window (another layout, a theme) hands the keyboard to a terminal;
    // the window it was run from keeps it.
    if (f.shown[f.current].focused)
        for (auto& [id, view] : s.views)
            view.focus_next = false;
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsAnyItemHovered() &&
        ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows)) {
        const ImVec2 a = ImGui::GetWindowPos();
        const ImVec2 origin = ImGui::GetMainViewport()->WorkPos;
        f.drag.press(f.current, pointer(s), {(a.x - origin.x) / s.dpi, (a.y - origin.y) / s.dpi});
    }
    f.current.clear();
    ImGui::End();
}

bool float_escape(App::State& s) {
    if (!s.floats.shown[s.floats.current].focused || !ImGui::IsKeyPressed(ImGuiKey_Escape, false))
        return false;
    return !ui::adapter::close_popups_here() && !ImGui::GetIO().WantTextInput;
}

void float_closed(App::State& s, const char* key) {
    const auto it = s.floats.shown.find(key);
    if (it == s.floats.shown.end())
        return;
    const bool focused = it->second.focused;
    s.floats.shown.erase(it);
    if (focused)
        s.focus_view(s.ws.focused_session());
}

bool any_float(const App::State& s) {
    const int now = ImGui::GetFrameCount();
    return std::any_of(s.floats.shown.begin(), s.floats.shown.end(),
                       [&](const auto& w) { return w.second.frame >= now - 1; });
}

}  // namespace agentdesk::desktop::detail
