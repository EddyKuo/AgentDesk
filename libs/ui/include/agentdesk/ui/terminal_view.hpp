// TerminalView: one terminal pane's grid drawing and input handling (ImGui, UI thread).
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#pragma once

#include <chrono>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <imgui.h>

#include "agentdesk/ui/classic_layout.hpp"
#include "agentdesk/ui/fonts.hpp"
#include "agentdesk/ui/input_mapping.hpp"
#include "agentdesk/ui/keymap.hpp"
#include "agentdesk/ui/links.hpp"
#include "agentdesk/ui/terminal_images.hpp"
#include "agentdesk/ui/terminal_source.hpp"

namespace agentdesk::ui {

struct TerminalTheme {
    ImU32 default_fg = IM_COL32(220, 221, 226, 255);
    ImU32 default_bg = IM_COL32(17, 17, 19, 255);
    ImU32 cursor = IM_COL32(236, 236, 240, 255);
    ImU32 selection = IM_COL32(96, 130, 240, 90);
    ImU32 match = IM_COL32(230, 182, 84, 110);
    ImU32 match_current = IM_COL32(240, 140, 60, 190);
    ImU32 scrollbar = IM_COL32(120, 120, 135, 120);
    // A theme's own 16 ANSI colours (its "ansi" list); null: the standard ones.
    const std::array<ImU32, 16>* ansi = nullptr;
    // Every colour put on one ramp (the Classic layout's monochrome terminal); none: as they are.
    std::optional<classic::MonoRamp> mono;
    // Whether the view paints default_bg under the grid. False when the pane has painted it
    // already: with a translucent default_bg, a second coat would make it nearly opaque.
    bool fill_background = true;
};

// Most history lines a view fetches for scrolling and search (paged, 200 per request).
inline constexpr int kMaxScrollback = 5000;

// One character cell in pixels, for the TerminalView multipliers of the same names. Call it inside an
// ImGui frame.
struct CellSize {
    float w = 0.0f;
    float h = 0.0f;
};
CellSize cell_size(const FontSet& fonts, float cell_width, float line_height);

// The background every cell of the screen is drawn with (0xRRGGBB, row by row); nullopt where the
// terminal's own shows. The right half of a wide character has its left half's.
std::vector<std::optional<std::uint32_t>> drawn_backgrounds(const terminal::ScreenSnapshot& screen,
                                                            const TerminalTheme& theme);

// Draws one terminal snapshot as a character grid and turns keyboard/mouse/IME/clipboard input
// into abstract input events. Owns no session state beyond view concerns (selection, scroll,
// search, pending resize, paste confirmation). UI thread only.
class TerminalView {
public:
    // Returns true when the view is focused (owns the keyboard) this frame.
    bool draw(const char* str_id, TerminalSource& source, const FontSet& fonts, bool request_focus);

    // Earliest time a redraw is needed without new input (pending debounced resize). None for a view
    // the last frame did not draw: what it waits for cannot happen until it is drawn again.
    [[nodiscard]] std::optional<std::chrono::steady_clock::time_point> next_deadline() const;
    [[nodiscard]] bool has_selection() const { return sel_a_.has_value() && sel_b_.has_value(); }
    // Files dropped on this terminal: their paths are typed in, quoted, as a paste on the next
    // draw.
    void drop_paths(std::vector<std::string> paths) { dropped_.push_back(std::move(paths)); }
    // The pointer was over the terminal on the last draw.
    [[nodiscard]] bool hovered() const noexcept { return hovered_; }
    [[nodiscard]] int scroll_offset() const noexcept { return scroll_offset_; }
    // App commands typed into this view (global key chords, context menu), oldest first.
    std::vector<std::string> take_commands() { return std::exchange(commands_, {}); }
    // A terminal.* command to run on the next draw (from the palette or a window key).
    void request(std::string command) { requested_.push_back(std::move(command)); }
    void open_search() {
        search_open_ = true;
        search_focus_ = true;
    }

