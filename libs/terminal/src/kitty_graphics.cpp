// KittyGraphics: command parsing, image data, placements and what scrolling does to them.
#include "kitty_graphics.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <tuple>
#include <utility>

#include "agentdesk/terminal/base64.hpp"
#include "inflate.hpp"

namespace agentdesk::terminal {

namespace {

constexpr std::size_t kMaxImages = 1024;          // of one screen
constexpr std::size_t kMaxPlacements = 1024;      // of one screen, history included
constexpr std::size_t kMaxShownPlacements = 256;  // told to a window: the nearest to the screen's bottom
constexpr int kMaxCells = 10'000;                 // a placement's columns or rows
constexpr double kMaxDrawnSide = 1e7;             // pixels

int clamp_int(std::uint32_t v, int max) {
    return static_cast<int>(std::min<std::uint32_t>(v, static_cast<std::uint32_t>(max)));
}

int pixels(double v) {
    return static_cast<int>(std::lround(std::clamp(v, 1.0, kMaxDrawnSide)));
}

int cells_for(int length, int cell) {
    return (length + cell - 1) / cell;
}

// Width and height from a PNG file's header; nullopt when it is not a PNG file.
std::optional<std::pair<std::uint32_t, std::uint32_t>> png_size(std::string_view file) {
    static constexpr std::string_view kStart("\x89PNG\r\n\x1a\n\0\0\0\rIHDR", 16);
    if (file.size() < 33 || !file.starts_with(kStart))
        return std::nullopt;
    const auto number = [&](std::size_t at) {
        std::uint32_t v = 0;
        for (std::size_t i = 0; i < 4; ++i)
            v = (v << 8) | static_cast<unsigned char>(file[at + i]);
        return v;
    };
    return std::pair{number(16), number(20)};
}

// A whole number as a command writes it: at most 11 characters, digits after an optional minus sign.
std::optional<std::int64_t> read_number(std::string_view value) {
    const bool negative = value.starts_with('-');
    const std::string_view digits = value.substr(negative ? 1 : 0);
    if (value.size() > 11 || digits.empty())
        return std::nullopt;
    std::int64_t n = 0;
    for (const char d : digits) {
        if (d < '0' || d > '9')
            return std::nullopt;
        n = n * 10 + (d - '0');
    }
    return negative ? -n : n;
}

// The field of `c` that `key` sets, or null when `fields` does not have that key.
template <class Command, class T, std::size_t N>
T* field_for(Command& c, char key, const std::pair<char, T Command::*> (&fields)[N]) {
    for (const auto& [name, field] : fields)
        if (name == key)
            return &(c.*field);
    return nullptr;
}

std::string answer(std::uint32_t quiet, std::uint32_t id, std::uint32_t number, std::uint32_t placement,
                   std::string_view message) {
    if ((id == 0 && number == 0) || quiet >= 2 || (quiet == 1 && message == "OK"))
        return {};
    std::string out = "\x1b_G";
    if (id != 0)
        out += "i=" + std::to_string(id);
    if (number != 0)
        out += (id != 0 ? ",I=" : "I=") + std::to_string(number);
    if (placement != 0)
        out += ",p=" + std::to_string(placement);
    out += ';';
    out += message;
    out += "\x1b\\";
    return out;
}

}  // namespace

// ---- commands

// One key=value pair, neither part empty. False when the value is not one this key can have, which makes
// the whole command invalid.
bool KittyGraphics::set_key(Command& c, char key, std::string_view value) {
    static constexpr std::pair<char, char Command::*> kLetters[] = {
        {'a', &Command::action},
        {'t', &Command::medium},
        {'o', &Command::compression},
        {'d', &Command::erase},
    };
    static constexpr std::pair<char, std::uint32_t Command::*> kNumbers[] = {
        {'q', &Command::quiet},       {'f', &Command::format},    {'i', &Command::id},
        {'I', &Command::number},      {'p', &Command::placement}, {'s', &Command::data_width},
        {'v', &Command::data_height}, {'S', &Command::file_size}, {'O', &Command::file_offset},
        {'x', &Command::src_x},       {'y', &Command::src_y},     {'w', &Command::src_width},
        {'h', &Command::src_height},  {'X', &Command::x_offset},  {'Y', &Command::y_offset},
        {'c', &Command::columns},     {'r', &Command::rows},      {'P', &Command::parent},
    };
    if (char* letter = field_for(c, key, kLetters)) {
        if (value.size() != 1)
            return false;
        *letter = value[0];
        return true;
    }
    const auto n = read_number(value);
    if (!n)
        return false;
    if (key == 'z') {
        if (*n < std::numeric_limits<std::int32_t>::min() || *n > std::numeric_limits<std::int32_t>::max())
            return false;
        c.z = static_cast<std::int32_t>(*n);
        return true;
    }
    if (key == 'H' || key == 'V')
        return true;  // offsets from a parent placement, which display() refuses
    // The others have no sign, not even "-0".
    if (value[0] == '-' || *n > std::numeric_limits<std::uint32_t>::max())
        return false;
    const auto v = static_cast<std::uint32_t>(*n);
    if (key == 'm')
        c.more = v != 0;
    else if (key == 'C')
        c.keep_cursor = v == 1;
    else if (key == 'U')
        c.is_virtual = v == 1;
    else if (std::uint32_t* number = field_for(c, key, kNumbers))
        *number = v;
    // Keys of a newer protocol are ignored, as the specification asks.
    return true;
}

std::optional<KittyGraphics::Command> KittyGraphics::parse(std::string_view text) {
    Command c;
    const auto semicolon = text.find(';');
    if (semicolon != std::string_view::npos)
        c.payload = text.substr(semicolon + 1);
    std::string_view keys = text.substr(0, semicolon);
    while (!keys.empty()) {
        const auto comma = keys.find(',');
        const std::string_view pair = keys.substr(0, comma);
        keys.remove_prefix(comma == std::string_view::npos ? keys.size() : comma + 1);
        if (pair.empty())
            continue;
        if (pair.size() < 3 || pair[1] != '=' || !set_key(c, pair[0], pair.substr(2)))
            return std::nullopt;
    }
    return c;
}

KittyGraphics::Outcome KittyGraphics::run(std::string_view command, const ImageGrid& grid,
                                          const ReadFile& read_file) {
    const auto parsed = parse(command);
    if (!parsed)
        return {};
    const Command& c = *parsed;
    switch (c.action) {
        case 't':
        case 'T':
        case 'q':
            return transmit(c, grid, read_file);
        case 'p':
            return display(c, grid);
        case 'd':
            upload_.reset();
            erase(c, grid);
            return {};
        default:
            return {answer(c.quiet, c.id, c.number, c.placement, "EINVAL: unsupported action"), {}};
    }
}

KittyGraphics::Outcome KittyGraphics::transmit(const Command& c, const ImageGrid& grid,
                                               const ReadFile& read_file) {
    // Later pieces carry only m (and q): anything that names another image starts afresh, so an
    // upload the program gave up does not swallow the next one.
    const bool continues = upload_ && (c.id == 0 || c.id == upload_->command.id) &&
                           (c.number == 0 || c.number == upload_->command.number) && c.action != 'q';
    if (!continues) {
        upload_.emplace();
        upload_->command = c;
        upload_->command.payload = {};
        if (c.id != 0 && c.number != 0)
            upload_->error = "EINVAL: both an image id and a number";
        else if (c.action == 'q' && c.id == 0)
            upload_->error = "EINVAL: a query needs an image id";
        else if (c.action != 'q' && c.id != 0)  // new data for an id: what it showed until now goes
            erase(Command{.erase = 'I', .id = c.id}, grid);
    }
    Upload& u = *upload_;
    u.command.quiet = std::max(u.command.quiet, c.quiet);
    if (u.error.empty()) {
        if (u.data.size() + c.payload.size() / 4 * 3 > kMaxImageBytes)
            u.error = "EFBIG: image too large";
        else if (!base64_append_decoded(u.data, c.payload))
            u.error = "EINVAL: invalid base64";
    }
    if (!u.error.empty())
        u.data = {};
    if (c.more)
        return {};
    Upload done = std::move(*upload_);
    upload_.reset();
    return finish_upload(std::move(done), grid, read_file);
}

std::shared_ptr<TerminalImage> KittyGraphics::decode(Upload& u, const ReadFile& read_file,
                                                     std::string& error) {
    const Command& c = u.command;
    const auto fail = [&](const char* why) {
        error = why;
        return nullptr;
    };
    if (c.format != 24 && c.format != 32 && c.format != 100)
        return fail("EINVAL: unsupported format");
    if (c.compression != 0 && c.compression != 'z')
        return fail("EINVAL: unsupported compression");
    if (c.medium == 'f' || c.medium == 't') {
        if (!read_file)
            return fail("EINVAL: unsupported medium");
        if (u.data.empty() || u.data.size() > 4096 || u.data.find('\0') != std::string::npos)
            return fail("EINVAL: invalid path");
        auto file = read_file({std::move(u.data), c.file_offset, c.file_size, c.medium == 't'});
        if (!file)
            return fail("EBADF: cannot read the file");
        u.data = std::move(*file);
    } else if (c.medium != 'd') {
        return fail("EINVAL: unsupported medium");
    }

    auto image = std::make_shared<TerminalImage>();
    std::uint32_t width = c.data_width, height = c.data_height;
    const auto size_ok = [&] {
        return width > 0 && height > 0 && width <= kMaxImageSide && height <= kMaxImageSide &&
               std::int64_t{width} * height <= kMaxImagePixels;
    };
    const bool png = c.format == 100;
    std::size_t expected = kMaxImageBytes;
    if (!png) {
        if (width == 0 || height == 0)
            return fail("EINVAL: dimensions required");
        if (!size_ok())
            return fail("EINVAL: dimensions too large");
        expected = std::size_t{width} * height * (c.format == 24 ? 3 : 4);
        if (expected > kMaxImagesBytes)
            return fail("EFBIG: image too large");
    }
    if (c.compression == 'z') {
        auto plain = inflate_zlib(u.data, expected);
        if (!plain)
            return fail("EINVAL: decompression failed");
        u.data = std::move(*plain);
    }
    if (png) {
        const auto size = png_size(u.data);
        if (!size)
            return fail("EBADPNG: not a PNG image");
        std::tie(width, height) = *size;
        if (!size_ok())
            return fail("EINVAL: dimensions too large");
    } else {
        if (u.data.size() < expected)
            return fail("ENODATA: insufficient image data");
        u.data.resize(expected);
    }
    image->format = png ? ImageFormat::kPng : c.format == 24 ? ImageFormat::kRgb : ImageFormat::kRgba;
    image->width = static_cast<int>(width);
    image->height = static_cast<int>(height);
    image->data = std::move(u.data);
    return image;
}

KittyGraphics::Outcome KittyGraphics::finish_upload(Upload upload, const ImageGrid& grid,
                                                    const ReadFile& read_file) {
    Command c = upload.command;
    std::string error = upload.error;
    std::shared_ptr<TerminalImage> image;
    if (error.empty())
        image = decode(upload, read_file, error);
    if (!image)
        return {answer(c.quiet, c.id, c.number, c.placement, error), {}};
    if (c.action == 'q')
        return {answer(c.quiet, c.id, c.number, c.placement, "OK"), {}};

    make_room(image->data.size());
    const bool unnamed = c.id == 0 && c.number == 0;
    if (c.id == 0)
        c.id = unused_id();
    image->key = next_key_++;
    Screen& s = active();
    s.images.push_back({c.id, c.number, std::move(image)});
    Outcome out;
    if (c.action == 'T')
        out = display(c, grid);
    else
        out.reply = answer(c.quiet, c.id, c.number, c.placement, "OK");
    if (unnamed)
        out.reply.clear();  // it does not know the id it was given
    return out;
}

KittyGraphics::Outcome KittyGraphics::display(const Command& c, const ImageGrid& grid) {
    Screen& s = active();
    const auto reply = [&](std::uint32_t id, std::string_view message) {
        return answer(c.quiet, id, c.number, c.placement, message);
    };
    if (c.parent != 0)
        return {reply(c.id, "EINVAL: relative placements are not supported"), {}};
    const Image* image = c.id != 0 ? find(s, c.id) : c.number != 0 ? find_number(s, c.number) : nullptr;
    if (image == nullptr)
        return {reply(c.id, "ENOENT: image not found"), {}};

    Placement p;
    p.image_id = image->id;
    p.id = c.placement;
    p.kind = c.is_virtual ? Kind::kVirtual : Kind::kAtCell;
    p.row = grid.cursor_row;
    p.col = grid.cursor_col;
    p.columns = clamp_int(c.columns, kMaxCells);
    p.rows = clamp_int(c.rows, kMaxCells);
    p.src_x = clamp_int(c.src_x, image->data->width);
    p.src_y = clamp_int(c.src_y, image->data->height);
    p.src_width = clamp_int(c.src_width, image->data->width);
    p.src_height = clamp_int(c.src_height, image->data->height);
    p.x_offset = clamp_int(c.x_offset, kMaxImageSide);
    p.y_offset = clamp_int(c.y_offset, kMaxImageSide);
    p.z = c.z;
    if (p.src_x >= image->data->width || p.src_y >= image->data->height)
        return {reply(image->id, "EINVAL: the source rectangle is outside the image"), {}};

    // A named placement moves; without a name each command adds one.
    if (p.id != 0)
        std::erase_if(s.placements,
                      [&](const Placement& o) { return o.image_id == p.image_id && o.id == p.id; });
    if (s.placements.size() >= kMaxPlacements)
        s.placements.erase(s.placements.begin());
    s.placements.push_back(p);

    Outcome out{reply(image->id, "OK"), {}};
    if (p.kind == Kind::kAtCell && !c.keep_cursor) {
        // The cursor goes to the cell right of the image's last row, scrolling as output would; at
        // most a screenful, however many rows the program asked for.
        const ImagePlacement box = at_cell(p, *image->data, grid);
        const bool wraps = p.col + box.cols >= grid.cols;
        const int down = std::min(box.rows - 1 + (wraps ? 1 : 0), 2 * grid.rows - 1 - grid.cursor_row);
        for (int i = 0; i < down; ++i)
            out.moves +=
                "\x1b"
                "D";
        out.moves += "\x1b[" + std::to_string(wraps ? 1 : p.col + box.cols + 1) + "G";
    }
    return out;
}

void KittyGraphics::erase(const Command& c, const ImageGrid& grid) {
    Screen& s = active();
    // Upper case also frees the data of images that show nowhere any more.
    const bool free_images = c.erase >= 'A' && c.erase <= 'Z';
    const char what = static_cast<char>(free_images ? c.erase - 'A' + 'a' : c.erase);
    const auto box_of = [&](const Placement& p) { return shown(p, *find(s, p.image_id)->data, grid); };
    const auto covers = [&](const Placement& p, int row, int col) {
        if (p.kind == Kind::kVirtual)
            return false;
        const ImagePlacement b = box_of(p);
        return row >= b.row && row < b.row + b.rows && col >= b.col && col < b.col + b.cols;
    };
    // Cells are counted from 1; 0 or a huge number is no cell.
    const int row = clamp_int(c.src_y, kMaxCells) - 1;
    const int col = clamp_int(c.src_x, kMaxCells) - 1;
    switch (what) {
        case 'a':
            remove_placements(s, free_images, [&](const Placement& p) {
                if (p.kind == Kind::kVirtual)
                    return false;
                const ImagePlacement b = box_of(p);
                return b.row + b.rows > 0 && b.row < grid.rows;
            });
            break;
        case 'i':
        case 'n': {
            const Image* image = what == 'i' ? find(s, c.id) : find_number(s, c.number);
            if (image == nullptr)
                return;
            const std::uint32_t id = image->id;
            const bool any = remove_placements(s, free_images, [&](const Placement& p) {
                return p.image_id == id && (c.placement == 0 || p.id == c.placement);
            });
            if (free_images && (any || c.placement == 0))
                free_if_unused(s, id);
            break;
        }
        case 'c':
            remove_placements(s, free_images, [&](const Placement& p) {
                return covers(p, grid.cursor_row, grid.cursor_col);
            });
            break;
        case 'p':
            remove_placements(s, free_images, [&](const Placement& p) { return covers(p, row, col); });
            break;
        case 'q':
            remove_placements(s, free_images,
                              [&](const Placement& p) { return p.z == c.z && covers(p, row, col); });
            break;
        case 'x':
            remove_placements(s, free_images, [&](const Placement& p) {
                if (p.kind == Kind::kVirtual || col < 0)
                    return false;
                const ImagePlacement b = box_of(p);
                return col >= b.col && col < b.col + b.cols;
            });
            break;
        case 'y':
            remove_placements(s, free_images, [&](const Placement& p) {
                if (p.kind == Kind::kVirtual || row < 0)
                    return false;
                const ImagePlacement b = box_of(p);
                return row >= b.row && row < b.row + b.rows;
            });
            break;
        case 'z':
            remove_placements(s, free_images,
                              [&](const Placement& p) { return p.kind != Kind::kVirtual && p.z == c.z; });
            break;
        case 'r': {  // images whose ids are in [x, y]
            const auto in_range = [&](std::uint32_t id) { return id >= c.src_x && id <= c.src_y; };
            remove_placements(s, free_images, [&](const Placement& p) { return in_range(p.image_id); });
            if (free_images)
                std::erase_if(s.images, [&](const Image& i) { return in_range(i.id); });
            break;
        }
        default:
            break;  // f: animation frames, which there are none of
    }
}

// ---- images

KittyGraphics::Image* KittyGraphics::find(Screen& s, std::uint32_t id) {
    const auto it =
        std::find_if(s.images.begin(), s.images.end(), [&](const Image& i) { return i.id == id; });
    return it == s.images.end() ? nullptr : &*it;
}

const KittyGraphics::Image* KittyGraphics::find(const Screen& s, std::uint32_t id) {
    return find(const_cast<Screen&>(s), id);
}

// Several images can share a number; it means the newest.
KittyGraphics::Image* KittyGraphics::find_number(Screen& s, std::uint32_t number) {
    if (number == 0)
        return nullptr;
    const auto it =
        std::find_if(s.images.rbegin(), s.images.rend(), [&](const Image& i) { return i.number == number; });
    return it == s.images.rend() ? nullptr : &*it;
}

// Placeholder cells name the image only (libvterm keeps no underline colour, which could name the
// placement): its first virtual placement.
const KittyGraphics::Placement* KittyGraphics::find_virtual(const Screen& s, std::uint32_t image_id) {
    const auto it = std::find_if(s.placements.begin(), s.placements.end(), [&](const Placement& p) {
        return p.kind == Kind::kVirtual && p.image_id == image_id;
    });
    return it == s.placements.end() ? nullptr : &*it;
}

// What a run of placeholder cells on `row` shows of a virtual placement.
KittyGraphics::Placement KittyGraphics::slots_of(const Placement& virtual_one, const ImageSlots& run,
                                                 int row) {
    Placement p = virtual_one;
    p.kind = Kind::kSlots;
    p.row = row;
    p.col = run.col;
    p.slot_row = run.image_row;
    p.slot_col = run.image_col;
    p.slot_width = run.width;
    return p;
}

std::shared_ptr<const TerminalImage> KittyGraphics::image(std::uint64_t key) const {
    for (const Screen* s : {&main_, &alternate_})
        for (const Image& i : s->images)
            if (i.data->key == key)
                return i.data;
    return nullptr;
}

void KittyGraphics::free_if_unused(Screen& s, std::uint32_t id) {
    if (std::none_of(s.placements.begin(), s.placements.end(),
                     [&](const Placement& p) { return p.image_id == id; }))
        std::erase_if(s.images, [&](const Image& i) { return i.id == id; });
}

template <class Match>
bool KittyGraphics::remove_placements(Screen& s, bool free_images, const Match& match) {
    std::vector<std::uint32_t> ids;
    std::erase_if(s.placements, [&](const Placement& p) {
        if (!match(p))
            return false;
        ids.push_back(p.image_id);
        return true;
    });
    if (free_images)
        for (const std::uint32_t id : ids)
            free_if_unused(s, id);
    return !ids.empty();
}

// Over the limit the oldest images go, those that show nowhere first.
void KittyGraphics::make_room(std::size_t bytes) {
    for (Screen* s : {&main_, &alternate_})
        while (s->images.size() >= kMaxImages) {
            const std::uint32_t id = s->images.front().id;
            remove_placements(*s, false, [&](const Placement& p) { return p.image_id == id; });
            s->images.erase(s->images.begin());
        }
    for (;;) {
        std::size_t total = bytes;
        for (const Screen* s : {&main_, &alternate_})
            for (const Image& i : s->images)
                total += i.data->data.size();
        if (total <= kMaxImagesBytes)
            return;
        std::optional<std::tuple<bool, std::uint64_t, Screen*, std::uint32_t>> oldest;
        for (Screen* s : {&main_, &alternate_})
            for (const Image& i : s->images) {
                const bool used = std::any_of(s->placements.begin(), s->placements.end(),
                                              [&](const Placement& p) { return p.image_id == i.id; });
                const auto candidate = std::tuple{used, i.data->key, s, i.id};
                if (!oldest ||
                    std::pair{used, i.data->key} < std::pair{std::get<0>(*oldest), std::get<1>(*oldest)})
                    oldest = candidate;
            }
        if (!oldest)
            return;
        Screen& s = *std::get<2>(*oldest);
        const std::uint32_t id = std::get<3>(*oldest);
        remove_placements(s, false, [&](const Placement& p) { return p.image_id == id; });
        std::erase_if(s.images, [&](const Image& i) { return i.id == id; });
    }
}

std::uint32_t KittyGraphics::unused_id() {
    do {
        if (++next_id_ == 0)
            next_id_ = 0x8000'0000u;
    } while (find(main_, next_id_) != nullptr || find(alternate_, next_id_) != nullptr);
    return next_id_;
}

// ---- where images show

// An image put at a cell. With both columns and rows it is stretched over them, with one of them the
// other follows from its shape, and without either it is shown pixel by pixel.
ImagePlacement KittyGraphics::at_cell(const Placement& p, const TerminalImage& image, const ImageGrid& grid) {
    ImagePlacement out;
    out.image = image.key;
    out.src_x = p.src_x;
    out.src_y = p.src_y;
    out.src_width = std::min(p.src_width == 0 ? image.width : p.src_width, image.width - p.src_x);
    out.src_height = std::min(p.src_height == 0 ? image.height : p.src_height, image.height - p.src_y);
    out.x = std::min(p.x_offset, grid.cell_width - 1);
    out.y = std::min(p.y_offset, grid.cell_height - 1);
    const double ratio = static_cast<double>(out.src_height) / out.src_width;
    const double fit_width = static_cast<double>(p.columns) * grid.cell_width - out.x;
    const double fit_height = static_cast<double>(p.rows) * grid.cell_height - out.y;
    out.width = pixels(p.columns != 0 ? fit_width : p.rows != 0 ? fit_height / ratio : out.src_width);
    out.height = pixels(p.rows != 0 ? fit_height : p.columns != 0 ? fit_width * ratio : out.src_height);
    out.cols = cells_for(out.x + out.width, grid.cell_width);
    out.rows = cells_for(out.y + out.height, grid.cell_height);
    out.row = p.row;
    out.col = p.col;
    out.z = p.z;
    return out;
}

// Placeholder cells: the whole image is fitted into its grid of slots, keeping its shape, and centred;
// these cells show their part of it.
ImagePlacement KittyGraphics::at_slots(const Placement& p, const TerminalImage& image,
                                       const ImageGrid& grid) {
    const int columns = p.columns != 0 ? p.columns : cells_for(image.width, grid.cell_width);
    const int rows = p.rows != 0 ? p.rows : cells_for(image.height, grid.cell_height);
    const double box_width = static_cast<double>(columns) * grid.cell_width;
    const double box_height = static_cast<double>(rows) * grid.cell_height;
    const double scale = std::min(box_width / image.width, box_height / image.height);
    ImagePlacement out;
    out.image = image.key;
    out.src_width = image.width;
    out.src_height = image.height;
    out.width = pixels(image.width * scale);
    out.height = pixels(image.height * scale);
    out.x = static_cast<int>(std::floor((box_width - out.width) / 2)) - p.slot_col * grid.cell_width;
    out.y = static_cast<int>(std::floor((box_height - out.height) / 2)) - p.slot_row * grid.cell_height;
    out.row = p.row;
    out.col = p.col;
    out.cols = p.slot_width;
    out.rows = 1;
    out.z = p.z;
    return out;
}

// The cells a placement shows in, after what a scroll region cut off.
ImagePlacement KittyGraphics::shown(const Placement& p, const TerminalImage& image, const ImageGrid& grid) {
    if (p.kind == Kind::kSlots)
        return at_slots(p, image, grid);
    ImagePlacement out = at_cell(p, image, grid);
    out.row += p.cut_top;
    out.rows -= p.cut_top + p.cut_bottom;
    out.y -= p.cut_top * grid.cell_height;
    return out;
}

bool KittyGraphics::has_virtual(bool main_screen) const {
    const Screen& s = main_screen ? main_ : active();
    return std::any_of(s.placements.begin(), s.placements.end(),
                       [](const Placement& p) { return p.kind == Kind::kVirtual; });
}

std::vector<ImagePlacement> KittyGraphics::placements(const ImageGrid& grid, int history,
                                                      const std::vector<ImageSlots>& slots) const {
    struct Shown {
        ImagePlacement at;
        std::uint32_t image_id;
        std::uint32_t id;
        bool slots;
    };
    const Screen& s = active();
    std::vector<Shown> all;
    const auto add = [&](const Placement& p) {
        const Image* image = find(s, p.image_id);
        if (image == nullptr)
            return;
        const ImagePlacement at = shown(p, *image->data, grid);
        if (at.rows <= 0 || at.cols <= 0 || at.row + at.rows <= -history || at.row >= grid.rows ||
            at.col >= grid.cols)
            return;
        // Rows of slots that continue each other are one placement: one drawing for the whole image.
        if (p.kind == Kind::kSlots) {
            for (std::size_t i = 0; i < std::min<std::size_t>(all.size(), 8); ++i) {
                Shown& above = all[all.size() - 1 - i];
                if (above.slots && above.at.image == at.image && above.at.col == at.col &&
                    above.at.cols == at.cols && above.at.x == at.x && above.at.z == at.z &&
                    above.at.row + above.at.rows == at.row &&
                    above.at.y - above.at.rows * grid.cell_height == at.y) {
                    ++above.at.rows;
                    return;
                }
            }
        }
        all.push_back({at, p.image_id, p.id, p.kind == Kind::kSlots});
    };
    for (const Placement& p : s.placements)
        if (p.kind != Kind::kVirtual)
            add(p);
    for (const ImageSlots& run : slots) {
        const Placement* v = find_virtual(s, run.image_id);
        if (v == nullptr)
            continue;
        add(slots_of(*v, run, run.row));
    }
    if (all.size() > kMaxShownPlacements) {
        std::stable_sort(all.begin(), all.end(), [](const Shown& a, const Shown& b) {
            return a.at.row + a.at.rows > b.at.row + b.at.rows;
        });
        all.resize(kMaxShownPlacements);
    }
    // Bottom to top, as the protocol orders them.
    std::stable_sort(all.begin(), all.end(), [](const Shown& a, const Shown& b) {
        return std::tie(a.at.z, a.image_id, a.id) < std::tie(b.at.z, b.image_id, b.id);
    });
    std::vector<ImagePlacement> out;
    out.reserve(all.size());
    for (const Shown& a : all)
        out.push_back(a.at);
    return out;
}

// ---- the screen moves

void KittyGraphics::use_alternate(bool on) {
    on_alternate_ = on;
    alternate_ = {};
    upload_.reset();
}

void KittyGraphics::row_to_history(const std::vector<ImageSlots>& slots) {
    for (Placement& p : main_.placements)
        if (p.kind != Kind::kVirtual)
            --p.row;
    // The history keeps text only: what its placeholder cells show is remembered here instead.
    for (const ImageSlots& run : slots) {
        const Placement* v = find_virtual(main_, run.image_id);
        if (v == nullptr)
            continue;
        const Placement p = slots_of(*v, run, -1);
        if (main_.placements.size() >= kMaxPlacements) {
            const auto oldest = std::find_if(main_.placements.begin(), main_.placements.end(),
                                             [](const Placement& o) { return o.kind != Kind::kVirtual; });
            if (oldest == main_.placements.end())
                return;
            main_.placements.erase(oldest);
        }
        main_.placements.push_back(p);
    }
}

std::vector<ImageSlots> KittyGraphics::row_from_history() {
    std::vector<ImageSlots> slots;
    std::erase_if(main_.placements, [&](const Placement& p) {
        if (p.kind != Kind::kSlots || p.row != -1)
            return false;
        slots.push_back({p.image_id, 0, p.col, p.slot_width, p.slot_row, p.slot_col});
        return true;
    });
    for (Placement& p : main_.placements)
        if (p.kind != Kind::kVirtual)
            ++p.row;
    return slots;
}

void KittyGraphics::scrolled(int top, int bottom, int dy, int pushed, const ImageGrid& grid) {
    Screen& s = active();
    if (s.placements.empty() || dy == 0)
        return;
    if (pushed > 0) {
        // row_to_history() moved everything up already; what is below a region did not move.
        for (Placement& p : s.placements)
            if (p.kind == Kind::kAtCell && p.row + pushed >= bottom)
                p.row += pushed;
        return;
    }
    const bool whole_screen = top <= 0 && bottom >= grid.rows;
    std::erase_if(s.placements, [&](Placement& p) {
        if (p.kind != Kind::kAtCell)
            return false;
        const ImagePlacement b = shown(p, *find(s, p.image_id)->data, grid);
        const int end = b.row + b.rows;
        if (end <= 0 || b.row >= grid.rows)
            return false;  // in the history
        // Of a region, only images wholly inside move, and what leaves it is cut off.
        if (!whole_screen && (b.row < top || end > bottom))
            return false;
        p.row += dy;
        if (!whole_screen) {
            p.cut_top += std::max(0, top - (b.row + dy));
            p.cut_bottom += std::max(0, end + dy - bottom);
        }
        const ImagePlacement now = shown(p, *find(s, p.image_id)->data, grid);
        return now.rows <= 0 || now.row + now.rows <= 0 || now.row >= grid.rows;
    });
}

void KittyGraphics::clear(const ImageGrid& grid, Where where) {
    Screen& s = active();
    remove_placements(s, true, [&](const Placement& p) {
        if (p.kind == Kind::kVirtual)
            return false;
        const ImagePlacement b = shown(p, *find(s, p.image_id)->data, grid);
        return where == Where::kHistory ? b.row + b.rows <= 0 : b.row + b.rows > 0 && b.row < grid.rows;
    });
}

void KittyGraphics::screen_cleared(const ImageGrid& grid) {
    clear(grid, Where::kScreen);
}

void KittyGraphics::history_cleared(const ImageGrid& grid) {
    if (!on_alternate_)
        clear(grid, Where::kHistory);
}

// ---- handover

void KittyGraphics::save(ByteWriter& w) const {
    const auto put_command = [&](const Command& c) {
        for (const char v : {c.action, c.medium, c.compression, c.erase})
            w.u8(static_cast<std::uint8_t>(v));
        for (const std::uint32_t v :
             {c.quiet, c.format, c.id, c.number, c.placement, c.data_width, c.data_height, c.file_size,
              c.file_offset, c.src_x, c.src_y, c.src_width, c.src_height, c.x_offset, c.y_offset, c.columns,
              c.rows, c.parent})
            w.u32(v);
        w.i32(c.z);
        w.boolean(c.keep_cursor);
        w.boolean(c.is_virtual);
    };
    for (const Screen* s : {&main_, &alternate_}) {
        w.u64(s->images.size());
        for (const Image& i : s->images) {
            w.u32(i.id);
            w.u32(i.number);
            w.u64(i.data->key);
            w.u8(static_cast<std::uint8_t>(i.data->format));
            w.i32(i.data->width);
            w.i32(i.data->height);
            w.str(i.data->data);
        }
        w.u64(s->placements.size());
        for (const Placement& p : s->placements) {
            w.u32(p.image_id);
            w.u32(p.id);
            w.u8(static_cast<std::uint8_t>(p.kind));
            for (const int v :
                 {p.row, p.col, p.columns, p.rows, p.src_x, p.src_y, p.src_width, p.src_height, p.x_offset,
                  p.y_offset, p.z, p.cut_top, p.cut_bottom, p.slot_row, p.slot_col, p.slot_width})
                w.i32(v);
        }
    }
    w.boolean(on_alternate_);
    w.u64(next_key_);
    w.u32(next_id_);
    w.boolean(upload_.has_value());
    if (upload_) {
        put_command(upload_->command);
        w.str(upload_->data);
        w.str(upload_->error);
    }
}

void KittyGraphics::load(ByteReader& r) {
    const auto get_command = [&] {
        Command c;
        for (char* v : {&c.action, &c.medium, &c.compression, &c.erase})
            *v = static_cast<char>(r.u8());
        for (std::uint32_t* v :
             {&c.quiet, &c.format, &c.id, &c.number, &c.placement, &c.data_width, &c.data_height,
              &c.file_size, &c.file_offset, &c.src_x, &c.src_y, &c.src_width, &c.src_height, &c.x_offset,
              &c.y_offset, &c.columns, &c.rows, &c.parent})
            *v = r.u32();
        c.z = r.i32();
        c.keep_cursor = r.boolean();
        c.is_virtual = r.boolean();
        return c;
    };
    for (Screen* s : {&main_, &alternate_}) {
        const auto images = r.count(33);
        for (std::uint64_t n = 0; n < images && r.ok(); ++n) {
            Image i;
            i.id = r.u32();
            i.number = r.u32();
            auto data = std::make_shared<TerminalImage>();
            data->key = r.u64();
            const auto format = r.u8();
            data->width = r.i32();
            data->height = r.i32();
            data->data = r.str();
            if (format > static_cast<std::uint8_t>(ImageFormat::kPng) || data->width < 1 ||
                data->height < 1 || data->width > kMaxImageSide || data->height > kMaxImageSide)
                r.fail();
            data->format = static_cast<ImageFormat>(format);
            i.data = std::move(data);
            s->images.push_back(std::move(i));
        }
        const auto placements = r.count(73);
        for (std::uint64_t n = 0; n < placements && r.ok(); ++n) {
            Placement p;
            p.image_id = r.u32();
            p.id = r.u32();
            const auto kind = r.u8();
            for (int* v : {&p.row, &p.col, &p.columns, &p.rows, &p.src_x, &p.src_y, &p.src_width,
                           &p.src_height, &p.x_offset, &p.y_offset, &p.z, &p.cut_top, &p.cut_bottom,
                           &p.slot_row, &p.slot_col, &p.slot_width})
                *v = r.i32();
            // Every placement has its image, and draws a part of it.
            const Image* image = find(*s, p.image_id);
            if (kind > static_cast<std::uint8_t>(Kind::kSlots) || image == nullptr || p.src_x < 0 ||
                p.src_y < 0 || p.src_x >= image->data->width || p.src_y >= image->data->height)
                r.fail();
            p.kind = static_cast<Kind>(kind);
            s->placements.push_back(p);
        }
    }
    on_alternate_ = r.boolean();
    next_key_ = r.u64();
    next_id_ = r.u32();
    if (r.boolean()) {
        upload_.emplace();
        upload_->command = get_command();
        upload_->data = r.str();
        upload_->error = r.str();
    }
}

}  // namespace agentdesk::terminal
