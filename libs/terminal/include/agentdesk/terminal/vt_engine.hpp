#pragma once

// VtEngine: the libvterm wrapper that parses a program's output, answers its queries, encodes
// input, keeps scrollback history and produces immutable screen snapshots.

#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "agentdesk/terminal/image.hpp"
#include "agentdesk/terminal/program_status.hpp"

struct VTerm;
struct VTermScreen;

namespace agentdesk::terminal {

class KittyGraphics;
struct ImageGrid;

struct Rgb {
    std::uint8_t r = 0, g = 0, b = 0;
    friend bool operator==(const Rgb&, const Rgb&) = default;
};

enum CellAttr : std::uint8_t {
    kAttrBold = 1u << 0,
    kAttrItalic = 1u << 1,
    kAttrUnderline = 1u << 2,
    kAttrReverse = 1u << 3,
    kAttrStrike = 1u << 4,
    kAttrBlink = 1u << 5,
    kAttrConceal = 1u << 6,
};

inline constexpr std::size_t kMaxCharsPerCell = 6;  // VTERM_MAX_CHARS_PER_CELL

struct Cell {
    std::array<char32_t, kMaxCharsPerCell> chars{};  // 0-terminated; all zero = blank
    std::uint8_t width = 1;                          // 1 or 2; 0 = right half of a wide char
    std::uint8_t attrs = 0;
    bool default_fg = true;
    bool default_bg = true;
    Rgb fg;
    Rgb bg;
    // One of the 16 ANSI colours (0-15), else -1: a theme with its own ANSI table may draw it
    // differently; fg/bg still hold the standard RGB.
    std::int8_t fg_ansi = -1;
    std::int8_t bg_ansi = -1;
    friend bool operator==(const Cell&, const Cell&) = default;
};

struct CursorState {
    int row = 0;
    int col = 0;
    bool visible = true;
    friend bool operator==(const CursorState&, const CursorState&) = default;
};

// Immutable copy of the visible screen. `generation` changes on resize/reset; `seq` grows with
// every change, so consumers can detect gaps (design doc 3.7).
// Mouse reporting the program turned on. Only then do clicks and the wheel go to it.
enum class MouseMode : std::uint8_t { kNone, kClick, kDrag, kMove };

enum class MouseAction : std::uint8_t { kPress, kRelease, kMove };

// An OSC 8 hyperlink shown on one screen row: cells [col0, col1) open `uri`.
struct Hyperlink {
    int row = 0;
    int col0 = 0;
    int col1 = 0;
    std::string uri;
    friend bool operator==(const Hyperlink&, const Hyperlink&) = default;
};

struct ScreenSnapshot {
    int rows = 0;
    int cols = 0;
    std::vector<Cell> cells;  // row-major, rows * cols
    CursorState cursor;
    bool alt_screen = false;
    MouseMode mouse = MouseMode::kNone;  // what the program asked to receive (DECSET 1000/1002/1003)
    std::string title;
    std::uint64_t generation = 0;
    std::uint64_t seq = 0;
    // Per row: 1 when the row was soft-wrapped (its text continues on the next row). Copying
    // joins such rows without a line break. May be empty
    // (treated as all 0).
    std::vector<std::uint8_t> wrapped;
    std::vector<Hyperlink> links;  // OSC 8 links on the screen, by row
    // Images on the screen and in its history, bottom to top, for cells of this many pixels.
    std::vector<ImagePlacement> images;
    int cell_width = 0;  // 0: from an agent-host that shows no images
    int cell_height = 0;
    std::uint64_t newest_line_id = 0;  // of the history's last line, the one above the screen's first

