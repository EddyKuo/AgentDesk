// The Sheet layout's rules; see sheet.hpp.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "agentdesk/ui/sheet.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace agentdesk::ui::sheet {

// ---------------------------------------------------------------- options
int pane_gaps_of(std::string_view word) {
    for (const int g : {4, 8, 12})
        if (word == std::to_string(g))
            return g;
    return 0;
}

std::string pane_gaps_word(int gaps) {
    return gaps == 4 || gaps == 8 || gaps == 12 ? std::to_string(gaps) : "off";
}

void apply_options(layout::Node& tree, const Options& o) {
    if (o.pane_gaps <= 0)
        return;
    const auto gap = static_cast<float>(o.pane_gaps);
    const layout::Corners round{{11.0f, 11.0f, 11.0f, 11.0f}, "chrome"};
    if (layout::Node* n = tree.find("sheet")) {
        n->background = "chrome";
        n->corners.reset();
        n->gap = gap;
        n->divider.reset();
    }
    if (layout::Node* n = tree.find("main")) {
        n->background = "chrome";
        if (n->content.pane) {
            n->content.pane->gap = gap;
            n->content.pane->border = layout::Line{1.0f, "border"};
            n->content.pane->corners = round;
        }
    }
    if (layout::Node* n = tree.find("panel")) {
        n->background = "background";
        n->corners = round;
        n->padding = layout::Padding{};
    }
}

void follow_sidebar(layout::Node& tree) {
    const layout::Node* side = tree.find("sidebar");
    if (layout::Node* margin = tree.find("sheet-left-margin"))
        margin->hidden = side != nullptr && !side->hidden;
}

// ---------------------------------------------------------------- the sidebar button
std::optional<Sidebar> sidebar_for_button(bool hides, Sidebar now, float restore, float rail) {
    if (hides && now.width < kRailBelow)
        return Sidebar{std::max(restore, kRailBelow), true};
    if (!hides && now.hidden)
        return Sidebar{rail, false};
    return std::nullopt;
}

// ---------------------------------------------------------------- the tab row
TabRow plan_tab_row(const TabRowIn& in) {
    constexpr float kPlus = 28.0f;  // the "+" and the button that shows the sidebar
    TabRow r;
    const float restore = in.restore ? kPlus : 0.0f;
    const float buttons = in.buttons ? r.buttons_width() : 0.0f;
    r.compact = in.width - std::max(11.0f, in.lights) - 12.0f - buttons - restore - kPlus < 90.0f;
    if (r.compact) {
        r.button = 20.0f;
        r.button_gap = 4.0f;
        r.button_margin = 0.0f;
    }
    r.left = std::max(r.compact ? 4.0f : 11.0f, in.lights);
    r.right = r.compact ? 4.0f : 12.0f;
    const float room =
        in.width - r.left - r.right - restore - (in.buttons ? r.buttons_width() : 0.0f) - kPlus;
    const float icons = kPanelIcon * static_cast<float>(in.panels);
    float panels = 0.0f;
    if (in.panels == 0) {
        r.panels = PanelButtons::kNone;
    } else if (room >= 110.0f + in.panel_words) {
        r.panels = PanelButtons::kWords;
        panels = in.panel_words;
    } else if (room >= 110.0f + icons) {
        r.panels = PanelButtons::kIcons;
        panels = icons;
    } else {
        r.panels = PanelButtons::kNone;
    }
    r.tabs = std::max(0.0f, room - panels);
    r.squeeze = r.tabs < 145.0f;
    return r;
}

float tab_width(const TabParts& t, const TabRow& row) {
    const bool squeeze = t.active && row.squeeze;
    const float pad = squeeze ? 4.0f : 13.0f;
    const float gap = squeeze ? 4.0f : 7.0f;
    float w = pad + 14.0f + gap + std::min(t.name, kTabName) + pad;
    if (!squeeze) {
        if (t.zoomed)
            w += gap + 12.0f;
        if (t.spinner)
            w += gap + 12.0f;
        else if (t.dot)
            w += gap + 6.0f;
        if (t.active)
            w += gap + 12.0f;  // its close button
    }
    if (!t.active)
        return w;
    const float feet = row.compact ? 0.0f : 2.0f * kTabFoot;
    return std::min(w, std::max(0.0f, row.tabs - feet)) + feet;
}

