#pragma once
// Internal to agent-ui: App::State, the types the window's files share, and the helpers more
// than one of them calls (namespace detail). Not for use outside apps/desktop.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "app.hpp"
#include "safe_read.hpp"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <chrono>
#include <climits>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <deque>
#include <filesystem>
#include <array>
#include <functional>
#include <future>
#include <fstream>
#include <iomanip>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <span>
#include <sstream>
#include <stop_token>
#include <string>
#include <thread>
#include <tuple>
#include <vector>
#include <imgui.h>

#include "agentdesk/platform/crt.hpp"
#include "agentdesk/platform/file_bytes.hpp"
#include "agentdesk/platform/system.hpp"
#include "desktop_os.hpp"

#include "agentdesk/host/git_tools.hpp"
#include "agentdesk/ipc/host_launcher.hpp"
#include "agentdesk/platform/text.hpp"
#include "agentdesk/ui/chrome_logic.hpp"
#include "agentdesk/ui/focus_mode.hpp"
#include "agentdesk/ui/color_math.hpp"
#include "agentdesk/ui/git_info.hpp"
#include "agentdesk/ui/i18n.hpp"
#include "agentdesk/ui/image_cache.hpp"
#include "agentdesk/ui/imgui_adapter.hpp"
#include "agentdesk/ui/programs.hpp"
#include "agentdesk/ui/schedule.hpp"
#include "agentdesk/ui/keyboard.hpp"
#include "agentdesk/ui/keymap.hpp"
#include "agentdesk/ui/layout.hpp"
#include "agentdesk/ui/mac_layout.hpp"
#include "agentdesk/ui/inbox.hpp"
#include "agentdesk/ui/mission.hpp"
#include "agentdesk/ui/mods.hpp"
#include "agentdesk/ui/path_text.hpp"
#include "agentdesk/ui/stage.hpp"
#include "agentdesk/ui/tab_strip.hpp"
#include "agentdesk/ui/telemetry.hpp"
#include "agentdesk/ui/terminal_view.hpp"
#include "agentdesk/ui/timeline.hpp"
#include "agentdesk/ui/theme_file.hpp"
#include "agentdesk/ui/updates.hpp"
#include "agentdesk/ui/float_window.hpp"
#include "agentdesk/ui/pane_size.hpp"
#include "agentdesk/ui/posted_notices.hpp"
#include "agentdesk/ui/workspace.hpp"
#include "agentdesk/ui/window_buttons.hpp"
#include "agentdesk/ui/layout_tips.hpp"
#include "pair_layout.hpp"
#include "style_layouts.hpp"
#include "system_notices.hpp"
#include "ui_tokens.hpp"

