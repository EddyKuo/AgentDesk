// The first-use tip cards; see layout_tips.hpp. The wording follows the user guide: keep the two
// in step when a layout's behaviour changes.
#include "agentdesk/ui/layout_tips.hpp"

#include <algorithm>

#include "agentdesk/ui/i18n.hpp"
#include "agentdesk/ui/layout_styles.hpp"

namespace agentdesk::ui::tips {

namespace {
using i18n::tr;

Tip key(std::string text, std::string command, std::string command2 = {}) {
    return {std::move(text), std::move(command), std::move(command2), false};
}
// Shown whether or not `command` has a key.
Tip mouse(std::string text, std::string command = {}) {
    return {std::move(text), std::move(command), {}, true};
}

Card make(std::string_view k) {
    Card c;
    c.key = std::string(k);
    c.title = k == kFocusKey ? std::string(tr("layout.name.focus")) : styles::display_name(k);
    // The texts are looked up on every call, so a card shows the current language.
    if (k == "sheet") {
        c.purpose = tr("tips.sheet.purpose");
        c.tips = {key(tr("tips.sheet.palette"), "app.palette"), key(tr("tips.sheet.sidebar"), "sidebar.rail"),
                  key(tr("tips.workspace.split"), "pane.split:right", "pane.split:down"),
                  mouse(tr("tips.workspace.files")), mouse(tr("tips.sheet.options"), "app.settings")};
    } else if (k == "workspace") {
        c.purpose = tr("tips.workspace.purpose");
        c.tips = {key(tr("tips.workspace.sidebar"), "sidebar.toggle"),
                  key(tr("common.go_to_any_space_tab_or"), "app.picker"),
                  key(tr("tips.workspace.split"), "pane.split:right", "pane.split:down"),
                  mouse(tr("tips.workspace.files")), key(tr("tips.workspace.palette"), "app.palette")};
    } else if (k == "terminals") {
        c.purpose = tr("tips.terminals.purpose");
        c.tips = {mouse(tr("tips.terminals.sidebar"), "sidebar.toggle"),
                  key(tr("tips.terminals.picker"), "app.picker"),
                  key(tr("tips.terminals.resize"), "terminals.resize_mode"),
                  key(tr("tips.terminals.split"), "pane.split:auto", "pane.close"),
                  mouse(tr("tips.terminals.gaps"), "terminals.gaps")};
    } else if (k == "mac") {
        c.purpose = tr("tips.mac.purpose");
        c.tips = {mouse(tr("tips.mac.menus")), mouse(tr("tips.mac.window")), mouse(tr("tips.mac.dock")),
                  key(tr("common.go_to_any_space_tab_or"), "app.picker"), key(tr("tips.mac.back"), "sidebar.toggle")};
    } else if (k == "stage") {
        c.purpose = tr("tips.stage.purpose");
        c.tips = {mouse(tr("tips.stage.swap")), key(tr("tips.stage.next"), "stage.next", "stage.prev"),
                  mouse(tr("tips.stage.filter")), mouse(tr("tips.stage.auto"), "stage.auto_switch"),
                  key(tr("common.back_to_your_layout"), "stage.toggle")};
    } else if (k == "inbox") {
        c.purpose = tr("tips.inbox.purpose");
        c.tips = {mouse(tr("tips.inbox.keys")), mouse(tr("tips.inbox.reply")), mouse(tr("tips.inbox.snooze")),
                  mouse(tr("tips.inbox.answers")), key(tr("tips.inbox.back"), "inbox.toggle")};
    } else if (k == "review") {
        c.purpose = tr("tips.review.purpose");
        c.tips = {key(tr("tips.review.next"), "review.next_file", "review.prev_file"),
                  key(tr("tips.review.follow"), "agent.next"), mouse(tr("tips.review.commit")),
                  mouse(tr("tips.review.reload"), "review.refresh"),
                  key(tr("tips.review.back"), "review.toggle")};
    } else if (k == "pair") {
        c.purpose = tr("tips.pair.purpose");
        c.tips = {mouse(tr("tips.pair.prompt")), key(tr("tips.pair.focus"), "pair.prompt"),
                  mouse(tr("tips.pair.result")), key(tr("tips.pair.swap"), "pair.swap"),
                  key(tr("common.back_to_your_layout"), "pair.toggle")};
    } else if (k == "classic") {
        c.purpose = tr("tips.classic.purpose");
        c.tips = {key(tr("tips.classic.menu"), "classic.menu"), mouse(tr("tips.classic.states")),
                  mouse(tr("tips.classic.effects"), "classic.effects"),
                  key(tr("tips.classic.sidebar"), "sidebar.toggle"),
                  mouse(tr("tips.fun_layout"), "app.settings")};
    } else if (k == "garden") {
        c.purpose = tr("tips.garden.purpose");
        c.tips = {mouse(tr("tips.garden.creatures")), mouse(tr("tips.garden.hover")),
                  mouse(tr("tips.garden.click")), mouse(tr("tips.garden.back"), "garden.toggle"),
                  mouse(tr("tips.fun_layout"), "app.settings")};
    } else if (k == kFocusKey) {
        c.purpose = tr("tips.focus.purpose");
        c.tips = {mouse(tr("tips.focus.dots")), mouse(tr("tips.focus.alerts")),
                  mouse(tr("tips.focus.header")), key(tr("cmd.agent.next"), "agent.next"),
                  key(tr("tips.focus.leave"), "focus.toggle")};
    } else {
        c.key.clear();
    }
    return c;
}
}  // namespace

const std::vector<std::string>& card_keys() {
    static const std::vector<std::string> k = {
        "sheet",   "workspace", "terminals",           "stage", "inbox", "review", "pair", "mac",
        "classic", "garden",    std::string(kFocusKey)};
    return k;
}

std::optional<Card> card(std::string_view key) {
    Card c = make(key);
    if (c.key.empty())
        return std::nullopt;
    return c;
}

std::string card_key(std::string_view layout, std::string_view style, bool focus) {
    if (focus)
        return std::string(kFocusKey);
    const auto& keys = card_keys();
    auto known = [&](std::string_view k) {
        return k != kFocusKey && std::find(keys.begin(), keys.end(), k) != keys.end();
    };
    if (known(layout))
        return std::string(layout);
    if (!style.empty() && known(style))
        return std::string(style);
    return {};
}

std::vector<ShownTip> resolve(const Card& c, const std::function<std::string(std::string_view)>& chord_for) {
    std::vector<ShownTip> out;
    for (const Tip& t : c.tips) {
        std::string chord = t.command.empty() ? std::string() : chord_for(t.command);
        if (!chord.empty() && !t.command2.empty())
            if (const std::string second = chord_for(t.command2); !second.empty())
                chord += " / " + second;
        if (chord.empty() && !t.always)
            continue;
        out.push_back({t.text, std::move(chord)});
    }
    return out;
}

bool should_show(std::string_view key, bool enabled, const std::vector<std::string>& seen) {
    if (!enabled || key.empty() || !card(key))
        return false;
    return std::find(seen.begin(), seen.end(), key) == seen.end();
}

bool mark_seen(std::vector<std::string>& seen, std::string_view key) {
    if (key.empty() || std::find(seen.begin(), seen.end(), key) != seen.end())
        return false;
    seen.emplace_back(key);
    return true;
}

}  // namespace agentdesk::ui::tips