    [[nodiscard]] bool row_wrapped(int row) const {
        return row >= 0 && static_cast<std::size_t>(row) < wrapped.size() &&
               wrapped[static_cast<std::size_t>(row)] != 0;
    }
    [[nodiscard]] const Cell& at(int row, int col) const {
        return cells[static_cast<std::size_t>(row) * static_cast<std::size_t>(cols) +
                     static_cast<std::size_t>(col)];
    }
    // UTF-8 text of one row (continuation cells skipped, trailing blanks trimmed).
    [[nodiscard]] std::string row_text(int row) const;
};

struct HistoryLine {
    std::uint64_t line_id = 0;
    std::vector<Cell> cells;
    bool wrapped = false;  // continues on the next line (soft wrap)
};

struct HistoryLimits {
    std::size_t max_lines = 10'000;
    std::size_t max_bytes = 16u * 1024u * 1024u;
};

struct VtEngineOptions {
    int rows = 40;
    int cols = 120;
    HistoryLimits history;
    std::size_t max_osc_bytes = 64 * 1024;  // per OSC sequence; larger ones are discarded whole
    std::uint64_t first_generation = 1;     // ScreenSnapshot::generation starts here
    // Pixels of a cell until the window that shows the terminal says (resize()).
    int cell_width = 10;
    int cell_height = 20;
};

enum class Key {
    kEnter,
    kTab,
    kBackspace,
    kEscape,
    kUp,
    kDown,
    kLeft,
    kRight,
    kInsert,
    kDelete,
    kHome,
    kEnd,
    kPageUp,
    kPageDown,
    kF1,
    kF2,
    kF3,
    kF4,
    kF5,
    kF6,
    kF7,
    kF8,
    kF9,
    kF10,
    kF11,
    kF12,
};

enum Modifier : std::uint8_t {
    kModNone = 0,
    kModShift = 1u << 0,
    kModAlt = 1u << 1,
    kModCtrl = 1u << 2,
};

// Event raised while feeding output. Called synchronously inside feed().
struct EngineEvents {
    std::function<void(const StatusReport&)> on_status;  // after the store was updated
    std::function<void()> on_bell;
    std::function<void()> on_shell_prompt;  // OSC 133 A: the store dropped its records
    // The bytes of a file the program wants shown as an image, or nullopt when it may not or cannot be
    // read. Without this function every such request is refused.
    std::function<std::optional<std::string>(const ImageFileRequest&)> read_image_file;
};

// Wraps libvterm. Single-threaded: one owner (the session actor) feeds output, encodes input
// and takes snapshots. Every byte must be fed in order; nothing may be dropped.
class VtEngine {
public:
    explicit VtEngine(const VtEngineOptions& options = {}, EngineEvents events = {});
    ~VtEngine();
    VtEngine(const VtEngine&) = delete;
    VtEngine& operator=(const VtEngine&) = delete;
    VtEngine(VtEngine&&) = delete;
    VtEngine& operator=(VtEngine&&) = delete;

    void feed(std::string_view bytes);
    // Feeds bytes held back from an incomplete trailing UTF-8 sequence (end of stream).
    void flush();
    // `cell_width` and `cell_height`: a cell's pixels, by which images are measured; 0 keeps them.
    void resize(int rows, int cols, int cell_width = 0, int cell_height = 0);

    // Input encoding according to the modes the program set (cursor keys, bracketed paste).
    void key(Key key, std::uint8_t mods = kModNone);
    void text(char32_t codepoint, std::uint8_t mods = kModNone);
    void paste(std::string_view utf8);
    // Mouse event at a cell (0-based), encoded per the program's mouse mode and protocol
    // (X10/UTF-8/SGR). button: 1 left, 2 middle, 3 right, 4/5 wheel up/down, 0 for a plain move.
    // Ignored while the program has mouse reporting off; moves are sent only when it asked.
    void mouse(int row, int col, int button, MouseAction action, std::uint8_t mods = kModNone);
    [[nodiscard]] MouseMode mouse_mode() const noexcept { return mouse_mode_; }
    // The program asked for win32-input-mode (CSI ?9001h, ConPTY does): modified Enter and
    // Escape are then sent as win32 key events, and a query for the mode (CSI ?9001$p) is answered
    // with its state. Codex needs that answer to turn on bracketed paste under ConPTY.
    [[nodiscard]] bool win32_input() const noexcept { return win32_on_; }

    // Bytes to write to the PTY input, in order: query replies (DA/DSR/CPR/OSC 7501) and
    // encoded input. The caller must write them before any later input.
    std::string take_pty_input();

