// What the Settings pages are made of (cards of rows, buttons, steppers, toggles, font pickers,
// segmented controls, layout previews) and the Updates and Privacy pages.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "overlay_kit.hpp"

#include "agentdesk/ui/settings_palette.hpp"

namespace agentdesk::desktop {
namespace detail {

// The page body has no ImGui item spacing: every gap below is explicit. Sizes are pixels at
// scale 1 (px / fpx scale them). A page is a list of groups: a heading over a card of rows.

namespace {
constexpr float kRowPadX = 14, kRowPadY = 9;
constexpr float kRowMinH = 44;
constexpr float kRowGap = 12;       // between the text and the control
constexpr float kRowTextMin = 130;  // narrower than this the control goes under the text
constexpr float kButtonH = 26;
constexpr float kCardRound = 8;

ImU32 opaque(std::uint32_t c) {
    return IM_COL32((c >> 16) & 0xff, (c >> 8) & 0xff, c & 0xff, 255);
}
}  // namespace

const SettingsColors& settings_colors() {
    static SettingsColors c;
    static int frame = -1;
    static const Palette* of = nullptr;
    if (frame == ImGui::GetFrameCount() && of == g_pal)
        return c;
    frame = ImGui::GetFrameCount();
    of = g_pal;
    const ui::SettingsPalette p = ui::settings_palette({.background = rgb_of(g_pal->bg),
                                                        .popover = rgb_of(g_pal->card),
                                                        .surface = rgb_of(g_pal->sidebar),
                                                        .foreground = rgb_of(g_pal->text),
                                                        .muted = rgb_of(g_pal->dim),
                                                        .blocked = rgb_of(g_pal->needs_you)});
    c = {.rail = opaque(p.rail),
         .canvas = opaque(p.canvas),
         .card = opaque(p.card),
         .control = opaque(p.control),
         .control_hover = opaque(p.control_hover),
         .text = opaque(p.foreground),
         .muted = opaque(p.muted),
         .dim = opaque(p.dim),
         .danger = opaque(p.danger),
         .danger_fill = opaque(p.danger_fill),
         .border = opaque(p.border),
         .subtle_border = opaque(p.subtle_border),
         .nav_active = opaque(p.nav_active),
         .nav_hover = opaque(p.nav_hover),
         .row_hover = opaque(p.row_hover),
         .switch_off = opaque(p.switch_off)};
    return c;
}

// Line height of `size` px text: 1.3 times the size, rounded.
float line_h(float size) {
    return std::round(fpx(size) * 1.3f);
}

void settings_gap(float h) {
    ImGui::Dummy(ImVec2(0, std::max(0.0f, h)));
}

float settings_width(const App::State& s) {
    return ImGui::GetContentRegionAvail().x - s.settings_layout.inset;
}

// Text wrapped to the width left, each line centred in a line `lh` high (12 px text on 17 px
// lines unless given).
void settings_wrapped(App::State& s, const char* text, ImU32 color, float size, float lh, ImFont* font) {
    ImFont* f = font != nullptr ? font : s.fonts.ui;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = settings_width(s);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float y = p.y;
    for_each_wrapped_line(f, fpx(size), text, w, [&](const char* a, const char* b) {
        const float th = f->CalcTextSizeA(fpx(size), FLT_MAX, 0, a, b).y;
        dl->AddText(f, fpx(size), ImVec2(p.x, y + (px(lh) - th) * 0.5f), color, a, b);
        y += px(lh);
    });
    ImGui::Dummy(ImVec2(w, y - p.y));
}

namespace {
void open_card(App::State& s) {
    auto& l = s.settings_layout;
    l.card = true;
    l.first_row = true;
    l.card_at = ImGui::GetCursorScreenPos();
    l.card_w = ImGui::GetContentRegionAvail().x;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    l.layers.Split(dl, 2);
    l.layers.SetCurrentChannel(dl, 1);
}

// The line between two rows of a card.
void row_separator(App::State& s, ImVec2 p, float w) {
    if (!std::exchange(s.settings_layout.first_row, false))
        ImGui::GetWindowDrawList()->AddRectFilled(p, ImVec2(p.x + w, p.y + 1.0f),
                                                  settings_colors().subtle_border);
}
}  // namespace

void settings_card_end(App::State& s) {
    auto& l = s.settings_layout;
    if (!std::exchange(l.card, false))
        return;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 b(l.card_at.x + l.card_w, ImGui::GetCursorScreenPos().y);
    l.layers.SetCurrentChannel(dl, 0);
    if (b.y > l.card_at.y) {
        dl->AddRectFilled(l.card_at, b, settings_colors().card, px(kCardRound));
        dl->AddRect(l.card_at, b, settings_colors().subtle_border, px(kCardRound));
    }
    l.layers.Merge(dl);
}

// A heading on its own: 12 px medium, dim, with an optional hint at the right; 20 px from what is
// above it, 6 px to what is below.
void settings_heading(App::State& s, const char* title, const char* hint) {
    settings_card_end(s);
    if (!std::exchange(s.settings_layout.first_group, false))
        settings_gap(px(20));
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float th = s.fonts.ui_medium->CalcTextSizeA(fpx(12), FLT_MAX, 0, title).y;
    dl->AddText(s.fonts.ui_medium, fpx(12), ImVec2(p.x + px(2), p.y + (px(16) - th) * 0.5f),
                settings_colors().dim, title);
    if (hint != nullptr && *hint != 0) {
        const ImVec2 t = s.fonts.ui->CalcTextSizeA(fpx(11.5f), FLT_MAX, 0, hint);
        dl->AddText(s.fonts.ui, fpx(11.5f), ImVec2(p.x + w - px(2) - t.x, p.y + (px(16) - t.y) * 0.5f),
                    settings_colors().dim, hint);
    }
    settings_gap(px(16) + px(6));
}

// A heading and the card its rows go in; the card ends at the next one or the end of the page.
void settings_section(App::State& s, const char* title, const char* hint) {
    settings_heading(s, title, hint);
    open_card(s);
}

// A row of the card for anything but text and one control: padded like the others. Draw between
// the two; settings_width() is the room there is.
void settings_block_begin(App::State& s) {
    auto& l = s.settings_layout;
    if (!l.card)
        open_card(s);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    row_separator(s, p, l.card_w);
    l.inset = px(kRowPadX);
    ImGui::Indent(l.inset);
    ImGui::SetCursorScreenPos(ImVec2(p.x + l.inset, p.y + px(kRowPadY)));
}

void settings_block_end(App::State& s) {
    auto& l = s.settings_layout;
    ImGui::Unindent(l.inset);
    l.inset = 0;
    ImGui::SetCursorScreenPos(ImVec2(l.card_at.x, ImGui::GetCursorScreenPos().y + px(kRowPadY)));
    ImGui::Dummy(ImVec2(0, 0));
}

// A row: the label (13 px medium) over an optional note (11.5 px on 16 px lines) at the left, the
// control at the right, both centred; at least 44 px high, a line above every row but the first.
// Where the text would get less than 130 px the control goes under it. A negative `control_h`
// means a settings button. Draw the control right after: the cursor is placed for it.
// settings_row_done() then moves below the row.
void settings_row(App::State& s, const char* label, const char* note, float control_w, float control_h) {
    auto& l = s.settings_layout;
    if (!l.card)
        open_card(s);
    if (control_h < 0)
        control_h = px(kButtonH);
    const auto& c = settings_colors();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = l.card_w - px(kRowPadX) * 2;
    row_separator(s, p, l.card_w);
    const bool stacked = control_w > 0 && w - control_w - px(kRowGap) < px(kRowTextMin);
    const float wrap = stacked || control_w <= 0 ? w : w - control_w - px(kRowGap);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    using Lines = std::vector<std::pair<const char*, const char*>>;
    const auto split = [&](ImFont* f, float size, const char* text) {
        Lines out;
        if (text != nullptr && *text != 0)
            for_each_wrapped_line(f, fpx(size), text, wrap,
                                  [&](const char* a, const char* b) { out.emplace_back(a, b); });
        return out;
    };
    const Lines title = split(s.fonts.ui_medium, 13, label);
    const Lines about = split(s.fonts.ui, 11.5f, note);
    const float text_h = line_h(13) * static_cast<float>(title.size()) +
                         (about.empty() ? 0.0f : px(2) + px(16) * static_cast<float>(about.size()));
    const float inner = stacked ? text_h + px(kRowGap) + control_h : std::max(text_h, control_h);
    const float h = std::max(px(kRowMinH), inner + px(kRowPadY) * 2);
    const float top = p.y + (h - inner) * 0.5f;
    float y = stacked ? top : p.y + (h - text_h) * 0.5f;
    const auto lines = [&](ImFont* f, float size, float lh, const Lines& of, ImU32 color) {
        for (const auto& [a, b] : of) {
            const float th = f->CalcTextSizeA(fpx(size), FLT_MAX, 0, a, b).y;
            dl->AddText(f, fpx(size), ImVec2(p.x + px(kRowPadX), y + (lh - th) * 0.5f), color, a, b);
            y += lh;
        }
    };
    lines(s.fonts.ui_medium, 13, line_h(13), title, c.text);
    y += px(2);
    lines(s.fonts.ui, 11.5f, px(16), about, c.muted);
    ImGui::SetCursorScreenPos(stacked
                                  ? ImVec2(p.x + px(kRowPadX), top + inner - control_h)
                                  : ImVec2(p.x + px(kRowPadX) + w - control_w, p.y + (h - control_h) * 0.5f));
    ImGui::SetNextItemWidth(control_w);
    l.row_end = p.y + h;
    l.row_x = p.x;
}

void settings_row_done(App::State& s) {
    ImGui::SetCursorScreenPos(ImVec2(s.settings_layout.row_x, s.settings_layout.row_end));
    ImGui::Dummy(ImVec2(0, 0));
}

bool stepper(App::State& s, const char* id, float& v, float step, float lo, float hi, const char* fmt,
             float scale) {
    const auto& c = settings_colors();
    bool changed = false;
    ImGui::PushID(id);
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const ImVec2 b(a.x + px(kStepperW), a.y + px(kStepperH));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a, b, c.control, px(7));
    // One 28 x 28 cell: a click moves the value one step, snapped to the step and clamped.
    auto cell = [&](const char* key, const char* label, float x, float dir) {
        const ImVec2 at(x, a.y + px(1));
        ImGui::SetCursorScreenPos(at);
        if (ImGui::InvisibleButton(key, ImVec2(px(28), px(28)))) {
            v = std::clamp(std::round((v + dir * step) / step) * step, lo, hi);
            changed = true;
        }
        const bool hov = ImGui::IsItemHovered();
        if (hov)
            dl->AddRectFilled(at, ImVec2(at.x + px(28), at.y + px(28)), c.control_hover, px(6),
                              dir < 0 ? ImDrawFlags_RoundCornersLeft : ImDrawFlags_RoundCornersRight);
        text_centered(dl, s.fonts.ui, fpx(15), at, ImVec2(px(28), px(28)), hov ? c.text : c.dim, label);
    };
    cell("##minus", "\xE2\x88\x92", a.x + px(1), -1.0f);
    char buf[32];
    std::snprintf(buf, sizeof buf, fmt, v * scale);
    const float vx = a.x + px(29);
    text_centered(dl, s.fonts.ui, fpx(12), ImVec2(vx, a.y), ImVec2(px(54), px(kStepperH)), c.text, buf);
    cell("##plus", "+", vx + px(54), 1.0f);
    for (const float x : {vx, vx + px(54) - 1.0f})
        dl->AddRectFilled(ImVec2(x, a.y + 1.0f), ImVec2(x + 1.0f, b.y - 1.0f), c.subtle_border);
    dl->AddRect(a, b, c.border, px(7));
    ImGui::SetCursorScreenPos(a);
    ImGui::Dummy(ImVec2(px(kStepperW), px(kStepperH)));
    ImGui::PopID();
    return changed;
}

namespace {
// Every font family installed on this computer, read once.
const std::vector<ui::FontFamily>& font_families() {
    static const std::vector<ui::FontFamily> families = ui::installed_font_families();
    return families;
}

}  // namespace

const ui::FontFamily* find_family(const std::string& name) {
    for (const auto& f : font_families())
        if (_stricmp(f.name.c_str(), name.c_str()) == 0)
            return &f;
    return nullptr;
}

// Terminal font: the chosen family (empty: the bundled JetBrains Mono) at the chosen weight, and
// its 700 face for bold.
void apply_terminal_font(App::State& s) {
    const auto* f = find_family(s.settings.terminal_font.empty() ? std::string("JetBrains Mono")
                                                                 : s.settings.terminal_font);
    ImFont* mono =
        f != nullptr ? ui::load_font_file(f->file_for(s.settings.terminal_weight), s.settings.font_size, true)
                     : nullptr;
    s.fonts.mono = mono != nullptr ? mono : ui::load_terminal_font(L"", s.settings.font_size);
    s.fonts.mono_line_per_em = ui::line_height_per_em(s.fonts.mono);
    ImFont* bold = f != nullptr ? ui::load_font_file(f->file_for(700), s.settings.font_size, true) : nullptr;
    s.fonts.mono_bold = bold != nullptr ? bold : s.fonts.mono;
}

// Interface font: the chosen family (empty: the bundled Geist, kept from startup) at 400, 500
// and 600.
void apply_ui_font(App::State& s) {
    if (s.base_ui == nullptr) {  // the bundled set, loaded once at startup
        s.base_ui = s.fonts.ui;
        s.base_ui_medium = s.fonts.ui_medium;
        s.base_ui_bold = s.fonts.ui_bold;
    }
    const auto* f = s.settings.ui_font.empty() ? nullptr : find_family(s.settings.ui_font);
    ImFont* r = f != nullptr ? ui::load_font_file(f->file_for(400), 13.0f, false) : nullptr;
    if (r == nullptr) {
        s.fonts.ui = s.base_ui;
        s.fonts.ui_medium = s.base_ui_medium;
        s.fonts.ui_bold = s.base_ui_bold;
    } else {
        ImFont* m = ui::load_font_file(f->file_for(500), 13.0f, false);
        ImFont* b = ui::load_font_file(f->file_for(600), 13.0f, false);
        s.fonts.ui = r;
        s.fonts.ui_medium = m != nullptr ? m : r;
        s.fonts.ui_bold = b != nullptr ? b : s.fonts.ui_medium;
    }
    ImGui::GetIO().FontDefault = s.fonts.ui;
}

// The interface language from the setting. The CJK fallback font follows the language, so the
// fonts are loaded again when it differs; text changes on the next frame either way.
void apply_language(App::State& s) {
    ui::i18n::set_language(ui::i18n::resolve(s.settings.language));
    if (ui::cjk_font_path() != s.fonts.cjk_source) {
        s.fonts = ui::load_fonts(s.settings.font_size, 13.0f);
        s.base_ui = nullptr;
        ImGui::GetIO().FontDefault = s.fonts.ui;
        apply_terminal_font(s);
        apply_ui_font(s);
    }
    os::language_changed();
}

// A font family combo: a filter box, the default entry, then up to 200 matching families (a
// computer can have thousands).
bool font_picker(App::State& /*s*/, const char* id, std::string& family, const char* default_label,
                 float width) {
    bool changed = false;
    ImGui::SetNextItemWidth(width);
    const std::string current = family.empty() ? std::string(default_label) : family;
    if (ImGui::BeginCombo(id, current.c_str(), ImGuiComboFlags_HeightLarge)) {
        static char filter[64] = {};
        if (ImGui::IsWindowAppearing()) {
            filter[0] = '\0';
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##filter", tr("settings.font.search"), filter, sizeof filter);
        // The default's label is translated; "###default" keeps its id the same in every language.
        if (ImGui::Selectable((std::string(default_label) + "###default").c_str(), family.empty())) {
            family.clear();
            changed = true;
        }
        const std::string query = platform::ascii_lower(filter);
        int shown = 0;
        for (const auto& f : font_families()) {
            if (!query.empty() && platform::ascii_lower(f.name).find(query) == std::string::npos)
                continue;
            if (++shown > 200) {
                ImGui::TextDisabled("%s", tr("settings.font.showing_max"));
                break;
            }
            if (ImGui::Selectable(f.name.c_str(), _stricmp(f.name.c_str(), family.c_str()) == 0)) {
                family = f.name;
                changed = true;
            }
        }
        ImGui::EndCombo();
    }
    return changed;
}

namespace {
constexpr float kChoiceH = 24, kChoicePadX = 10, kChoiceGap = 2;

float choice_width(App::State& s, const char* label) {
    return std::ceil(s.fonts.ui_medium->CalcTextSizeA(fpx(12.5f), FLT_MAX, 0, label).x) + px(kChoicePadX) * 2;
}
// ---------------------------------------------------------------- the layout cards' pictures
// A line of text, `w` design px wide.
void preview_line(ImDrawList* d, float x, float y, float w, ImU32 c) {
    d->AddRectFilled(ImVec2(x, y), ImVec2(x + px(w), y + px(3)), c, px(2));
}

void preview_lines(ImDrawList* d, float x, float y, int n, ImU32 c) {
    for (int i = 0; i < n; ++i)
        preview_line(d, x + px(5), y + px(5) + static_cast<float>(i) * px(7), i % 2 ? 22.0f : 32.0f, c);
}

// An empty terminal.
void preview_pane(ImDrawList* d, ImVec2 p, ImVec2 q) {
    d->AddRectFilled(p, q, g_pal->bg, px(2));
    d->AddRect(p, q, g_pal->border, px(2));
}

void preview_terminals(ImDrawList* d, ImVec2 a, ImVec2 b) {
    const ImVec2 size(b.x - a.x, b.y - a.y);
    const ImU32 bg = IM_COL32(0x13, 0x16, 0x19, 255);
    d->AddRectFilled(a, b, bg, px(6));
    d->AddRect(a, b, g_pal->border, px(6));
    const ImVec2 in(a.x + px(4), a.y + px(4));
    const float iw = size.x - px(8);
    d->AddRectFilled(in, ImVec2(in.x + iw, in.y + px(10)), IM_COL32(0x1d, 0x1f, 0x22, 255), px(4));
    d->AddRectFilled(ImVec2(in.x + px(1), in.y + px(1)), ImVec2(in.x + px(31), in.y + px(9)),
                     IM_COL32(0x34, 0x37, 0x3c, 255), px(3));
    d->AddRect(ImVec2(in.x + px(1), in.y + px(1)), ImVec2(in.x + px(31), in.y + px(9)),
               IM_COL32(0x4a, 0x4d, 0x53, 255), px(3));
    const float top = in.y + px(14);
    const float cw = (iw - px(4)) * 0.5f;
    for (int i = 0; i < 2; ++i) {
        const ImVec2 p(in.x + static_cast<float>(i) * (cw + px(4)), top);
        const ImVec2 q(p.x + cw, b.y - px(4));
        d->AddRectFilled(p, q, IM_COL32(0x17, 0x19, 0x1c, 255), px(4));
        d->AddRect(p, q, IM_COL32(0x2c, 0x2f, 0x34, 255), px(4));
        d->AddLine(ImVec2(p.x, p.y + px(7)), ImVec2(q.x, p.y + px(7)), IM_COL32(0x25, 0x28, 0x2c, 255));
        preview_line(d, p.x + px(3), p.y + px(2), 14, IM_COL32(0x5d, 0x61, 0x68, 255));
    }
}

// The wallpaper, a menu bar strip, a window card with two panes and the Dock pill.
void preview_mac(ImDrawList* d, ImVec2 a, ImVec2 b) {
    const ImVec2 size(b.x - a.x, b.y - a.y);
    const ImU32 c0 = mix(g_pal->bg, g_pal->focus, g_pal->light ? 0.22f : 0.30f);
    const ImU32 c1 = mix(g_pal->bg, g_pal->info, g_pal->light ? 0.12f : 0.16f);
    const ImU32 mid = mix(c0, c1, 0.5f);
    d->AddRectFilled(a, b, c0, px(6));
    d->AddRectFilledMultiColor(ImVec2(a.x, a.y + px(7)), ImVec2(b.x, b.y - px(6)), c0, mid, c1, mid);
    d->AddRectFilled(ImVec2(a.x, b.y - px(6)), b, c1, px(6), ImDrawFlags_RoundCornersBottom);
    d->AddRectFilled(a, ImVec2(b.x, a.y + px(7)), mix(g_pal->sidebar, g_pal->bg, 0.3f), px(6),
                     ImDrawFlags_RoundCornersTop);
    d->AddLine(ImVec2(a.x, a.y + px(7)), ImVec2(b.x, a.y + px(7)), g_pal->border);
    draw_brand_mark(d, ImVec2(a.x + px(4), a.y + px(1.5f)), px(4));
    for (int i = 0; i < 4; ++i)
        preview_line(d, a.x + px(10) + static_cast<float>(i) * px(10), a.y + px(2), 7, g_pal->dim);
    const ImVec2 wa(a.x + px(10), a.y + px(11));
    const ImVec2 wb(b.x - px(10), b.y - px(15));
    d->AddRectFilled(ImVec2(wa.x + px(1), wa.y + px(2)), ImVec2(wb.x + px(1), wb.y + px(2)),
                     IM_COL32(0, 0, 0, 40), px(4));
    d->AddRectFilled(wa, wb, g_pal->card, px(4));
    d->AddRect(wa, wb, g_pal->border, px(4));
    for (int i = 0; i < 3; ++i)
        d->AddCircleFilled(ImVec2(wa.x + px(4) + static_cast<float>(i) * px(4), wa.y + px(3.5f)), px(1.3f),
                           window_button_color(i, g_pal->card));
    const float pw = (wb.x - wa.x - px(9)) * 0.5f;
    preview_pane(d, ImVec2(wa.x + px(3), wa.y + px(7)), ImVec2(wa.x + px(3) + pw, wb.y - px(3)));
    preview_pane(d, ImVec2(wb.x - px(3) - pw, wa.y + px(7)), ImVec2(wb.x - px(3), wb.y - px(3)));
    const float dw = size.x * 0.46f;
    const ImVec2 da(a.x + (size.x - dw) * 0.5f, b.y - px(12));
    d->AddRectFilled(da, ImVec2(da.x + dw, b.y - px(3)), alpha(g_pal->sidebar, 230), px(3));
    d->AddRect(da, ImVec2(da.x + dw, b.y - px(3)), g_pal->border, px(3));
    static constexpr const char* kTiles[] = {"ansi4", "ansi3", "", "", ""};
    for (int i = 0; i < 5; ++i) {
        const ImVec2 t(da.x + px(2.5f) + static_cast<float>(i) * (dw - px(5)) / 5.0f, da.y + px(2));
        const ImU32 fill = *kTiles[i] != 0 ? avatar_color(kTiles[i]) : raised_color();
        d->AddRectFilled(t, ImVec2(t.x + px(5), t.y + px(5)), fill, px(1.5f));
    }
    d->AddRect(a, b, g_pal->border, px(6));
}

// A bar; a column of cards (the first needs you: a red stripe and two answer chips) beside
// the opened agent's terminal.
void preview_inbox(ImDrawList* d, ImVec2 a, ImVec2 b) {
    const ImVec2 size(b.x - a.x, b.y - a.y);
    d->AddRectFilled(a, b, g_pal->bg, px(6));
    d->AddRectFilled(a, ImVec2(b.x, a.y + px(8)), g_pal->sidebar, px(6), ImDrawFlags_RoundCornersTop);
    d->AddLine(ImVec2(a.x, a.y + px(8)), ImVec2(b.x, a.y + px(8)), g_pal->border);
    preview_line(d, a.x + px(4), a.y + px(2.5f), 12, g_pal->text);
    d->AddRectFilled(ImVec2(a.x + px(19), a.y + px(2)), ImVec2(a.x + px(29), a.y + px(6)),
                     alpha(g_pal->needs_you, 0x50), px(2));
    const float qx = a.x + size.x * 0.44f;
    d->AddRectFilled(ImVec2(a.x, a.y + px(8)), ImVec2(qx, b.y), g_pal->sidebar, px(6),
                     ImDrawFlags_RoundCornersBottomLeft);
    d->AddLine(ImVec2(qx, a.y + px(8)), ImVec2(qx, b.y), g_pal->border);
    float y = a.y + px(12);
    for (int i = 0; i < 3; ++i) {
        const float h = i == 0 ? px(20) : px(11);
        const ImVec2 p(a.x + px(4), y);
        const ImVec2 q(qx - px(4), y + h);
        d->AddRectFilled(p, q, g_pal->card, px(2));
        d->AddRect(p, q, i == 0 ? alpha(g_pal->needs_you, 0xA0) : g_pal->border, px(2));
        if (i < 2)
            d->AddRectFilled(p, ImVec2(p.x + px(1.5f), q.y), i == 0 ? g_pal->needs_you : g_pal->done, px(1));
        preview_line(d, p.x + px(4), p.y + px(2.5f), i == 0 ? 16.0f : 12.0f, g_pal->dim);
        if (i == 0) {
            preview_line(d, p.x + px(4), p.y + px(8), 24, g_pal->faint);
            for (int k = 0; k < 2; ++k)
                d->AddRectFilled(ImVec2(p.x + px(4) + static_cast<float>(k) * px(9), q.y - px(6)),
                                 ImVec2(p.x + px(11) + static_cast<float>(k) * px(9), q.y - px(2.5f)),
                                 k == 0 ? alpha(g_pal->focus, 0xC0) : raised_color(), px(1));
        }
        y += h + px(3);
    }
    preview_pane(d, ImVec2(qx + px(4), a.y + px(12)), ImVec2(b.x - px(4), b.y - px(4)));
    d->AddRect(a, b, g_pal->border, px(6));
}

// A bar, one big pane on the stage and a filmstrip of four thumbnails below; the first
// glows in the needs-you colour.
void preview_stage(ImDrawList* d, ImVec2 a, ImVec2 b) {
    const ImVec2 size(b.x - a.x, b.y - a.y);
    d->AddRectFilled(a, b, g_pal->bg, px(6));
    d->AddRectFilled(a, ImVec2(b.x, a.y + px(8)), g_pal->sidebar, px(6), ImDrawFlags_RoundCornersTop);
    d->AddLine(ImVec2(a.x, a.y + px(8)), ImVec2(b.x, a.y + px(8)), g_pal->border);
    preview_line(d, a.x + px(4), a.y + px(2.5f), 12, g_pal->text);
    preview_line(d, a.x + px(18), a.y + px(2.5f), 18, g_pal->dim);
    const float strip_h = std::round(size.y * 0.3f);
    preview_pane(d, ImVec2(a.x + px(5), a.y + px(11)), ImVec2(b.x - px(5), b.y - strip_h - px(2)));
    for (int i = 0; i < 3; ++i)
        preview_line(d, a.x + px(4), a.y + px(13) + static_cast<float>(i) * px(5), i == 1 ? 34.0f : 24.0f,
                     g_pal->faint);
    const ImVec2 sa(a.x, b.y - strip_h);
    d->AddRectFilled(sa, b, g_pal->sidebar, px(6), ImDrawFlags_RoundCornersBottom);
    d->AddLine(sa, ImVec2(b.x, sa.y), g_pal->border);
    const float gap = px(3);
    const float tw = (size.x - px(8) - gap * 3) / 4.0f;
    for (int i = 0; i < 4; ++i) {
        const ImVec2 p(a.x + px(4) + static_cast<float>(i) * (tw + gap), sa.y + px(4));
        const ImVec2 q(p.x + tw, b.y - px(4));
        if (i == 0)
            d->AddRect(ImVec2(p.x - px(1.5f), p.y - px(1.5f)), ImVec2(q.x + px(1.5f), q.y + px(1.5f)),
                       alpha(g_pal->needs_you, 0x50), px(3), 0, px(1.5f));
        d->AddRectFilled(p, q, g_pal->card, px(2));
        d->AddRect(p, q, i == 0 ? g_pal->needs_you : g_pal->border, px(2));
        d->AddRectFilled(ImVec2(p.x + px(2), p.y + px(5)), ImVec2(q.x - px(2), q.y - px(2)), g_pal->term_bg,
                         px(1));
        d->AddCircleFilled(ImVec2(p.x + px(3), p.y + px(2.5f)), px(1.2f),
                           i == 0   ? g_pal->needs_you
                           : i == 1 ? g_pal->working
                                    : g_pal->done);
    }
    d->AddRect(a, b, g_pal->border, px(6));
}

void preview_workspace(ImDrawList* d, ImVec2 a, ImVec2 b) {
    const float sx = a.x + px(42);
    d->AddLine(ImVec2(sx, a.y), ImVec2(sx, b.y), g_pal->border);
    preview_lines(d, a.x, a.y, 4, g_pal->dim);
    const float ty = a.y + px(11);
    d->AddLine(ImVec2(sx, ty), ImVec2(b.x, ty), g_pal->border);
    float x = sx + px(2);
    d->AddRectFilled(ImVec2(x, a.y + px(2)), ImVec2(x + px(20), ty - px(2)), g_pal->focus, px(2));
    x += px(22);
    for (int i = 0; i < 2; ++i, x += px(18))
        d->AddRectFilled(ImVec2(x, a.y + px(2)), ImVec2(x + px(16), ty - px(2)), raised_color(), px(2));
    const float tw = (b.x - sx - px(8) - px(3)) * 0.5f;
    preview_pane(d, ImVec2(sx + px(4), ty + px(4)), ImVec2(sx + px(4) + tw, b.y - px(4)));
    preview_pane(d, ImVec2(sx + px(4) + tw + px(3), ty + px(4)), ImVec2(b.x - px(4), b.y - px(4)));
}

// Review: a terminal on the left; changed files, a diff (green and red rows) and the
// commit box on the right.
void preview_review(ImDrawList* d, ImVec2 a, ImVec2 b) {
    const ImVec2 size(b.x - a.x, b.y - a.y);
    const float mx = a.x + size.x * 0.5f;
    const float ty = a.y + px(11);
    d->AddLine(ImVec2(a.x, ty), ImVec2(mx, ty), g_pal->border);
    d->AddLine(ImVec2(mx, a.y), ImVec2(mx, b.y), g_pal->border);
    preview_pane(d, ImVec2(a.x + px(4), ty + px(4)), ImVec2(mx - px(4), b.y - px(4)));
    preview_line(d, mx + px(4), a.y + px(4), 20, g_pal->dim);
    for (int i = 0; i < 3; ++i)
        preview_line(d, mx + px(4), ty + px(3) + static_cast<float>(i) * px(5), i == 1 ? 26.0f : 18.0f,
                     i == 1 ? g_pal->text : g_pal->faint);
    const float dy = ty + px(19);
    d->AddLine(ImVec2(mx, dy - px(2)), ImVec2(b.x, dy - px(2)), g_pal->border);
    for (int i = 0; i < 4; ++i) {
        const ImU32 c = i == 1 ? alpha(g_pal->needs_you, 0x50) : i == 2 ? alpha(g_pal->done, 0x50) : 0;
        const float y = dy + static_cast<float>(i) * px(5);
        if (c != 0)
            d->AddRectFilled(ImVec2(mx + px(1), y - px(1)), ImVec2(b.x - px(1), y + px(4)), c);
        preview_line(d, mx + px(6), y, i % 2 ? 30.0f : 22.0f, g_pal->dim);
    }
    d->AddRectFilled(ImVec2(mx + px(4), b.y - px(9)), ImVec2(b.x - px(16), b.y - px(4)), g_pal->bg, px(2));
    d->AddRectFilled(ImVec2(b.x - px(14), b.y - px(9)), ImVec2(b.x - px(4), b.y - px(4)), g_pal->text, px(2));
}

// Any other layout: a tab bar over one terminal.
void preview_plain(ImDrawList* d, ImVec2 a, ImVec2 b) {
    const float ty = a.y + px(11);
    d->AddLine(ImVec2(a.x, ty), ImVec2(b.x, ty), g_pal->border);
    preview_pane(d, ImVec2(a.x + px(4), ty + px(4)), ImVec2(b.x - px(4), b.y - px(4)));
}

}  // namespace

ImVec2 segmented_size(App::State& s, Choices options) {
    float w = px(3) * 2 + px(kChoiceGap) * static_cast<float>(options.size() - 1);
    for (const auto& [key, label] : options)
        w += choice_width(s, label);
    return ImVec2(w, px(kChoiceH) + px(3) * 2);
}

// Choices as wide as their words, 24 px high, side by side in a bordered strip; the chosen one is
// raised. `off` names one that can't be chosen now.
bool segmented(App::State& s, const char* id, std::string& value, Choices options, const char* off) {
    const auto& c = settings_colors();
    bool changed = false;
    ImGui::PushID(id);
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const ImVec2 size = segmented_size(s, options);
    const ImVec2 b(a.x + size.x, a.y + size.y);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a, b, c.rail, px(8));
    dl->AddRect(a, b, c.subtle_border, px(8));
    float x = a.x + px(3);
    for (const auto& [key, label] : options) {
        const ImVec2 at(x, a.y + px(3));
        const ImVec2 cell(choice_width(s, label), px(kChoiceH));
        const ImVec2 end(at.x + cell.x, at.y + cell.y);
        const bool disabled = off != nullptr && std::string_view(off) == key;
        ImGui::SetCursorScreenPos(at);
        if (ImGui::InvisibleButton(key, cell) && !disabled && value != key) {
            value = key;
            changed = true;
        }
        const bool on = value == key;
        const bool hov = ImGui::IsItemHovered() && !disabled;
        if (on || hov)
            dl->AddRectFilled(at, end, hov ? c.control_hover : c.control, px(6));
        if (on)
            dl->AddRect(at, end, c.border, px(6));
        text_centered(dl, s.fonts.ui_medium, fpx(12.5f), at, cell,
                      disabled    ? alpha(c.dim, 0x80)
                      : on || hov ? c.text
                                  : c.muted,
                      label);
        x += cell.x + px(kChoiceGap);
    }
    ImGui::SetCursorScreenPos(a);
    ImGui::Dummy(size);
    ImGui::PopID();
    return changed;
}

bool settings_choice(App::State& s, const char* label, const char* note, const char* id, std::string& value,
                     Choices options, const char* off) {
    const ImVec2 size = segmented_size(s, options);
    settings_row(s, label, note, size.x, size.y);
    const bool changed = segmented(s, id, value, options, off);
    settings_row_done(s);
    return changed;
}

// A small drawing of a layout in the current theme's colors for its Settings card.
// workspace: a 42 px sidebar of lines, a tab strip (one accent tab, two raised), two terminals
// side by side. terminals: its own fixed dark look, a bar with one tab over two cards. mac: a
// wallpaper with a menu bar, a window card and the Dock. Anything else: a plain frame with one
// terminal.
void layout_preview(ImDrawList* d, const std::string& name, ImVec2 a, ImVec2 size) {
    if (style_layout_preview(d, name, a, size))  // Classic
        return;
    const ImVec2 b(a.x + size.x, a.y + size.y);
    // These draw their own ground and frame.
    if (name == "terminals")
        return preview_terminals(d, a, b);
    if (name == "mac")
        return preview_mac(d, a, b);
    if (name == "inbox")
        return preview_inbox(d, a, b);
    if (name == "stage")
        return preview_stage(d, a, b);
    d->AddRectFilled(a, b, g_pal->sidebar, px(6));
    if (name == "workspace")
        preview_workspace(d, a, b);
    else if (name == "review")
        preview_review(d, a, b);
    else
        preview_plain(d, a, b);
    d->AddRect(a, b, g_pal->border, px(6));
}

// A settings button: 26 px high, 12 px medium with 10 px of padding each side, rounded 6.
ImVec2 settings_button_size(App::State& s, const char* label, ImFont* font) {
    const ImVec2 t = (font != nullptr ? font : s.fonts.ui_medium)->CalcTextSizeA(fpx(12), FLT_MAX, 0, label);
    return ImVec2(std::ceil(t.x) + px(20) + 2.0f, px(kButtonH));
}

bool settings_button(App::State& s, const char* id, const char* label, ButtonKind kind) {
    const auto& c = settings_colors();
    const bool filled = kind == ButtonKind::kPrimary || kind == ButtonKind::kConfirm;
    ImFont* font = filled ? s.fonts.ui_bold : s.fonts.ui_medium;
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const ImVec2 size = settings_button_size(s, label, font);
    const ImVec2 b(a.x + size.x, a.y + size.y);
    const bool clicked = ImGui::InvisibleButton(id, size);
    const bool hov = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImU32 ink = c.text;
    if (filled) {
        const ImU32 fill = kind == ButtonKind::kPrimary ? c.text : c.danger_fill;
        ink = kind == ButtonKind::kPrimary ? c.canvas : IM_COL32(255, 255, 255, 255);
        dl->AddRectFilled(a, b, hov ? alpha(fill, 0xE0) : fill, px(6));
    } else if (kind == ButtonKind::kDanger) {
        ink = c.danger;
        if (hov)
            dl->AddRectFilled(a, b, alpha(g_pal->needs_you, 0x16), px(6));
    } else {
        dl->AddRectFilled(a, b, hov ? c.control_hover : c.control, px(6));
        dl->AddRect(a, b, c.border, px(6));
    }
    text_centered(dl, font, fpx(12), a, size, ink, label);
    return clicked;
}

namespace {
// Text in a settings button's place (the same size, no frame), for a state that is not an action.
void settings_chip(App::State& s, const char* label, ImU32 color) {
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const ImVec2 size = settings_button_size(s, label);
    ImGui::Dummy(size);
    text_centered(ImGui::GetWindowDrawList(), s.fonts.ui_medium, fpx(12), a, size, color, label);
}

}  // namespace

// An on/off switch, 36 x 20, rounded 10, with a 16 px knob: accent and to the right when on.
// Returns true when clicked.
bool settings_toggle(const char* id, bool on) {
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const ImVec2 size(px(36), px(20));
    const bool clicked = ImGui::InvisibleButton(id, size);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a, ImVec2(a.x + size.x, a.y + size.y), on ? g_pal->focus : settings_colors().switch_off,
                      px(10));
    const float r = px(8);
    const float cx = on ? a.x + size.x - px(2) - r : a.x + px(2) + r;
    dl->AddCircleFilled(ImVec2(cx, a.y + size.y * 0.5f), r,
                        on ? accent_foreground() : IM_COL32(255, 255, 255, 255));
    return clicked;
}

