#include "terminal/child_output_filter.hpp"
#include <gtest/gtest.h>

// The rules that decide whether a child's CSI may reach the outer terminal.
// They used to live as lambdas inside Renderer::forward_output, where only the
// PTY e2e could touch them; the boundary cases below (mode lists, defaults,
// same params with a different final) are the ones a hand edit gets wrong.

using namespace terminal;

TEST(ChildOutputFilterTest, PrivateModeListsMatchWholeFields) {
    EXPECT_TRUE(HasPrivateMode("?1049", "1049"));
    EXPECT_TRUE(HasPrivateMode("?25;1049", "1049"));
    EXPECT_TRUE(HasPrivateMode("?1049;25", "1049"));
    EXPECT_FALSE(HasPrivateMode("?10490", "1049"));  // a different mode, not a prefix
    EXPECT_FALSE(HasPrivateMode("?104", "1049"));
    EXPECT_FALSE(HasPrivateMode("1049", "1049"));  // not a private list
    EXPECT_FALSE(HasPrivateMode("", "1049"));
}

TEST(ChildOutputFilterTest, FirstParamUsesTheCsiDefault) {
    EXPECT_EQ(FirstParam(""), 1);
    EXPECT_EQ(FirstParam(";5"), 1);
    EXPECT_EQ(FirstParam("12;5"), 12);
    EXPECT_EQ(FirstParam("?25"), 1);  // the private marker is not a number
    EXPECT_EQ(FirstParam("0"), 0);
}

TEST(ChildOutputFilterTest, DropsOnlyTheOuterTerminalState) {
    EXPECT_TRUE(ChildCsiMustBeDropped("?1049", 'h'));
    EXPECT_TRUE(ChildCsiMustBeDropped("?1049", 'l'));
    EXPECT_TRUE(ChildCsiMustBeDropped("?47", 'h'));
    EXPECT_TRUE(ChildCsiMustBeDropped("?1047", 'l'));
    EXPECT_TRUE(ChildCsiMustBeDropped("?1048", 'h'));
    EXPECT_TRUE(ChildCsiMustBeDropped("?6", 'h'));
    EXPECT_TRUE(ChildCsiMustBeDropped("?69", 'l'));
    EXPECT_TRUE(ChildCsiMustBeDropped("", 'r'));
    EXPECT_TRUE(ChildCsiMustBeDropped("1;24", 'r'));
    EXPECT_TRUE(ChildCsiMustBeDropped("!", 'p'));

    EXPECT_FALSE(ChildCsiMustBeDropped("?25", 'h'));   // cursor visibility is the child's
    EXPECT_FALSE(ChildCsiMustBeDropped("?1049", 'm'));  // same params, not a mode set
    EXPECT_FALSE(ChildCsiMustBeDropped("?10490", 'l'));
    EXPECT_FALSE(ChildCsiMustBeDropped("31", 'm'));
    EXPECT_FALSE(ChildCsiMustBeDropped("", 'H'));
    EXPECT_FALSE(ChildCsiMustBeDropped("2", 'J'));
    EXPECT_FALSE(ChildCsiMustBeDropped("", 'p'));  // plain CSI p is not soft reset
}

TEST(ChildOutputFilterTest, AltBufferSwitchIsOnlyTheThreeModes) {
    EXPECT_TRUE(IsAltBufferSwitch("?1049"));
    EXPECT_TRUE(IsAltBufferSwitch("?47"));
    EXPECT_TRUE(IsAltBufferSwitch("?1047"));
    EXPECT_FALSE(IsAltBufferSwitch("?1048"));
    EXPECT_FALSE(IsAltBufferSwitch("?6"));
}
