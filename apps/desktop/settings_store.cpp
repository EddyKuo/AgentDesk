// ui.json: the Settings record, reading it (with old-key migration) and writing it back without
// losing keys or overwriting a file that has errors. Also the data and executable folders.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "app_internal.hpp"


namespace agentdesk::desktop {
namespace detail {

std::filesystem::path data_dir() {
    try {
        return platform::data_dir();
    } catch (const std::exception&) {  // it cannot be made: the files live in the temporary folder
        return std::filesystem::temp_directory_path() / "AgentDesk";
    }
}

std::filesystem::path home_dir() {
    return platform::home_dir();
}

bool replace_file(const std::filesystem::path& tmp, const std::filesystem::path& target, std::error_code* why) {
    try {
        platform::replace_file_atomically(tmp, target);
    } catch (const std::system_error& e) {
        if (why != nullptr)
            *why = e.code();
        return false;
    }
    if (why != nullptr)
        why->clear();
    return true;
}

std::string env(const char* name) {
    return platform::env_var(name).value_or(std::string());
}

std::filesystem::path exe_dir() {
    return os::program_files_dir();
}

// The shown layout's {dark, light} themes, else the defaults.
std::pair<std::string, std::string> layout_theme_pair(const Settings& st) {
    if (const auto it = st.layout_themes.find(st.layout); it != st.layout_themes.end())
        return it->second;
    return {st.theme_dark, st.theme_light};
}

namespace {
// ui.json parsed but a key has the wrong type: the defaults are used, and nothing is written over
// the person's file until they fix it (as when it does not parse).
bool g_settings_unreadable = false;

// The appearance schedule and the ambient tint. A value of the wrong kind falls back to its
// default here (it is rewritten on the next save); times are "HH:MM" strings.
void read_theme_features(const Json& j, Settings& s) {
    if (const auto it = j.find("appearance_schedule"); it != j.end() && it->is_object()) {
        auto& a = s.appearance_schedule;
        const Json& o = *it;
        if (o.value("mode", Json()) == "sun")
            a.mode = "sun";
        for (const auto& [key, field] : {std::pair{"light_at", &a.light_at}, {"dark_at", &a.dark_at}})
            if (const auto v = o.find(key); v != o.end() && v->is_string())
                if (const auto m = ui::schedule::parse_hhmm(v->get<std::string>()))
                    *field = *m;
        if (a.light_at == a.dark_at)  // an error the file can't keep: back to the defaults
            a = ui::schedule::AppearanceSchedule{a.mode, 7 * 60, 19 * 60, a.latitude, a.longitude, a.sun_offset};
        for (const auto& [key, field, limit] :
             {std::tuple{"latitude", &a.latitude, 90.0}, {"longitude", &a.longitude, 180.0}})
            if (const auto v = o.find(key); v != o.end() && v->is_number() && std::abs(v->get<double>()) <= limit)
                *field = ui::schedule::round_tenth(v->get<double>());
        if (const auto v = o.find("sun_offset"); v != o.end() && v->is_number_integer())
            a.sun_offset = std::clamp(v->get<int>(), -120, 120);
        if (a.mode == "sun" && !a.latitude)
            a.mode = "fixed";
    }
    s.ambient = j.value("ambient", Json()) == "subtle" ? "subtle" : "off";
    if (const auto v = j.find("ambient_done"); v != j.end() && v->is_boolean())
        s.ambient_done = v->get<bool>();
}

// The theme keys. Files from before "appearance" existed keep their one theme as the fixed
// choice; ids of the older preset spelling are read as today's (theme_id).
void read_themes(const Json& j, Settings& s) {
    s.theme = theme_id(j.value("theme", s.theme));
    const bool light = std::string(palette_by_id(s.theme)->id) == s.theme && palette_by_id(s.theme)->light;
    s.appearance = j.value("appearance", j.contains("theme") ? (light ? "light" : "dark") : "system");
    s.theme_dark = theme_id(j.value("theme_dark", light ? std::string("midnight") : s.theme));
    s.theme_light = theme_id(j.value("theme_light", light ? s.theme : std::string("paper")));
    if (const auto lt = j.find("layout_themes"); lt != j.end() && lt->is_object())
        for (const auto& [name, pair] : lt->items())
            if (pair.is_object())
                s.layout_themes[name] = {theme_id(pair.value("dark", s.theme_dark)),
                                         theme_id(pair.value("light", s.theme_light))};
    read_theme_features(j, s);
}

// The string elements of `list`, in order; anything else in it is skipped.
template <class Out>
void add_strings(const Json& list, Out& out) {
    for (const auto& v : list)
        if (v.is_string())
            out.insert(out.end(), v.get<std::string>());
}

// The list keys. "panels" and "mods_enabled" replace the defaults only when present as a list.
void read_lists(const Json& j, Settings& s) {
    add_strings(j.value("folded_machines", Json::array()), s.folded_machines);
    if (const auto it = j.find("panels"); it != j.end() && it->is_array()) {
        s.panels.clear();
        add_strings(*it, s.panels);
    }
    add_strings(j.value("palette_recent", Json::array()), s.palette_recent);
    if (const auto it = j.find("agents_changed"); it != j.end() && it->is_object())
        s.agents_changed = *it;
    if (const auto it = j.find("mods_enabled"); it != j.end() && it->is_array()) {
        s.mods_enabled.clear();
        add_strings(*it, s.mods_enabled);
    }
}

// The two choices about what AgentDesk does on its own (usage reports, updates) are honoured even
// when the rest of the file can't be used.
void read_choices(const Json& j, Settings& s) {
    if (!j.is_object())
        return;
    if (const auto it = j.find("telemetry"); it != j.end() && it->is_boolean())
        s.telemetry = it->get<bool>();
    if (const auto it = j.find("updates"); it != j.end() && it->is_string())
        if (const auto mode = ui::updates::mode_from(it->get<std::string>()))
            s.updates = ui::updates::mode_name(*mode);
}

// Throws Json::exception when a key has the wrong type (load_settings catches it);
// `choices` then holds what read_choices found.
Settings load_settings_unchecked(Settings& choices) {
    Settings s;
    std::ifstream in(data_dir() / L"ui.json", std::ios::binary);
    if (!in) {
        s.zoom = os::first_run_zoom();
        return s;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    const auto j = Json::parse(ss.str(), nullptr, false);
    read_choices(j, s);
    choices = s;
    if (!j.is_object() || j.value("schema_version", 0) != 1)
        return s;
    s.close_notice_shown = j.value("close_notice_shown", false);
    s.last_cwd = j.value("last_cwd", "");
    s.terminal_weight = std::clamp(j.value("terminal_weight", s.terminal_weight), 100, 900);
    s.ui_font = j.value("ui_font", "");
    s.language = j.value("language", "auto");
    if (s.language != "auto" && !ui::i18n::from_code(s.language))
        s.language = "auto";
    s.window_buttons = j.value("window_buttons", "mac") == "windows" ? "windows" : "mac";
    s.translucent = j.value("translucent", false);
    s.window_opacity = std::clamp(j.value("window_opacity", 0.8f), 0.3f, 1.0f);
    read_themes(j, s);
    s.zoom = std::clamp(j.value("zoom", 1.0f), 0.5f, 3.0f);
    s.font_size = std::clamp(j.value("font_size", 14.0f), 8.0f, 32.0f);  // the stepper's 8-32
    s.sounds = j.value("sounds", true);
    s.toasts = j.value("toasts", true);
    s.notifications = safe::string_or(j, "notifications", "in_app") == "system" ? "system" : "in_app";
    s.copy_on_select = j.value("copy_on_select", true);
    s.scroll_speed = std::clamp(j.value("scroll_speed", 1.0f), 0.1f, 5.0f);
    s.sidebar = j.value("sidebar", true);
    s.details = j.value("details", false);
    s.worktree_dir = j.value("worktree_dir", "");
    s.shell_profile = j.value("shell_profile", "");
    s.ui_text = std::clamp(j.value("ui_text", 15.0f), 11.0f, 24.0f);
    s.sidebar_width = std::clamp(j.value("sidebar_width", 268.0f), 44.0f, 480.0f);
    s.sidebar_restore = std::clamp(j.value("sidebar_restore", 268.0f), 160.0f, 480.0f);
    s.spaces_share = std::clamp(j.value("spaces_share", 0.5f), 0.1f, 0.9f);
    s.panel_width = std::clamp(j.value("panel_width", 368.0f), 280.0f, 900.0f);
    s.agents_sort = j.value("agents_sort", std::string("priority"));
    s.terminal_font = j.value("terminal_font", "");
    s.line_height = std::clamp(j.value("line_height", 1.0f), 0.8f, 2.0f);
    s.cell_width = std::clamp(j.value("cell_width", 1.0f), 0.8f, 2.0f);
    s.sound_done = j.value("sound_done", "");
    s.option_as_alt = safe::string_or(j, "option_as_alt", "auto");
    s.sound_blocked = j.value("sound_blocked", "");
    s.welcomed = j.value("welcomed", "");
    s.seen_version = j.value("seen_version", "");
    s.focus_on = j.value("focus_on", false);
    s.focus_alerts = ui::focus::alerts_mode(j.value("focus_alerts", std::string("edge_sound")));
    // Stage: its own keys, else what Mission Control (which it replaced) had saved.
    s.stage_filter = std::string(ui::stage::filter_name(ui::stage::parse_filter(
        j.value("stage_filter", j.value("mission_filter", std::string("all"))))));
    s.stage_size = std::string(ui::stage::size_name(ui::stage::parse_size(j.value("stage_size", std::string("m")))));
    s.stage_shells = j.value("stage_shells", j.value("mission_shells", false));
    s.stage_auto_switch = j.value("stage_auto_switch", false);
    s.inbox_order = ui::inbox::order_name(j.value("inbox_order", std::string("newest")));
    if (const auto it = j.find("inbox_answers"); it != j.end())
        s.inbox_answers = ui::inbox::parse_answers(*it, &s.inbox_answer_errors);
    read_lists(j, s);
    // A file from before the default changed may not say the layout: it showed the old default.
    s.layout_default = safe::string_or(j, "layout_default");
    s.layout = j.value("layout", s.layout_default.empty() ? std::string("workspace") : s.layout);
    s.layout_return = j.value("layout_return", "");
    s.review_follow = j.value("review_follow", "agent") == "focused" ? "focused" : "agent";
    s.timeline_range = j.value("timeline_range", "1h");
    if (s.timeline_range != "15m" && s.timeline_range != "4h" && s.timeline_range != "24h")
        s.timeline_range = "1h";
    s.timeline_since_left = j.value("timeline_since_left", true);
    read_style_settings(j, s.styles);
    read_pair_settings(j, s.pair);
    // Layouts that no longer ship: Tiling is Terminals with square corners, Cockpit the first layout,
    // Mission Control is Stage.
    if (const auto r = ui::styles::replacement_for(s.layout)) {
        s.layout = r->layout;
        if (r->square_corners)
            s.styles.terminals_square = true;
    }
    if (const auto r = ui::styles::replacement_for(s.layout_return))
        s.layout_return = r->layout;
    if (const auto it = j.find("tips"); it != j.end() && it->is_boolean())
        s.tips = it->get<bool>();
    if (const auto it = j.find("tips_seen"); it != j.end() && it->is_array())
        add_strings(*it, s.tips_seen);
    for (const auto& m : j.value("machines", Json::array())) {
        if (m.is_object() && !m.value("name", "").empty() && !m.value("target", "").empty())
            s.machines.push_back({m.value("name", ""), m.value("target", ""), m.value("ctl", "")});
    }
    return s;
}

}  // namespace

Settings load_settings() {
    Settings choices;
    try {
        return load_settings_unchecked(choices);
    } catch (const Json::exception&) {
        g_settings_unreadable = true;
        return choices;
    }
}

// Interface text size relative to the 13 px the chrome is designed at; the whole chrome scales
// with it and the zoom.
float ui_text_factor(const Settings& s) {
    return s.ui_text / 13.0f;
}
float ui_scale(const Settings& s) {
    return s.zoom * ui_text_factor(s);
}

std::string g_settings_problem;  // why the last write did not happen (shown once as a toast)

namespace {

// Everything AgentDesk owns in ui.json, but for the two choices of set_choices.
Json settings_json(const Settings& s) {
    Json ours =
        Json{
            {"schema_version", 1},
            {"close_notice_shown", s.close_notice_shown},
            {"last_cwd", s.last_cwd},
            {"theme", s.theme},
            {"terminal_weight", s.terminal_weight},
            {"ui_font", s.ui_font},
            {"language", s.language},
            {"appearance", s.appearance},
            {"appearance_schedule",
             [&] {
                 const auto& a = s.appearance_schedule;
                 auto deg = [](const std::optional<double>& v) { return v ? Json(*v) : Json(nullptr); };
                 return Json{{"mode", a.mode},
                             {"light_at", ui::schedule::format_hhmm(a.light_at)},
                             {"dark_at", ui::schedule::format_hhmm(a.dark_at)},
                             {"latitude", deg(a.latitude)},
                             {"longitude", deg(a.longitude)},
                             {"sun_offset", a.sun_offset}};
             }()},
            {"ambient", s.ambient},
            {"ambient_done", s.ambient_done},
            {"window_buttons", s.window_buttons},
            {"translucent", s.translucent},
            {"window_opacity", s.window_opacity},
            {"theme_dark", s.theme_dark},
            {"theme_light", s.theme_light},
            {"layout_themes",
             [&] {
                 Json m = Json::object();
                 for (const auto& [name, pair] : s.layout_themes)
                     m[name] = Json{{"dark", pair.first}, {"light", pair.second}};
                 return m;
             }()},
            {"zoom", s.zoom},
            {"font_size", s.font_size},
            {"sounds", s.sounds},
            {"toasts", s.toasts},
            {"notifications", s.notifications},
            {"copy_on_select", s.copy_on_select},
            {"scroll_speed", s.scroll_speed},
            {"sidebar", s.sidebar},
            {"details", s.details},
            {"worktree_dir", s.worktree_dir},
            {"shell_profile", s.shell_profile},
            {"ui_text", s.ui_text},
            {"sidebar_width", s.sidebar_width},
            {"sidebar_restore", s.sidebar_restore},
            {"spaces_share", s.spaces_share},
            {"panel_width", s.panel_width},
            {"agents_sort", s.agents_sort},
            {"palette_recent", s.palette_recent},
            {"terminal_font", s.terminal_font},
            {"line_height", s.line_height},
            {"cell_width", s.cell_width},
            {"sound_done", s.sound_done},
            {"option_as_alt", s.option_as_alt},
            {"sound_blocked", s.sound_blocked},
            {"welcomed", s.welcomed},
            {"seen_version", s.seen_version},
            {"focus_on", s.focus_on},
            {"focus_alerts", s.focus_alerts},
            {"stage_filter", s.stage_filter},
            {"stage_size", s.stage_size},
            {"stage_shells", s.stage_shells},
            {"stage_auto_switch", s.stage_auto_switch},
            {"inbox_order", s.inbox_order},
            {"folded_machines", s.folded_machines},
            {"panels", s.panels},
            {"agents_changed", s.agents_changed},
            {"mods_enabled", std::vector<std::string>(s.mods_enabled.begin(), s.mods_enabled.end())},
            {"layout", s.layout},
            {"layout_default", s.layout_default},
            {"layout_return", s.layout_return},
            {"review_follow", s.review_follow},
            {"timeline_range", s.timeline_range},
            {"timeline_since_left", s.timeline_since_left},
            {"machines", [&] {
                 Json list = Json::array();
                 for (const auto& m : s.machines)
                     list.push_back({{"name", m.name}, {"target", m.target}, {"ctl", m.ctl}});
                 return list;
             }()}};
    write_style_settings(ours, s.styles);
    write_pair_settings(ours, s.pair);
    ours["tips"] = s.tips;
    ours["tips_seen"] = s.tips_seen;
    return ours;
}

// Usage reports and updates (see read_choices): written only when they are not the default.
void set_choices(Json& doc, const Settings& s) {
    // Telemetry off writes false; on deletes the key (on is the default).
    if (s.telemetry)
        doc.erase("telemetry");
    else
        doc["telemetry"] = false;
    if (s.updates == "auto")
        doc.erase("updates");
    else
        doc["updates"] = s.updates;
}

// False when the disk did not take all of it: a cut-off file must never take the real one's place.
bool write_document(const std::filesystem::path& file, const Json& doc) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out << doc.dump(2, ' ', false, Json::error_handler_t::replace) << "\n";
    out.flush();
    return static_cast<bool>(out);
}

}  // namespace

// Re-reads the file, applies our keys onto it (keys we do not own stay), writes only if nobody
// changed it meanwhile (3 tries), and never overwrites a file that does not parse.
void save_settings(const Settings& s) {
    const auto path = data_dir() / L"ui.json";
    const auto tmp = std::filesystem::path(path).concat(L".tmp");
    const Json ours = settings_json(s);
    for (int attempt = 0; attempt < 3; ++attempt) {
        std::error_code ec;
        const bool exists = std::filesystem::exists(path, ec);
        bool read_ok = true;
        const std::string before = exists ? read_file(path, &read_ok) : std::string();
        if (exists && !read_ok) {
            g_settings_problem = tr("settings.store.cannot_read");
            return;
        }
        if (g_settings_unreadable) {  // a value of the wrong type: the person's file stays as is
            g_settings_problem = tr("settings.store.has_errors");
            return;
        }
        Json doc = Json::object();
        if (exists && !before.empty()) {
            doc = Json::parse(before, nullptr, false);
            if (!doc.is_object()) {
                g_settings_problem = tr("settings.store.has_errors");
                return;
            }
        }
        for (const auto& [k, v] : ours.items())
            doc[k] = v;
        // Keys of layouts that no longer ship (Tiling, Cockpit, Mission Control): what carries over
        // was read at start-up, so they leave the file now.
        ui::styles::drop_obsolete_settings(doc);
        set_choices(doc, s);
        if (!write_document(tmp, doc)) {
            std::filesystem::remove(tmp, ec);
            g_settings_problem = tr("settings.store.not_saved");
            return;
        }
        bool again_ok = true;
        const std::string now = exists ? read_file(path, &again_ok) : std::string();
        if (now != before) {  // changed while we wrote: start over from the new text
            std::filesystem::remove(tmp, ec);
            continue;
        }
        if (!replace_file(tmp, path)) {
            std::filesystem::remove(tmp, ec);
            g_settings_problem = tr("settings.store.not_saved");
        }
        return;
    }
    g_settings_problem = tr("settings.store.not_saved");
}
}  // namespace detail

}  // namespace agentdesk::desktop