bool settings_switch(App::State& s, const char* label, const char* note, const char* id, bool& on) {
    settings_row(s, label, note, px(36), px(20));
    const bool clicked = settings_toggle(id, on);
    if (clicked)
        on = !on;
    settings_row_done(s);
    return clicked;
}

// A note under a card: 8 px below it, 12 px text on 17 px lines.
void settings_footnote(App::State& s, const char* text) {
    settings_card_end(s);
    settings_gap(px(8));
    ImGui::Indent(px(2));
    settings_wrapped(s, text, settings_colors().muted, 12, 17);
    ImGui::Unindent(px(2));
}

// ------------------------------------------------------------------ Updates page
namespace {
// Local time of day as HH:MM.
std::string clock_at(std::uint64_t secs) {
    const std::time_t t = static_cast<std::time_t>(secs);
    std::tm tm{};
    localtime_s(&tm, &t);
    char buf[16];
    std::snprintf(buf, sizeof buf, "%02d:%02d", tm.tm_hour, tm.tm_min);
    return buf;
}

// Unix seconds as the date and time in the person's own format.
std::string local_date_time(std::uint64_t secs) {
    return os::local_date_time(secs);
}

enum class UpdateControl { kNone, kDownload, kRetryDownload, kRetryCore, kUpdateCore };

// One row of the Updates page: what it says and the control at its right.
struct UpdateRow {
    std::string text;
    UpdateControl control = UpdateControl::kNone;
};

// The outcome of the last check, in words. `just_asked`: "Check now" was pressed moments ago.
std::string check_result(const ui::updates::Status& u, bool just_asked) {
    if (u.checking)
        return {};
    if (u.checked) {
        const std::string at = clock_at(*u.checked);
        if (u.app_ready || u.app_available || u.core.ready)
            return trf("settings.updates.checked_at", {at});
        return (just_asked ? "\xE2\x9C\x93 " : "") + trf("settings.updates.up_to_date_at", {at});
    }
    if (u.check_failed)
        return tr("settings.updates.no_check");
    return tr(u.mode == ui::updates::Mode::kOff ? "settings.updates.checks_off"
                                                : "settings.updates.checks_hourly");
}

UpdateRow app_update_row(const ui::updates::Status& u) {
    if (u.off_by_env)
        return {trf("settings.updates.off_by_env", {"AGENTDESK_NO_UPDATE"}), UpdateControl::kNone};
    if (!u.app_updates)
        return {tr("settings.updates.app_source"), UpdateControl::kNone};
    const std::string staged = !u.app_ready ? std::string()
                               : u.mode == ui::updates::Mode::kAuto
                                   ? trf("settings.updates.app_ready", {*u.app_ready})
                                   : trf("settings.updates.app_ready_manual", {*u.app_ready});
    const auto with_staged = [&](std::string text) {
        return staged.empty() ? text : text.empty() ? staged : text + " " + staged;
    };
    if (u.downloading)
        return {with_staged(trf("settings.updates.downloading", {u.app_available.value_or("")}))};
    if (u.app_error)  // curl's or tar's own words stay as they are
        return {with_staged(trf("settings.updates.download_failed", {*u.app_error})),
                u.app_available ? UpdateControl::kRetryDownload : UpdateControl::kNone};
    if (u.app_available)
        return {with_staged(trf("settings.updates.available", {*u.app_available})), UpdateControl::kDownload};
    return {staged};
}

UpdateRow core_update_row(const ui::updates::Status& u) {
    const auto& c = u.core;
    if (u.off_by_env)
        return {tr("settings.updates.core_off"), UpdateControl::kNone};
    if (c.managed)
        return {c.ready ? trf("settings.updates.core_managed_ready", {*c.managed, *c.ready})
                        : trf("settings.updates.core_managed", {*c.managed}),
                UpdateControl::kNone};
    if (c.updating)
        return {tr("settings.updates.core_updating"), UpdateControl::kNone};
    if (c.error)  // the error itself comes from agent-host and stays as it is
        return {trf("settings.updates.core_failed", {*c.error}), UpdateControl::kRetryCore};
    if (c.ready)
        return {trf("settings.updates.core_ready", {*c.ready}), UpdateControl::kUpdateCore};
    return {u.core_updates  ? ""
            : u.app_updates ? tr("settings.updates.core_with_app")
                            : tr("settings.updates.core_source"),
            UpdateControl::kNone};
}

const char* update_control_label(UpdateControl k) {
    switch (k) {
        case UpdateControl::kDownload:
            return tr("settings.updates.download");
        case UpdateControl::kRetryDownload:
        case UpdateControl::kRetryCore:
            return tr("settings.updates.retry");
        case UpdateControl::kUpdateCore:
            return tr("settings.updates.update_core");
        case UpdateControl::kNone:
            break;
    }
    return "";
}

float update_control_width(App::State& s, UpdateControl k) {
    return k == UpdateControl::kNone ? 0.0f
                                     : settings_button_size(s, update_control_label(k), s.fonts.ui_bold).x;
}

void draw_update_control(App::State& s, UpdateControl k) {
    if (k == UpdateControl::kNone)
        return;
    const bool app = k == UpdateControl::kDownload || k == UpdateControl::kRetryDownload;
    if (settings_button(s, app ? "##st-app-download" : "##st-core-update", update_control_label(k),
                        ButtonKind::kPrimary))
        run_command(s, app ? "app.download_update" : "app.update_core");
}

// How updates arrive, and the check that works in every mode.
void update_mode_section(App::State& s, const ui::updates::Status& u) {
    settings_section(s, tr("settings.updates.mode_section"));
    const char* note = tr("settings.updates.mode_auto_note");
    if (u.mode == ui::updates::Mode::kNotify)
        note = tr("settings.updates.mode_notify_note");
    else if (u.mode == ui::updates::Mode::kOff)
        note = tr("settings.updates.mode_off_note");
    if (settings_choice(s, tr("settings.updates.mode"), note, "##st-updates", s.settings.updates,
                        {{"auto", tr("settings.updates.mode_auto")},
                         {"notify", tr("settings.updates.mode_notify")},
                         {"off", tr("common.off")}})) {
        ui::updates::set_mode(ui::updates::mode_from(s.settings.updates).value_or(ui::updates::Mode::kAuto));
        save_settings(s.settings);
    }

    // "Check now" pressed within the last 3 s (App::tick ends it).
    const bool just_asked =
        s.updates_asked && Clock::now() - *s.updates_asked < std::chrono::milliseconds(3000);
    const std::string result = check_result(u, just_asked);
    const char* button = tr(u.checking ? "settings.updates.checking" : "settings.updates.check_now");
    settings_row(s, tr("common.check_updates"), result.c_str(), settings_button_size(s, button).x);
    if (u.checking) {
        settings_chip(s, button, settings_colors().dim);
    } else if (settings_button(s, "##st-check-updates", button)) {
        s.updates_asked = Clock::now();
        run_command(s, "app.check_updates");
    }
    settings_row_done(s);
}

}  // namespace