    [[nodiscard]] ScreenSnapshot snapshot() const;
    [[nodiscard]] std::uint64_t seq() const noexcept { return seq_; }
    [[nodiscard]] const CursorState& cursor() const noexcept { return cursor_; }
    [[nodiscard]] std::size_t pending_utf8_bytes() const noexcept { return utf8_carry_.size(); }
    [[nodiscard]] std::uint64_t generation() const noexcept { return generation_; }
    [[nodiscard]] const std::deque<HistoryLine>& history() const noexcept { return history_; }
    [[nodiscard]] std::uint64_t first_history_line_id() const noexcept;
    [[nodiscard]] std::size_t history_bytes() const noexcept { return history_bytes_; }
    [[nodiscard]] bool history_truncated() const noexcept { return history_truncated_; }
    [[nodiscard]] const ProgramStatusStore& status() const noexcept { return status_; }
    [[nodiscard]] const std::string& cwd_uri() const noexcept { return cwd_uri_; }
    [[nodiscard]] bool status_query_answered() const noexcept { return status_query_answered_; }
    // The image of a placement's key; null once the program or the limits removed it.
    [[nodiscard]] std::shared_ptr<const TerminalImage> image(std::uint64_t key) const;

    // The root program exited: apply OSC 7501 lifetime rules.
    void on_process_exit();

    // agent-host's self-update (design doc 7.4 OQ-09; terminals keep running): the old host
    // saves the engine, the new host restores it and feeds the next byte.
    // Only between two bytes where no escape sequence is half read: the parser is in its ground
    // state (the UTF-8 carry and pending replies travel along).
    [[nodiscard]] bool at_handover_point() const;
    // Everything this engine holds (screens, modes, pen, history, links, OSC 7501 records, seq),
    // or empty when not at a handover point.
    [[nodiscard]] std::string save_state() const;
    // An engine that continues exactly where `state` stopped. `options` gives the limits; the size
    // comes from the state. Throws std::runtime_error when the data is not a state this build reads.
    static std::unique_ptr<VtEngine> restore(const VtEngineOptions& options, EngineEvents events,
                                             std::string_view state);

private:
    struct Callbacks;
    friend struct Callbacks;

    void bump() noexcept { ++seq_; }
    void push_history(int cols, const void* vterm_cells);
    bool pop_history(int cols, void* vterm_cells);
    void handle_osc(int command, std::string body);
    void handle_status_osc(const std::string& body);  // OSC 7501
    void handle_link_osc(const std::string& body);    // OSC 8
    void write_vt(std::string_view bytes);
    void run_image_commands();
    [[nodiscard]] ImageGrid image_grid() const;
    void move_links(int src_row0, int src_row1, int dest_row0, int dest_row1, int dy);
    [[nodiscard]] std::string cells_text(int row, int col0, int col1) const;
    [[nodiscard]] Cell convert(const void* vterm_cell) const;

    struct VTermDeleter {
        void operator()(VTerm* vt) const noexcept;
    };
    std::unique_ptr<VTerm, VTermDeleter> vt_;
    VTermScreen* screen_ = nullptr;
    VtEngineOptions options_;
    EngineEvents events_;
    std::string pty_input_;
    std::string utf8_carry_;
    std::deque<HistoryLine> history_;
    std::size_t history_bytes_ = 0;
    std::uint64_t next_line_id_ = 1;
    bool history_truncated_ = false;
    CursorState cursor_;
    bool alt_screen_ = false;
    MouseMode mouse_mode_ = MouseMode::kNone;
    bool win32_on_ = false;
    bool win32_known_ = false;  // the mode was set or reset at least once
    std::string win32_tail_;    // the part of a set or reset seen so far (it can span two writes)
    struct TrackedLink {
        Hyperlink link;
        std::string text;  // the cells' text when the link closed; overwritten cells drop it
    };
    std::vector<TrackedLink> links_;
    std::optional<std::pair<CursorState, std::string>> open_link_;  // OSC 8 opened at, uri
    std::string title_;
    std::string title_pending_;
    std::string osc_;
    int osc_command_ = 0;
    bool osc_overflow_ = false;
    std::string cwd_uri_;
    ProgramStatusStore status_;
    bool status_query_answered_ = false;
    int rows_ = 0;
    int cols_ = 0;
    std::uint64_t generation_;
    std::uint64_t seq_ = 0;
    std::unique_ptr<KittyGraphics> images_;
    std::string apc_;  // the APC string being read, while it can be an image command
    bool apc_wanted_ = false;
    std::vector<std::string> image_commands_;  // read, to be run where the write is split next
    int pushed_rows_ = 0;                      // rows the scroll in progress has put into the history
    int cell_width_;
    int cell_height_;
};

// Encodes a code point as UTF-8 (helper shared with tests and the renderer).
void append_utf8(std::string& out, char32_t cp);

}  // namespace agentdesk::terminal