namespace agentdesk::desktop {
// detail stands where app.cpp's anonymous namespace was: its names are visible unqualified
// in agentdesk::desktop, as they were before the split.
namespace detail {}
using namespace detail;

namespace detail {
namespace ipc = agentdesk::ipc;
using Json = nlohmann::json;
using Clock = std::chrono::steady_clock;
using ui::Attention;
namespace safe = agentdesk::desktop::safe;
// Interface text (libs/ui/i18n/strings.csv): tr() for text, trl() for widget labels.
using agentdesk::ui::i18n::tr;
using agentdesk::ui::i18n::trf;
using agentdesk::ui::i18n::trl;
using agentdesk::ui::i18n::trn;
using agentdesk::ui::i18n::trnf;
using ui::Dir;

// ------------------------------------------------------------ themes.cpp
// ------------------------------------------------------------------ palettes
// Every colour the chrome and the terminals use. AgentDesk's own palettes come first; the
// preset themes and the theme files (shipped themes\ and <data>\themes\) follow, with their
// chrome colours derived from each theme's background, foreground and ANSI table.
struct Palette {
    const char* id;
    const char* label;
    bool light;
    ImU32 bg, sidebar, card, border, focus, hover, selected, text, dim, faint;
    ImU32 needs_you, done, working, idle, info;
    ImU32 term_bg, term_fg, cursor, selection;
    const std::array<ImU32, 16>* ansi = nullptr;  // the theme's 16 ANSI colours (null: VtEngine's)
};
// AgentDesk's own palettes, in the order Settings lists them. The first is the fallback.
std::span<const Palette> builtin_palettes();

// A preset theme or a theme file before its chrome colours are derived (0xRRGGBB values).
struct PresetPalette {
    std::uint32_t background = 0, foreground = 0, selection = 0;
    std::optional<std::uint32_t> cursor;
    std::array<std::uint32_t, 16> ansi{};
    std::optional<std::array<std::uint32_t, 3>> status;  // working, blocked, done
};
// The four preset themes by name. Their ids get kPresetPrefix, since moss and paper are also
// names of our own palettes.
const std::array<std::pair<const char*, PresetPalette>, 4>& preset_palettes();

// The preset themes' ids. Settings written by 0.2.0 and earlier named them with another prefix:
// theme_id() reads "<anything>-<preset>" as the same preset.
inline constexpr std::string_view kPresetPrefix = "preset-";
std::string theme_id(std::string id);
std::vector<const Palette*> all_palettes();
extern const Palette* g_pal;
extern float g_scale;
float px(float v);
ImVec4 v4(ImU32 c);
ImU32 alpha(ImU32 c, int a);
bool palette_exists(const std::string& id);
// The palette of that id, or the first one (Midnight) when there is none.
const Palette* palette_by_id(const std::string& id);
bool system_light();
const Palette* effective_palette(const std::string& appearance, const std::string& dark, const std::string& light,
                                 const std::string& layout_theme);
void apply_style(float dpi, float zoom);
// Only the ImGui colours from g_pal (sizes stay): for a palette whose colours move each frame.
void apply_style_colors();
// Theme files (the theme editor): where a theme's file is (empty for ours and the presets),
// whether it is the person's own (<data>\themes), reading a saved one again in place (or adding
// it), and dropping a deleted one from the lists. reload_theme returns why it failed, or "".
std::filesystem::path theme_file_path(const std::string& id);
bool is_user_theme(const std::string& id);
std::string reload_theme(const std::string& name);
void forget_theme(const std::string& id);
// A Palette for a theme that is not in the lists (the editor's draft); its ANSI table is kept in
// `ansi_storage`, which must outlive the Palette.
Palette palette_from_theme(const ui::theme::ThemeFile& t, const char* id, const char* label,
                           std::array<ImU32, 16>& ansi_storage);
std::uint32_t rgb_of(ImU32 c);  // 0xRRGGBB
ui::color::PaletteColors check_colors_of(const Palette& p);

// ------------------------------------------------------------ settings_store.cpp
// ------------------------------------------------------------------ settings (ui.json)
struct MachineConfig {
    std::string name;    // shown in the sidebar
    std::string target;  // ssh target: user@host or an ssh config alias
    std::string ctl;     // agentctl on that machine (empty: on PATH)
};

struct Settings {
    std::vector<MachineConfig> machines;
    std::set<std::string> mods_enabled;  // the examples stay off until turned on (Settings > Mods)
    std::string layout{ui::layout::kDefaultLayout};
    // The default layout this ui.json was last written with; "" from before Sheet became it.
    std::string layout_default{ui::layout::kDefaultLayout};
    bool close_notice_shown = false;
    std::string last_cwd;
    std::string theme = "midnight";
    float zoom = 1.0f;
    float font_size = 14.0f;
    bool sounds = true;
    bool toasts = true;  // a note when an agent the person isn't looking at needs them or finishes
    // Where notes go, those and AgentDesk's own: "in_app" (the window's corner) or "system"
    // (Windows' or macOS's notifications).
    std::string notifications = "in_app";
    bool copy_on_select = true;
    float scroll_speed = 1.0f;
    bool sidebar = true;
    bool details = false;
    std::string worktree_dir;  // empty: .agentdesk/worktrees in the home folder
    std::string shell_profile;  // new spaces/tabs/splits; empty: pwsh, powershell, cmd
    float ui_text = 15.0f;       // interface text size at zoom 1 (13 = the chrome's design size)
    float sidebar_width = 268;   // design px, 44..480; under 160 = rail
    float sidebar_restore = 268; // width the rail toggle goes back to
    float spaces_share = 0.5f;   // spaces / agents split of the sidebar lists
    float panel_width = 368;     // right panel (Files / Changes), 280..900
    std::string agents_sort = "priority";  // or "space"
    std::vector<std::string> palette_recent;  // last 20 palette commands, newest first
    std::string terminal_font;   // font family; "" = JetBrains Mono (bundled)
    int terminal_weight = 500;   // terminal font weight (500: JetBrains Mono Medium)
    std::string ui_font;         // interface font family; "" = Geist (bundled)
    std::string language = "auto";  // "auto" (the system's) or an i18n code: "en", "zh-TW", "zh-CN", "ja"
    std::string appearance = "system";  // "system", "light", "dark" or "schedule"
    // "mac": three round buttons at the top left (the layout's traffic_lights); "windows": the usual
    // minimize, maximize and close at the top right.
    std::string window_buttons = "mac";
    // Translucent window (Settings > Look, where the system can blur behind the window): the
    // canvas, chrome and terminal backgrounds are drawn at `window_opacity` (0.3..1) over the
    // blurred desktop; cards, menus and dialogs stay solid.
    bool translucent = false;
    float window_opacity = 0.8f;
    std::string theme_dark = "midnight";
    std::string theme_light = "paper";
    // A layout is a look: each keeps its own dark and light theme (layout -> {dark, light}).
    // Without an entry the two above are used.
    std::map<std::string, std::pair<std::string, std::string>> layout_themes;
    float line_height = 1.0f;    // terminal cell height multiplier
    float cell_width = 1.0f;     // terminal cell width multiplier
    std::string sound_done;      // MP3 replacing the bundled sounds
    // macOS: the Option keys in terminals, "auto" | "on" | "off" | "left" | "right" (FR-40).
    std::string option_as_alt = "auto";
    std::string sound_blocked;
    std::string welcomed;        // "", "finished" or "skipped"
    std::string seen_version;    // What's new was shown for this version (once after an update)
    std::vector<std::string> folded_machines;  // machine headers folded in the sidebar
    std::vector<std::string> panels = {"files", "changes"};  // panel buttons in the tab bar
    Json agents_changed = Json::object();  // session id -> {s: state, at: ms since 1970}
    // On unless the file says "telemetry": false; turning it on again removes the key.
    bool telemetry = true;
    // How AgentDesk's own updates arrive: "auto" (not written to the file), "notify" or "off".
    std::string updates = "auto";
    // Focus mode (focus_mode.cpp): on across restarts, and how an agent that needs you is told
    // while it is on ("edge", "edge_sound" or "normal").
    bool focus_on = false;
    std::string focus_alerts = "edge_sound";
    // Stage (stage_layout.cpp): the strip's filter ("all", "needs_you", "working") and thumbnail
    // size ("s", "m", "l"), whether terminals without an agent status get thumbnails, and whether
    // an agent that starts needing you takes the stage by itself (off: the stage never changes
    // unless the person changes it). Read from Mission Control's keys when these are missing.
    std::string stage_filter = "all";
    std::string stage_size = "m";
    bool stage_shells = false;
    bool stage_auto_switch = false;
    // Inbox (inbox_layout.cpp): the card order ("newest" or "oldest") and the person's quick
    // answers per program (ui.json inbox_answers, only read: the file keeps what the person wrote).
    std::string inbox_order = "newest";
    ui::inbox::AnswerTable inbox_answers;
    std::vector<std::string> inbox_answer_errors;
    // The layout a toggle (stage.toggle, review.toggle) came from, to go back to on the second
    // press (toggle_layout).
    std::string layout_return;
    // Review: "agent" keeps showing the last agent's changes when the focus moves to a plain
    // shell; "focused" always follows the focused pane.
    std::string review_follow = "agent";
    // Timeline: the range last chosen (15m, 1h, 4h, 24h) and whether the time away is shaded.
    std::string timeline_range = "1h";
    bool timeline_since_left = true;
    // Appearance "schedule": light and dark by clock time or by the sun (appearance.cpp).
    ui::schedule::AppearanceSchedule appearance_schedule;
    // Tint by agent state (ambient.cpp): "off" or "subtle"; also a cool tint for finished agents.
    std::string ambient = "off";
    bool ambient_done = false;
    StyleSettings styles;  // Terminals' options, Fun layouts and Classic keys (style_layouts.hpp)
    PairSettings pair;     // Pair's setup choices and the pair shown (pair_layout.hpp)
    // First-use tips (layout_tips.cpp): on unless turned off; the cards already seen (layout names
    // and "focus").
    bool tips = true;
    std::vector<std::string> tips_seen;
};
// %AGENTDESK_DATA_DIR%, else %LOCALAPPDATA%\AgentDesk; created when missing.
std::filesystem::path data_dir();
// The person's home folder; empty when unknown. Moves `tmp` over `target` in one step; false when
// that failed, with the reason in `why`. An environment variable; empty when unset.
std::filesystem::path home_dir();
bool replace_file(const std::filesystem::path& tmp, const std::filesystem::path& target,
                  std::error_code* why = nullptr);
std::string env(const char* name);
// The folder agent-ui.exe is in (fonts\, sounds\, programs\, themes\, mods\ ship there).
std::filesystem::path exe_dir();
std::pair<std::string, std::string> layout_theme_pair(const Settings& st);
Settings load_settings();
float ui_text_factor(const Settings& s);
float ui_scale(const Settings& s);
extern std::string g_settings_problem;
using platform::read_file;
void save_settings(const Settings& s);

// ------------------------------------------------------------ layouts.cpp
// ------------------------------------------------------------------ layouts
// A layout is a tree of blocks (rows, columns, stacks; the sidebar, tab bar, panes, panel and
// status bar are blocks), parsed by libs/ui layout.hpp. Built-ins are workspace, terminals and
// mac; <data>\layouts\<name>.json adds one or replaces a built-in of that name. The person's
// clicks on a layout (sizes, shown/hidden, a stack's child, where a float sits) live apart from
// the file, in <data>\layouts\.state\<name>.json, so editing the file never loses them.
// AgentDesk's older files ({"sidebar", "tab_bar", "status_bar", "theme", "style", "font_size",
// "details"} and no tree) still load: read as the built-in of their style with those parts hidden
// (layout::from_legacy); the file itself is left as it is.
namespace lay = ui::layout;

struct LayoutSpec {
    std::string name;
    lay::Node file;  // as its file (or the built-in) has it
    lay::Node tree;  // with the person's clicks: what is drawn
    bool builtin = false;
    bool from_file = false;
    bool legacy = false;
    std::optional<bool> details;  // AgentDesk's own details pane (old files only)
    std::string error;            // the file is broken: the built-in shows meanwhile
    std::filesystem::file_time_type mtime{};
    // From the tree.
    std::string theme;         // a palette AgentDesk has, else "" (the person's theme)
    bool look_applies = true;  // false when the layout names a theme AgentDesk lacks
    std::string style;         // "", "terminals" or "mac": which renderers its blocks name
    std::optional<float> font_size;
    // The theme pair (dark, light) it was designed with: the file's "suggested_themes", else the
    // shipped table (ui::theme::builtin_suggestion). Only offered in Settings, never applied by itself.
    std::optional<std::pair<std::string, std::string>> suggested;
};
std::filesystem::path layouts_dir();
std::filesystem::path layout_state_path(const std::string& name);
void derive_layout(LayoutSpec& l);
void save_layout_state(const LayoutSpec& l);
std::vector<LayoutSpec> load_layouts(const Settings& st);
void write_example_mods();

// ------------------------------------------------------------ programs.cpp
// The program table (what a terminal runs: name, icon, colour) and small helpers the drawing
// files share.
extern std::filesystem::file_time_type g_programs_mtime;
std::string load_programs();
ui::Program program_of(const ui::SessionView& v);
ui::Program program_of_profile(const std::string& executable, const std::string& id);
const std::filesystem::path& program_icon_file(const ui::Program& p);
ImU32 hex_color(const std::string& hex, ImU32 fallback);
extern ui::ImageCache* g_program_images;
void program_icon(ImDrawList* dl, const ui::Program& p, ImVec2 min, float size, ImU32 color);
bool is_shell(const std::string& program);
bool is_shell_profile(const std::string& id);
std::string folder_name(const std::string& cwd);
bool path_within(const std::string& p, const std::string& dir);
std::string display_path(const std::string& cwd);
// A file of the data folder for messages, with this system's separator: layouts\a.json, layouts/a.json.
std::string data_file_text(const std::string& folder, const std::string& name);
std::string elapsed_since(const std::string& iso);
float text_clipped(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 col, const std::string& text,
                   float max_w);
ImU32 attention_color(Attention a);
Dir parse_dir(const std::string& s);

// ------------------------------------------------------------ commands.cpp
struct CommandInfo {
    const char* id;
    const char* label;  // English: also searched in the palette when another language is shown
    const char* key;    // its title in libs/ui/i18n/strings.csv
};

inline constexpr CommandInfo kCommands[] = {
    {"tab.new", "New terminal (tab)", "cmd.tab.new"},
    {"space.new", "New space (terminal)", "cmd.space.new"},
    {"agent.new", "Start a program... (Claude Code, Codex, ...)", "cmd.agent.new"},
    {"pane.split:right", "Split right", "cmd.pane.split.right"},
    {"pane.split:down", "Split down", "cmd.pane.split.down"},
    {"pane.zoom", "Zoom / unzoom pane", "cmd.pane.zoom"},
    {"pane.close", "Close pane (ends its terminal)", "cmd.pane.close"},
    {"app.picker", "Find a space or agent", "cmd.app.picker"},
    {"sidebar.rail", "Collapse / expand the sidebar", "cmd.sidebar.rail"},
    {"worktree.open", "Open worktree", "cmd.worktree.open"},
    {"worktree.remove", "Remove worktree", "cmd.worktree.remove"},
    {"machine.add", "Add machine", "cmd.machine.add"},
    {"panel:files", "Show / hide the Files panel", "cmd.panel.files"},
    {"app.welcome", "Welcome", "cmd.app.welcome"},
    {"app.whats_new", "What's new", "cmd.app.whats_new"},
    {"app.feedback", "Send feedback", "cmd.app.feedback"},
    {"tab.settle", "Settle tab (put it away, it keeps running)", "cmd.tab.settle"},
    {"tab.unsettle", "Bring back tabs put away", "cmd.tab.unsettle"},
    {"terminal.right_click:program", "Send right-clicks to the pane", "cmd.terminal.right_click.program"},
    {"terminal.right_click:menu", "Use the AgentDesk right-click menu", "cmd.terminal.right_click.menu"},
    {"layout.clone", "Duplicate layout", "cmd.layout.clone"},
    {"layout.reset", "Reset layout", "cmd.layout.reset"},
    {"mod.clone", "Duplicate mod", "cmd.mod.clone"},
    {"app.reset", "Reset to the default screen", "cmd.app.reset"},
    {"terminal.kill", "End the focused terminal and its sub-agents", "cmd.terminal.kill"},
    {"panel:changes", "Show / hide the Changes panel", "cmd.panel.changes"},
    {"pane.rename", "Rename pane", "cmd.pane.rename"},
    {"tab.rename", "Rename tab", "cmd.tab.rename"},
    {"space.rename", "Rename space", "cmd.space.rename"},
    {"tab.close", "Close tab (ends its terminals)", "cmd.tab.close"},
    {"space.close", "Close space (ends its terminals)", "cmd.space.close"},
    {"tab.move:left", "Move tab left", "cmd.tab.move.left"},
    {"tab.move:right", "Move tab right", "cmd.tab.move.right"},
    {"tab.next", "Next tab", "cmd.tab.next"},
    {"tab.prev", "Previous tab", "cmd.tab.prev"},
    {"space.next", "Next space", "cmd.space.next"},
    {"space.prev", "Previous space", "cmd.space.prev"},
    {"agent.next", "Next agent", "cmd.agent.next"},
    {"agent.prev", "Previous agent", "cmd.agent.prev"},
    {"pane.go:left", "Focus pane left", "cmd.pane.go.left"},
    {"pane.go:right", "Focus pane right", "cmd.pane.go.right"},
    {"pane.go:up", "Focus pane up", "cmd.pane.go.up"},
    {"pane.go:down", "Focus pane down", "cmd.pane.go.down"},
    {"pane.swap:left", "Swap pane left", "cmd.pane.swap.left"},
    {"pane.swap:right", "Swap pane right", "cmd.pane.swap.right"},
    {"pane.swap:up", "Swap pane up", "cmd.pane.swap.up"},
    {"pane.swap:down", "Swap pane down", "cmd.pane.swap.down"},
    {"terminal.search", "Find in terminal", "cmd.terminal.search"},
    {"worktree.new", "New git worktree", "cmd.worktree.new"},
    {"session.interrupt", "Send Ctrl+C to the focused session", "cmd.session.interrupt"},
    {"session.stop", "Stop the focused session", "cmd.session.stop"},
    {"session.force_stop", "Force stop the focused session", "cmd.session.force_stop"},
    {"session.restart", "Restart: new session in the same folder", "cmd.session.restart"},
    {"sidebar.toggle", "Show / hide sidebar", "cmd.sidebar.toggle"},
    {"details.toggle", "Show / hide details", "cmd.details.toggle"},
    {"app.palette", "Command palette", "cmd.app.palette"},
    {"app.settings", "Settings", "cmd.app.settings"},
    {"app.help", "Keyboard shortcuts", "cmd.app.help"},
    {"app.zoom_in", "Zoom in", "cmd.app.zoom_in"},
    {"app.zoom_out", "Zoom out", "cmd.app.zoom_out"},
    {"app.zoom_reset", "Reset zoom", "cmd.app.zoom_reset"},
    {"app.keys", "Edit keys.json", "cmd.app.keys"},
    {"layout.switch", "Next layout", "cmd.layout.switch"},
    {"mods.reload", "Reload mods and layouts", "cmd.mods.reload"},
    {"mods.folder", "Open the mods folder", "cmd.mods.folder"},
    {"app.exit_all", "Exit and stop all sessions", "cmd.app.exit_all"},
    {"focus.toggle", "Focus mode: one terminal, nothing else", "cmd.focus.toggle"},
    {"stage.toggle", "Stage: one agent big, the others live below (again: back)", "cmd.stage.toggle"},
    {"stage.next", "Stage: next agent on stage", "cmd.stage.next"},
    {"stage.prev", "Stage: previous agent on stage", "cmd.stage.prev"},
    {"stage.back", "Stage: swap back to the agent before", "cmd.stage.back"},
    {"stage.filter:all", "Stage: show all agents in the strip", "cmd.stage.filter.all"},
    {"stage.filter:needs_you", "Stage: show agents that need you", "cmd.stage.filter.needs_you"},
    {"stage.filter:working", "Stage: show working agents", "cmd.stage.filter.working"},
    {"stage.size:s", "Stage: small thumbnails", "cmd.stage.size.s"},
    {"stage.size:m", "Stage: medium thumbnails", "cmd.stage.size.m"},
    {"stage.size:l", "Stage: large thumbnails", "cmd.stage.size.l"},
    {"stage.auto_switch", "Stage: let an agent that needs you take the stage (on / off)", "cmd.stage.auto_switch"},
    {"stage.shells", "Stage: thumbnails for plain terminals too (on / off)", "cmd.stage.shells"},
    {"inbox.toggle", "Inbox: every agent waiting for you, with its question (again: back)", "cmd.inbox.toggle"},
    {"inbox.order:newest", "Inbox: newest waiting first", "cmd.inbox.order.newest"},
    {"inbox.order:oldest", "Inbox: longest waiting first", "cmd.inbox.order.oldest"},
    {"inbox.unsnooze", "Inbox: show snoozed cards again", "cmd.inbox.unsnooze"},
    {"garden.toggle", "Garden: your agents as little creatures", "cmd.garden.toggle"},
    {"review.toggle", "Review: show the agent's changes beside it (again: back)", "cmd.review.toggle"},
    {"pair.toggle", "Pair: two agents side by side, one prompt for both (again: back)", "cmd.pair.toggle"},
    {"pair.swap", "Pair: swap the left and right agents", "cmd.pair.swap"},
    {"pair.close", "Pair: stop pairing (both terminals keep running)", "cmd.pair.close"},
    {"review.next_file", "Review: next changed file", "cmd.review.next_file"},
    {"review.prev_file", "Review: previous changed file", "cmd.review.prev_file"},
    {"review.refresh", "Review: read the changes again", "cmd.review.refresh"},
    {"timeline.toggle", "Timeline: what each agent did and when", "cmd.timeline.toggle"},
    {"timeline.range:15m", "Timeline: last 15 minutes", "cmd.timeline.range.15m"},
    {"timeline.range:1h", "Timeline: last hour", "cmd.timeline.range.1h"},
    {"timeline.range:4h", "Timeline: last 4 hours", "cmd.timeline.range.4h"},
    {"timeline.range:24h", "Timeline: last 24 hours", "cmd.timeline.range.24h"},
    // Theme features (theme_commands.cpp).
    {"appearance:system", "Appearance: System", "cmd.appearance.system"},
    {"appearance:light", "Appearance: Light", "cmd.appearance.light"},
    {"appearance:dark", "Appearance: Dark", "cmd.appearance.dark"},
    {"appearance:schedule", "Appearance: Schedule", "cmd.appearance.schedule"},
    {"appearance.toggle", "Toggle light / dark", "cmd.appearance.toggle"},
    {"theme.suggested", "Use the layout's suggested themes", "cmd.theme.suggested"},
    {"theme.ambient:off", "Tint by agent state: Off", "cmd.theme.ambient.off"},
    {"theme.ambient:subtle", "Tint by agent state: Subtle", "cmd.theme.ambient.subtle"},
    {"theme.new", "New theme...", "cmd.theme.new"},
    {"theme.edit", "Edit current theme...", "cmd.theme.edit"},
    {"theme.folder", "Open the themes folder", "cmd.theme.folder"},
    // layout options and keyboard tools
    {"pane.split:auto", "Split along the longer side", "cmd.pane.split.auto"},
    {"terminals.resize_mode", "Resize panes with the keyboard", "cmd.terminals.resize_mode"},
    {"terminals.gaps", "Terminals: gaps off / on", "cmd.terminals.gaps"},
    {"terminals.corners", "Terminals: square / round corners", "cmd.terminals.corners"},
    {"classic.menu", "Classic: open the menu bar", "cmd.classic.menu"},
    {"classic.effects", "Classic: screen effects off / light / full", "cmd.classic.effects"},
    {"layout.tips", "Tips for this layout", "cmd.layout.tips"},
};
bool known_command(std::string_view name);

// ------------------------------------------------------------ git_cache.cpp
// ------------------------------------------------------------------ git facts per folder
// The checkout's top, its common dir (worktrees), the branch and ahead/behind of upstream, for
// the sidebar's spaces. One background thread runs git for queued folders; a second watches each
// local repo's git folder, so a commit or checkout made outside shows at once. Facts are asked
// again every 60 s, but only while the window is in front.

// Calls another machine's agent-host (fs.list, fs.read, git.run). Runs on a worker thread;
// returns the result, or nullopt when the machine did not answer.
using RemoteCall =
    std::function<std::optional<Json>(const std::string& machine, const std::string& method, const Json& params)>;
// git `args` in `cwd` on `machine` through its agent-host's git.run (it adds its own safety
// switches and -C). Not started when the machine did not answer.
host::ToolResult remote_git(const RemoteCall& remote, const std::string& machine, const std::string& cwd,
                            const std::vector<std::wstring>& args);

struct GitInfo {
    bool repo = false;
    std::string top;         // checkout top (a worktree's own folder)
    std::string common_top;  // main checkout's top (differs for a linked worktree)
    std::string common_dir;  // the repo's own git folder (`git rev-parse --git-common-dir`)
    bool worktree = false;
    std::string branch;      // "HEAD" when detached
    int ahead = 0;
    int behind = 0;
    // Uncommitted changes, only for folders asked for with GitCache::with_changes (Pair's headers,
    // Inbox's cards):
    // files changed (untracked ones included) and lines added and removed; files -1 until known.
    int changed_files = -1;
    int lines_added = 0;
    int lines_removed = 0;
};

class GitCache {
public:
    GitCache();
    ~GitCache();
    GitCache(const GitCache&) = delete;
    GitCache& operator=(const GitCache&) = delete;

