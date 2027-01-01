// The layout.*, sidebar.* and mod commands: showing, sizing, switching, cloning and resetting layouts,
// and the mods folder.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "commands_internal.hpp"
#include "overlay_kit.hpp"

namespace agentdesk::desktop {
namespace detail {

// The side panel is chosen per space (the space's `panel`, kept in the UI document): the shown
// space's choice opens or closes the layout's "panel" node and picks the "panel-body" child.
void sync_panel(App::State& s, LayoutSpec& l) {
    lay::Node* panel = l.tree.find("panel");
    if (panel == nullptr)
        return;
    const auto* sp = s.ws.active();
    panel->hidden = sp == nullptr || sp->panel.empty();
    if (sp != nullptr && !sp->panel.empty())
        l.tree.select("panel-body", sp->panel);
}

namespace {
// The arguments of the layout.* commands: a JSON object ({"id": ..., "px": ...}), or the short
// spellings a key or the palette can carry: "id", "id=300" (px), "stack=child".
Json layout_args(const std::string& arg, const char* first, const char* second) {
    if (!arg.empty() && arg.front() == '{') {
        Json j = Json::parse(arg, nullptr, false);
        return j.is_object() ? j : Json::object();
    }
    Json j = Json::object();
    const auto eq = arg.find('=');
    j[first] = arg.substr(0, eq);
    if (eq != std::string::npos) {
        const std::string v = arg.substr(eq + 1);
        if (std::string(second) == "px") {
            char* end = nullptr;
            const double d = std::strtod(v.c_str(), &end);
            if (end != v.c_str())
                j["px"] = d;
        } else {
            j[second] = v;
        }
    }
    return j;
}
}  // namespace

// layout.toggle / layout.show / layout.hide {id}, layout.resize {id, px | weight} and
// layout.select {stack, child}. The change counts as the person's click and is kept in
// layouts\.state. nullopt: not a layout command.
std::optional<std::string> layout_command(App::State& s, const std::string& name, const std::string& arg) {
    LayoutSpec& l = s.layout();
    if (name == "layout.toggle" || name == "layout.show" || name == "layout.hide") {
        const std::string id = layout_args(arg, "id", "").value("id", std::string());
        lay::Node* n = l.tree.find(id);
        if (n == nullptr)
            return trf("command.error.no_node_shown", {id});
        const bool hide = name == "layout.toggle" ? !n->hidden : name == "layout.hide";
        if (id == "panel") {  // the panel is the space's choice
            if (auto* sp = s.ws.active()) {
                const lay::Node* body = l.tree.find("panel-body");
                const lay::Node* shown = body != nullptr ? body->active_child() : nullptr;
                sp->panel = hide ? std::string() : shown != nullptr ? shown->id : std::string("files");
                s.doc_changed();
            }
        }
        n->hidden = hide;
    } else if (name == "layout.resize") {
        const Json a = layout_args(arg, "id", "px");
        const std::string id = a.value("id", std::string());
        lay::Node* n = l.tree.find(id);
        if (n == nullptr)
            return trf("command.error.no_node", {id});
        if (a.contains("px") && a["px"].is_number())
            n->size = lay::Span::pixels(a["px"].get<float>());
        else if (a.contains("weight") && a["weight"].is_number())
            n->size = lay::Span::weight(a["weight"].get<float>());
    } else if (name == "layout.select") {
        const Json a = layout_args(arg, "stack", "child");
        const std::string st = a.value("stack", std::string());
        const std::string ch = a.value("child", std::string());
        if (!l.tree.select(st, ch))
            return trf("command.error.no_stack_child", {st, ch});
        if (st == "panel-body")
            if (auto* sp = s.ws.active(); sp != nullptr && !sp->panel.empty()) {
                sp->panel = ch;
                s.doc_changed();
            }
    } else {
        return std::nullopt;
    }
    save_layout_state(l);
    derive_layout(l);
    return std::string();
}

namespace {
// Letters, digits, - or _: a layout name that is also a safe file name.
bool valid_layout_name(const std::string& n) {
    return !n.empty() && std::all_of(n.begin(), n.end(), [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '-' || c == '_';
    });
}

// layout.clone {name, as}: the layout (default: the shown one) as a new file `as` (default
// <name>-copy), never over a file that is there, marked cloned_from, with its clicks; then shown.
// An old-format layout is written in the current format.
std::string clone_layout(App::State& s, const std::string& arg) {
    const Json a = layout_args(arg, "name", "as");
    const std::string from =
        a.value("name", std::string()).empty() ? s.settings.layout : a.value("name", std::string());
    const std::string to =
        a.value("as", std::string()).empty() ? from + "-copy" : a.value("as", std::string());
    if (!valid_layout_name(from) || !valid_layout_name(to))
        return tr("command.error.clone_names");
    const auto it =
        std::find_if(s.layouts.begin(), s.layouts.end(), [&](const LayoutSpec& l) { return l.name == from; });
    if (it == s.layouts.end())
        return trf("command.error.clone_no_layout", {from});
    save_layout_state(*it);
    std::error_code ec;
    std::filesystem::create_directories(layouts_dir(), ec);
    const auto dest = layouts_dir() / platform::to_wide(to + ".json");
    if (std::filesystem::exists(dest, ec) ||
        std::any_of(s.layouts.begin(), s.layouts.end(), [&](const LayoutSpec& l) { return l.name == to; }))
        return trf("command.error.clone_exists", {data_file_text("layouts", to + ".json")});
    lay::Node node = it->file;
    node.cloned_from = Json{{"name", from}, {"version", AGENTDESK_VERSION_STRING}};
    {
        std::ofstream out(dest, std::ios::binary);
        out << lay::text_of(node);
    }
    if (std::filesystem::exists(layout_state_path(from), ec))
        std::filesystem::copy_file(layout_state_path(from), layout_state_path(to),
                                   std::filesystem::copy_options::overwrite_existing, ec);
    s.layouts = load_layouts(s.settings);
    run_command(s, "layout:" + to);
    s.toast(tr("command.layout.duplicated"), data_file_text("layouts", to + ".json"), "", g_pal->info);
    return {};
}

// layout.reset [name]: only a layout AgentDesk ships. The person's file of that name is set
// aside as <name>.json.old-<time> (never over an older one) and its clicks are dropped.
std::string reset_layout(App::State& s, const std::string& arg) {
    const std::string which = arg.empty() ? s.settings.layout : arg;
    if (lay::builtin_text(which).empty())
        return trf("command.error.reset_not_shipped", {which});
    std::error_code ec;
    int aside = 0;
    std::vector<std::filesystem::path> files;
    for (const auto& e : std::filesystem::directory_iterator(layouts_dir(), ec))
        if (e.is_regular_file() && e.path().extension() == L".json")
            files.push_back(e.path());
    const long long stamp = static_cast<long long>(std::time(nullptr));
    for (const auto& f : files) {
        const auto j = Json::parse(read_file(f), nullptr, false);
        const auto stem = f.stem().u8string();
        const std::string file_name(stem.begin(), stem.end());
        // An old AgentDesk file says its name inside.
        const std::string n = lay::is_legacy(j) ? safe::string_or(j, "name", file_name) : file_name;
        if (n != which)
            continue;
        std::filesystem::path to;
        for (int i = 1;; ++i) {
            to = f;
            to +=
                platform::to_wide(".old-" + std::to_string(stamp) + (i == 1 ? "" : "-" + std::to_string(i)));
            if (!std::filesystem::exists(to, ec))
                break;
        }
        std::filesystem::rename(f, to, ec);
        if (ec)
            return trf("command.error.set_aside",
                       {data_file_text("layouts", file_name + ".json"), ec.message()});
        ++aside;
    }
    std::filesystem::remove(layout_state_path(which), ec);
    s.layouts = load_layouts(s.settings);
    if (std::none_of(s.layouts.begin(), s.layouts.end(),
                     [&](const LayoutSpec& l) { return l.name == s.settings.layout; }))
        run_command(s, "layout:" + std::string(lay::kDefaultLayout));
    s.toast(trf("command.layout.reset", {which}), aside > 0 ? tr("command.layout.reset.kept") : "", "",
            g_pal->info);
    return {};
}

// mod.clone <mod>: copies the mod folder to <mod>-copy (then -copy-2, ...); without a name, asks.
void clone_mod(App::State& s, const std::string& arg) {
    if (arg.empty()) {
        open_rename(s, "mod.clone", "", "");
        return;
    }
    const auto dir = data_dir() / L"mods";
    const auto src = dir / platform::to_wide(arg);
    std::error_code ec;
    if (arg.find_first_of("/\\:") != std::string::npos || arg == "." || arg == ".." ||
        !std::filesystem::is_directory(src, ec)) {
        s.toast(trf("command.mod.none", {arg}), tr("command.mod.none.body"), "", g_pal->info);
        return;
    }
    std::string to = arg + "-copy";
    for (int n = 2; std::filesystem::exists(dir / platform::to_wide(to), ec); ++n)
        to = arg + "-copy-" + std::to_string(n);
    std::filesystem::copy(src, dir / platform::to_wide(to), std::filesystem::copy_options::recursive, ec);
    if (ec)
        s.toast(trf("command.mod.duplicate_failed", {arg}), ec.message(), "", g_pal->needs_you);
    else
        s.toast(tr("command.mod.duplicated"),
                trf("command.mod.duplicated.body", {data_file_text("mods", to)}), "", g_pal->info);
}

// layout.switch <name>; without one, the next listed one (fun layouts only when Settings > Look > Fun
// layouts is on).
void switch_layout(App::State& s, const std::string& arg) {
    std::string next = arg;
    if (next.empty()) {
        std::vector<std::string> names;
        for (const auto& l : s.layouts)
            names.push_back(l.name);
        next = ui::styles::next_listed(names, s.settings.layout, s.settings.styles.fun_layouts);
    }
    if (next.empty() && !s.layouts.empty())
        next = s.layouts.front().name;
    s.settings.layout = next;
    save_settings(s.settings);
    s.toast(trf("common.layout_n", {layout_display_name(next)}), "", "", g_pal->info, 2);
    s.focus_view(s.ws.focused_session());
    if (s.layout().style == "inbox")
        inbox_entered(s);  // the queue, not the terminal, takes the keys
}

// sidebar.toggle. In Focus the sidebar is not drawn: asking for it leaves Focus, and shows it if hidden.
std::string toggle_sidebar(App::State& s) {
    if (s.settings.focus_on) {
        set_focus(s, false);
        const lay::Node* side = s.layout().tree.find("sidebar");
        if (side == nullptr || !side->hidden)
            return {};
    }
    // layout.toggle on the "sidebar" node. A layout without one (terminals) switches to the first
    // layout that has a sidebar, shown, so "show the sidebar" works from every layout.
    if (s.layout().tree.find("sidebar") != nullptr)
        return layout_command(s, "layout.toggle", "sidebar").value_or(std::string());
    for (auto& l : s.layouts)
        if (lay::Node* side = l.tree.find("sidebar"); side != nullptr) {
            if (side->hidden) {
                side->hidden = false;
                save_layout_state(l);
            }
            return exec_command(s, "layout.switch:" + l.name);
        }
    return {};
}

// sidebar.rail: collapses the sidebar to a rail (44 px, 76 px with the round window buttons), remembering
// its width, or widens it back (at least 160 px). A hidden sidebar is shown first.
std::string toggle_sidebar_rail(App::State& s) {
    LayoutSpec& l = s.layout();
    lay::Node* side = l.tree.find("sidebar");
    if (side == nullptr)
        return trf("command.error.no_node_shown", {"sidebar"});
    const float width = side->size && side->size->px ? side->size->value : 268.0f;
    if (side->hidden) {
        side->hidden = false;
    } else if (width >= 160) {
        s.settings.sidebar_restore = width;
        save_settings(s.settings);
        side->size =
            lay::Span::pixels(mac_window_buttons(s) ? 76.0f : 44.0f);  // the rail holds the round buttons
    } else {
        side->size = lay::Span::pixels(std::max(160.0f, s.settings.sidebar_restore));
    }
    save_layout_state(l);
    return {};
}
}  // namespace

// Switching, cloning and resetting layouts; the sidebar; mods.
Outcome exec_layout_mod_command(App::State& s, const Command& c) {
    if (c.name == "layout.switch" || c.name == "layout") {
        switch_layout(s, c.arg);
    } else if (c.name == "layout.clone") {
        return clone_layout(s, c.arg);
    } else if (c.name == "layout.reset") {
        return reset_layout(s, c.arg);
    } else if (c.name == "sidebar.toggle") {
        return toggle_sidebar(s);
    } else if (c.name == "sidebar.rail") {
        return toggle_sidebar_rail(s);
    } else if (c.name == "mod.clone") {
        clone_mod(s, c.arg);
    } else if (c.name == "mods.reload") {
        s.layouts = load_layouts(s.settings);
        s.mods->load(s.settings.mods_enabled);
        s.toast(tr("command.mods.reloaded"), "", "", g_pal->info, 2);
    } else if (c.name == "mods.folder") {
        const auto dir = data_dir() / L"mods";
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        os::open_path(dir);
    } else if (c.name == "mod") {
        const auto c2 = c.arg.find(':');
        if (c2 == std::string::npos)
            return tr("command.error.mod_args");
        s.mods->run_command(c.arg.substr(0, c2), c.arg.substr(c2 + 1));
    } else {
        return std::nullopt;
    }
    return kDone;
}

}  // namespace detail
}  // namespace agentdesk::desktop