    TerminalTheme theme;
    const Keymap* keymap = nullptr;  // global chords are reported, terminal chords run here
    TerminalImages* images = nullptr;  // shows the programs' images; none: their place stays empty
    bool copy_on_select = true;
    float scroll_speed = 1.0f;
    std::string parent_name;   // sub-agent: its parent's name ("Send back to ..." in the menu)
    float line_height = 1.0f;  // cell height multiplier, clamped to 0.8..2
    float cell_width = 1.0f;   // cell width multiplier, clamped to 0.8..2
    // When the program reads the mouse, right-clicks go to it instead
    // of opening the menu. Shift+right-click always opens the menu.
    bool right_click_to_program = false;
    // Draws the right-click menu's rows inside the open popup (the app's own menu); empty uses
    // a plain built-in menu. Return true to close the menu.
    std::function<bool()> menu_rows;

private:
    struct Lines;    // history + screen rows of one frame (terminal_view.cpp)
    struct Frame;    // geometry of one drawn frame (terminal_view.cpp)
    struct Pointer;  // the mouse in one frame (terminal_view.cpp)
    struct Keys;     // the keyboard in one frame (terminal_view.cpp)

    // The steps of draw(), in its order.
    Frame begin_frame(TerminalSource& source, const terminal::ScreenSnapshot& snap);
    // What request() and drop_paths() left for this draw.
    void run_requests(TerminalSource& source, const terminal::ScreenSnapshot& snap);
    // Which lines the view shows: the scroll position, moved to the search's match when asked to.
    void place_lines(Frame& f, const Lines& lines);
    // Links, the program's mouse, the scrollbar, the selection, the menu and the middle-click paste.
    void handle_mouse(TerminalSource& source, const Lines& lines, const Frame& f, Pointer& mouse);
    void handle_link(TerminalSource& source, const Lines& lines, const Frame& f, Pointer& mouse);
    // Draws the grid and all that lies on it; returns paint_cursor's place.
    ImVec2 paint(TerminalSource& source, const Lines& lines, const Frame& f, const Pointer& mouse,
                 bool active) const;
    void paint_preedit(const Frame& f, ImVec2 caret) const;
    void draw_notice();

    void handle_resize(TerminalSource& source, GridSize wanted, const terminal::ScreenSnapshot& snap);
    void handle_keyboard(const char* str_id, TerminalSource& source, const terminal::ScreenSnapshot& snap);
    void run_bound_keys(Keys& keys, TerminalSource& source, const terminal::ScreenSnapshot& snap);
    // The keys left over, for the program: named keys, Ctrl/Alt chords, then text.
    void send_typed(const Keys& keys, TerminalSource& source);
    // Read-only view: only the keymap's global chords, reported to the app.
    void report_global_chords(const char* str_id);
    // terminal.* commands and "send:<bytes>"; anything else goes to the app.
    void run_command(const std::string& cmd, TerminalSource& source, const terminal::ScreenSnapshot& snap);
    void copy_selection(const terminal::ScreenSnapshot& snap);
    void request_paste(TerminalSource& source, std::string text);
    // Copied files as quoted paths, text, or an image as the path of a file it is saved to.
    // forward_key: Ctrl+V; with nothing to paste the program gets the key.
    void paste_clipboard(TerminalSource& source, bool forward_key);
    void paste_image(TerminalSource& source);
    void paste_paths(TerminalSource& source, const std::vector<std::string>& paths);
    void draw_paste_popup(TerminalSource& source);
    void draw_context_menu(TerminalSource& source, const terminal::ScreenSnapshot& snap);
    void draw_search_bar(ImVec2 area_min, ImVec2 area_max);
    void update_search(const std::vector<HistoryLineText>* hist, const terminal::ScreenSnapshot& snap);
    void clear_selection();
    // Program mouse reporting (DECSET 1000/1002/1003).
    void forward_mouse(TerminalSource& source, const terminal::ScreenSnapshot& snap, bool hovered,
                       CellPos cell);
    // Wheel: arrow keys on an alternate screen that ignores the mouse, else history scrolling.
    void scroll_with_wheel(TerminalSource& source, const terminal::ScreenSnapshot& snap, bool hovered,
                           bool report_mouse);
    void handle_scrollbar_drag(const Frame& f, float track_h, float thumb_h, bool start);
    void start_selection(const Lines& lines, const Frame& f, const terminal::ScreenSnapshot& snap, CellPos p);
    void extend_selection(const Lines& lines, const Frame& f, const terminal::ScreenSnapshot& snap,
                          CellPos mouse_cell);
    void paint_history_rows(ImDrawList* dl, const Frame& f, const terminal::ScreenSnapshot& snap,
                            const std::vector<HistoryLineText>& hist, std::string& scratch) const;
    // The screen rows inside the clip rect, [first, last).
    static std::pair<int, int> visible_screen_rows(const ImDrawList* dl, const Frame& f,
                                                   const terminal::ScreenSnapshot& snap);
    void paint_screen_backgrounds(ImDrawList* dl, const Frame& f, const terminal::ScreenSnapshot& snap) const;
    void paint_screen_rows(ImDrawList* dl, const Frame& f, const terminal::ScreenSnapshot& snap,
                           std::string& scratch) const;
    // The images whose z is in [z_first, z_last].
    void paint_images(ImDrawList* dl, const Frame& f, TerminalSource& source,
                      const terminal::ScreenSnapshot& snap, int z_first, int z_last) const;
    void paint_matches(ImDrawList* dl, const Frame& f, int rows) const;
    void paint_selection(ImDrawList* dl, const Frame& f, const Lines& lines,
                         const terminal::ScreenSnapshot& snap) const;
    void paint_link_underline(ImDrawList* dl, const Frame& f, int rows) const;
    // Draws the cursor (live screen only) and returns its top-left, where the IME window goes.
    ImVec2 paint_cursor(ImDrawList* dl, const Frame& f, const terminal::ScreenSnapshot& snap,
                        bool active) const;
    std::uint8_t mouse_buttons_ = 0;  // bit per button 1..3 pressed inside and not yet released
    std::optional<CellPos> last_mouse_cell_;