    // Another machine's folders: git through its agent-host (git.run), set by the app.
    RemoteCall remote;
    // Called on the worker thread when a folder's facts came in: the window draws them (set by the app).
    std::function<void()> wake;

    // Cached facts for `dir` on `machine` ("" = here; empty until the first answer); schedules a
    // refresh when stale.
    GitInfo get(const std::string& dir, const std::string& machine = {});
    // The same, with the folder's uncommitted change counts kept up to date from now on.
    GitInfo with_changes(const std::string& dir, const std::string& machine = {});
    // Ask again soon (a command or an agent turn ended: a checkout or commit may have happened).
    void invalidate(const std::string& dir);
    // `dir` and every other folder in its repo (a commit there moves their ahead/behind too).
    void invalidate_repo(const std::string& dir, const std::string& machine = {});
    // The window is in front: the 60 s fallback runs only then.
    void set_active(bool active) { active_ = active; }

private:
    struct Entry {
        GitInfo info;
        Clock::time_point at{};
        bool queued = false;
        bool changes = false;      // count the uncommitted changes too (with_changes)
        Clock::time_point used{};  // last asked for by the UI
    };

    // Entries are keyed by "<machine>|<dir>", or just <dir> on this computer.
    static std::string key_of(const std::string& dir, const std::string& machine);
    static std::string machine_of(const std::string& key);
    static std::string dir_of(const std::string& key);

    // Local repos' git folders are watched for changes (a change notification on Windows, the
    // files' times on macOS). A change looks again at every folder of that repo; folders no longer
    // asked about for 10 minutes stop being watched.
    void watch_loop(std::stop_token st);

    static std::string trim(std::string s);

    GitInfo query(const std::string& key, bool changes);

    void run(std::stop_token st);

    std::mutex mutex_;
    std::condition_variable_any cv_;
    std::deque<std::string> queue_;
    std::map<std::string, Entry> entries_;
    std::atomic<bool> active_{true};
    // What wakes the watcher, per system (win/git_cache_win.cpp, macos/git_cache_macos.cpp).
    struct Watch;
    struct WatchDeleter {
        void operator()(Watch* p) const noexcept;
    };
    static Watch* new_watch();
    void wake_watcher();
    std::unique_ptr<Watch, WatchDeleter> watch_;  // before the threads that use it
    std::jthread worker_;
    std::jthread watcher_;
};

// ------------------------------------------------------------ side_panels.cpp
// ------------------------------------------------------------------ Files / Changes panels
// Both panels follow the focused pane's live folder, refresh every 10 s and when the folder
// changes on disk, and never write under .git while reading. Git and file reads run on one
// worker thread.
class SidePanels {
public:
    struct FileEntry {
        std::string name;
        bool dir = false;
    };
    struct Change {
        char letter = 'M';
        std::string path;  // relative to the repo top, '/' separators
        int add = 0;
        int del = 0;
        bool binary = false;
        bool untracked = false;
    };
    struct DiffRow {
        enum Kind { kContext, kAdd, kDel, kHunk, kOther } kind = kContext;
        int number = 0;
        std::string text;
    };

    SidePanels() : worker_([this](std::stop_token st) { run(st); }) {}
    ~SidePanels();
    SidePanels(const SidePanels&) = delete;
    SidePanels& operator=(const SidePanels&) = delete;

    // Folders on another machine go through its agent-host (fs.list, fs.read, git.run).
    RemoteCall remote;
    // Called on the worker thread when a read finished or a watched folder changed: the window draws
    // it, or asks for it (set by the app).
    std::function<void()> wake;

    std::mutex mutex;  // guards everything below
    // Files
    std::string files_root;
    std::string files_machine;  // "" = this computer
    std::set<std::string> expanded;                  // relative folder paths ("" = root)
    std::map<std::string, std::vector<FileEntry>> listing;
    std::map<std::string, char> marks;               // relative file path (lower case) -> A/M/D/U
    std::string files_error;
    bool files_loading = false;
    bool files_limited = false;
    std::string preview_path;  // relative; empty = tree
    std::string preview_text;
    std::string preview_message;
    // Selection in the read-only preview: (line, byte) ends; line -1 = none.
    int sel_line_a = -1;
    std::size_t sel_byte_a = 0;
    int sel_line_b = -1;
    std::size_t sel_byte_b = 0;
    bool sel_dragging = false;
    // Changes
    std::string changes_cwd;
    std::string changes_machine;
    std::string repo_top;
    bool not_repo = false;
    std::vector<Change> changes;
    bool changes_more = false;
    std::string changes_error;
    bool changes_loading = false;
    std::string open_diff;  // path of the open file
    bool user_closed = false;
    std::vector<DiffRow> diff;
    std::string diff_message;
    std::string commit_note;
    bool committing = false;
    char commit_msg[512] = {};

    // Called every frame with the current folder; refreshes when it changed or every 10 s.
    void track_files(const std::string& root, const std::string& machine = {});
    void track_changes(const std::string& cwd, const std::string& machine = {});
    void toggle_folder(const std::string& rel);
    void open_file(const std::string& rel);
    void close_preview();
    void select_change(const std::string& path);
    void commit();
    // Read the changes again on the next track_changes (an agent's turn ended, or Refresh).
    void refresh_changes() {
        std::lock_guard lock(mutex);
        changes_at_ = {};
    }

private:
    static constexpr std::size_t kPerFolder = 500;
    static constexpr std::size_t kTotal = 5000;

    // Hidden and system files included, only .git skipped, folders first then by name.
    std::pair<std::vector<FileEntry>, bool> list_folder(const std::string& mc, const std::string& root,
                                                        const std::string& rel, bool* failed = nullptr);

    // git in `cwd`, here or on machine `mc` (its agent-host runs it with the same switches).
    host::ToolResult git_run(const std::string& mc, const std::string& cwd, std::vector<std::wstring> args);
    std::string git_out(const std::string& mc, const std::string& cwd, std::vector<std::wstring> args,
                        bool* ok = nullptr);
    std::string top_of(const std::string& mc, const std::string& cwd);
    // porcelain v1 -z: "XY path\0"
    std::vector<std::pair<std::string, std::string>> status(const std::string& mc, const std::string& top, bool* ok);
    // Changes list letter: conflicts (U) first, then D, A, M.
    static char letter_of(const std::string& xy);
    // Files tree mark: added first, then U, D, M.
    static char file_mark_of(const std::string& xy);