// ---------------------------------------------------------------- colours on a program's background
Ink ink_on(Rgb background) {
    const Rgb text = color::best_on(background);
    return {text, color::mix(background, text, 0.78), color::mix(background, text, 0.12)};
}

// ---------------------------------------------------------------- a program's own background
namespace {
// Cells of one colour in a row that make a surface; fewer are an accent on one.
constexpr int kBand = 4;

// The one surface colour along an edge of `len` cells (`bg(i)`), short accents on it left out.
// nullopt: the edge has more than one, or gaps that set its parts apart.
template <typename At>
std::optional<Bg> edge_band(int len, At bg, const Bg& base) {
    std::optional<Bg> band;
    bool accent_before = false;
    for (int from = 0; from < len;) {
        const Bg c = bg(from);
        int end = from + 1;
        while (end < len && bg(end) == c)
            ++end;
        const bool accent = end - from < kBand;
        if (accent) {
            if (!c || c == base || accent_before)
                return std::nullopt;
        } else if (band && *band != c) {
            return std::nullopt;
        } else {
            band = c;
        }
        accent_before = accent;
        from = end;
    }
    return band;
}
}  // namespace

std::optional<Bg> screen_background(const Screen& s, const std::optional<Bg>& before) {
    if (s.rows <= 0 || s.cols <= 0 || s.cells.empty())
        return std::nullopt;
    if (before) {
        int same = 0, total = 0;
        const auto count = [&](int row, int col) {
            ++total;
            same += s.at(row, col) == *before ? 1 : 0;
        };
        for (int row = 0; row < s.rows; ++row) {
            if (row == 0 || row == s.rows - 1) {
                for (int col = 0; col < s.cols; ++col)
                    count(row, col);
            } else {
                count(row, 0);
                if (s.cols > 1)
                    count(row, s.cols - 1);
            }
        }
        // A popup can cover the middle without changing what is around it.
        if (same >= kBand && same * 5 >= total * 4)
            return before;
    }
    // The only colour that can hold a majority, found in one pass (Boyer-Moore), then counted.
    Bg candidate;
    std::size_t votes = 0, kept = 0;
    for (const Bg& c : s.cells) {
        kept += before && c == *before ? 1 : 0;
        if (votes == 0) {
            candidate = c;
            votes = 1;
        } else if (c == candidate) {
            ++votes;
        } else {
            --votes;
        }
    }
    const std::size_t total = s.cells.size();
    if (kept >= kBand && kept * 10 >= total * 7)
        return before;
    const auto same = static_cast<std::size_t>(std::count(s.cells.begin(), s.cells.end(), candidate));
    if (same >= kBand && same * 5 >= total * 4)
        return std::optional<Bg>(candidate);
    return std::nullopt;
}

std::vector<EdgeRun> edge_runs(const Screen& s, const Bg& base) {
    std::vector<EdgeRun> out;
    if (s.rows <= 0 || s.cols <= 0 || s.cells.empty())
        return out;
    const auto add = [&](Side side, int from, int to, const Bg& c) {
        if (c && from < to)
            out.push_back({side, from, to, *c});
    };
    const Bg top = edge_band(s.cols, [&](int x) { return s.at(0, x); }, base).value_or(base);
    const Bg bottom = edge_band(s.cols, [&](int x) { return s.at(s.rows - 1, x); }, base).value_or(base);
    add(Side::kTop, 0, s.cols, top);
    add(Side::kBottom, 0, s.cols, bottom);
    // A bar across the whole width also covers the margins beside its row.
    const int start = top != base ? 1 : 0;
    const int end = std::max(start, s.rows - (bottom != base ? 1 : 0));
    for (const auto& [side, col] : {std::pair{Side::kLeft, 0}, std::pair{Side::kRight, s.cols - 1}}) {
        const Bg mid =
            edge_band(end - start, [&](int y) { return s.at(start + y, col); }, base).value_or(base);
        add(side, 0, start, top);
        add(side, start, end, mid);
        add(side, end, s.rows, bottom);
    }
    return out;
}