// How updates arrive (only in a build that looks for them), then AgentDesk itself and agent-host,
// each one row with its version, its state and what can be done.
void settings_updates(App::State& s) {
    const auto u = ui::updates::status();
    if (u.checks && !u.off_by_env)
        update_mode_section(s, u);
    settings_section(s, "AgentDesk");
    {
        const UpdateRow app = app_update_row(u);
        const bool restart = u.app_updates && u.app_ready;
        const float action_w = update_control_width(s, app.control);
        const float restart_w =
            restart ? settings_button_size(s, tr("settings.updates.restart"), s.fonts.ui_bold).x : 0.0f;
        const std::string title = "AgentDesk " + u.app_version;
        settings_row(s, title.c_str(), app.text.c_str(),
                     settings_button_size(s, tr("cmd.app.whats_new")).x +
                         (action_w > 0 ? px(8) + action_w : 0.0f) + (restart ? px(8) + restart_w : 0.0f));
        if (settings_button(s, "##st-whats-new", tr("cmd.app.whats_new")))
            run_command(s, "app.whats_new");
        if (action_w > 0) {
            ImGui::SameLine(0, px(8));
            draw_update_control(s, app.control);
        }
        if (restart) {
            ImGui::SameLine(0, px(8));
            if (settings_button(s, "##st-app-update", tr("settings.updates.restart"), ButtonKind::kPrimary))
                run_command(s, "app.update");
        }
        settings_row_done(s);
    }
    settings_section(s, "agent-host");
    {
        const UpdateRow core = core_update_row(u);
        const std::string title = "agent-host " + u.core.version.value_or("");
        settings_row(s, title.c_str(), core.text.c_str(), update_control_width(s, core.control));
        draw_update_control(s, core.control);
        settings_row_done(s);
    }
}

