// Interface translation (libs/ui i18n): the built-in table, CSV parsing, lookups with English
// fallback, placeholders, plural keys, system language tags and override files.
#include "agentdesk/ui/i18n.hpp"

#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <regex>
#include <string>

#include <gtest/gtest.h>

namespace i18n = agentdesk::ui::i18n;
using i18n::Lang;

namespace {

// Puts the language back after each test: the active language is global.
class I18n : public ::testing::Test {
protected:
    void SetUp() override { saved_ = i18n::language(); }
    void TearDown() override {
        i18n::set_language(saved_);
        i18n::load_overrides({});
    }

private:
    Lang saved_ = Lang::kEn;
};

}  // namespace

TEST(I18nTable, BuiltInTableHasNoErrors) {
    const auto& t = i18n::builtin_table();
    for (const auto& e : t.errors)
        ADD_FAILURE() << e;
    EXPECT_FALSE(t.entries.empty());
}

TEST(I18nTable, TranslationsUseTheSamePlaceholdersAsEnglish) {
    for (const auto& e : i18n::builtin_table().entries) {
        const auto en = i18n::placeholders(e.text[0]);
        for (std::size_t l = 1; l < i18n::kLangCount; ++l)
            if (!e.text[l].empty())
                EXPECT_EQ(i18n::placeholders(e.text[l]), en)
                    << e.key << " in " << i18n::code(i18n::kLangs[l]);
    }
}

TEST(I18nTable, PluralKeysComeInPairs) {
    std::set<std::string> keys;
    for (const auto& e : i18n::builtin_table().entries)
        keys.insert(e.key);
    for (const auto& k : keys) {
        if (k.ends_with(".one"))
            EXPECT_TRUE(keys.contains(k.substr(0, k.size() - 4) + ".other")) << k;
        if (k.ends_with(".other"))
            EXPECT_TRUE(keys.contains(k.substr(0, k.size() - 6) + ".one")) << k;
    }
}

TEST(I18nTable, ParsesQuotedFieldsAndReportsProblems) {
    const auto t = i18n::parse_csv(
        "\xEF\xBB\xBFkey,en,zh-TW,context\r\n"
        "a.b,\"Hello, \"\"you\"\"\",你好,\"two\nlines\"\r\n"
        "a.b,again,,\n"
        ",no key,,\n"
        "c.d,,,\n");
    ASSERT_EQ(t.entries.size(), 2u);
    EXPECT_EQ(t.entries[0].key, "a.b");
    EXPECT_EQ(t.entries[0].text[0], "Hello, \"you\"");
    EXPECT_EQ(t.entries[0].text[1], "你好");
    EXPECT_EQ(t.entries[0].text[2], "");  // no zh-CN column
    EXPECT_EQ(t.errors.size(), 3u);       // duplicate a.b, a row without a key, c.d without English
}

TEST(I18nTable, MissingHeaderColumnsAreAnError) {
    EXPECT_FALSE(i18n::parse_csv("id,text\nx,y\n").errors.empty());
}

TEST(I18nTable, Placeholders) {
    EXPECT_EQ(i18n::placeholders("{1} of {0}, {1}"), (std::vector<int>{0, 1}));
    EXPECT_TRUE(i18n::placeholders("{} {x} {").empty());
}

TEST(I18nTable, CodesRoundTrip) {
    for (Lang l : i18n::kLangs)
        EXPECT_EQ(i18n::from_code(i18n::code(l)), l);
    EXPECT_FALSE(i18n::from_code("auto"));
    EXPECT_EQ(i18n::native_name(Lang::kZhTw), "繁體中文");
}