    void load_files(const std::string& mc, const std::string& root, std::set<std::string> folders,
                    const std::string& preview);

    bool read_text(const std::string& mc, const std::string& path, std::string& out, std::string& message);

    void load_preview(const std::string& mc, const std::string& root, const std::string& rel);

    void load_changes(const std::string& mc, const std::string& cwd, std::string open, bool closed);

    static std::string untab(const std::string& s);
    static std::string cut(std::string s);

    void load_diff(const std::string& mc, const std::string& top, const Change& c);

    // A recursive change notification on the watched folder (150 ms batching), for as long as a
    // panel is drawn. All but folder_changed() are called with `mutex` held.
    void watch(const std::string& dir);
    bool shown(Clock::time_point& last);         // a panel is drawn; true when it was closed until now
    [[nodiscard]] std::string to_watch() const;  // empty: no panel is open
    static bool due(Clock::time_point last, std::atomic<bool>& changed);  // whether to read again
    void folder_changed();                                                // from the worker

    enum class Panel { kFiles, kChanges };
    // Called with `mutex` held (from the public calls above).
    void post(Panel panel, std::function<void()> fn);
    // A task that threw (a name that does not convert, an answer of an unexpected shape): its
    // panel says so and stops loading, and the worker goes on.
    void task_failed(Panel panel, const char* what);

    void run(std::stop_token st);

    std::map<std::string, std::pair<std::set<std::string>, std::string>> files_contexts_;
    Clock::time_point files_at_{};
    Clock::time_point changes_at_{};
    // A panel on screen is drawn at least once a second; one not drawn for this long is closed.
    static constexpr std::chrono::seconds kShownLately{3};
    Clock::time_point files_shown_{};
    Clock::time_point changes_shown_{};
    Clock::time_point watched_until_{};
    bool watching_ = false;  // the worker has a folder under watch; with `mutex`
    std::atomic<bool> files_changed_{false};
    std::atomic<bool> changes_changed_{false};
    std::string watch_dir_;
    struct Task {
        Panel panel = Panel::kFiles;
        std::function<void()> fn;
    };
    std::deque<Task> tasks_;
    std::condition_variable_any cv_;
    std::jthread worker_;
};
}  // namespace detail

// ------------------------------------------------------------------ state
struct ViewState {
    ui::TerminalView view;
    bool focus_next = false;
};

struct Toast {
    std::string title;
    std::string body;
    std::string session;
    ImU32 color = 0;
    Clock::time_point until;
};

enum class LaunchTarget { kTab, kSpace, kSplitRight, kSplitDown };

struct Placement {
    std::string machine;  // "" = this PC
    std::string session;
    LaunchTarget target = LaunchTarget::kTab;
    int space = -1;
    std::string space_id;  // the space by id: indices move while the create is pending
    std::string split_of;
    std::string replace;  // restart in place
    std::string space_name;
    std::string pair_side;  // "left" / "right": one side of a pair being started (pair_layout.cpp)
};

struct WorktreeEntry {
    std::string path;
    std::string branch;  // empty: detached
    bool main = false;
    long long time = 0;  // last commit (unix seconds)
    std::string age;     // "5m", "3h", "2d", "4mo"
};

struct Remote {
    MachineConfig cfg;
    std::shared_ptr<ui::HostClient> host;  // shared: the panel worker may hold it during a request
};

namespace detail {
inline constexpr char kTestNotice[] = "test";  // the tag of the one Settings sends
void post_system_notice(App::State& s, ui::PostedNotices::Notice notice);
}

struct App::State {
    AppConfig config;
    std::unique_ptr<ui::HostClient> host;           // this PC
    std::vector<Remote> remotes;                    // other machines over ssh
    std::mutex remotes_mutex;                       // remotes is replaced on the UI thread, read by the panel worker
    std::map<std::string, std::string> machine_of;  // session id -> machine name ("" here)
    std::string launch_machine;
    Settings settings;
    ui::Keymap keymap;
    std::vector<std::string> keymap_errors;
    std::filesystem::file_time_type keys_mtime{};
    Clock::time_point keys_checked{};
    ui::FontSet fonts;
    float dpi = 1.0f;
    // Appearance "schedule": appearance.toggle shows the other look until the next switch.
    std::optional<std::chrono::system_clock::time_point> schedule_override_until;
    bool schedule_override_light = false;
    bool window_focused = true;
    // This frame's round window buttons (traffic_lights_input): where they start and the pointer.
    struct TrafficLights {
        bool shown = false;
        ImVec2 at{};
        bool group_hovered = false;
        int held = -1;  // 0 close, 1 minimize, 2 zoom
    } lights;
    std::atomic<bool> exit_now{false};  // also set by shutdown_host's answer (a HostClient thread)
    // Updates and Privacy.
    std::optional<Clock::time_point> updates_asked;  // Settings asked for an update check (polls while set)
    bool show_data = false;                          // Privacy shows what telemetry would send
    std::optional<std::string> update_dismissed;     // the version whose update notice was closed
    std::optional<std::string> core_update_error_dismissed;  // the agent-host update error closed
    std::string noted_host;                          // host instance whose version updates.cpp has
    bool was_connected = false;
    bool window_opened = false;
    Clock::time_point observed_at{};
    ImFont* report_font = nullptr;  // JetBrains Mono for the telemetry report lines

    ui::Workspace ws;
    std::set<std::string> hidden;  // sessions the user closed the pane of (still running)
    std::set<std::string> known;   // placed, hidden, or deliberately skipped
    // Terminals with a pane come back after a restart (session.keep; sync_keep in sessions.cpp):
    // those that had one a frame ago, and when each one's host was last told.
    std::set<std::string> with_pane;
    std::map<std::string, Clock::time_point> keep_told;
    bool doc_loaded = false;
    std::string last_doc;
    Clock::time_point doc_dirty_at{};
    bool doc_dirty = false;
    std::string last_sent_doc;

    std::map<std::string, ViewState> views;
    ui::AttentionTracker attention;
    std::map<std::string, std::string> prev_process_state;
    std::map<std::string, Clock::time_point> launched_here;
    // Created by this window but not yet in the host's session list (the create reply comes
    // before the next list refresh): kept in the layout for a while.
    std::map<std::string, Clock::time_point> awaiting_list;
    std::deque<Toast> toasts;
    // System notifications posted by this run, and the reasons already told (each once).
    ui::PostedNotices posted_notices{
        "agentdesk-" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count())};
    std::set<std::string> notice_reasons_told;
    std::vector<std::string> agent_order;
    std::string peek;  // sub-agent shown in the floating peek window
    std::unique_ptr<ui::ModHost> mods;
    std::vector<std::string> pending_mod_commands;
    std::vector<LayoutSpec> layouts;
    std::map<std::string, std::string> last_agent_state;  // for mod events
    Clock::time_point next_tick{};
    [[nodiscard]] const LayoutSpec& layout() const {
        for (const auto& l : layouts)
            if (l.name == settings.layout)
                return l;
        return layouts.front();
    }
    LayoutSpec& layout() {
        return const_cast<LayoutSpec&>(std::as_const(*this).layout());
    }
    ui::layout::Placement placed;  // the shown layout, as this frame drew it
    struct LayoutDrag {
        std::string container;
        int index = 0;
        ui::layout::Axis axis = ui::layout::Axis::kRow;
    };
    std::optional<LayoutDrag> layout_drag;  // a layout separator held down

    std::mutex placements_mutex;
    std::vector<Placement> placements;      // completed creates waiting for the UI thread
    std::vector<std::string> async_errors;  // from worker callbacks

    // per-frame
    std::vector<std::shared_ptr<ui::RemoteSession>> sessions;
    std::map<std::string, ui::SessionView> views_by_id;
    std::map<std::string, std::shared_ptr<ui::RemoteSession>> by_id;
    ui::Rect pane_area{};
    ui::PaneMetrics pane_metrics;  // of the panes last drawn: what a new terminal's size is worked out from
    bool started_dev = false;
    std::size_t next_dev_command = 0;
    Clock::time_point next_dev_at{};
    std::size_t next_input = 0;  // --input step
    Clock::time_point input_at{};
    bool input_shot_wait = false;
    std::optional<ImVec2> input_mouse;  // last scripted mouse position, re-applied every frame
    int input_up = -1;                  // button to release on a later frame (a real click spans frames)
    int input_clicks_left = 0;          // dblclick: the second press
    Clock::time_point input_shot_since{};

