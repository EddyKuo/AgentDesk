// Layout styles: the mod name -> style table and the per-style defaults; see layout_styles.hpp.
#include "agentdesk/ui/layout_styles.hpp"

#include <array>

#include "agentdesk/ui/i18n.hpp"

namespace agentdesk::ui::styles {

namespace {
struct ModStyle {
    std::string_view mod;
    std::string_view style;
};

// Every mod name a style's renderer draws, and the style it selects.
// clang-format off
constexpr std::array<ModStyle, 27> kModStyles{{
    {"sheet-side", "sheet"},
    {"sheet-tabs", "sheet"},
    {"sheet-pane", "sheet"},
    {"mac-menubar", "mac"},
    {"mac-dock", "mac"},
    {"mac-window-title", "mac"},
    {"terminals-bar", "terminals"},
    {"terminals-pane", "terminals"},
    {"classic-menubar", "classic"},
    {"classic-tabs", "classic"},
    {"classic-status", "classic"},
    {"classic-sidebar", "classic"},
    {"classic-pane", "classic"},
    {"focus-strip", "focus"},  // Focus mode's tree
    {"stage-bar", "stage"},
    {"stage-strip", "stage"},
    {"stage-empty", "stage"},
    {"inbox-bar", "inbox"},
    {"inbox-queue", "inbox"},
    {"review-head", "review"},
    {"review-changes", "review"},
    {"review-commit", "review"},
    {"pair-bar", "pair"},
    {"pair-stage", "pair"},
    {"pair-prompt", "pair"},
    {"garden-bar", "garden"},
    {"garden-scene", "garden"},
}};
// clang-format on

// The fun layouts.
constexpr std::array<std::string_view, 2> kFunLayouts{{"classic", "garden"}};
}  // namespace

std::string_view style_of_mod(std::string_view mod) {
    for (const auto& m : kModStyles)
        if (m.mod == mod)
            return m.style;
    return {};
}

std::string style_of_tree(const layout::Node& tree) {
    std::string first;
    for (const layout::Node* n : tree.walk()) {
        std::string_view found = style_of_mod(n->mod());
        if (found.empty() && n->is_block() && n->content.type == layout::Content::Type::kTab &&
            n->content.pane && n->content.pane->header)
            found = style_of_mod(n->content.pane->header->mod());
        if (found == "mac")
            return "mac";
        if (first.empty())
            first = std::string(found);
    }
    return first;
}

std::string display_name(std::string_view layout) {
    using i18n::tr;
    // Looked up on every call so the name follows the interface language. The AgentDesk names
    // are product names and stay as they are.
    if (layout == "sheet")
        return "AgentDesk Sheet";
    if (layout == "workspace")
        return "AgentDesk";
    if (layout == "terminals")
        return tr("common.terminals");
    if (layout == "mac")
        return "AgentDesk Mac";
    if (layout == "stage")
        return tr("common.stage");
    if (layout == "inbox")
        return tr("common.inbox");
    if (layout == "review")
        return tr("common.review");
    if (layout == "pair")
        return tr("common.pair");
    if (layout == "classic")
        return "AgentDesk Classic";
    if (layout == "garden")
        return tr("common.garden");
    return std::string(layout);
}

bool is_fun_layout(std::string_view layout) {
    for (const auto f : kFunLayouts)
        if (f == layout)
            return true;
    return false;
}

bool is_listed(std::string_view layout, bool fun_layouts, std::string_view current) {
    return fun_layouts || layout == current || !is_fun_layout(layout);
}

std::string next_listed(const std::vector<std::string>& names, std::string_view current, bool fun_layouts) {
    const auto n = names.size();
    std::size_t at = n;
    for (std::size_t i = 0; i < n; ++i)
        if (names[i] == current)
            at = i;
    if (at == n) {
        for (const auto& name : names)
            if (is_listed(name, fun_layouts))
                return name;
        return names.empty() ? std::string() : names.front();
    }
    for (std::size_t k = 1; k <= n; ++k) {
        const std::string& cand = names[(at + k) % n];
        // The current one only counts as listed for its own card, not for the cycle.
        if (is_listed(cand, fun_layouts))
            return cand;
    }
    return std::string(current);
}

std::optional<Replacement> replacement_for(std::string_view removed_layout) {
    if (removed_layout == "tiling")
        return Replacement{"terminals", true};
    if (removed_layout == "cockpit")
        return Replacement{"workspace", false};
    if (removed_layout == "mission")  // Stage took over Mission Control's job
        return Replacement{"stage", false};
    return std::nullopt;
}

bool is_obsolete_setting(std::string_view key) {
    for (const std::string_view prefix : {"tiling_", "cockpit_", "mission_"})
        if (key.starts_with(prefix))
            return true;
    return false;
}

int drop_obsolete_settings(nlohmann::json& doc) {
    if (!doc.is_object())
        return 0;
    std::vector<std::string> gone;
    for (const auto& [k, v] : doc.items())
        if (is_obsolete_setting(k))
            gone.push_back(k);
    for (const auto& k : gone)
        doc.erase(k);
    return static_cast<int>(gone.size());
}

bool has_clock(std::string_view style) {
    return style == "mac" || style == "classic";
}

PaneLook pane_look(std::string_view style, const layout::PaneFrame* frame) {
    PaneLook l;
    if (style == "terminals") {
        l.radius = 12.0f;
        l.header = 38.0f;
    } else if (style == "classic") {
        l.radius = 0.0f;
        l.header = 20.0f;
    } else if (style == "sheet") {
        l.radius = 0.0f;
        l.header = 32.0f;
        l.gap = 1.0f;
    }
    if (frame == nullptr)
        return l;
    if (frame->radius)
        l.radius = *frame->radius;
    if (frame->border)
        l.border = *frame->border;
    if (frame->focus)
        l.focus = *frame->focus;
    if (frame->header && frame->header->height)
        l.header = *frame->header->height;
    if (frame->gap)
        l.gap = *frame->gap;
    l.corners = frame->corners;
    l.program_background = frame->header && frame->header->program_background;
    l.focus_lone = frame->focus_lone.value_or(true);
    l.veil = std::clamp(frame->veil.value_or(0.0f), 0.0f, 1.0f);
    return l;
}

ToastArea toast_area(std::string_view style, float bottom_block) {
    if (style == "mac")
        return {true, 28.0f + 10.0f};  // under the menu bar
    if (style == "classic")
        return {false, 22.0f};  // over the status line
    if (style == "stage")
        return {true, 42.0f + 8.0f};  // under the bar: the filmstrip fills the bottom
    if (style == "pair")
        return {false, 60.0f};  // over the shared prompt bar
    return {false, bottom_block};
}

bool effects_allowed(std::string_view setting, bool light_theme, bool high_contrast) {
    return setting != "off" && !light_theme && !high_contrast;
}

}  // namespace agentdesk::ui::styles