// ---------------------------------------------------------------- the terminal in its pane
Rect grid_area(Rect area, float pad_x, float pad_y, float cell_w, float cell_h) {
    const float w = std::max(0.0f, area.w - 2.0f * pad_x);
    const float h = std::max(0.0f, area.h - 2.0f * pad_y);
    if (cell_w <= 0.0f || cell_h <= 0.0f)
        return {area.x + pad_x, area.y + pad_y, w, h};
    const float rows = std::max(1.0f, std::floor(h / cell_h));
    const float spare = std::max(0.0f, h - rows * cell_h);
    return {area.x + pad_x, area.y + pad_y + std::floor(spare * 0.5f), w, rows * cell_h};
}

std::vector<Rect> around(Rect area, const std::vector<Rect>& holes) {
    const float right = area.x + area.w;
    const float bottom = area.y + area.h;
    std::vector<float> ys{area.y, bottom};
    std::vector<Rect> in;
    for (const Rect& h : holes) {
        const float x0 = std::max(h.x, area.x), x1 = std::min(h.x + h.w, right);
        const float y0 = std::max(h.y, area.y), y1 = std::min(h.y + h.h, bottom);
        if (x0 >= x1 || y0 >= y1)
            continue;
        in.push_back({x0, y0, x1 - x0, y1 - y0});
        ys.push_back(y0);
        ys.push_back(y1);
    }
    std::sort(ys.begin(), ys.end());
    std::sort(in.begin(), in.end(), [](const Rect& a, const Rect& b) { return a.x < b.x; });
    std::vector<Rect> out;
    // Band by band between the holes' tops and bottoms, left to right.
    for (std::size_t i = 0; i + 1 < ys.size(); ++i) {
        const float y0 = ys[i], y1 = ys[i + 1];
        if (y1 <= y0)
            continue;
        float x = area.x;
        for (const Rect& h : in) {
            if (h.y >= y1 || h.y + h.h <= y0)
                continue;
            if (h.x > x)
                out.push_back({x, y0, h.x - x, y1 - y0});
            x = std::max(x, h.x + h.w);
        }
        if (x < right)
            out.push_back({x, y0, right - x, y1 - y0});
    }
    return out;
}

// ---------------------------------------------------------------- the sidebar's rows
Rgb letter_color(std::string_view color) {
    static constexpr std::array<std::pair<std::string_view, Rgb>, 6> kStrong{{{"ansi1", 0xc24f84},
                                                                             {"ansi2", 0x2f8f55},
                                                                             {"ansi3", 0xc8653a},
                                                                             {"ansi4", 0x3f74d9},
                                                                             {"ansi5", 0x7461e0},
                                                                             {"ansi6", 0x1b8a7e}}};
    for (const auto& [name, c] : kStrong)
        if (name == color)
            return c;
    return 0x1b8a7e;
}

