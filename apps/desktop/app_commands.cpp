// The commands about AgentDesk itself: its window, dialogs, look and updates.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "commands_internal.hpp"
#include "float_window.hpp"
#include "overlay_kit.hpp"

namespace agentdesk::desktop {
namespace detail {

namespace {
// The escape hatch: keys.json set aside, the default layout with its sidebar as shipped.
void reset_to_default_screen(App::State& s) {
    const auto keys = data_dir() / L"keys.json";
    std::error_code ec;
    if (std::filesystem::exists(keys, ec))
        std::filesystem::rename(keys, std::filesystem::path(keys).concat(L".aside"), ec);
    s.keymap = ui::Keymap::defaults();
    s.keymap_errors.clear();
    s.settings.layout = lay::kDefaultLayout;
    save_settings(s.settings);
    if (lay::Node* side = s.layout().tree.find("sidebar")) {
        const lay::Node* shipped = s.layout().file.find("sidebar");
        side->hidden = shipped != nullptr && shipped->hidden;
        side->size = shipped != nullptr ? shipped->size : side->size;
        save_layout_state(s.layout());
    }
    s.toast(tr("command.reset.title"), tr("command.reset.body"), "", g_pal->info);
}
}  // namespace

// The window itself, Focus and leaving.
Outcome exec_window_command(App::State& s, const Command& c) {
    const std::string& name = c.name;
    if (name == "app.hide" || name == "app.hide_others") {
        app_hide(name == "app.hide_others");
    } else if (name == "window.minimize") {
        window_minimize(s.config.window);
    } else if (name == "window.maximize") {
        window_toggle_maximize(s.config.window);
    } else if (name == "window.close") {
        window_close(s.config.window);
    } else if (name == "window.fill") {
        // The Mac layout's window fills the desktop (no margins), or floats again.
        s.mac.fill = !s.mac.fill;
    } else if (name == "focus.toggle" || name == "focus.on" || name == "focus.off") {
        set_focus(s, name == "focus.on" || (name == "focus.toggle" && !s.settings.focus_on));
    } else if (name == "app.exit_all") {
        s.show_exit = true;
        std::lock_guard lock(s.placements_mutex);
        s.exit_error.clear();
    } else {
        return std::nullopt;
    }
    return kDone;
}

// The palette, dialogs and floating overlays, and the files and notices they open.
Outcome exec_dialog_command(App::State& s, const Command& c) {
    const std::string& name = c.name;
    const std::string& arg = c.arg;
    if (name == "overlay.close") {
        s.show_palette = s.show_picker = s.show_help = false;
        s.peek.clear();
    } else if (name == "app.picker") {
        s.show_picker = !s.show_picker;
        s.picker_buf[0] = '\0';
        s.picker_sel = -1;
        s.picker_reset = true;
    } else if (name == "app.palette") {
        s.show_palette = !s.show_palette;
        s.palette_buf[0] = '\0';
        s.palette_sel = 0;
    } else if (name == "app.help") {
        s.show_help = !s.show_help;
    } else if (name == "app.welcome") {
        s.show_welcome = true;
    } else if (name == "machine.add") {
        s.show_machine_add = true;
    } else if (name == "app.settings") {
        // `arg` names the page to open on ("mods", "alerts", ...).
        s.show_settings = true;
        for (const char* sec : {"Look", "Keyboard", "Machines", "Alerts", "Mods", "Updates", "Privacy"})
            if (_stricmp(arg.c_str(), sec) == 0)
                s.settings_tab = sec;
    } else if (name == "app.keys") {
        const auto path = data_dir() / L"keys.json";
        load_keys(s);  // writes the defaults when the file is missing
        os::open_text_file(path);
        s.toast(tr("command.keys.title"), tr("command.keys.body"), "", g_pal->info);
    } else if (name == "app.whats_new" || name == "app.feedback") {
        const bool feedback = name == "app.feedback";
        (feedback ? s.feedback_open : s.whats_new_open) = true;
        raise_float(s, feedback ? "feedback" : "whats-new");
        s.feedback_note.clear();
        if (name == "app.feedback" && !arg.empty() && s.feedback_buf[0] == '\0')
            std::snprintf(s.feedback_buf, sizeof s.feedback_buf, "%s", arg.c_str());
    } else if (name == "app.test_notification") {
        // Whatever Settings says: the person is here to answer when the system asks for permission.
        system_notices::post({kTestNotice, tr("notice.system.test.title"), tr("notice.system.test.body")});
    } else {
        return std::nullopt;
    }
    return kDone;
}

// What the person chose about the look, kept in ui.json.
Outcome exec_look_command(App::State& s, const Command& c) {
    const std::string& name = c.name;
    const std::string& arg = c.arg;
    if (name == "app.reset") {
        reset_to_default_screen(s);
    } else if (name == "details.toggle") {
        s.settings.details = !s.settings.details;
        save_settings(s.settings);
    } else if (name == "app.zoom_in" || name == "app.zoom_out" || name == "app.zoom_reset") {
        // Steps of 0.1 between 0.5 and 3.
        s.settings.zoom =
            name == "app.zoom_reset"
                ? 1.0f
                : std::clamp(
                      std::round((s.settings.zoom + (name == "app.zoom_in" ? 0.1f : -0.1f)) * 10.0f) / 10.0f,
                      0.5f, 3.0f);
        save_settings(s.settings);
        apply_zoom(s);
    } else if (name == "theme") {
        // The theme goes on the shown layout, as its light or its dark half by the theme's kind;
        // the other half and the Appearance setting stay.
        const Palette* p = palette_by_id(arg);
        auto pair = layout_theme_pair(s.settings);
        (p->light ? pair.second : pair.first) = p->id;
        s.settings.layout_themes[s.settings.layout] = pair;
        s.settings.theme = p->id;
        save_settings(s.settings);
    } else {
        return std::nullopt;
    }
    return kDone;
}

// Checking for, downloading and installing updates.
Outcome exec_update_command(App::State& s, const Command& c) {
    const std::string& name = c.name;
    if (name == "app.check_updates" || name == "app.download_update") {
        // Both work in every update mode.
        switch (name == "app.check_updates" ? ui::updates::check_now() : ui::updates::download()) {
            case ui::updates::Answer::kStarted:
                break;
            case ui::updates::Answer::kDisabled:
                return tr("command.error.updates_disabled");
            case ui::updates::Answer::kNoChecks:
                return tr("command.error.no_update_checks");
            case ui::updates::Answer::kNothing:
                return tr("command.error.no_download");
        }
    } else if (name == "app.update_core") {
        // `agentctl update` in the background when a new agent-host is waiting or the last try
        // failed. agent-host hands its terminals to the new one; they keep running (design doc
        // 7.4 OQ-09).
        if (ui::updates::disabled_by_env())
            return tr("command.error.updates_disabled");
        const auto core = ui::updates::core();
        if (!core.ready && !core.error)
            return tr("command.error.host_up_to_date");
        ui::updates::update_core();
    } else if (name == "app.update") {
        // Puts the downloaded AgentDesk in place and starts it.
        if (ui::updates::disabled_by_env())
            return tr("command.error.updates_disabled");
        std::string error;
        if (!ui::updates::apply(ui::updates::Apply::kExplicit, &error)) {
            if (error.empty())
                return tr("command.error.no_update");
            return trf("command.error.update_replace", {error});
        }
        ui::updates::relaunch();
        s.exit_now = true;
    } else {
        return std::nullopt;
    }
    return kDone;
}

}  // namespace detail
}  // namespace agentdesk::desktop
