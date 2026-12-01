// The AgentDesk Mac layout's rules: menu contents, Dock items and sizes, clock text.
#include "agentdesk/ui/mac_layout.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "agentdesk/ui/i18n.hpp"

namespace agentdesk::ui::mac {

namespace {
using i18n::tr;

constexpr const char* kEllipsis = "\xE2\x80\xA6";
constexpr const char* kDash = " \xE2\x80\x94 ";

MenuItem item(std::string label, std::string command, bool enabled = true, bool checked = false) {
    MenuItem m;
    m.label = std::move(label);
    m.command = std::move(command);
    m.enabled = enabled;
    m.checked = checked;
    return m;
}

MenuItem separator() {
    MenuItem m;
    m.kind = MenuItem::Kind::kSeparator;
    return m;
}

MenuItem header(std::string label) {
    MenuItem m;
    m.kind = MenuItem::Kind::kHeader;
    m.label = std::move(label);
    m.enabled = false;
    return m;
}

std::string dots(const char* label) {
    return std::string(label) + kEllipsis;
}

}  // namespace

const char* menu_title(Menu m) {
    switch (m) {
        case Menu::kApp:
            return "AgentDesk";
        case Menu::kFile:
            return tr("mac.menu.file");
        case Menu::kEdit:
            return tr("mac.menu.edit");
        case Menu::kView:
            return tr("mac.menu.view");
        case Menu::kWindow:
            return tr("common.window");
        case Menu::kHelp:
            return tr("mac.menu.help");
    }
    return "";
}

std::vector<MenuItem> menu_items(Menu m, const MenuContext& c) {
    const bool tab = std::any_of(c.tabs.begin(), c.tabs.end(), [](const MenuTab& t) { return t.active; });
    std::vector<MenuItem> out;
    switch (m) {
        case Menu::kApp:
            out = {item(tr("mac.menu.whats_new_app"), "app.whats_new"),
                   separator(),
                   item(dots(tr("cmd.app.settings")), "app.settings"),
                   item(dots(tr("mac.menu.check_updates")), "app.settings:updates"),
                   separator(),
                   item(tr("common.hide_agentdesk"), "window.minimize"),
                   item(tr("common.close_window"), "window.close"),
                   item(dots(tr("mac.menu.stop_all")), "app.exit_all")};
            break;
        case Menu::kFile:
            out = {item(tr("common.new_tab"), "tab.new"),
                   item(tr("common.new_space"), "space.new"),
                   item(dots(tr("mac.menu.start_program")), "agent.new"),
                   separator(),
                   item(tr("cmd.pane.split.right"), "pane.split:right", tab),
                   item(tr("cmd.pane.split.down"), "pane.split:down", tab),
                   separator(),
                   item(tr("common.close_pane"), "pane.close", tab),
                   item(tr("common.close_tab"), "tab.close", tab)};
            break;
        case Menu::kEdit:
            out = {item(tr("common.copy"), "terminal.copy", tab),
                   item(tr("common.paste"), "terminal.paste", tab),
                   item(tr("common.select_all"), "terminal.select_all", tab), separator(),
                   item(dots(tr("mac.menu.find")), "terminal.search", tab)};
            break;
        case Menu::kView:
            out.push_back(header(tr("common.layout")));
            for (const auto& [name, shown] : c.layouts)
                out.push_back(item(shown, "layout.switch:" + name, true, name == c.layout));
            out.push_back(separator());
            out.push_back(item(tr("common.show_sidebar"), "sidebar.toggle"));
            out.push_back(separator());
            out.push_back(item(tr("cmd.app.zoom_in"), "app.zoom_in"));
            out.push_back(item(tr("cmd.app.zoom_out"), "app.zoom_out"));
            out.push_back(item(tr("mac.menu.actual_size"), "app.zoom_reset"));
            out.push_back(separator());
            out.push_back(item(tr("cmd.app.palette"), "app.palette"));
            out.push_back(item(tr("cmd.app.help"), "app.help"));
            out.push_back(item(tr("cmd.app.keys"), "app.keys"));
            break;
        case Menu::kWindow: {
            out = {item(tr("common.minimize"), "window.minimize"),
                   item(tr("common.zoom"), "window.maximize"),
                   item(tr("common.fill_the_desktop"), "window.fill", true, c.fill)};
            if (!c.tabs.empty() && c.space >= 0) {
                out.push_back(separator());
                bool settled = false;
                for (std::size_t i = 0; i < c.tabs.size(); ++i) {
                    const MenuTab& t = c.tabs[i];
                    settled = settled || t.settled;
                    out.push_back(item(t.settled ? i18n::trf("mac.menu.in_dock", {t.title}) : t.title,
                                       "tab.goto:" + std::to_string(c.space) + ":" + std::to_string(i), true,
                                       t.active));
                }
                out.push_back(item(tr("mac.menu.show_all_tabs"), "tab.unsettle", settled));
            }
            out.push_back(separator());
            out.push_back(item(dots(tr("mac.menu.go_to")), "app.picker"));
            break;
        }
        case Menu::kHelp:
            out = {item(tr("cmd.app.welcome"), "app.welcome"),
                   item(tr("cmd.app.whats_new"), "app.whats_new"),
                   item(tr("cmd.app.help"), "app.help"),
                   item(tr("cmd.layout.tips"), "layout.tips"),
                   separator(),
                   item(dots(tr("cmd.app.feedback")), "app.feedback")};
            break;
    }
    return out;
}

std::vector<DockItem> dock_items(const std::vector<std::string>& space_ids,
                                 const std::vector<std::string>& tab_ids) {
    std::vector<DockItem> out;
    for (std::size_t i = 0; i < space_ids.size(); ++i)
        out.push_back({DockItem::Kind::kSpace, static_cast<int>(i), "s:" + space_ids[i]});
    if (!space_ids.empty())
        out.push_back({DockItem::Kind::kSeparator, -1, "sep:1"});
    for (std::size_t i = 0; i < tab_ids.size(); ++i)
        out.push_back({DockItem::Kind::kTab, static_cast<int>(i), "t:" + tab_ids[i]});
    if (!tab_ids.empty())
        out.push_back({DockItem::Kind::kSeparator, -1, "sep:2"});
    out.push_back({DockItem::Kind::kNew, -1, "new"});
    out.push_back({DockItem::Kind::kSettings, -1, "settings"});
    return out;
}

DockGeometry dock_geometry(const std::vector<DockItem>& items, float tile, float gap, float pad) {
    DockGeometry g;
    float x = pad;
    for (std::size_t i = 0; i < items.size(); ++i) {
        const float w = items[i].tile() ? tile : 1.0f;
        g.x.push_back(x);
        g.w.push_back(w);
        x += w + (i + 1 < items.size() ? gap : 0.0f);
    }
    g.width = x + pad;
    return g;
}

float dock_target_scale(const std::vector<DockItem>& items, int item, int hovered) {
    const int n = static_cast<int>(items.size());
    if (hovered < 0 || hovered >= n || item < 0 || item >= n ||
        !items[static_cast<std::size_t>(item)].tile() || !items[static_cast<std::size_t>(hovered)].tile())
        return 1.0f;
    // Distance in tiles: separators between them do not count.
    const int lo = std::min(item, hovered);
    const int hi = std::max(item, hovered);
    int d = 0;
    for (int i = lo + 1; i <= hi; ++i)
        d += items[static_cast<std::size_t>(i)].tile() ? 1 : 0;
    return d == 0 ? 1.25f : d == 1 ? 1.1f : 1.0f;
}

float approach(float current, float target, float dt) {
    const float k = 1.0f - std::exp(-std::max(0.0f, dt) * 20.0f);
    const float next = current + (target - current) * k;
    return std::abs(target - next) < 0.002f ? target : next;
}

std::string clock_text(int weekday, int hour, int minute) {
    // Day names are looked up on every call, so the clock follows the interface language.
    static constexpr std::array<const char*, 7> kDays = {"mac.clock.sun", "mac.clock.mon", "mac.clock.tue",
                                                         "mac.clock.wed", "mac.clock.thu", "mac.clock.fri",
                                                         "mac.clock.sat"};
    char buf[16];
    std::snprintf(buf, sizeof buf, "%02d:%02d", std::clamp(hour, 0, 23), std::clamp(minute, 0, 59));
    return i18n::trf("mac.clock.time",
                     {tr(kDays[static_cast<std::size_t>(((weekday % 7) + 7) % 7)]), std::string_view(buf)});
}

long long ms_to_next_minute(long long ms_into_minute) {
    const long long into = ((ms_into_minute % 60000) + 60000) % 60000;
    return 60000 - into;
}

AgentCounts count_agents(const std::vector<Attention>& states) {
    AgentCounts c;
    for (const Attention a : states) {
        c.needs += a == Attention::kBlocked ? 1 : 0;
        c.working += a == Attention::kWorking ? 1 : 0;
    }
    return c;
}

std::string window_title(const std::string& space, const std::string& tab) {
    if (space.empty())
        return tab;
    if (tab.empty())
        return space;
    return space + kDash + tab;
}

}  // namespace agentdesk::ui::mac