// ------------------------------------------------------------------ Privacy page
namespace {
// A usage report exactly as it goes out: a title, a dim line about it, then the JSON pretty
// printed in a bordered box, 12 px monospace on 17 px lines.
void settings_report(App::State& s, const std::string& title, const std::string& about,
                     const ui::telemetry::Json& report) {
    if (s.report_font == nullptr)
        s.report_font = ui::load_terminal_font(L"", 12.0f);  // the bundled JetBrains Mono
    ImFont* mono = s.report_font != nullptr ? s.report_font : s.fonts.mono;
    const std::string text = report.dump(2, ' ', false, ui::telemetry::Json::error_handler_t::replace);
    settings_block_begin(s);
    const auto& c = settings_colors();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float w = settings_width(s);
    ImVec2 p = ImGui::GetCursorScreenPos();
    dl->AddText(s.fonts.ui_medium, fpx(13), p, c.text, title.c_str());
    p.y += line_h(13) + px(4);
    if (!about.empty()) {
        dl->AddText(s.fonts.ui, fpx(12), p, c.muted, about.c_str());
        p.y += line_h(12) + px(4);
    }
    p.y += px(4);
    int lines = 1;
    for (const char ch : text)
        lines += ch == '\n' ? 1 : 0;
    const float h = px(10) * 2 + px(17) * static_cast<float>(lines);
    const ImVec2 b(p.x + w, p.y + h);
    dl->AddRectFilled(p, b, c.rail, px(8));
    dl->AddRect(p, b, c.subtle_border, px(8));
    dl->PushClipRect(ImVec2(p.x + 1, p.y + 1), ImVec2(b.x - 1, b.y - 1), true);
    float y = p.y + px(10);
    for (std::size_t at = 0; at <= text.size();) {
        const auto nl = text.find('\n', at);
        const std::string line = text.substr(at, nl == std::string::npos ? std::string::npos : nl - at);
        dl->AddText(mono, fpx(12), ImVec2(p.x + px(10), y + (px(17) - fpx(12)) * 0.5f), c.muted,
                    line.empty() ? " " : line.c_str());
        y += px(17);
        if (nl == std::string::npos)
            break;
        at = nl + 1;
    }
    dl->PopClipRect();
    ImGui::SetCursorScreenPos(ImVec2(p.x, b.y));
    ImGui::Dummy(ImVec2(w, 0));
    settings_block_end(s);
}

// Under "What we send" when shown: every report waiting to go, today's draft and the last one
// sent; or a line saying nothing is collected while sharing is off.
void privacy_reports(App::State& s, const ui::telemetry::Json& st) {
    const bool have = st.is_object();
    if (!have || !st.value("enabled", false)) {
        settings_footnote(s, tr("settings.privacy.off_note"));
        return;
    }
    if (const auto q = st.find("queued"); q != st.end() && q->is_array())
        for (const auto& r : *q)
            if (r.is_object())
                settings_report(s, trf("settings.privacy.queued_title", {safe::string_or(r, "day")}),
                                tr("settings.privacy.queued_about"), r);
    if (const auto d = st.find("draft"); d != st.end() && d->is_object())
        settings_report(s, tr("settings.privacy.draft_title"), tr("settings.privacy.draft_about"), *d);
    if (const auto l = st.find("last_sent"); l != st.end() && l->is_object() && l->contains("report")) {
        const auto& r = (*l)["report"];
        const std::uint64_t at =
            l->contains("at") && (*l)["at"].is_number_unsigned() ? (*l)["at"].get<std::uint64_t>() : 0;
        settings_report(s, trf("settings.privacy.last_title", {safe::string_or(r, "day")}),
                        trf("settings.privacy.last_about", {local_date_time(at)}), r);
    }
}

}  // namespace