namespace {
// The code point at `i` (advanced past it); 0 at the end or for a broken sequence.
char32_t next_code_point(const std::string& s, std::size_t& i) {
    if (i >= s.size())
        return 0;
    const auto b0 = static_cast<unsigned char>(s[i]);
    const std::size_t len = b0 < 0x80 ? 1 : b0 >= 0xF0 ? 4 : b0 >= 0xE0 ? 3 : b0 >= 0xC0 ? 2 : 0;
    if (len == 0 || i + len > s.size())
        return 0;
    char32_t cp = len == 1 ? b0 : b0 & (0xFFu >> (len + 1));
    for (std::size_t k = 1; k < len; ++k)
        cp = (cp << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3Fu);
    i += len;
    return cp;
}

bool is_flag_letter(char32_t c) {
    return c >= 0x1F1E6 && c <= 0x1F1FF;
}

// A code point shown as a picture by itself: the emoji blocks, and of the older symbols the ones
// Unicode gives an emoji look by default (the others, such as arrows and check marks, are text).
bool is_picture(char32_t c) {
    static constexpr std::array<std::pair<char32_t, char32_t>, 34> kPictures{
        {{0x231A, 0x231B}, {0x23E9, 0x23EC}, {0x23F0, 0x23F0}, {0x23F3, 0x23F3}, {0x25FD, 0x25FE},
         {0x2614, 0x2615}, {0x2648, 0x2653}, {0x267F, 0x267F}, {0x2693, 0x2693}, {0x26A1, 0x26A1},
         {0x26AA, 0x26AB}, {0x26BD, 0x26BE}, {0x26C4, 0x26C5}, {0x26CE, 0x26CE}, {0x26D4, 0x26D4},
         {0x26EA, 0x26EA}, {0x26F2, 0x26F3}, {0x26F5, 0x26F5}, {0x26FA, 0x26FA}, {0x26FD, 0x26FD},
         {0x2705, 0x2705}, {0x270A, 0x270B}, {0x2728, 0x2728}, {0x274C, 0x274C}, {0x274E, 0x274E},
         {0x2753, 0x2755}, {0x2757, 0x2757}, {0x2795, 0x2797}, {0x27B0, 0x27B0}, {0x27BF, 0x27BF},
         {0x2B1B, 0x2B1C}, {0x2B50, 0x2B50}, {0x2B55, 0x2B55}, {0x1F000, 0x1FAFF}}};
    return std::any_of(kPictures.begin(), kPictures.end(),
                       [c](const auto& r) { return c >= r.first && c <= r.second; });
}
}  // namespace

std::pair<std::string, std::string> split_emoji(const std::string& title) {
    std::size_t i = 0;
    const char32_t first = next_code_point(title, i);
    std::size_t after = i;
    const char32_t second = next_code_point(title, after);
    // An older symbol asks to be drawn as a picture with U+FE0F after it.
    if (!is_picture(first) && !(first >= 0x203C && first <= 0x3299 && second == 0xFE0F))
        return {{}, title};
    if (is_flag_letter(first)) {
        if (is_flag_letter(second))
            i = after;
    } else {
        // What belongs to the same picture: U+FE0F, a skin tone, and more pictures joined to it.
        for (std::size_t j = i;;) {
            const char32_t c = next_code_point(title, j);
            if (c == 0x200D)
                next_code_point(title, j);
            else if (c != 0xFE0F && !(c >= 0x1F3FB && c <= 0x1F3FF))
                break;
            i = j;
        }
    }
    const std::string emoji = title.substr(0, i);
    const std::size_t rest = title.find_first_not_of(' ', i);
    return {emoji, rest == std::string::npos ? std::string() : title.substr(rest)};
}

bool helpers_folded(std::optional<bool> own, bool option, bool blocked) {
    return !blocked && own.value_or(option);
}

// ---------------------------------------------------------------- the new default
bool takes_new_default(std::string_view layout, bool told, bool own_file) {
    return !told && layout == "workspace" && !own_file;
}

layout::State carried_clicks(const layout::State& from) {
    layout::State out;
    for (const char* id : {"sidebar", "spaces", "agents", "panel"}) {
        const auto it = from.nodes.find(id);
        if (it == from.nodes.end())
            continue;
        layout::NodeState n;
        n.size = it->second.size;
        // Which panel shows is each space's own choice, not the layout's.
        if (std::string_view(id) == "sidebar")
            n.hidden = it->second.hidden;
        if (!n.empty())
            out.nodes[id] = std::move(n);
    }
    return out;
}

}  // namespace agentdesk::ui::sheet