    // Selection ends as (line key, column): key is a history line_id or kScreenKey + screen row,
    // so a selection made while scrolled back covers cells of history lines too.
    struct SelPoint {
        std::uint64_t key = 0;
        int col = 0;
        friend bool operator==(const SelPoint&, const SelPoint&) = default;
    };
    std::optional<SelPoint> sel_a_;  // anchor
    std::optional<SelPoint> sel_b_;  // end
    bool selecting_ = false;
    std::chrono::steady_clock::time_point drag_scrolled_at_{};
    bool hovered_ = false;
    std::vector<std::vector<std::string>> dropped_;
    // Ctrl+hover link: where the pointer was when it was looked up, and what it found.
    struct HoverLink {
        int line = -1;  // combined line index (history then screen)
        int col = -1;
        std::uint64_t seq = 0;
        int available = -1;
        std::optional<LinkTarget> target;
        std::vector<std::pair<int, std::pair<int, int>>> spans;  // line, [col0, col1)
    };
    HoverLink hover_link_;
    // Looks the pointer's link up again when the pointer, the screen or the history changed.
    void update_hover_link(TerminalSource& source, const terminal::ScreenSnapshot& snap, const Lines& lines,
                           int mouse_line, int mouse_col);
    static bool find_text_link(const Lines& lines, int first, int last, int mouse_line, int mouse_col,
                               const std::string& cwd, HoverLink& h);
    int drawn_in_ = -1;  // the last frame that drew it
    std::optional<GridSize> pending_size_;
    std::chrono::steady_clock::time_point pending_since_{};
    std::optional<GridSize> requested_size_;
    bool controlled_size_ = false;  // source.controls_size() at the last resize check
    std::string paste_pending_;
    bool open_paste_popup_ = false;
    bool open_context_menu_ = false;
    std::string notice_;
    std::vector<std::string> commands_;
    std::vector<std::string> requested_;
    // Scrollback: lines of history above the live screen (0 = live).
    int scroll_offset_ = 0;
    bool dragging_scrollbar_ = false;
    std::shared_ptr<const std::vector<HistoryLineText>> hist_;  // this frame's history
    // Search over history + screen (case-insensitive). Lines are indexed history first.
    struct Match {
        int line = 0;
        int col = 0;
        int len = 0;
    };
    bool search_open_ = false;
    bool search_focus_ = false;
    bool refocus_ = false;
    char search_buf_[256] = {};
    std::string search_query_;
    std::size_t search_lines_seen_ = 0;
    std::uint64_t search_screen_seq_ = 0;
    std::vector<Match> matches_;
    int match_index_ = -1;
    bool jump_to_match_ = false;
};

}  // namespace agentdesk::ui
