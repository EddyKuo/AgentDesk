#pragma once

// The kitty graphics protocol (https://sw.kovidgoyal.net/kitty/graphics-protocol/) inside VtEngine:
// runs the commands a program sends, keeps the images and where they are, and moves them with the
// rows they are on. The two screens (main and alternate) have their own images, as in kitty.
//
// Not supported, and answered with an error: animations, placements relative to another one, and
// shared memory.

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "agentdesk/terminal/bytes.hpp"
#include "agentdesk/terminal/image.hpp"

namespace agentdesk::terminal {

// The grid a command runs on.
struct ImageGrid {
    int rows = 0;
    int cols = 0;
    int cell_width = 1;  // pixels
    int cell_height = 1;
    int cursor_row = 0;
    int cursor_col = 0;
};

// Placeholder cells next to each other on one row that show neighbouring slots of one image.
struct ImageSlots {
    std::uint32_t image_id = 0;
    int row = 0;  // on the screen
    int col = 0;
    int width = 0;      // cells
    int image_row = 0;  // the slot of the first cell, in the image's own grid
    int image_col = 0;
};

class KittyGraphics {
public:
    using ReadFile = std::function<std::optional<std::string>(const ImageFileRequest&)>;
    struct Outcome {
        std::string reply;  // for the program
        std::string moves;  // output that puts the cursor where the command leaves it
    };

    explicit KittyGraphics(std::uint64_t first_key) : next_key_(first_key) {}

    // One command: an APC string without its leading G.
    Outcome run(std::string_view command, const ImageGrid& grid, const ReadFile& read_file);

    // What happens to the screen under the images.
    void use_alternate(bool on);  // entering and leaving both clear the alternate screen's images
    void row_to_history(const std::vector<ImageSlots>& slots);  // the main screen's top row moved up
    std::vector<ImageSlots> row_from_history();  // and came back: the slots its placeholder cells show
    // Rows [top, bottom) moved by `dy`. `pushed`: that many went into the history just before.
    void scrolled(int top, int bottom, int dy, int pushed, const ImageGrid& grid);
    void screen_cleared(const ImageGrid& grid);
    void history_cleared(const ImageGrid& grid);

    [[nodiscard]] bool empty() const { return main_.images.empty() && alternate_.images.empty(); }
    // Whether placeholder cells could show anything on the screen in use, or on the main one.
    [[nodiscard]] bool has_virtual(bool main_screen) const;
    [[nodiscard]] std::shared_ptr<const TerminalImage> image(std::uint64_t key) const;
    // Everything that shows on the screen in use or, on the main one, in its last `history` rows.
    [[nodiscard]] std::vector<ImagePlacement> placements(const ImageGrid& grid, int history,
                                                         const std::vector<ImageSlots>& slots) const;

    void save(ByteWriter& w) const;
    void load(ByteReader& r);  // marks `r` failed when the data does not check out

private:
    struct Command {
        char action = 't';
        char medium = 'd';
        char compression = 0;
        char erase = 'a';
        std::uint32_t quiet = 0;
        std::uint32_t format = 32;
        std::uint32_t id = 0;
        std::uint32_t number = 0;
        std::uint32_t placement = 0;
        std::uint32_t data_width = 0, data_height = 0;
        std::uint32_t file_size = 0, file_offset = 0;
        std::uint32_t src_x = 0, src_y = 0, src_width = 0, src_height = 0;
        std::uint32_t x_offset = 0, y_offset = 0;
        std::uint32_t columns = 0, rows = 0;
        std::uint32_t parent = 0;
        std::int32_t z = 0;
        bool more = false;
        bool keep_cursor = false;
        bool is_virtual = false;
        std::string_view payload;
    };
    struct Image {
        std::uint32_t id = 0;
        std::uint32_t number = 0;
        std::shared_ptr<const TerminalImage> data;
    };
    enum class Kind : std::uint8_t {
        kAtCell,   // put at the cursor
        kVirtual,  // shows only where placeholder cells ask for it
        kSlots,    // a row of placeholder cells that went into the history
    };
    struct Placement {
        std::uint32_t image_id = 0;
        std::uint32_t id = 0;
        Kind kind = Kind::kAtCell;
        int row = 0;  // from the screen's top, negative in the history
        int col = 0;
        int columns = 0, rows = 0;  // cells to fit into, 0: by the image's size
        int src_x = 0, src_y = 0, src_width = 0, src_height = 0;
        int x_offset = 0, y_offset = 0;
        int z = 0;
        int cut_top = 0, cut_bottom = 0;                 // rows a scroll region has cut off
        int slot_row = 0, slot_col = 0, slot_width = 0;  // kSlots
    };
    struct Screen {
        std::vector<Image> images;  // oldest first
        std::vector<Placement> placements;
    };
    // A transmission whose data is still coming in pieces.
    struct Upload {
        Command command;  // of its first piece; its payload is not kept
        std::string data;
        std::string error;
    };
    enum class Where { kScreen, kHistory };

    static std::optional<Command> parse(std::string_view text);
    static bool set_key(Command& c, char key, std::string_view value);
    static Image* find(Screen& s, std::uint32_t id);
    static const Image* find(const Screen& s, std::uint32_t id);
    static Image* find_number(Screen& s, std::uint32_t number);
    static const Placement* find_virtual(const Screen& s, std::uint32_t image_id);
    static Placement slots_of(const Placement& virtual_one, const ImageSlots& run, int row);
    static ImagePlacement at_cell(const Placement& p, const TerminalImage& image, const ImageGrid& grid);
    static ImagePlacement at_slots(const Placement& p, const TerminalImage& image, const ImageGrid& grid);
    static ImagePlacement shown(const Placement& p, const TerminalImage& image, const ImageGrid& grid);
    template <class Match>
    static bool remove_placements(Screen& s, bool free_images, const Match& match);
    static void free_if_unused(Screen& s, std::uint32_t id);
    void clear(const ImageGrid& grid, Where where);

    Outcome transmit(const Command& c, const ImageGrid& grid, const ReadFile& read_file);
    Outcome finish_upload(Upload upload, const ImageGrid& grid, const ReadFile& read_file);
    Outcome display(const Command& c, const ImageGrid& grid);
    void erase(const Command& c, const ImageGrid& grid);
    // The image the finished upload describes, or an error message.
    static std::shared_ptr<TerminalImage> decode(Upload& upload, const ReadFile& read_file,
                                                 std::string& error);
    void make_room(std::size_t bytes);
    [[nodiscard]] std::uint32_t unused_id();
    [[nodiscard]] Screen& active() { return on_alternate_ ? alternate_ : main_; }
    [[nodiscard]] const Screen& active() const { return on_alternate_ ? alternate_ : main_; }

    Screen main_;
    Screen alternate_;
    bool on_alternate_ = false;
    std::optional<Upload> upload_;
    std::uint64_t next_key_;
    std::uint32_t next_id_ = 0x8000'0000u;  // for images the program gave no id
};

}  // namespace agentdesk::terminal