    // overlays
    bool show_palette = false;
    char palette_buf[256] = {};
    int palette_sel = 0;
    bool show_help = false;
    bool show_settings = false;
    bool show_exit = false;
    std::string exit_error;     // guarded by placements_mutex (shutdown_host answers on its thread)
    bool exit_pending = false;  // "Stop all and exit" sent, no answer yet; guarded by placements_mutex
    bool show_close_notice = false;
    bool show_launcher = false;
    LaunchTarget launch_target = LaunchTarget::kTab;
    std::string launch_split_of;
    char launch_cwd[512] = {};
    char launch_name[128] = {};
    int launcher_sel = 0;
    std::string launch_error;
    bool launch_busy = false;
    bool show_rename = false;
    std::string rename_kind;  // tab, space, pane
    std::string rename_target;
    char rename_buf[128] = {};
    bool rename_open = false;   // the prompt is showing
    bool rename_close = false;  // close it on the next frame (rename pressed again)
    bool show_worktree = false;
    char wt_repo[512] = {};
    char wt_branch[128] = {};
    int wt_profile = 0;
    std::string wt_error;
    bool wt_busy = false;
    bool open_popup_next = false;
    std::string popup_to_open;
    // chrome
    GitCache git;
    std::unique_ptr<SidePanels> panels = std::make_unique<SidePanels>();
    std::set<std::string> folded_machines;
    ImFont* base_ui = nullptr;  // the bundled interface fonts (Geist), restored when ui_font is cleared
    ImFont* base_ui_medium = nullptr;
    ImFont* base_ui_bold = nullptr;
    struct TabWheel {
        float acc = 0;
        int steps = 0;
        Clock::time_point last{}, switched{};
    } tab_wheel;
    std::set<std::string> folded_groups;
    std::set<std::string> folded_agents;
    // Each agent's last state and when it changed (ms since 1970), kept across restarts in
    // ui.json (agents_changed).
    struct Changed {
        std::string s;
        long long at = 0;
    };
    std::map<std::string, Changed> changed;
    bool changed_loaded = false;
    std::map<std::string, bool> busy_terminal;  // a command or an agent turn running
    std::string spaces_revealed;                // active space last brought into view
    int spaces_revealed_at = -1;
    float spaces_list_h = 0;
    int drag_space = -1;
    int drag_tab = -1;
    std::string drag_pane;          // pane being dragged by its grip
    ImVec2 drag_pane_from{};
    std::map<std::string, ui::Rect> pane_rects;  // panes of the shown tab, this frame
    float tab_scroll = 0;
    std::vector<std::string> hidden_tabs;  // tab ids the menu of tabs out of view lists
    ImVec2 hidden_tabs_at{};               // its top corner on the side of its pill
    bool hidden_tabs_left = false;
    bool show_confirm = false;
    bool show_picker = false;
    char picker_buf[256] = {};
    int picker_sel = -1;
    bool picker_reset = true;
    bool picker_earlier = false;
    char help_buf[128] = {};
    std::string settings_section;
    bool settings_open = false;
    // The Settings page being drawn: the open card, whose background is painted under its rows once
    // its height is known, and the row in progress.
    struct SettingsLayout {
        ImDrawListSplitter layers;
        bool card = false;
        bool first_row = false;    // of the card: no line above it
        bool first_group = false;  // of the page: no gap above it
        ImVec2 card_at{};
        float card_w = 0;
        float inset = 0;  // the padding of the block in progress
        float row_end = 0;
        float row_x = 0;
    } settings_layout;
    // The movable windows (float_window.cpp).
    struct FloatWindows {
        struct Shown {
            int frame = -1;  // the last one it was drawn in
            float height = 0;
            bool focused = false;
            // Focused in the frame before as well: the Esc that closes a dialog over it gives it
            // the focus at once and must not close it too.
            bool takes_keys = false;
        };
        std::map<std::string, Shown> shown;
        ui::float_window::Places places;  // where each was dropped
        bool places_read = false;
        ui::float_window::Drag drag;
        std::string raise;    // the one to bring to the front
        std::string due;      // `raise` as this frame's drawing began
        ui::float_window::Holders held;  // who had the keyboard
        ui::float_window::Handback handback;
        int preview_keys = -1;  // the last frame the file preview had the keyboard (Ctrl+A, Ctrl+C)
        // The person went to a terminal (an agent, a note, a pane): it gets the keyboard, also
        // from a window that has it.
        bool jump = false;
        bool close_asked = false;  // a "close" shortcut pressed in the window in use
        std::string current;  // between begin_float and end_float
    } floats;
    bool show_welcome = false;
    bool welcome_open = false;
    bool welcome_panels_seen = false;
    bool welcome_copied = false;
    bool whats_new_open = false;
    bool feedback_open = false;
    char feedback_buf[4096] = {};
    std::string feedback_note;
    int welcome_page = 0;
    bool show_machine_add = false;
    std::vector<std::pair<std::string, std::string>> ssh_hosts;  // alias, what it reaches
    // Add a machine: target -> "adding" or why it could not be added.
    std::map<std::string, std::string> machine_add_state;
    std::set<std::string> machine_add_pending;  // needs the person to answer something first
    std::string machine_add_copied;
    char machine_buf[256] = {};
    std::string confirm_title, confirm_detail, confirm_ok, confirm_command;
    std::string mod_confirm;  // Settings > Mods: the mod whose "turn on?" warning is showing
    std::string settings_tab;  // tab to select when the settings window opens
    bool show_worktree_open = false;
    std::vector<WorktreeEntry> worktree_list;
    std::string worktree_not_repo;  // Open worktree outside git: the folder (shown in the dialog)
    std::string worktree_machine;  // machine the listed worktrees are on
    char wt_filter[128] = {};
    int wt_sel = 0;
    std::vector<std::string> chord_commands;  // window chords Windows reserves (main.cpp), run next frame
    // Commands raised while the layout draws (pane header buttons, pane and window menus, a
    // terminal's bound keys, the tab bar) wait until it is drawn: closing a pane can erase the
    // tab or space being drawn, and layout.reset / mods.reload replace the layout in use.
    struct DeferredCommand {
        std::string cmd;
        bool person = true;
        std::string focused;  // the focused session when it was raised (it ran with that focus)
    };
    bool defer_commands = false;
    std::vector<DeferredCommand> deferred_commands;
    ui::ImageCache program_images;  // the program icons (programs\icons), as textures
    std::unique_ptr<ui::TerminalImages> terminal_images;  // what programs show in their terminals
    // The AgentDesk Mac layout (mac_layout.cpp): the open menu and where each menu opens, whether
    // the window fills the desktop, and each Dock tile's current magnification (by DockItem::key).
    struct MacState {
        int menu = -1;                // ui::mac::Menu, -1: none open
        std::vector<ImVec2> menu_at;  // where each menu's dropdown opens, this frame
        bool keyed = false;           // the open menu was moved through with the keyboard
        bool fill = false;
        std::map<std::string, float> scale;
    } mac;
    // The terminals this frame drew (draw_pane adds them) and the ones the last frame drew: what
    // the person can see, for update_attention. A Stage thumbnail does not count.
    std::set<std::string> drawn_sessions;
    std::set<std::string> visible_sessions;
    // Focus mode (focus_mode.cpp; on/off is Settings::focus_on): its tree, the edge glow and the
    // pane header that fades in at the top.
    struct FocusState {
        LayoutSpec layout;  // the built-in "focus" tree, made on first use
        Clock::time_point glow_at{};
        ImU32 glow_color = 0;
        int glow_peak = 0;
        ui::focus::HeaderReveal header;
    } focus_mode;
    // A terminal's last screen lines for a thumbnail or card (Stage's filmstrip, Inbox's cards;
    // screen_tail_of), worked out again only when its screen changed and at most 4 times a second.
    // Display only.
    struct ScreenTail {
        std::uint64_t seq = 0;
        std::uint64_t generation = 0;
        bool filled = false;
        int lines = 0;
        Clock::time_point at{};
        std::vector<ui::mission::TailLine> tail;
    };
    std::map<std::string, ScreenTail> screen_tails;
    bool tails_pending = false;  // this frame: a tail waits for its next refresh (cleared in App::frame)
    // Stage (stage_layout.cpp): what was on stage, the order agents were first seen in (the strip's
    // stable order), who needed the person last frame (to spot a new one), the strip's scroll and
    // each thumbnail's eased position, the swap fade and the last key or click.
    struct StageState {
        ui::stage::History history;
        std::string shown;  // on stage last frame
        std::map<std::string, long long> first_seen;
        long long seen_next = 0;
        std::map<std::string, Attention> last_att;
        std::map<std::string, double> blocked_at;  // tok::now_ms() when it started needing you
        std::map<std::string, ui::tokens::Tween> slot;
        ui::tokens::Tween scroll_anim;
        float scroll = 0;
        double swap_at = -1.0;  // tok::now_ms() of the last swap (the stage fades in)
        double input_at = 0;    // tok::now_ms() of the last key or click
        // This frame's model, worked out by the bar (drawn first) for the stage and the strip.
        struct Thumb {
            Attention att = Attention::kNone;
            bool unreachable = false;
            bool shell = false;  // a terminal without an agent status (stage_shells)
            int kids = 0;        // live sub-agents
        };
        std::map<std::string, Thumb> thumbs;  // every agent (and shell) that could have a thumbnail
        std::vector<std::string> ring;        // all of them in their stable order (next / previous)
        std::vector<std::string> order;       // the strip: filtered, left to right, without the stage
        int blocked = 0, working = 0;         // counts for the filter buttons (without the stage)
        bool animating = false;
    } stage;
    // The Inbox layout (inbox_layout.cpp): the selected card, the queue's scroll and whether it
    // holds the keyboard, the reply being typed, snoozed cards, each card's eased position and
    // cards on their way out. Their screen lines come from the shared cache (screen_tail_of).
    struct InboxState {
        std::string selected;
        int selected_at = -1;          // its place last frame (the next card takes it when it goes)
        std::map<std::string, double> sent;  // an answer or reply went out (tok::now_ms()): "Sent"
        float scroll = 0;
        bool queue_focus = false;      // the queue's keys apply (it was clicked, or Inbox just opened)
        bool take_keyboard = false;    // next frame: take the keyboard from a terminal for the queue
        bool reply_focus_next = false; // next frame: put the caret in the selected card's reply
        bool reply_active = false;     // the reply field holds the keyboard (last frame)
        std::string reply_for;         // whose card the reply text belongs to
        char reply[1024] = {};
        std::map<std::string, ui::inbox::Snooze> snoozed;
        std::map<std::string, float> top;  // each card's eased top, relative to the list
        // A card that went away (answered, snoozed, dismissed): drawn sliding out for a moment.
        struct Ghost {
            std::string id;
            std::string title;
            std::string line;
            ui::Program program;
            bool done = false;
            float top = 0;
            float h = 0;
            double since = 0;  // tok::now_ms() when it left
        };
        std::vector<Ghost> leaving;
        std::map<std::string, Ghost> shown;  // last frame's cards, to make ghosts from
        bool animating = false;   // a card's lines held back: come back soon
        int drawn_frame = -10;    // the ImGui frame that last drew the queue (a gap: just shown)
        double zero_since = -1;   // when the queue last became empty (the Inbox zero animation)
        Clock::time_point answers_checked{};
        std::filesystem::file_time_type answers_mtime{};
    } inbox;
    // The Review layout (review_layout.cpp): whose changes show, and that agent's state last frame
    // (a turn ending, Working to anything else, reads the changes again).
    struct ReviewState {
        std::string target;
        std::string target_state;
        float list_size = 0;  // the list / diff splitter as the person dragged it (real px; 0: default)
        bool was_committing = false;
        std::string committing_msg;  // the message of the commit under way
        std::string committed;       // "Committed ..." after one went through (until the folder changes)
        std::string shown_diff;      // the open file last frame: the list scrolls to a new one
    } review;
    // The Timeline overlay (timeline.cpp): each machine's state history from its agent-host
    // (session.timeline), asked for while the overlay or a timeline block shows.
    struct TimelineMachine {
        std::vector<ui::timeline::HostSession> sessions;  // times already in this computer's clock
        bool asked = false;      // a request is out
        bool answered = false;   // at least one answer came
        bool unsupported = false;  // its agent-host does not know session.timeline
        std::string error;       // the last request failed (kept data stays)
        long long last_ok_ms = 0;  // when it last answered (this computer's clock)
        long long offset_ms = 0;   // this computer's clock minus the host's (from its now_ms)
        Clock::time_point fetched{};
        long long fetched_since = 0;  // the earliest time the last request covered (this computer's clock)
    };
    struct TimelineState {
        bool open = false;
        bool showing = false;  // a timeline block drew this frame (reset when the overlay's turn comes)
        bool shown = false;    // the overlay or a block showed in the last frame
        long long end_ms = 0;            // the right edge when panned back; 0 = now
        std::map<std::string, TimelineMachine> machines;  // "" = this computer
        // Answers from HostClient worker threads, picked up by the UI thread.
        struct Inbox {
            std::mutex mutex;
            std::vector<std::tuple<std::string, Json, std::string, long long>> answers;  // machine, result, error, at
        };
        std::shared_ptr<Inbox> inbox = std::make_shared<Inbox>();
        std::optional<long long> left_at_ms;  // the window last lost focus (this run only)
        std::string selected;
        bool focus_list = false;
    } timeline;
    StyleUi styles;  // the resize mode, agent state changes, Classic (style_layouts.hpp)
    PairUi pair;     // the Pair layout (pair_layout.cpp)
    // First-use tips (layout_tips.cpp).
    struct LayoutTips {
        std::string open_key;   // the card shown now ("" none)
        std::string request;    // a card to open once no other popup is open
        std::string shown_key;  // the card of what is on screen, and since when
        Clock::time_point shown_since{};
    } layout_tips;