TEST(I18nTable, SystemTagsMapToOurLanguages) {
    using V = std::vector<std::string>;
    EXPECT_EQ(i18n::match_system_tags(V{"zh-Hant-TW"}), Lang::kZhTw);
    EXPECT_EQ(i18n::match_system_tags(V{"zh-HK"}), Lang::kZhTw);
    EXPECT_EQ(i18n::match_system_tags(V{"zh_TW"}), Lang::kZhTw);
    EXPECT_EQ(i18n::match_system_tags(V{"zh-Hans-CN"}), Lang::kZhCn);
    EXPECT_EQ(i18n::match_system_tags(V{"zh-SG"}), Lang::kZhCn);
    EXPECT_EQ(i18n::match_system_tags(V{"ja-JP"}), Lang::kJa);
    EXPECT_EQ(i18n::match_system_tags(V{"fr-FR", "ja"}), Lang::kJa);  // the first one we have
    EXPECT_EQ(i18n::match_system_tags(V{"fr-FR", "de"}), Lang::kEn);
    EXPECT_EQ(i18n::match_system_tags(V{}), Lang::kEn);
}

TEST_F(I18n, LooksUpTheCurrentLanguage) {
    i18n::set_language(Lang::kEn);
    EXPECT_STREQ(i18n::tr("common.window"), "Window");
    i18n::set_language(Lang::kZhTw);
    EXPECT_STREQ(i18n::tr("common.window"), "視窗");
    i18n::set_language(Lang::kJa);
    EXPECT_STREQ(i18n::tr("common.window"), "ウインドウ");
}

TEST_F(I18n, LabelsKeepTheirIdInEveryLanguage) {
    i18n::set_language(Lang::kZhCn);
    EXPECT_STREQ(i18n::trl("common.window"), "窗口###common.window");
    i18n::set_language(Lang::kEn);
    EXPECT_STREQ(i18n::trl("common.window"), "Window###common.window");
}

TEST_F(I18n, UnknownKeysShowThemselves) {
    EXPECT_STREQ(i18n::tr("no.such.key"), "no.such.key");
    EXPECT_STREQ(i18n::trl("no.such.key"), "no.such.key###no.such.key");
}

TEST_F(I18n, OverridesReplaceTextAndRejectOtherPlaceholders) {
    const auto dir = std::filesystem::temp_directory_path() / "agentdesk-i18n-test";
    std::filesystem::create_directories(dir);
    {
        std::ofstream out(dir / "zh-TW.json", std::ios::binary);
        out << R"({"common.window": "視窗 {0}", "common.zoom": "放大", "no.such": "x"})";
    }
    const auto notes = i18n::load_overrides(dir);
    EXPECT_EQ(notes.size(), 2u);  // the placeholder and the unknown key
    i18n::set_language(Lang::kZhTw);
    EXPECT_STREQ(i18n::tr("common.zoom"), "放大");
    EXPECT_STREQ(i18n::tr("common.window"), "視窗");  // rejected: English has no {0}
    i18n::load_overrides({});
    EXPECT_STREQ(i18n::tr("common.zoom"), "縮放");
    std::filesystem::remove_all(dir);
}

// A row pasted into the middle of another row's quoted text parses without an error and only shows
// up as a missing text in the interface.
TEST(I18nTable, NoRowHidesInsideAnotherRowsText) {
    static const std::regex row(R"(\n[a-z][a-z0-9_]*(\.[a-z0-9_]+)+,)");
    for (const auto& e : i18n::builtin_table().entries)
        for (const auto& text : e.text)
            EXPECT_FALSE(std::regex_search(text, row)) << e.key;
}

// One key per English text: screens that say the same thing share a key. The exceptions say the
// same English with meanings that other languages must word differently.
TEST(I18nTable, EnglishTextIsNotRepeated) {
    const std::set<std::string> homonyms = {
        "Light",          // a light theme / light screen effects
        "now",            // the timeline's right edge / waited for less than a minute
        "{0} needs you",  // {0} is an agent's name / {0} is a count
    };
    std::map<std::string, std::vector<std::string>> by_text;
    for (const auto& e : i18n::builtin_table().entries)
        by_text[e.text[0]].push_back(e.key);
    for (const auto& [text, keys] : by_text)
        if (keys.size() > 1 && !homonyms.contains(text))
            ADD_FAILURE() << "\"" << text << "\" has " << keys.size() << " keys, starting with " << keys[0];
}
