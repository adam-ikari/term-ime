#include "ime/language.hpp"
#include <gtest/gtest.h>
#include <string>
#include <vector>

// LanguageManager had no direct tests: its fallback rules (unknown or disabled
// active id -> first enabled), enabled-only switching, wrap-around and the
// change callback were only exercised indirectly through the settings e2e.
// Those are the rules App relies on to pick a rime schema, so pin them here.

namespace {

LanguageConfig lang(const char* id, bool enabled) {
    LanguageConfig l;
    l.id = id;
    l.name = id;
    l.schema = std::string("schema_") + id;
    l.enabled = enabled;
    return l;
}

}  // namespace

TEST(LanguageManagerTest, LoadPicksTheActiveLanguageById) {
    LanguageManager m;
    m.load({lang("zh-Hans", true), lang("en", true)}, "en");
    EXPECT_EQ(m.current().id, "en");
    EXPECT_EQ(m.current().schema, "schema_en");
}

TEST(LanguageManagerTest, LoadFallsBackToTheFirstEnabled) {
    LanguageManager m;
    // Unknown id.
    m.load({lang("a", false), lang("b", true), lang("c", true)}, "nope");
    EXPECT_EQ(m.current().id, "b");
    // Known but disabled.
    m.load({lang("a", false), lang("b", true), lang("c", true)}, "a");
    EXPECT_EQ(m.current().id, "b");
}

TEST(LanguageManagerTest, EmptyListIsSafe) {
    LanguageManager m;
    EXPECT_EQ(m.current().id, "");
    EXPECT_TRUE(m.all_languages().empty());
    EXPECT_TRUE(m.enabled_languages().empty());
    EXPECT_FALSE(m.has_language("x"));
    m.next_language();  // must not index an empty vector
    m.prev_language();
    EXPECT_EQ(m.current().id, "");
}

TEST(LanguageManagerTest, SwitchRejectsUnknownAndDisabled) {
    LanguageManager m;
    m.load({lang("a", true), lang("b", false)}, "a");
    int calls = 0;
    m.on_language_change([&](const LanguageConfig&) { ++calls; });

    EXPECT_TRUE(m.switch_language("a"));  // already active: success, no callback
    EXPECT_EQ(calls, 0);
    EXPECT_FALSE(m.switch_language("b"));  // disabled
    EXPECT_FALSE(m.switch_language("nope"));
    EXPECT_EQ(m.current().id, "a");
    EXPECT_EQ(calls, 0);
}

TEST(LanguageManagerTest, SwitchFiresTheCallbackOnARealChange) {
    LanguageManager m;
    m.load({lang("a", true), lang("b", true)}, "a");
    std::vector<std::string> seen;
    m.on_language_change([&](const LanguageConfig& l) { seen.push_back(l.id); });

    EXPECT_TRUE(m.switch_language("b"));
    EXPECT_EQ(m.current().id, "b");
    ASSERT_EQ(seen.size(), 1u);
    EXPECT_EQ(seen[0], "b");
}

TEST(LanguageManagerTest, NextAndPrevSkipDisabledAndWrap) {
    LanguageManager m;
    m.load({lang("a", true), lang("b", false), lang("c", true)}, "a");
    std::vector<std::string> seen;
    m.on_language_change([&](const LanguageConfig& l) { seen.push_back(l.id); });

    m.next_language();
    EXPECT_EQ(m.current().id, "c");
    m.next_language();
    EXPECT_EQ(m.current().id, "a");  // wraps
    m.prev_language();
    EXPECT_EQ(m.current().id, "c");  // wraps backwards
    m.prev_language();
    EXPECT_EQ(m.current().id, "a");
    EXPECT_EQ(seen, (std::vector<std::string>{"c", "a", "c", "a"}));
}

TEST(LanguageManagerTest, SingleEnabledLanguageIsAStableNoOp) {
    LanguageManager m;
    m.load({lang("a", true), lang("b", false)}, "a");
    int calls = 0;
    m.on_language_change([&](const LanguageConfig&) { ++calls; });

    m.next_language();
    m.prev_language();
    EXPECT_EQ(m.current().id, "a");
    EXPECT_EQ(calls, 0);
}

TEST(LanguageManagerTest, EnabledLanguagesFiltersAndHasLanguageSeesAll) {
    LanguageManager m;
    m.load({lang("a", true), lang("b", false), lang("c", true)}, "a");
    const auto enabled = m.enabled_languages();
    ASSERT_EQ(enabled.size(), 2u);
    EXPECT_EQ(enabled[0].id, "a");
    EXPECT_EQ(enabled[1].id, "c");
    EXPECT_TRUE(m.has_language("b"));  // disabled still exists
    EXPECT_EQ(m.all_languages().size(), 3u);
}