// The usage-data switch and a way to read exactly what is sent. Returns true when ui.json
// changed.
bool settings_privacy(App::State& s) {
    bool changed = false;
    const ui::telemetry::Json st = ui::telemetry::status();
    const bool have = st.is_object();
    const bool on = have ? st.value("setting", false) : s.settings.telemetry;
    std::string why;
    if (have && st.contains("off_because") && st["off_because"].is_string())
        why = trf("settings.privacy.off_because", {st["off_because"].get<std::string>()});
    settings_section(s, tr("settings.privacy.section"));
    settings_row(s, tr("settings.privacy.share.label"),
                 !why.empty() ? why.c_str() : tr("settings.privacy.share.note"), px(36));
    if (settings_toggle("##st-telemetry", on)) {
        s.settings.telemetry = !on;
        changed = true;
        ui::telemetry::set_setting(s.settings.telemetry);  // the reporter reads it again now
    }
    settings_row_done(s);
    const bool sends = have && st.value("sends", false);
    const char* label = s.show_data ? tr("settings.privacy.hide") : tr("settings.privacy.show");
    settings_row(s, tr("settings.privacy.what.label"),
                 have && !sends ? tr("settings.privacy.what.source") : tr("settings.privacy.what.note"),
                 settings_button_size(s, label).x);
    if (settings_button(s, "##st-telemetry-show", label))
        s.show_data = !s.show_data;
    settings_row_done(s);
    if (s.show_data)
        privacy_reports(s, st);
    return changed;
}
// ------------------------------------------------------------------ Keyboard page (macOS)
// The Option keys in terminals: Alt for terminal shortcuts (an ESC prefix), or characters
// (accents, symbols). Choices and wording as in herdr-app's macOS settings.
bool settings_keyboard(App::State& s) {
    // The stored value and the key of its shown name.
    static constexpr std::pair<const char*, const char*> kChoices[] = {
        {"auto", "settings.option_choice.auto"},   {"on", "settings.option_choice.on"},
        {"off", "settings.option_choice.off"},     {"left", "settings.option_choice.left"},
        {"right", "settings.option_choice.right"},
    };
    bool changed = false;
    settings_section(s, tr("settings.option_key.section"));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const auto& c = settings_colors();
    const float w = ImGui::GetContentRegionAvail().x;
    const float h = px(44);
    for (const auto& [value, label_key] : kChoices) {
        const bool on = s.settings.option_as_alt == value;
        const ImVec2 a = ImGui::GetCursorScreenPos();
        ImGui::PushID(value);
        if (ImGui::InvisibleButton("##opt", ImVec2(w, h)) && !on) {
            s.settings.option_as_alt = value;
            ui::keyboard::set_option_as_alt(value);
            changed = true;
        }
        if (ImGui::IsItemHovered())
            dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), c.row_hover, px(8));
        ImGui::PopID();
        row_separator(s, a, w);
        const float ty = a.y + (h - line_h(13)) * 0.5f;
        dl->AddText(s.fonts.ui, fpx(13), ImVec2(a.x + px(14), ty), on ? g_pal->focus : c.muted,
                    on ? "\xE2\x97\x89" : "\xE2\x97\x8B");  // ◉ / ○
        dl->AddText(s.fonts.ui_medium, fpx(13), ImVec2(a.x + px(14) + px(24), ty), c.text, tr(label_key));
    }
    settings_footnote(s, tr("settings.option_key.note"));
    return changed;
}
}  // namespace detail

}  // namespace agentdesk::desktop
