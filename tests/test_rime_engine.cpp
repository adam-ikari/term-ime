// gtest first: rime_api.h defines macros that break the bundled gtest headers
// when they are parsed afterwards.
#include <gtest/gtest.h>
#include "ime/rime_engine.hpp"

// fuzzy_variant() is the pure id mapping behind the five fuzzy toggles: which
// schema twin a group set means. It needs no session and no data dir.

TEST(RimeImeFuzzyVariantTest, MapsOnlyTheBundledSimplifiedSchema) {
    RimeIme ime;
    ime.set_fuzzy_groups({});  // explicit precise spelling
    EXPECT_EQ(ime.fuzzy_variant("luna_pinyin_simp"), "luna_pinyin_simp");
    EXPECT_EQ(ime.fuzzy_variant("double_pinyin"), "double_pinyin");  // no fuzzy twin

    ime.set_fuzzy_groups({"zh_z", "n_l", "r", "hu_f", "nose"});  // all on: bundled twin
    EXPECT_EQ(ime.fuzzy_variant("luna_pinyin_simp"), "luna_pinyin_simp_fuzzy");

    ime.set_fuzzy_groups({"zh_z", "nose"});  // subset: generated per-combination twin
    EXPECT_EQ(ime.fuzzy_variant("luna_pinyin_simp"), "luna_pinyin_simp_fuzzy_zh_z_nose");

    ime.set_fuzzy_groups({"n_l"});  // the signature follows the canonical group order
    EXPECT_EQ(ime.fuzzy_variant("luna_pinyin_simp"), "luna_pinyin_simp_fuzzy_n_l");
}
