#include "core/key_classification.hpp"
#include <gtest/gtest.h>
#include <initializer_list>
#include <string>

// Key routing is where the historical swallowed-key bugs lived: a byte
// misclassified as punctuation gets eaten by the IME, and a paging key
// misclassified either pages when the child wanted it or vanishes into the
// shell. Both predicates were file-static inside App, reachable only through
// the e2e suites; these tables pin the boundaries directly.

using namespace key_classification;

namespace {
std::vector<uint8_t> seq(std::initializer_list<int> bytes) {
    return std::vector<uint8_t>(bytes.begin(), bytes.end());
}
}  // namespace

TEST(KeyClassificationTest, PunctuationFilterCoversAsciiPunctOnly) {
    for (char ch : std::string("azAZ09 "))
        EXPECT_FALSE(is_punct_key(ch)) << "unexpected punct: " << ch;
    for (char ch : std::string(",.<>/?:;'\"\\|`~!@#$%^&*()-_+=[]{}"))
        EXPECT_TRUE(is_punct_key(ch)) << "missing punct: " << ch;
    EXPECT_FALSE(is_punct_key(static_cast<char>(0xE4))) << "a UTF-8 lead byte is not ASCII punctuation";
    EXPECT_FALSE(is_punct_key('\t'));
}

TEST(KeyClassificationTest, ArrowKeysPageInBothCursorModes) {
    EXPECT_EQ(sequence_paging_direction(seq({0x1b, '[', 'A'})), -1);  // up
    EXPECT_EQ(sequence_paging_direction(seq({0x1b, '[', 'B'})), 1);   // down
    EXPECT_EQ(sequence_paging_direction(seq({0x1b, '[', 'C'})), 1);   // right
    EXPECT_EQ(sequence_paging_direction(seq({0x1b, '[', 'D'})), -1);  // left
    EXPECT_EQ(sequence_paging_direction(seq({0x1b, 'O', 'A'})), -1);  // application mode
    EXPECT_EQ(sequence_paging_direction(seq({0x1b, 'O', 'B'})), 1);
}

TEST(KeyClassificationTest, PageUpDownPageButOtherTildeKeysDoNot) {
    EXPECT_EQ(sequence_paging_direction(seq({0x1b, '[', '5', '~'})), -1);  // PageUp
    EXPECT_EQ(sequence_paging_direction(seq({0x1b, '[', '6', '~'})), 1);   // PageDown
    EXPECT_EQ(sequence_paging_direction(seq({0x1b, '[', '3', '~'})), 0);   // Delete
    EXPECT_EQ(sequence_paging_direction(seq({0x1b, '[', '1', '~'})), 0);   // Home
}

TEST(KeyClassificationTest, ModifiedAndMalformedSequencesAreNotPaging) {
    EXPECT_EQ(sequence_paging_direction(seq({0x1b, '[', '1', ';', '5', 'A'})), 0);  // Ctrl-Up
    EXPECT_EQ(sequence_paging_direction(seq({0x1b, '[', 'Z'})), 0);                 // backtab
    EXPECT_EQ(sequence_paging_direction(seq({'A'})), 0);
    EXPECT_EQ(sequence_paging_direction(seq({0x1b})), 0);
    EXPECT_EQ(sequence_paging_direction(seq({})), 0);
}
