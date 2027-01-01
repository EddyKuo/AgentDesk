#pragma once

// The key conventions that differ per system: keymap_win.cpp (Ctrl, "Ctrl+Shift+T") and
// macos/keymap_macos.cpp (Cmd, "⇧⌘T", herdr-app's keys.macos.json; FR-40). CMake builds one.

#include <optional>
#include <string>
#include <vector>

#include <imgui.h>

namespace agentdesk::ui::keymap_os {

// The modifier a keys.json name other than "shift" and "alt" stands for ("ctrl"; on macOS also
// "cmd"), or nullopt when it is not one.
std::optional<ImGuiKeyChord> modifier(const std::string& name);
// The chord's modifiers as shown in menus and hints, in this system's order and style.
std::string modifier_text(ImGuiKeyChord chord);

struct Binding {
    const char* section;  // "global", "terminal"
    std::string chord;    // keys.json text
    std::string command;
};
// Every default binding, in install order.
std::vector<Binding> default_bindings();

// The tables of one system in install order; <tab>-1..9 select tabs and <space>-1..9 spaces.
template <class Global, class Terminal, class Layout>
std::vector<Binding> bindings_of(const Global& global, const Terminal& terminal, const Layout& layout,
                                 const std::string& tab, const std::string& space) {
    std::vector<Binding> out;
    for (const auto& [chord, cmd] : global)
        out.push_back({"global", chord, cmd});
    for (int i = 1; i <= 9; ++i) {
        const std::string n = std::to_string(i);
        out.push_back({"global", tab + "-" + n, "tab.select:" + n});
        out.push_back({"global", space + "-" + n, "space.select:" + n});
    }
    for (const auto& [chord, cmd] : terminal)
        out.push_back({"terminal", chord, cmd});
    for (const auto& d : layout)
        out.push_back({d.section, d.chord, d.command});
    return out;
}

}  // namespace agentdesk::ui::keymap_os
