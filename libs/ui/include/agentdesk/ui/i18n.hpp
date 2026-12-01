#pragma once
// Interface translation (docs/design/i18n-plan.md). Every text of the interface has a key in
// libs/ui/i18n/strings.csv, which is built into agent-ui; the active language picks a column, and
// a missing translation falls back to English. Files in the data folder's lang/ can override the
// built-in text. Lookups are for the UI thread; the returned pointers stay valid until the next
// load_overrides().
#include <array>
#include <cstdint>
#include <filesystem>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace agentdesk::ui::i18n {

enum class Lang : std::uint8_t { kEn, kZhTw, kZhCn, kJa };
inline constexpr std::size_t kLangCount = 4;
inline constexpr std::array<Lang, kLangCount> kLangs = {Lang::kEn, Lang::kZhTw, Lang::kZhCn, Lang::kJa};

std::string_view code(Lang lang);         // "en", "zh-TW", "zh-CN", "ja": ui.json and the CSV header
std::string_view native_name(Lang lang);  // the language's name in itself: "English", "繁體中文"
std::optional<Lang> from_code(std::string_view code);

// The system's preferred interface language, mapped to one of ours (zh-Hant/TW/HK/MO, zh-Hans/CN/SG,
// ja; anything else is English). `tags` are BCP 47 tags in order of preference.
Lang match_system_tags(const std::vector<std::string>& tags);
Lang system_language();
// The setting's value ("auto" or a code) as a language; an unknown code is "auto".
Lang resolve(std::string_view setting);

void set_language(Lang lang);
Lang language();

// The text of `key` in the current language; English when it has no translation; the key itself
// when the key is unknown (the I18nKeys test keeps that from shipping).
const char* tr(std::string_view key);
// tr() with "###<key>" after it, for ImGui widgets: the widget's id stays the same in every
// language, and two keys that translate to the same words stay two widgets.
const char* trl(std::string_view key);
// tr() with {0}, {1}... replaced by `args`; a translation may put them in any order.
std::string trf(std::string_view key, std::initializer_list<std::string_view> args);
// "<key>.one" when n is 1, otherwise "<key>.other".
const char* trn(std::string_view key, long long n);
// trn() with {0} as n and {1}... as `args`.
std::string trnf(std::string_view key, long long n, std::initializer_list<std::string_view> args = {});

// The table, for tests and tools.
struct Entry {
    std::string key;
    std::array<std::string, kLangCount> text;  // "" = not translated
};
struct Table {
    std::vector<Entry> entries;
    std::vector<std::string> errors;  // malformed rows, duplicate keys, missing English
};
Table parse_csv(std::string_view csv);
const Table& builtin_table();

// Applies <dir>/<code>.json ({"key": "text", ...}) over the built-in table, for every language
// that has a file. Returns what was skipped and why (unknown key, placeholders that differ from
// English, unreadable file).
std::vector<std::string> load_overrides(const std::filesystem::path& dir);

// The {n} numbers in a text, sorted and without repeats.
std::vector<int> placeholders(std::string_view text);

}  // namespace agentdesk::ui::i18n