    // ---------------------------------------------------------------- helpers
    // The UI document (spaces, tabs, panes) changed: persist() sends it to the host soon.
    void doc_changed() {
        doc_dirty = true;
        doc_dirty_at = Clock::now();
    }
    [[nodiscard]] std::string title_of(const ui::SessionView& v) const {
        if (!v.name.empty())
            return v.name;
        return program_of(v).name;
    }
    [[nodiscard]] std::string pane_title(const std::string& id) const {
        const auto loc = ws.find(id);
        if (loc.space >= 0) {
            const auto& t =
                ws.spaces[static_cast<std::size_t>(loc.space)].tabs[static_cast<std::size_t>(loc.tab)];
            if (const auto it = t.pane_names.find(id); it != t.pane_names.end() && !it->second.empty())
                return it->second;
        }
        const auto it = views_by_id.find(id);
        return it == views_by_id.end() ? std::string("terminal") : title_of(it->second);
    }
    [[nodiscard]] Attention attention_of(const std::string& id) const {
        const auto it = views_by_id.find(id);
        if (it != views_by_id.end() &&
            (it->second.lost || it->second.process_state != "Running"))
            return Attention::kNone;
        return attention.get(id);
    }
    // Folder that names an unnamed space: its first terminal's git top (a worktree's own
    // folder), on whichever machine it runs, else that terminal's folder.
    [[nodiscard]] std::map<std::string, std::string> session_cwds() {
        std::map<std::string, std::string> m;
        for (const auto& sp : ws.spaces) {
            if (sp.tabs.empty())
                continue;
            const auto ids = ws.sessions_in(sp.tabs.front());
            if (ids.empty())
                continue;
            const auto it = views_by_id.find(ids.front());
            if (it == views_by_id.end() || it->second.cwd.empty())
                continue;
            const auto mi = machine_of.find(ids.front());
            const std::string machine = mi != machine_of.end() ? mi->second : sp.machine;
            const GitInfo g = git.get(it->second.cwd, machine);
            std::string top = g.repo ? g.top : std::string();
            if (top.empty() && machine.empty())
                top = ui::git_top(it->second.cwd);  // until git answers
            m[ids.front()] = top.empty() ? it->second.cwd : top;
        }
        return m;
    }
    [[nodiscard]] std::string focused_cwd() const {
        const auto id = ws.focused_session();
        const auto it = views_by_id.find(id);
        if (it != views_by_id.end())
            return it->second.cwd;
        return settings.last_cwd;
    }
    // Tells the person something, where Settings > Alerts says: a toast in the corner or a system
    // notification. A click goes to `session`, if any. What is about no terminal ("Layout: ...")
    // stays in the corner while the person is here to see it.
    void toast(std::string title, std::string body, std::string session, ImU32 color, int seconds = 0) {
        if (settings.notifications == "system" && !(session.empty() && window_focused))
            detail::post_system_notice(
                *this, {std::move(title), std::move(body), std::move(session), color, seconds});
        else
            corner_toast(std::move(title), std::move(body), std::move(session), color, seconds);
    }
    // A toast shows 5 s, errors and warnings (needs_you, working colours) 8 s.
    void corner_toast(std::string title, std::string body, std::string session, ImU32 color,
                      int seconds = 0) {
        if (seconds <= 0)
            seconds = color == g_pal->needs_you || color == g_pal->working ? 8 : 5;
        // No cap: every toast stacks until it times out.
        toasts.push_back({std::move(title), std::move(body), std::move(session), color,
                          Clock::now() + std::chrono::seconds(seconds)});
    }
    void focus(const std::string& id) {
        if (id.empty())
            return;
        if (ws.find(id).space < 0) {
            hidden.erase(id);
            const std::string m = machine_of.count(id) ? machine_of[id] : std::string();
            const int sp = space_for_cwd(views_by_id.count(id) ? views_by_id[id].cwd : std::string(), m);
            if (sp >= 0) {
                ws.add_tab(id, sp);
            } else {
                ws.add_space(id);
                ws.spaces.back().machine = m;
            }
        }
        ws.focus(id);
        views[id].focus_next = true;
        floats.jump = true;
        attention.seen(id);
    }
    ui::HostClient* host_for(const std::string& machine) {
        for (auto& r : remotes)
            if (r.cfg.name == machine)
                return r.host.get();
        return host.get();
    }
    [[nodiscard]] bool machine_connected(const std::string& machine) const {
        if (machine.empty())
            return host->connected();
        for (const auto& r : remotes)
            if (r.cfg.name == machine)
                return r.host->connected();
        return false;
    }
    [[nodiscard]] std::string machine_label(const std::string& machine) const {
        return machine.empty() ? std::string("This computer") : machine;
    }
    // The machine's spaces are still on their way: it is connecting (not connected, no error
    // yet), or this computer's document has not arrived. Disconnected or failed is not loading.
    [[nodiscard]] bool machine_loading(const std::string& machine) const {
        const ui::HostClient* h = host.get();
        for (const auto& r : remotes)
            if (r.cfg.name == machine && !machine.empty())
                h = r.host.get();
        if (!machine.empty() && h == host.get())
            return false;  // a machine no longer configured
        if (h->connected())
            return machine.empty() && !doc_loaded;
        return h->last_error().empty();
    }
    // The state shown after a machine's name in the sidebar.
    [[nodiscard]] std::string machine_state(const std::string& machine) const {
        if (machine_connected(machine))
            return "connected";
        return machine_loading(machine) ? "connecting" : "unreachable";
    }
    int space_for_cwd(const std::string& cwd, const std::string& machine = {}) {
        if (cwd.empty()) {
            if (ws.spaces.empty())
                return -1;
            const auto& a = ws.spaces[static_cast<std::size_t>(
                std::clamp(ws.active_space, 0, static_cast<int>(ws.spaces.size()) - 1))];
            return a.machine == machine ? ws.active_space : -1;
        }
        for (int s = 0; s < static_cast<int>(ws.spaces.size()); ++s) {
            if (ws.spaces[static_cast<std::size_t>(s)].machine != machine)
                continue;
            for (const auto& t : ws.spaces[static_cast<std::size_t>(s)].tabs) {
                for (const auto& id : ws.sessions_in(t)) {
                    const auto it = views_by_id.find(id);
                    if (it != views_by_id.end() && _stricmp(it->second.cwd.c_str(), cwd.c_str()) == 0)
                        return s;
                }
            }
        }
        return -1;
    }
    void focus_view(const std::string& id) {
        if (!id.empty())
            views[id].focus_next = true;
    }
};
namespace detail {
// ------------------------------------------------------------ app.cpp
void load_keys(App::State& s);
void observe(App::State& s);
void reconcile_core_update_error(std::optional<std::string>& dismissed, const ui::updates::CoreInfo& core);
void start_remotes(App::State& s);

// ------------------------------------------------------------ sessions.cpp
void adopt_doc(App::State& s, const Json& doc);
// "cols" and "rows" for a session.create whose terminal `placement` will put on screen, when they
// can be told.
void add_size(const App::State& s, const Placement& placement, Json& params);
void create_session(App::State& s, const std::string& profile, const std::string& cwd,
                    const std::string& name, Placement placement);
void sync_sessions(App::State& s);
void persist(App::State& s);
void run_mods(App::State& s);
void update_attention(App::State& s);

// ------------------------------------------------------------ commands.cpp
std::string pick_shell(const std::string& wanted, const std::vector<std::pair<std::string, std::string>>& profiles);
std::string trimmed(const std::string& t);
void open_launcher(App::State& s, LaunchTarget target);
void open_rename(App::State& s, const std::string& kind, const std::string& target,
                 const std::string& current);
void sync_panel(App::State& s, LayoutSpec& l);
// person: the person ran it (palette, keys, a click), not a mod or --run; only those count in
// telemetry.
void run_command(App::State& s, const std::string& cmd, bool person = true);
void run_deferred_commands(App::State& s);

// ------------------------------------------------------------ chrome.cpp
void draw_mod_panels(App::State& s, const std::string& where, const std::string& only_mod = {});
float fpx(float v);
ImU32 mix(ImU32 a, ImU32 b, float t);
ImU32 raised_color();
ImU32 accent_foreground();
ImU32 avatar_color(const std::string& name);
void draw_icon(App::State& s, ImDrawList* dl, const char* glyph, float size, ImVec2 center, ImU32 col);
// The square corner at `at` outside a rounded one of `radius`, and the rounded edge itself as a line;
// `in` points from the corner into the rectangle, 1 or -1 each way.
void corner_wedge(ImDrawList* dl, ImVec2 at, float radius, ImVec2 in, ImU32 col);
void corner_line(ImDrawList* dl, ImVec2 at, float radius, ImVec2 in, ImU32 col, float width);
bool icon_button(App::State& s, const char* id, const char* glyph, ImVec2 pos, float side, float icon,
                 const char* tip, ImU32 col, bool on = false);
extern ui::MenuNav g_menu_nav;
void menu_keys();
bool begin_menu(const char* id);
bool menu_row(App::State& s, const char* glyph, const char* label, const std::string& chord = {}, bool enabled = true);
std::vector<std::pair<std::string, std::string>> shell_profiles(App::State& s, const std::string& machine);
void draw_shell_picker(App::State& s, const char* id, const char* target);
void menu_separator();
float status_mark(App::State& s, ImDrawList* dl, float x, float cy, Attention a, bool compact, bool measure = false);
void window_drag_area(App::State& s, ImVec2 a, ImVec2 b);
// Round window buttons (Settings > Look > Window buttons = "mac"). Input before the layout draws,
// so the bars' drag areas leave them alone; paint after it, on top of the bars.
bool mac_window_buttons(const App::State& s);
// Whether the Windows-style buttons show instead; neither kind does where the system draws its own.
bool windows_window_buttons(const App::State& s);
void traffic_lights_input(App::State& s, ImVec2 origin);
void traffic_lights_paint(App::State& s);
// The first x a bar spanning [top, bottom] may use without covering the round buttons, `margin`
// after them; `x` itself when they are not shown there.
float clear_of_traffic_lights(const App::State& s, float x, float top, float bottom, float margin);
// The window buttons' colours (close, minimize, zoom, their glyphs, the inactive colour) in the
// active theme, for buttons drawn on `bar` (libs/ui window_buttons; cached per theme and bar).
ui::window_buttons::Colors window_button_colors(ImU32 bar);
ImU32 window_button_color(int kind, ImU32 bar);  // kind 0 close, 1 minimize, 2 zoom
ImU32 window_button_glyph(int kind, ImU32 bar);
// How a layout draws its window buttons: round (most), small flat squares (Terminals with square
// corners).
enum class WindowButtonLook { kRound, kSquare };
// One window button (kind 0 close with a cross, 1 minimize with a bar, 2 zoom with a plus) of radius
// `r` centred on `c`, in the theme's colours for `bar` (0: the chrome); the window buttons and the
// Mac layout's inner window draw theirs with it.
void paint_round_button(ImDrawList* dl, ImVec2 c, float r, int kind, bool lit, bool glyph, bool held,
                        ImU32 bar = 0, WindowButtonLook look = WindowButtonLook::kRound);

// The space's git tail: "repo · branch" without the parts the name already says, main/master
// dropped, then ahead/behind.
struct GitTail {
    std::string text;
    int ahead = 0;
    int behind = 0;
};
GitTail git_tail(const GitInfo& g, const std::string& space_name, bool worktree_row);
void open_confirm(App::State& s, std::string title, std::string detail, std::string ok, std::string command);
void confirm_close_space(App::State& s, int index);

// ------------------------------------------------------------ sidebar.cpp
void draw_brand(App::State& s, ImVec2 pos, float w, bool rail);
void draw_brand_mark(ImDrawList* dl, ImVec2 min, float side);
// The avatar letter: the title's first character, upper-cased when ASCII.
std::string avatar_letter(const std::string& title);
void draw_space_avatar(App::State& s, ImDrawList* dl, ImVec2 min, float side, ImU32 fill, ImU32 ink,
                       const std::string& letter, float font, float radius);
// `sheet`: as the Sheet layout shows the list (sheet_side.cpp).
float draw_spaces(App::State& s, ImVec2 pos, float w, float h, bool rail, bool sheet = false);
bool is_agent(const ui::SessionView& v);
// A tab is shown by its lead pane: the first agent, else the first pane.
std::string lead_pane(App::State& s, const std::vector<std::string>& ids);
std::string agent_detail(App::State& s, const std::string& id, const ui::SessionView& v);
long long now_ms();
void refresh_git_facts(App::State& s);
bool live_agent(App::State& s, const std::string& id, const ui::SessionView& v);
void draw_agents(App::State& s, ImVec2 pos, float w, float h, bool rail, bool sheet = false);
// The agents the sidebar lists, in its order (this also sets State::agent_order, which
// agent.next / agent.prev follow), with each one's urgency counting its sub-agents and the live
// sub-agents by parent. Focus's strip and Stage use it so their agents agree.
struct AgentRoster {
    std::vector<std::string> ids;
    std::map<std::string, int> urgency;
    std::map<std::string, std::vector<std::string>> kids;
};
AgentRoster agent_roster(App::State& s);
void draw_sidebar_footer(App::State& s, ImVec2 pos, float w, bool rail);

// ------------------------------------------------------------ tab_bar.cpp
void draw_tab_bar(App::State& s, ImVec2 pos, float width, float height);
// The "+" menu (popup "##newmenu", opened by the caller in the same ID scope).
void draw_new_menu(App::State& s);
// Windows' minimize, maximize and close, ending at `right`, centred in [top, top + h].
void draw_window_buttons(App::State& s, float right, float top, float h);
// The most urgent state of a tab's terminals, and the tab's label.
Attention tab_attention(App::State& s, const std::vector<std::string>& ids);
// tab_name is the label without the zoom mark and the mods' additions.
std::string tab_label(App::State& s, const ui::Tab& tab, int i, const std::vector<std::string>& ids,
                      bool zoom_mark = true);
std::string tab_name(App::State& s, const ui::Tab& tab, int i, const std::vector<std::string>& ids);
// The tab's context menu (popup "##tabctx" on the last item): Rename, New tab, Close. A Close sets
// `close_tab` to the tab's id for the caller to close after drawing.
void tab_menu(App::State& s, const ui::Tab& tab, std::string& close_tab);
// Parts of a strip of tabs, for the layouts that draw their own: the wheel over [a, b] switches tabs;
// the pill that counts the tabs out of view at one end (its width with its margins, the pill, the
// menu it opens) and the fade over that end, which spares the active tab.
void wheel_switch_tabs(App::State& s, ImVec2 a, ImVec2 b);
float hidden_tabs_width(App::State& s, bool left, int count);
void draw_hidden_tabs_pill(App::State& s, ImDrawList* dl, const ui::Space& sp, bool left,
                           const std::vector<int>& hidden, float x, float cy);
void draw_hidden_tabs_menu(App::State& s, ui::Space& sp);
void fade_strip_end(ImDrawList* dl, bool left, float x0, float x1, float active0, float active1, float y0,
                    float y1);

// ------------------------------------------------------------ terminals_layout.cpp
// ---------------------------------------------------------------- Terminals layout
// A layout with its own top bar and pane headers. It was designed in graphite colours
// (background #131619, text #e8e9eb); here each colour is taken from the active theme by the same
// step from the background toward the text.
struct TerminalsLook {
    ImU32 tray, tab, tab_edge, hover, edge, chip, text, dim, tab_text;  // top bar
    ImU32 pane_border, pane_focus, button, button_hover;                 // panes and pane headers
};
TerminalsLook terminals_look();
void draw_terminals_bar(App::State& s, ImVec2 pos, float width, float height);

// ------------------------------------------------------------ mac_layout.cpp
// The AgentDesk Mac layout: a menu bar, a wallpaper desktop with the active tab in a floating
// window, and a Dock of spaces and tabs.
// The tree to place this frame when it differs from the layout's: the window filling the desktop,
// or no tab to show (the window card is not drawn then).
std::optional<lay::Node> mac_layout_tree(const App::State& s, const lay::Node& tree);
// The wallpaper, the window's shadow and the empty-desktop hint, under the layout's backgrounds.
void draw_mac_backdrop(App::State& s, const lay::Node& tree);
void draw_mac_menubar(App::State& s, ImVec2 pos, float w, float h);
// What a menu bar's menus list: the layouts, the shown one and the shown space's tabs (also Classic's).
ui::mac::MenuContext menu_bar_context(App::State& s);
void draw_mac_window_title(App::State& s, ImVec2 pos, float w, float h);
void draw_mac_dock(App::State& s, ImVec2 pos, float w, float h);
void draw_terminals_pane_header(App::State& s, const std::string& id, const ui::SessionView& v, ImVec2 pos,
                                float w, float h, bool focused);

// ------------------------------------------------------------ tab_bar.cpp
void draw_status_bar(App::State& s, ImVec2 pos, float width, float height);

// ------------------------------------------------------------ panes.cpp
// `frame`: the layout's pane frame for these panes (null: the style's defaults).
void draw_panes(App::State& s, ImVec2 pos, ImVec2 size, bool connected, const lay::PaneFrame* frame = nullptr);
std::string panel_folder(App::State& s, std::string* machine = nullptr);
ImU32 mark_color(char m);
void panel_header(App::State& s, ImDrawList* dl, ImVec2 a, float w, const char* title,
                  const std::string& right, bool back, bool* back_clicked, bool bare = false);
// A pane's title as the headers show it.
std::string default_pane_title(App::State& s, const std::string& id, const ui::SessionView& v,
                               const ui::Program& prog);
void draw_pane_grip(App::State& s, ImDrawList* dl, const std::string& id, ImVec2 pos, ImVec2 max, float w,
                    float header_h, float cy);

// ------------------------------------------------------------ code_preview.cpp
void draw_code_preview(App::State& s, SidePanels& p, ImVec2 size);

// ------------------------------------------------------------ files_changes.cpp
void draw_side_panel(App::State& s, ImVec2 pos, ImVec2 size, bool bare = false);
// `card`: painted as one; without, the caller has painted what it lies on.
void draw_details(App::State& s, ImVec2 pos, ImVec2 size, bool connected, bool card);

// ------------------------------------------------------------ overlays.cpp
void push_overlay_style();
void pop_overlay_style();

// How a dialog's title row shows Esc.
enum class EscChip {
    kButton,  // a chip, 6 x 2 px padding, rounded 5, 11 px dim, no border; the hover colour and
              // foreground under the mouse; a click closes
    kPlain,   // plain 11 px dim text (prompts)
};
bool overlay_title(App::State& s, const char* title, EscChip esc = EscChip::kButton, float size = 15.0f);
void worktree_title(App::State& s, const std::string& title, const std::string& right = {});
bool worktree_input(App::State& s, const char* id, const char* hint, char* buf, std::size_t size,
                    ImGuiInputTextFlags flags = 0);
void draw_palette(App::State& s);
void draw_picker(App::State& s);

// ------------------------------------------------------------ notices.cpp
void draw_toasts(App::State& s);
void follow_system_notices(App::State& s);
bool dialog_outside_click();
void draw_peek(App::State& s);

// ------------------------------------------------------------ overlays.cpp
void center_next(float w, float y_frac = 0.18f);
void heading(App::State& s, const char* text);
void primary_button_style(bool push);
void draw_help(App::State& s);
void draw_launcher(App::State& s);
void draw_rename(App::State& s);

// ------------------------------------------------------------ worktrees.cpp
void draw_worktree(App::State& s);
void draw_worktree_open(App::State& s);

// ------------------------------------------------------------ settings_pages.cpp
float line_h(float size);
void settings_gap(float h);
void settings_wrapped(App::State& s, const char* text, ImU32 color, float size = 12.0f, float lh = 17.0f,
                      ImFont* font = nullptr);
float settings_width(const App::State& s);  // left of the cursor's line, inside the block's padding
// The colours of the Settings window for the theme in use (ui/settings_palette.hpp).
struct SettingsColors {
    ImU32 rail, canvas, card, control, control_hover, text, muted, dim, danger, danger_fill;
    ImU32 border, subtle_border, nav_active, nav_hover, row_hover, switch_off;
};
const SettingsColors& settings_colors();
void settings_heading(App::State& s, const char* title, const char* hint = nullptr);
void settings_section(App::State& s, const char* title, const char* hint = nullptr);
void settings_card_end(App::State& s);
void settings_block_begin(App::State& s);
void settings_block_end(App::State& s);
void settings_row(App::State& s, const char* label, const char* note, float control_w, float control_h = -1.0f);
void settings_row_done(App::State& s);

// A stepper: one bordered group (rounded 7) of 28 x 28 cells with "−" and "+" around a 54 px
// value; 112 x 30 with the border. Returns true when the value changed.
inline constexpr float kStepperW = 28 + 54 + 28 + 2;
inline constexpr float kStepperH = 28 + 2;
bool stepper(App::State& s, const char* id, float& v, float step, float lo, float hi, const char* fmt, float scale = 1.0f);
const ui::FontFamily* find_family(const std::string& name);
void apply_terminal_font(App::State& s);
void apply_ui_font(App::State& s);
void apply_language(App::State& s);
bool font_picker(App::State& /*s*/, const char* id, std::string& family, const char* default_label, float width);
using Choices = std::initializer_list<std::pair<const char*, const char*>>;  // value, shown name
ImVec2 segmented_size(App::State& s, Choices options);
bool segmented(App::State& s, const char* id, std::string& value, Choices options, const char* off = nullptr);
// A row whose control is segmented().
bool settings_choice(App::State& s, const char* label, const char* note, const char* id, std::string& value,
                     Choices options, const char* off = nullptr);
void layout_preview(ImDrawList* d, const std::string& name, ImVec2 a, ImVec2 size);
ImVec2 settings_button_size(App::State& s, const char* label, ImFont* font = nullptr);
enum class ButtonKind { kSecondary, kPrimary, kDanger, kConfirm };  // kConfirm: does what kDanger asked
bool settings_button(App::State& s, const char* id, const char* label,
                     ButtonKind kind = ButtonKind::kSecondary);
bool settings_toggle(const char* id, bool on);
// A row with a switch; flips `on` and returns true when clicked.
bool settings_switch(App::State& s, const char* label, const char* note, const char* id, bool& on);
void settings_footnote(App::State& s, const char* text);
void settings_updates(App::State& s);
bool settings_privacy(App::State& s);
bool settings_keyboard(App::State& s);  // macOS only

// ------------------------------------------------------------ settings_dialog.cpp
void draw_settings(App::State& s);

// ------------------------------------------------------------ sessions.cpp
void play_alert(App::State& s, bool blocked);

// ------------------------------------------------------------ state_card.cpp
// One look for the empty, loading and error states of the newer views (Focus, Stage,
// Review, Timeline): a centred title (`title_size` semibold; `needs_you` for an error; a spinner
// above it while loading), a dim hint, an optional detail line in its own colour, buttons 36 px
// high (the first in the accent colour, each running its command or action) and a text link.
// Long lines wrap. `framed`: on a card (12 px corners, the border), else bare.
enum class CardKind { kEmpty, kLoading, kError };
struct StateCard {
    struct Button {
        std::string label;
        std::string command;
        std::function<void()> action;  // instead of a command
    };
    CardKind kind = CardKind::kEmpty;
    std::string title;
    std::string hint;
    std::string detail;
    ImU32 detail_color = 0;  // 0: dim
    std::vector<Button> buttons;
    float title_size = 18.0f;  // design px
    bool framed = false;
    // A small drawing above the title (empty states; ui_tokens.hpp).
    tok::Art art = tok::Art::kNone;
    // A text link under the buttons (accent colour, underlined while hovered).
    std::string link;
    std::function<void()> on_link;
};
void draw_state_card(App::State& s, ImVec2 pos, ImVec2 size, const StateCard& card);
// The shared empty state: a drawing, one line (`title`), an optional quieter hint and an optional
// accent button running `command`. Built on draw_state_card, so it lays out like the others.
void draw_empty_state(App::State& s, ImVec2 pos, ImVec2 size, tok::Art art, const std::string& title,
                      const std::string& hint = {}, const std::string& button = {},
                      const std::string& command = {});
// The same empty state laid out in one row for short areas (a strip): the drawing on the left,
// the line and the hint beside it, then the button (or the text link), centred together. Falls
// back to the line alone when even that does not fit.
struct EmptyRow {
    tok::Art art = tok::Art::kNone;
    std::string title;
    std::string hint;
    std::string button;
    std::string command;
    std::string link;
    std::function<void()> on_link;
};
void draw_empty_row(App::State& s, ImVec2 pos, ImVec2 size, const EmptyRow& row);
// The right end of a full-width layout bar (Stage, Inbox, Pair): New (the new menu), Settings and
// back to the layout before (`toggle_command`), right to left from `right`; returns their left edge.
float layout_bar_buttons(App::State& s, float right, float cy, const char* toggle_command);
// A button label followed by the command's key ("New terminal   Ctrl+Shift+T"), when it has one.
std::string with_chord(const App::State& s, const std::string& label, const char* command);
// Grey bars standing in for text that is not there yet, `row_h` apart, each `bar_h` high and the
// given fraction of `w` long; they breathe once every 1.2 s (the caller keeps frames coming).
void draw_skeleton_rows(ImDrawList* dl, ImVec2 pos, float w, std::initializer_list<float> widths, float row_h,
                        float bar_h);

// ------------------------------------------------------------ focus_mode.cpp
// Focus mode: the shown layout gives way to one terminal and a 22 px strip of the other agents.
LayoutSpec& focus_layout(App::State& s);
void set_focus(App::State& s, bool on);
void draw_focus_strip(App::State& s, ImVec2 pos, float w, float h);
// No tab to show in Focus: "No terminal to focus" (or the connecting card).
void draw_focus_empty(App::State& s, ImDrawList* dl, ImVec2 pos, ImVec2 size, bool connected);
// An agent needs you or finished while Focus is on and the window is in front: the edge glows
// instead of the note (and the sound, unless focus_alerts says to play it). Returns false when the
// usual alert should run instead.
bool focus_alert(App::State& s, bool blocked);
// The glow around the window's inner edge, over everything but dialogs.
void draw_focus_glow(App::State& s);
// Something in Focus moves without input (the glow, the header fading): the next frame is due.
bool focus_animating(const App::State& s);
// Draws `fn`'s vertices at `alpha` (0..1) of their own opacity.
void with_alpha(ImDrawList* dl, float alpha, const std::function<void()>& fn);
// 45-degree stripes over [a, b], `step` apart along x. Areas with the same `origin` continue each
// other's stripes.
void stripes(ImDrawList* dl, ImVec2 a, ImVec2 b, ImVec2 origin, float step, float width, ImU32 col);

// ------------------------------------------------------------ stage_layout.cpp
// Stage: one agent's pane big on the stage, every other agent as a live thumbnail in a filmstrip
// below; a click swaps a thumbnail onto the stage. The blocks stage-bar, stage-strip, stage-empty.
bool draw_stage_block(App::State& s, const std::string& mod, ImVec2 pos, ImVec2 size);
// The stage.* commands (and Mission Control's names for them); nullopt when `name` is not one.
std::optional<std::string> stage_command(App::State& s, const std::string& name, const std::string& arg);
// The strip's height for the chosen thumbnail size and the window, and the empty stage when there
// is nothing to show (style_layout_tree).
std::optional<ui::layout::Node> stage_layout_tree(const App::State& s, const ui::layout::Node& tree);
// After the panes: the stage fading in after a swap, over the pane drawn there.
void draw_stage_overlay(App::State& s);
// The last `lines` lines of a terminal's screen for a thumbnail (cached; display only, never read
// for its state).
const App::State::ScreenTail& screen_tail_of(App::State& s, const std::string& id, int lines);
// The colour of one piece of those lines in the shown theme.
ImU32 tail_color(const ui::mission::TailSegment& seg);
// The rows every agent's right-click menu ends with (Stage's thumbnails, Garden's creatures): Peek,
// Rename, Close pane.
void agent_menu_rows(App::State& s, const std::string& id);
// Stage's rows in Settings > Look.
bool look_stage_options(App::State& s);

// ------------------------------------------------------------ inbox_layout.cpp
// Inbox: every agent that needs you as a card (its question, quick answers, a reply field), the
// ones that finished below; the "main" block beside the queue shows the agent opened from it.
void draw_inbox_bar(App::State& s, ImVec2 pos, float w, float h);
void draw_inbox_queue(App::State& s, ImVec2 pos, ImVec2 size);
// The inbox.* commands; nullopt when `name` is not one.
std::optional<std::string> inbox_command(App::State& s, const std::string& name, const std::string& arg);
// Switching to the Inbox: the queue takes the keyboard.
void inbox_entered(App::State& s);

// ------------------------------------------------------------ welcome.cpp
void draw_welcome(App::State& s);

// ------------------------------------------------------------ machine_add.cpp
void draw_machine_add(App::State& s);

// ------------------------------------------------------------ notes.cpp
void draw_notes(App::State& s);
void draw_confirm(App::State& s);
void draw_exit(App::State& s);
void draw_close_notice(App::State& s);

// ------------------------------------------------------------ layouts.cpp (switching)
// Shows the layout of `style` ("stage", "review": the built-in of that name, else the first
// layout of that style), remembering the one shown in ui.json layout_return; when one of that
// style already shows, goes back to the remembered one (the workspace when there is none). Leaves
// Focus first. Returns an error, or "".
std::string toggle_layout(App::State& s, const std::string& style);

// ------------------------------------------------------------ review_layout.cpp
// The Review layout's blocks (review-head, review-changes, review-commit); false for another name.
bool draw_review_block(App::State& s, const std::string& mod, ImVec2 pos, ImVec2 size);
// review.* commands, and panel:changes while Review shows. nullopt: not one of them.
std::optional<std::string> exec_review_command(App::State& s, const std::string& name, const std::string& arg);

// ------------------------------------------------------------ pair_layout.cpp
// Pair: two agents side by side with a shared prompt bar and the race between them.
// Its blocks (pair-bar, pair-stage, pair-prompt); false for another name.
bool draw_pair_block(App::State& s, const std::string& mod, ImVec2 pos, ImVec2 size);
// pair.* commands. nullopt: not one of them.
std::optional<std::string> exec_pair_command(App::State& s, const std::string& name, const std::string& arg);
// A session started for one side of a pair arrived: it goes into the pair's tab (sessions.cpp).
void place_pair_side(App::State& s, const Placement& p);
// Every tick: the pair's sessions, the race and the change counts (whatever layout shows).
void pair_tick(App::State& s);
// Pair's pane frame and header (draw_styled_pane), and its picture on the Settings card.
StyledPane draw_pair_pane(App::State& s, const std::string& id, const ui::SessionView& v, ImVec2 pos,
                          ImVec2 max, bool focused);
void pair_layout_preview(ImDrawList* d, ImVec2 a, ImVec2 size);
// One pane drawn at `r` as the shown layout frames it (panes.cpp).
void draw_one_pane(App::State& s, const std::string& id, ui::Rect r, bool connected,
                   const ui::styles::PaneLook& look);
// Where new git worktrees of `g` go on `machine` (worktrees.cpp): Settings' folder, else the
// .agentdesk/worktrees folder in the person's home here; "" for another machine (its agent-host picks).
std::string worktree_root(const App::State& s, const std::string& machine, const GitInfo& g);
// <root>/<repo>/<branch as a folder name>, as root's system writes it; empty when root is (the host
// picks the folder then).
std::string worktree_path(const std::string& root, const std::string& repo, const std::string& branch);

// ------------------------------------------------------------ timeline.cpp
// The Timeline overlay (timeline.toggle) and the "timeline" layout block.
void draw_timeline_overlay(App::State& s);
bool draw_timeline_block(App::State& s, const std::string& mod, ImVec2 pos, ImVec2 size);
// timeline.* commands. nullopt: not one of them.
std::optional<std::string> exec_timeline_command(App::State& s, const std::string& name, const std::string& arg);
// How soon the timeline needs a frame (its "now" line, a pending answer); 1 s cap when hidden.
long long timeline_wakeup_ms(const App::State& s);
// ------------------------------------------------------------ layout_tips.cpp
// The first-use tips card (opens by itself the first time a layout shows; layout.tips brings it
// back), its command, and the Settings > Look row ("Show tips for this layout", tips on / off).
void draw_layout_tips(App::State& s);
std::optional<std::string> exec_tips_command(App::State& s, const std::string& name, const std::string& arg);
bool look_tips_row(App::State& s);
// ------------------------------------------------------------ theme features
// appearance.cpp: the appearance to pick the theme half by ("system", "light" or "dark"), with
// "schedule" worked out; the Settings rows under Appearance when it is "schedule".
std::string resolved_appearance(App::State& s);
std::optional<std::string> exec_appearance_command(App::State& s, const std::string& name, const std::string& arg);
bool look_schedule(App::State& s);
// theme_suggest.cpp: a layout's suggested pair when both themes exist and the layout does not
// force its own (else nullopt; a missing theme is reported once); the star on suggested cards;
// the palette a layout shows with now (its card's thumbnail); the Settings row; theme.suggested.
std::optional<std::pair<std::string, std::string>> usable_suggestion(const LayoutSpec& l);
void draw_suggested_mark(ImDrawList* dl, ImVec2 c, float r, ImU32 col);
const Palette* layout_palette(App::State& s, const LayoutSpec& l);
bool look_theme_suggestion(App::State& s);
std::optional<std::string> exec_suggest_command(App::State& s, const std::string& name);
// ambient.cpp: tint by agent state. ambient_palette() returns `base` or a tinted copy of it;
// recolor says the copy's colours changed this frame (apply_style_colors). `paused` (the theme
// editor is open) drops the tint at once. ambient_moving() asks for ~30 frames a second.
struct AmbientResult {
    const Palette* palette = nullptr;
    bool recolor = false;
};
AmbientResult ambient_palette(App::State& s, const Palette* base, bool paused);
bool ambient_moving();
double ambient_strength();  // 0..1, for --report
bool look_ambient(App::State& s);  // its Settings rows
// Windows' "Animation effects" is off (ui_tokens.cpp: tok::reduce_motion, read at most every 2 s).
bool motion_reduced();
// theme_commands.cpp: appearance:*, appearance.toggle and theme.* (nullopt: not one of them,
// else "" when it ran or why it failed).
std::optional<std::string> exec_theme_command(App::State& s, const std::string& name, const std::string& arg);
// Sets g_pal for this frame (and the ImGui style when it changed).
void update_palette(App::State& s);
// Settings > Look > Translucent window is on and this window can show it.
bool window_translucent(const App::State& s);
// ...and below full opacity: the canvas is left unpainted and the chrome and terminals get one
// translucent coat each.
bool window_see_through(const App::State& s);
// theme_editor.cpp: the editor's draft palette while it is open (`changed`: its colours moved
// since the last call), whether it is open, opening it on a theme (the person's own in place when
// `in_place`, else a copy; `from_settings` goes back to Settings when it closes), its commands
// (theme.new, theme.edit, theme.delete, theme.folder) and the dialog.
const Palette* theme_editor_draft(const App::State& s, bool* changed);
bool theme_editor_open(const App::State& s);
void edit_theme(App::State& s, const std::string& id, bool in_place, bool from_settings);
std::optional<std::string> exec_theme_editor_command(App::State& s, const std::string& name, const std::string& arg);
void draw_theme_editor(App::State& s);
}  // namespace detail

}  // namespace agentdesk::desktop
