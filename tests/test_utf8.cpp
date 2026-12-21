#include <gtest/gtest.h>
#include "util/utf8.hpp"
#include "terminal/parser.hpp"
#include "terminal/screen.hpp"
#include "terminal/string_body.hpp"

namespace {

// Read one row of the grid as a UTF-8 string.
std::string row_text(const Screen& screen, int row) {
    std::string out;
    for (int c = 0; c < screen.cols(); ++c) {
        out += utf8::encode(screen.get(row, c).ch);
    }
    return out;
}

void feed(Parser& parser, const std::string& bytes) {
    parser.feed(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size());
}

}  // namespace

class Utf8Test : public ::testing::Test {
   protected:
    void SetUp() override {}
};

TEST_F(Utf8Test, EncodeAscii) {
    EXPECT_EQ(utf8::encode(U'A'), "A");
    EXPECT_EQ(utf8::encode(U'Z'), "Z");
    EXPECT_EQ(utf8::encode(U'0'), "0");
}

TEST_F(Utf8Test, EncodeChinese) {
    // "中" in UTF-8 is E4 B8 AD
    std::string result = utf8::encode(U'中');
    EXPECT_EQ(result.size(), 3);
    EXPECT_EQ((unsigned char)result[0], 0xE4);
    EXPECT_EQ((unsigned char)result[1], 0xB8);
    EXPECT_EQ((unsigned char)result[2], 0xAD);
}

TEST_F(Utf8Test, EncodeEmoji) {
    // 😀 U+1F600 in UTF-8 is F0 9F 98 80
    std::string result = utf8::encode(U'😀');
    EXPECT_EQ(result.size(), 4);
}

TEST_F(Utf8Test, DecodeAscii) {
    const uint8_t data[] = {'A', 'B', 'C'};
    size_t pos = 0;
    EXPECT_EQ(utf8::decode(data, 3, pos), U'A');
    EXPECT_EQ(pos, 1);
    EXPECT_EQ(utf8::decode(data, 3, pos), U'B');
    EXPECT_EQ(pos, 2);
}

TEST_F(Utf8Test, DecodeChinese) {
    // "中" in UTF-8
    const uint8_t data[] = {0xE4, 0xB8, 0xAD};
    size_t pos = 0;
    EXPECT_EQ(utf8::decode(data, 3, pos), U'中');
    EXPECT_EQ(pos, 3);
}

TEST_F(Utf8Test, RoundTrip) {
    char32_t chars[] = {U'A', U'中', U'日', U'😀', U'€'};
    for (char32_t ch : chars) {
        std::string encoded = utf8::encode(ch);
        const uint8_t* data = reinterpret_cast<const uint8_t*>(encoded.data());
        size_t pos = 0;
        char32_t decoded = utf8::decode(data, encoded.size(), pos);
        EXPECT_EQ(decoded, ch) << "Round trip failed for character";
    }
}

// ---- Parser: UTF-8 split across feed() boundaries ----
TEST_F(Utf8Test, ParserJoinsSequenceSplitAcrossFeeds) {
    Screen screen(3, 10);
    Parser parser(screen);
    const std::string chinese = utf8::encode(U'中');  // E4 B8 AD
    ASSERT_EQ(chinese.size(), 3u);

    for (char byte : chinese) {
        parser.feed(reinterpret_cast<const uint8_t*>(&byte), 1);
    }

    EXPECT_EQ(screen.get(0, 0).ch, U'中') << "row: " << row_text(screen, 0);
    // Double-width advance: the cursor skips the second column of the glyph.
    EXPECT_EQ(screen.cursor_col(), 2);
}

TEST_F(Utf8Test, ParserSplitsFourByteEmoji) {
    Screen screen(2, 10);
    Parser parser(screen);
    const std::string emoji = utf8::encode(U'😀');  // F0 9F 98 80
    ASSERT_EQ(emoji.size(), 4u);

    parser.feed(reinterpret_cast<const uint8_t*>(emoji.data()), 2);  // F0 9F
    EXPECT_EQ(screen.get(0, 0).ch, U' ') << "half a sequence must not be written";
    parser.feed(reinterpret_cast<const uint8_t*>(emoji.data()) + 2, 2);

    EXPECT_EQ(screen.get(0, 0).ch, U'😀');
}

TEST_F(Utf8Test, ParserReplacesSequenceTruncatedForever) {
    Screen screen(2, 10);
    Parser parser(screen);
    const std::string chinese = utf8::encode(U'中');
    parser.feed(reinterpret_cast<const uint8_t*>(chinese.data()), 2);  // E4 B8
    feed(parser, "A");                                                 // E4 B8 41 is invalid

    EXPECT_EQ(screen.get(0, 0).ch, U'\uFFFD');
    EXPECT_EQ(screen.get(0, 1).ch, U'A');
}

TEST_F(Utf8Test, ParserReplacesStrayContinuationByte) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, std::string("\x80", 1) + "B");

    EXPECT_EQ(screen.get(0, 0).ch, U'\uFFFD');
    EXPECT_EQ(screen.get(0, 1).ch, U'B');
}

// ---- Parser: control sequences must never reach the grid ----
TEST_F(Utf8Test, ParserSwallowsPrivateCsi) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, "\x1b[?25l");
    feed(parser, "A");

    EXPECT_EQ(row_text(screen, 0), "A         ");
    EXPECT_EQ(screen.cursor_col(), 1);
}

TEST_F(Utf8Test, ParserSwallowsPrivateCsiWithParameters) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, "\x1b[>0;276;0c");
    feed(parser, "A");

    EXPECT_EQ(row_text(screen, 0), "A         ");
}

TEST_F(Utf8Test, ParserSwallowsOscWithBelAndSt) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, "\x1b]0;title\x07");
    feed(parser, "A");
    feed(parser, "\x1b]2;other\x1b\\");
    feed(parser, "B");

    EXPECT_EQ(row_text(screen, 0), "AB        ");
}

TEST_F(Utf8Test, ParserSwallowsOscWithUtf8Body) {
    Screen screen(2, 20);
    Parser parser(screen);
    // A CJK window title is the common case: the body is bytes >= 0x80 and must
    // not be decoded as text while the machine is inside the control string.
    feed(parser, "\x1b]0;标题测试\x07");
    feed(parser, "A");

    EXPECT_EQ(row_text(screen, 0), "A                   ");
}

TEST_F(Utf8Test, ParserAbortsCsiAtHighByte) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, "\x1b[3\xC3\xA9m");  // the high byte abandons the CSI
    feed(parser, "ABCDEF");

    // 'é' never reaches the grid and 'm' is not an SGR final byte, so the pen
    // stays at the default rather than turning the letters green.
    EXPECT_EQ(row_text(screen, 0), "\xEF\xBF\xBDmABCDEF  ");
    EXPECT_EQ(screen.get(0, 3).fg, 7);
}

// Character-set designation escapes are ESC + intermediate + final, and their
// finals are printable ('B' = US ASCII, '0' = DEC line graphics). htop and vim
// emit "\x1b(B" on nearly every repaint: if the final byte is treated as text
// the shadow model accumulates stray glyphs and redraw_shell() paints them back.
// NOTE: every ESC below is written as "\x1b" "x" -- a bare "\x1b7" is one greedy
// hex escape (0x1B7), not ESC followed by '7'.
TEST_F(Utf8Test, ParserSwallowsCharsetDesignationFinals) {
    Screen screen(2, 20);
    Parser parser(screen);
    feed(parser, "\x1b" "(B\x1b" ")0\x1b" "*A\x1b" "+B");
    feed(parser, "A");
    EXPECT_EQ(row_text(screen, 0), "A                   ");
}

TEST_F(Utf8Test, ParserSwallowsOtherThreeByteEscapes) {
    Screen screen(2, 20);
    Parser parser(screen);
    // DECALN, ISO 2022 shift selection, RFC 1479, and a two-intermediate
    // designation: none of the finals are text.
    feed(parser, "\x1b" "#8\x1b" "%G\x1b" "/B\x1b" "-A\x1b" "(/A");
    feed(parser, "A");
    EXPECT_EQ(row_text(screen, 0), "A                   ");
}

TEST_F(Utf8Test, ParserSavesAndRestoresCursorOnEsc7And8) {
    Screen screen(2, 20);
    Parser parser(screen);
    feed(parser, "abc");                // cursor one past "abc", at column 3
    feed(parser, "\x1b" "7");           // DECSC
    feed(parser, "xyz");                // overwrite the trail
    feed(parser, "\x1b" "8");           // DECRC
    feed(parser, "Q");
    EXPECT_EQ(row_text(screen, 0), "abcQyz              ");
}

TEST_F(Utf8Test, ParserKeepsKnownCsiBehaviour) {
    Screen screen(4, 10);
    Parser parser(screen);
    feed(parser, "abc\x1b[2;3HX");  // cursor position still works
    EXPECT_EQ(row_text(screen, 1), "  X       ");
    feed(parser, "\x1b[2J");  // erase display
    EXPECT_EQ(row_text(screen, 1), "          ");
}

// ---- Parser: auto-wrap at the right margin ----
TEST_F(Utf8Test, ParserWrapsToNextLine) {
    Screen screen(3, 5);
    Parser parser(screen);
    feed(parser, "abcdef");

    EXPECT_EQ(row_text(screen, 0), "abcde");
    EXPECT_EQ(row_text(screen, 1), "f    ");
    EXPECT_EQ(screen.cursor_row(), 1);
    EXPECT_EQ(screen.cursor_col(), 1);
}

TEST_F(Utf8Test, ParserWrapsInsteadOfSplittingWideChar) {
    Screen screen(3, 5);
    Parser parser(screen);
    feed(parser, "abcd");
    feed(parser, utf8::encode(U'中'));

    EXPECT_EQ(screen.get(0, 3).ch, U'd');
    EXPECT_EQ(screen.get(0, 4).ch, U' ') << "no half glyph in the last column";
    EXPECT_EQ(screen.get(1, 0).ch, U'中');
}

// 8-bit C1 CSI (0x9B) is what a UTF-8 terminal sends as "ESC [": a child that
// emits C1 instead of ESC[ (some ncurses terminfo entries use single-byte
// sequences) must still get cursor moves and SGR applied, not printed as U+FFFD
// garbage. Same for C1 DSR etc. through the shared CSI path.
TEST_F(Utf8Test, ParserAcceptsC1Csi) {
    Screen screen(4, 10);
    Parser parser(screen);
    feed(parser, "abc");
    feed(parser, "\x9b" "2;3H");  // C1 CSI 2;3H = cursor to row 2, col 3
    feed(parser, "X");
    EXPECT_EQ(row_text(screen, 1), "  X       ");
    feed(parser, "\x9b" "31m");  // C1 CSI 31m = red fg
    feed(parser, "R");
    EXPECT_EQ(screen.get(1, 3).ch, U'R');
    EXPECT_EQ(screen.get(1, 3).fg, 1);
}

// ECMA-48 C1 controls arrive in UTF-8 terminals as two-byte sequences: the C1
// code point encoded as UTF-8 (e.g. DCS 0x90 is C2 90). Only CSI was recognised,
// so every other C1 string introducer was decoded as ordinary text and its
// whole body -- including payloads meant to be swallowed -- was written to the
// grid. A CJK title inside a C1 DCS/OSC must never reach the screen.
TEST_F(Utf8Test, ParserSwallowsC1StringControls) {
    Screen screen(2, 20);
    Parser parser(screen);
    feed(parser, "A");
    feed(parser, "\xC2\x90");  // C1 DCS
    feed(parser, "中");        // body: a CJK title, as real children send
    feed(parser, "\x1b\\");   // ESC backslash is ST, terminates
    feed(parser, "B");
    EXPECT_EQ(row_text(screen, 0).substr(0, 2), "AB") << "DCS body leaked to the grid";

    feed(parser, "\xC2\x9D");  // C1 OSC
    feed(parser, "title");
    feed(parser, "\x07");     // BEL terminates
    feed(parser, "C");
    EXPECT_EQ(row_text(screen, 0).substr(0, 3), "ABC") << "OSC body leaked to the grid";
}

// A UTF-8 continuation byte can be 0x9C, which is also the 8-bit ST: 东 is
// E4 B8 9C. A byte-wise string body ends the OSC in the middle of the title and
// the rest (八区) is written to the grid as text. Real terminals decode UTF-8
// inside the string body (tmux verified), so a continuation byte stays body;
// only a standalone 0x9C -- or C2 9C, the UTF-8 encoding of U+009C -- is ST.
TEST_F(Utf8Test, ParserOscBodyDoesNotEndOnUtf8ContinuationByte) {
    Screen screen(2, 20);
    Parser parser(screen);
    feed(parser, "\x1b]0;东八区\x07");  // OSC title, BEL-terminated
    feed(parser, "X");
    EXPECT_EQ(row_text(screen, 0).substr(0, 1), "X") << "title tail leaked to the grid";
}

// BEL ends OSC only. In DCS/SOS/PM/APC it is payload; a parser that ends the
// string there writes the rest of the payload onto the grid (tmux swallows it
// until ST, verified).
TEST_F(Utf8Test, ParserBelDoesNotEndDcs) {
    Screen screen(2, 20);
    Parser parser(screen);
    feed(parser, "\x1bPpayload\x07still-in-dcs\x1b\\");
    feed(parser, "Z");
    EXPECT_EQ(row_text(screen, 0).substr(0, 1), "Z") << "DCS tail after BEL leaked to the grid";
}

// ESC inside a string is not body: a real terminal ends the string and starts
// a new escape sequence (tmux executes ESC [ ? 1049 h after an unterminated
// OSC, verified). The shadow model must agree, or it silently swallows a
// sequence the outer terminal is executing.
TEST_F(Utf8Test, ParserEscInsideStringStartsANewSequence) {
    Screen screen(2, 20);
    Parser parser(screen);
    feed(parser, "main");
    feed(parser, "\x1b]0;unterminated\x1b[?1049h");  // no ST: ESC starts a new sequence
    EXPECT_EQ(row_text(screen, 0), std::string(20, ' '))
        << "the ?1049h after ESC was swallowed as OSC body";
    feed(parser, "\x1b[?1049l");
    EXPECT_EQ(row_text(screen, 0).substr(0, 4), "main");
}

TEST_F(Utf8Test, ParserUtf8EncodedStTerminatesString) {
    Screen screen(2, 20);
    Parser parser(screen);
    feed(parser, "\x1b]0;title\xC2\x9C");  // UTF-8 ST, as a UTF-8 child sends it
    feed(parser, "Y");
    EXPECT_EQ(row_text(screen, 0).substr(0, 1), "Y") << "C2 9C was not ST";
}

// ---- StringBody: the scanner shared by Parser and the output filter ----

TEST_F(Utf8Test, StringBodyKeepsUtf8ContinuationBytes) {
    terminal::StringBody body;
    body.begin(true);  // OSC
    for (uint8_t b : {0xE4, 0xB8, 0x9C})  // 东: the last byte is also 8-bit ST
        EXPECT_EQ(body.feed(b), terminal::StringBody::Event::Body) << "byte " << std::hex << int(b);
    EXPECT_EQ(body.feed(0x07), terminal::StringBody::Event::Terminated);
}

TEST_F(Utf8Test, StringBodyRecognizesBothStForms) {
    terminal::StringBody body;
    body.begin(true);
    EXPECT_EQ(body.feed(0x9C), terminal::StringBody::Event::Terminated);
    body.begin(true);
    EXPECT_EQ(body.feed(0xC2), terminal::StringBody::Event::Body);
    EXPECT_EQ(body.feed(0x9C), terminal::StringBody::Event::Terminated);  // UTF-8 ST
}

TEST_F(Utf8Test, StringBodyBelOnlyEndsOsc) {
    terminal::StringBody body;
    body.begin(false);  // DCS
    EXPECT_EQ(body.feed(0x07), terminal::StringBody::Event::Body);
    body.begin(true);  // OSC
    EXPECT_EQ(body.feed(0x07), terminal::StringBody::Event::Terminated);
}

TEST_F(Utf8Test, StringBodyKeepsFourByteSequences) {
    terminal::StringBody body;
    body.begin(true);  // OSC
    for (uint8_t b : {0xF0, 0x9F, 0x98, 0x80})  // 😀
        EXPECT_EQ(body.feed(b), terminal::StringBody::Event::Body) << "byte " << std::hex << int(b);
    EXPECT_EQ(body.feed(0x07), terminal::StringBody::Event::Terminated);
}

TEST_F(Utf8Test, StringBodyReportsEscAndResyncsOnBadContinuation) {
    terminal::StringBody body;
    body.begin(true);
    EXPECT_EQ(body.feed(0x1B), terminal::StringBody::Event::Escape);
    body.begin(true);
    EXPECT_EQ(body.feed(0xE4), terminal::StringBody::Event::Body);
    EXPECT_EQ(body.feed(0x07), terminal::StringBody::Event::Terminated)
        << "a bad continuation resyncs on BEL instead of swallowing it";
}

TEST_F(Utf8Test, ParserWrapAtBottomScrolls) {
    Screen screen(2, 3);
    Parser parser(screen);
    feed(parser, "abcdefg");

    EXPECT_EQ(row_text(screen, 0), "def");
    EXPECT_EQ(row_text(screen, 1), "g  ");
}

// ---- Parser: alternate screen ----
TEST_F(Utf8Test, ParserAlternateScreenRestoresPrimary) {
    Screen screen(3, 10);
    Parser parser(screen);
    feed(parser, "primary");
    feed(parser, "\x1b[?1049h");  // enter alt: primary saved, alt cleared
    EXPECT_EQ(row_text(screen, 0), "          ");
    feed(parser, "ALT");
    feed(parser, "\x1b[?1049l");  // leave alt: primary restored
    EXPECT_EQ(row_text(screen, 0), "primary   ");
}

TEST_F(Utf8Test, AlternateScreenSurvivesResize) {
    Screen screen(3, 10);
    Parser parser(screen);
    feed(parser, "abc");
    feed(parser, "\x1b[?1049h");
    screen.resize(2, 4);  // geometry changes while the alt screen is up
    feed(parser, "xyz");
    feed(parser, "\x1b[?1049l");
    EXPECT_EQ(row_text(screen, 0), "abc ");
}

TEST_F(Utf8Test, PrivateMode1048SavesCursorOnly) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, "abc");
    feed(parser, "\x1b[?1048h");  // save cursor at column 3
    feed(parser, "\x1b[1;1H");    // home
    feed(parser, "\x1b[?1048l");  // restore column 3
    feed(parser, "X");
    EXPECT_EQ(row_text(screen, 0), "abcX      ");
}

// ---- Screen: resize keeps content ----
TEST_F(Utf8Test, ScreenResizePreservesOverlap) {
    Screen screen(3, 5);
    screen.put(U'X', 0, 0);
    screen.put(U'Y', 2, 4);
    screen.move_cursor(2, 4);

    screen.resize(5, 8);
    EXPECT_EQ(screen.get(0, 0).ch, U'X');
    EXPECT_EQ(screen.get(2, 4).ch, U'Y');
    EXPECT_EQ(screen.get(4, 7).ch, U' ');
    EXPECT_EQ(screen.cursor_row(), 2);
    EXPECT_EQ(screen.cursor_col(), 4);

    screen.resize(2, 3);  // shrink: overlap kept, cursor clamped
    EXPECT_EQ(screen.get(0, 0).ch, U'X');
    EXPECT_EQ(screen.cursor_row(), 1);
    EXPECT_EQ(screen.cursor_col(), 2);
}

// ---- Screen: wide-pair boundaries at the right margin ----
// A wide glyph written into the only column has no right half, so it is a left
// half whose pair does not exist. Erasing it must not expand the range past the
// margin (regression: ASan heap-buffer-overflow in erase_line).
TEST_F(Utf8Test, ScreenEraseWideLeftAtLastColumnStaysInBounds) {
    Screen screen(2, 1);

    screen.put(U'中', 0, 0);
    screen.erase_line(2, Pen{});
    EXPECT_EQ(screen.get(0, 0).ch, U' ');

    screen.put(U'中', 0, 0);
    screen.erase_cells(0, 0, 1, Pen{});
    EXPECT_EQ(screen.get(0, 0).ch, U' ');

    screen.put(U'中', 0, 0);
    screen.erase_display(2, Pen{});
    EXPECT_EQ(screen.get(0, 0).ch, U' ');
}

// Writing a wide glyph over the left half of another pair retires the orphaned
// right half one column further right; that column may not exist.
TEST_F(Utf8Test, ScreenPutWideOverWideAtRightEdgeStaysInBounds) {
    Screen screen(1, 2);
    screen.put(U'中', 0, 1);  // left half in the last column, no right half
    screen.put(U'字', 0, 0);  // would clear the orphan at column 2
    EXPECT_EQ(screen.get(0, 0).ch, U'字');
}

// ---- Parser: SGR pen (16 colors) ----
TEST_F(Utf8Test, SgrForegroundAndReset) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, "\x1b[31mX");
    EXPECT_EQ(screen.get(0, 0).ch, U'X');
    EXPECT_EQ(screen.get(0, 0).fg, 1);
    EXPECT_EQ(screen.get(0, 0).bright, false);

    feed(parser, "\x1b[0mY");
    EXPECT_EQ(screen.get(0, 1).ch, U'Y');
    EXPECT_EQ(screen.get(0, 1).fg, 7);  // default pen after reset
}

TEST_F(Utf8Test, SgrBoldAndBackground) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, "\x1b[1mA");
    EXPECT_EQ(screen.get(0, 0).ch, U'A');
    EXPECT_EQ(screen.get(0, 0).bright, true);
    EXPECT_EQ(screen.get(0, 0).fg, 7);  // bold lifts, it does not recolor

    feed(parser, "\x1b[22;42mB");
    EXPECT_EQ(screen.get(0, 1).ch, U'B');
    EXPECT_EQ(screen.get(0, 1).bright, false);
    EXPECT_EQ(screen.get(0, 1).bg, 2);
}

TEST_F(Utf8Test, SgrBrightPaletteAndReverse) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, "\x1b[90mX");  // bright black fg
    EXPECT_EQ(screen.get(0, 0).fg, 0);
    EXPECT_EQ(screen.get(0, 0).bright, true);

    feed(parser, "\x1b[0m\x1b[7mR");  // reverse video
    EXPECT_EQ(screen.get(0, 1).ch, U'R');
    EXPECT_EQ(screen.get(0, 1).reverse, true);

    feed(parser, "\x1b[27m\x1b[104mS");  // bright blue bg
    EXPECT_EQ(screen.get(0, 2).reverse, false);
    EXPECT_EQ(screen.get(0, 2).bg, 4);
    EXPECT_EQ(screen.get(0, 2).bg_bright, true);

    feed(parser, "\x1b[49mT");  // bg back to default
    EXPECT_EQ(screen.get(0, 3).bg, 0);
    EXPECT_EQ(screen.get(0, 3).bg_bright, false);
}

TEST_F(Utf8Test, Ed3LeavesTheVisibleScreenAlone) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, "abc\x1b[3J");  // erase scrollback, not the screen
    EXPECT_EQ(row_text(screen, 0), "abc       ");
}

TEST_F(Utf8Test, SgrItalicAndUnderline) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, "\x1b[3;4mX");
    EXPECT_TRUE(screen.get(0, 0).italic);
    EXPECT_TRUE(screen.get(0, 0).underline);

    feed(parser, "\x1b[23;24mY");
    EXPECT_FALSE(screen.get(0, 1).italic);
    EXPECT_FALSE(screen.get(0, 1).underline);
}

TEST_F(Utf8Test, EraseKeepsItalicAndUnderlinePen) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, "\x1b[3;4m\x1b[K");  // erase the line with the attribute pen
    EXPECT_TRUE(screen.get(0, 0).italic);
    EXPECT_TRUE(screen.get(0, 0).underline);
}

TEST_F(Utf8Test, SgrMultipleParametersCombine) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, "\x1b[31;42;1mX");  // red fg, green bg, bright
    EXPECT_EQ(screen.get(0, 0).fg, 1);
    EXPECT_EQ(screen.get(0, 0).bg, 2);
    EXPECT_EQ(screen.get(0, 0).bright, true);
}

TEST_F(Utf8Test, SgrEmptyFormAndTruecolorAreIgnored) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, "\x1b[31mA");
    feed(parser, "\x1b[mB");  // empty SGR means reset
    EXPECT_EQ(screen.get(0, 0).fg, 1);
    EXPECT_EQ(screen.get(0, 1).fg, 7);

    // 38;5;196 must not leak its sub-arguments into the 16-color pen.
    feed(parser, "\x1b[38;5;196;48;2;1;2;3mC");
    EXPECT_EQ(screen.get(0, 2).ch, U'C');
    EXPECT_EQ(screen.get(0, 2).fg, 7);
    EXPECT_EQ(screen.get(0, 2).bg, 0);
    EXPECT_EQ(screen.get(0, 2).bg_bright, false);
}

// ---- Parser: SGR extended colors (256-color / 24bit truecolor) ----
TEST_F(Utf8Test, Sgr256ColorForeground) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, "\x1b[38;5;196mA");
    EXPECT_EQ(screen.get(0, 0).ch, U'A');
    EXPECT_EQ(screen.get(0, 0).fg_extended, true);
    EXPECT_EQ(screen.get(0, 0).fg_truecolor, false);
    EXPECT_EQ(screen.get(0, 0).fg_index, 196);
    // Extended colors leave the 16-color fields untouched.
    EXPECT_EQ(screen.get(0, 0).fg, 7);
    EXPECT_EQ(screen.get(0, 0).bright, false);
}

TEST_F(Utf8Test, SgrTruecolorForeground) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, "\x1b[38;2;10;20;30mB");
    EXPECT_EQ(screen.get(0, 0).ch, U'B');
    EXPECT_EQ(screen.get(0, 0).fg_extended, true);
    EXPECT_EQ(screen.get(0, 0).fg_truecolor, true);
    EXPECT_EQ(screen.get(0, 0).fg_rgb.r, 10);
    EXPECT_EQ(screen.get(0, 0).fg_rgb.g, 20);
    EXPECT_EQ(screen.get(0, 0).fg_rgb.b, 30);
}

TEST_F(Utf8Test, Sgr256ColorBackground) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, "\x1b[48;5;236mC");
    EXPECT_EQ(screen.get(0, 0).ch, U'C');
    EXPECT_EQ(screen.get(0, 0).bg_extended, true);
    EXPECT_EQ(screen.get(0, 0).bg_truecolor, false);
    EXPECT_EQ(screen.get(0, 0).bg_index, 236);
}

TEST_F(Utf8Test, SgrTruecolorBackground) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, "\x1b[48;2;1;2;3mD");
    EXPECT_EQ(screen.get(0, 0).ch, U'D');
    EXPECT_EQ(screen.get(0, 0).bg_extended, true);
    EXPECT_EQ(screen.get(0, 0).bg_truecolor, true);
    EXPECT_EQ(screen.get(0, 0).bg_rgb.r, 1);
    EXPECT_EQ(screen.get(0, 0).bg_rgb.g, 2);
    EXPECT_EQ(screen.get(0, 0).bg_rgb.b, 3);
}

TEST_F(Utf8Test, SgrResetTurnsOffExtendedForeground) {
    Screen screen(2, 10);
    Parser parser(screen);
    // Red bg, then truecolor fg {1,2,3}, then 39: the reset turns the extended
    // foreground back to the default and leaves the background untouched.
    feed(parser, "\x1b[41;38;2;1;2;3;39mE");
    EXPECT_EQ(screen.get(0, 0).ch, U'E');
    EXPECT_EQ(screen.get(0, 0).fg_extended, false);
    EXPECT_EQ(screen.get(0, 0).fg, 7);  // default fg back
    EXPECT_EQ(screen.get(0, 0).bright, false);
    EXPECT_EQ(screen.get(0, 0).bg, 1);  // bg kept across the fg reset
}

TEST_F(Utf8Test, SgrExtendedMissingParamsDefault) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, "\x1b[38;5mF");  // 38;5 without an index: defaults to 0
    EXPECT_EQ(screen.get(0, 0).ch, U'F');
    EXPECT_EQ(screen.get(0, 0).fg_extended, true);
    EXPECT_EQ(screen.get(0, 0).fg_index, 0);

    feed(parser, "\x1b[38;2;1;2mG");  // 38;2 missing blue: defaults to 0
    EXPECT_EQ(screen.get(0, 1).ch, U'G');
    EXPECT_EQ(screen.get(0, 1).fg_truecolor, true);
    EXPECT_EQ(screen.get(0, 1).fg_rgb.r, 1);
    EXPECT_EQ(screen.get(0, 1).fg_rgb.g, 2);
    EXPECT_EQ(screen.get(0, 1).fg_rgb.b, 0);
}

TEST_F(Utf8Test, Sgr16ColorThen256Color) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, "\x1b[32;38;5;21mF");
    EXPECT_EQ(screen.get(0, 0).ch, U'F');
    EXPECT_EQ(screen.get(0, 0).fg_extended, true);
    EXPECT_EQ(screen.get(0, 0).fg_truecolor, false);
    EXPECT_EQ(screen.get(0, 0).fg_index, 21);
    EXPECT_EQ(screen.get(0, 0).fg, 2);  // 16-color field keeps the earlier value

    // A later 16-color code wins back over the extended foreground.
    feed(parser, "\x1b[33mG");
    EXPECT_EQ(screen.get(0, 1).ch, U'G');
    EXPECT_EQ(screen.get(0, 1).fg_extended, false);
    EXPECT_EQ(screen.get(0, 1).fg, 3);
}

TEST_F(Utf8Test, EraseDisplayCarriesExtendedColors) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, "XXXXXXXXXX");
    feed(parser, "\x1b[48;2;1;2;3m");  // truecolor bg
    feed(parser, "\x1b[2;1H");
    feed(parser, "\x1b[1J");
    EXPECT_EQ(screen.get(0, 0).ch, U' ');
    EXPECT_EQ(screen.get(0, 0).bg_extended, true);
    EXPECT_EQ(screen.get(0, 0).bg_truecolor, true);
    EXPECT_EQ(screen.get(0, 0).bg_rgb.r, 1);
    EXPECT_EQ(screen.get(0, 0).bg_rgb.g, 2);
    EXPECT_EQ(screen.get(0, 0).bg_rgb.b, 3);
}

// ---- Parser: ED / EL erase ----
TEST_F(Utf8Test, EraseDisplayKeepsCursorRule) {
    Screen screen(3, 10);
    Parser parser(screen);
    feed(parser, "AAAAAA");
    feed(parser, "\x1b[2;3H");                     // cursor at (1, 2)
    feed(parser, "\x1b[0J");                       // ED 0: cursor to end of screen
    EXPECT_EQ(row_text(screen, 0), "AAAAAA    ");  // above cursor untouched
    EXPECT_EQ(row_text(screen, 1), "          ");
    EXPECT_EQ(row_text(screen, 2), "          ");

    feed(parser, "BBBBBB");  // resumes writing at the erased (1, 2)
    EXPECT_EQ(row_text(screen, 1), "  BBBBBB  ");

    feed(parser, "\x1b[2J");  // ED 2: whole screen
    EXPECT_EQ(row_text(screen, 0), "          ");
    EXPECT_EQ(row_text(screen, 1), "          ");
    EXPECT_EQ(row_text(screen, 2), "          ");
}

TEST_F(Utf8Test, EraseDisplayColoredByPen) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, "XXXXXXXXXX");
    feed(parser, "\x1b[44;1m");  // blue bg, bold
    feed(parser, "\x1b[2;1H");   // cursor at (1, 0)
    feed(parser, "\x1b[1J");     // ED 1: start of screen to cursor
    // Erased cells carry the active pen, not the default one.
    EXPECT_EQ(screen.get(0, 0).ch, U' ');
    EXPECT_EQ(screen.get(0, 0).bg, 4);
    EXPECT_EQ(screen.get(0, 0).bright, true);
    EXPECT_EQ(screen.get(0, 9).ch, U' ');
    EXPECT_EQ(screen.get(0, 9).bg, 4);
    EXPECT_EQ(screen.get(1, 0).ch, U' ');  // cursor cell itself erased
    EXPECT_EQ(screen.get(1, 0).bg, 4);
}

TEST_F(Utf8Test, EraseLineModes) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, "1234567890");
    feed(parser, "\x1b[2;1Habcdefghij");
    feed(parser, "\x1b[1;4H\x1b[0K");  // EL 0: cursor to end of line
    EXPECT_EQ(row_text(screen, 0), "123       ");
    EXPECT_EQ(row_text(screen, 1), "abcdefghij");
    feed(parser, "\x1b[2;4H\x1b[1K");  // EL 1: start of line to cursor
    EXPECT_EQ(row_text(screen, 1), "    efghij");
    feed(parser, "\x1b[2K");  // EL 2: whole line
    EXPECT_EQ(row_text(screen, 1), "          ");
    EXPECT_EQ(row_text(screen, 0), "123       ");  // other line untouched
}

// ---- Parser: parameterized cursor movement ----
TEST_F(Utf8Test, CursorMoveWithCounts) {
    Screen screen(5, 10);
    Parser parser(screen);
    feed(parser, "\x1b[2B");  // down 2
    EXPECT_EQ(screen.cursor_row(), 2);
    EXPECT_EQ(screen.cursor_col(), 0);
    feed(parser, "\x1b[5C");  // right 5
    EXPECT_EQ(screen.cursor_col(), 5);
    feed(parser, "\x1b[2A");  // up 2
    EXPECT_EQ(screen.cursor_row(), 0);
    feed(parser, "\x1b[3D");  // left 3
    EXPECT_EQ(screen.cursor_col(), 2);
}

TEST_F(Utf8Test, CursorMoveClampsAtMargins) {
    Screen screen(3, 5);
    Parser parser(screen);
    feed(parser, "\x1b[50A");  // up far past the top
    EXPECT_EQ(screen.cursor_row(), 0);
    feed(parser, "\x1b[50B");  // down far past the bottom
    EXPECT_EQ(screen.cursor_row(), 2);
    feed(parser, "\x1b[50D");  // left far past the left margin
    EXPECT_EQ(screen.cursor_col(), 0);
    feed(parser, "\x1b[50C");  // right far past the right margin
    EXPECT_EQ(screen.cursor_col(), 4);
}

TEST_F(Utf8Test, ChaAndVpa) {
    Screen screen(5, 10);
    Parser parser(screen);
    feed(parser, "\x1b[7G");  // CHA: column 7 (0-based 6)
    EXPECT_EQ(screen.cursor_col(), 6);
    EXPECT_EQ(screen.cursor_row(), 0);
    feed(parser, "\x1b[3d");  // VPA: row 3 (0-based 2)
    EXPECT_EQ(screen.cursor_row(), 2);
    EXPECT_EQ(screen.cursor_col(), 6);
}

TEST_F(Utf8Test, EchErasesNCellsRightOfCursor) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, "abcdef");
    feed(parser, "\x1b[1;2H");  // cursor at (0, 1)
    feed(parser, "\x1b[2X");    // ECH 2
    EXPECT_EQ(row_text(screen, 0), "a  def    ");
    feed(parser, "\x1b[8X");  // ECH past the right margin: clamps
    EXPECT_EQ(row_text(screen, 0), "a         ");
    EXPECT_EQ(screen.cursor_col(), 1);  // ECH leaves the cursor in place
}

TEST_F(Utf8Test, SaveAndRestoreCursor) {
    Screen screen(5, 10);
    Parser parser(screen);
    feed(parser, "abc\x1b[s");  // save at (0, 3)
    feed(parser, "\x1b[2;3H");  // move away
    EXPECT_EQ(screen.cursor_row(), 1);
    EXPECT_EQ(screen.cursor_col(), 2);
    feed(parser, "\x1b[u");  // restore to (0, 3)
    EXPECT_EQ(screen.cursor_row(), 0);
    EXPECT_EQ(screen.cursor_col(), 3);
}

// ---- Parser: Tab advances to the next 8-column stop ----
TEST_F(Utf8Test, TabAdvancesToTabStop) {
    Screen screen(3, 10);
    Parser parser(screen);
    feed(parser, "a\tb");  // 'a' at col 0, tab to col 8, 'b' at col 8
    EXPECT_EQ(screen.get(0, 0).ch, U'a');
    EXPECT_EQ(screen.get(0, 8).ch, U'b');
    EXPECT_EQ(screen.get(0, 1).ch, U' ');  // skipped columns stay blank
    EXPECT_EQ(screen.cursor_col(), 9);
}

// ---- Screen: wide character right half is marked ----
TEST_F(Utf8Test, WideCharMarksRightHalf) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, utf8::encode(U'中'));
    EXPECT_EQ(screen.get(0, 0).ch, U'中');
    EXPECT_EQ(screen.get(0, 0).wide, true);
    EXPECT_EQ(screen.get(0, 1).ch, 0);  // right half: empty char, wide marker
    EXPECT_EQ(screen.get(0, 1).wide, true);
    EXPECT_EQ(screen.cursor_col(), 2);
}

TEST_F(Utf8Test, WideCharRightHalfClearedByErase) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, utf8::encode(U'中'));
    feed(parser, "\x1b[2K");  // erase line clears both halves
    EXPECT_EQ(screen.get(0, 0).wide, false);
    EXPECT_EQ(screen.get(0, 1).wide, false);
    EXPECT_EQ(screen.get(0, 1).ch, U' ');
}

// Contract shared with the renderer: the left half of a wide glyph carries the
// character (wide=true), the right half is ch==0 && wide=true. redraw_shell()
// skips the right half based on exactly these flags.
TEST_F(Utf8Test, WideCharRowHalvesHaveRightShapes) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, utf8::encode(U'中'));
    feed(parser, "AB");
    feed(parser, utf8::encode(U'文'));
    feed(parser, "cd");  // wraps to row 1
    // Left halves carry the glyph; right halves are empty with wide=true.
    EXPECT_EQ(screen.get(0, 0).ch, U'中');
    EXPECT_EQ(screen.get(0, 0).wide, true);
    EXPECT_EQ(screen.get(0, 1).ch, 0);
    EXPECT_EQ(screen.get(0, 1).wide, true);
    EXPECT_EQ(screen.get(0, 2).ch, U'A');
    EXPECT_EQ(screen.get(0, 2).wide, false);
    EXPECT_EQ(screen.get(0, 4).ch, U'文');
    EXPECT_EQ(screen.get(0, 4).wide, true);
    EXPECT_EQ(screen.get(0, 5).ch, 0);
    EXPECT_EQ(screen.get(0, 5).wide, true);
    EXPECT_EQ(screen.get(0, 6).ch, U'c');
    EXPECT_EQ(screen.get(0, 7).ch, U'd');
    EXPECT_EQ(screen.get(0, 8).ch, U' ');
    EXPECT_EQ(screen.get(0, 8).wide, false);
}

// The invariant redraw_shell() depends on: `wide` may only mean "this glyph owns
// the next column too". It acts on the flag alone (skip the next column), so a
// wide flag left on a cell that no longer owns a neighbour makes it skip a
// column that holds a real, unrelated character -- that character then never
// reaches the screen. These cases overwrite one half of a wide glyph with a
// narrow one, which is ordinary shell output (CUP into the middle of a CJK
// line), not a corner case.
TEST_F(Utf8Test, NarrowOverRightHalfRetiresTheWholeWidePair) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, utf8::encode(U'中'));   // 中 occupies cols 0-1
    feed(parser, "\x1b[1;2H");          // cursor onto the right half
    feed(parser, "x");                   // narrow char lands inside the pair
    // The x must survive and be renderable, and no wide flag may claim it.
    EXPECT_EQ(screen.get(0, 1).ch, U'x');
    EXPECT_EQ(screen.get(0, 1).wide, false);
    EXPECT_EQ(screen.get(0, 0).wide, false) << "left half still claims a neighbour it lost";
    EXPECT_EQ(screen.get(0, 0).ch, U' ') << "orphaned left half left behind";
}

TEST_F(Utf8Test, NarrowOverLeftHalfRetiresTheOrphanedRightHalf) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, utf8::encode(U'中'));
    feed(parser, "\x1b[1;1H");  // cursor onto the left half
    feed(parser, "y");
    EXPECT_EQ(screen.get(0, 0).ch, U'y');
    EXPECT_EQ(screen.get(0, 0).wide, false);
    EXPECT_EQ(screen.get(0, 1).ch, U' ') << "orphan right half renders as a stray space";
    EXPECT_EQ(screen.get(0, 1).wide, false);
}

// Writing a wide glyph whose right half lands on the left half of another pair
// must orphan *that* pair's right half, one column further right. Writing at col
// 1 also lands on 中's right half, so 中 is destroyed whole -- both assertions
// below are the same invariant seen from the two sides.
TEST_F(Utf8Test, WideOverWidePairOrphansNothing) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, utf8::encode(U'中'));   // cols 0-1
    feed(parser, utf8::encode(U'文'));   // cols 2-3
    feed(parser, "\x1b[1;2H");           // onto col 1, so the new pair spans 1-2
    feed(parser, utf8::encode(U'語'));   // claims col 2, eating 文's left half
    EXPECT_EQ(screen.get(0, 1).ch, U'語');
    EXPECT_EQ(screen.get(0, 2).ch, 0);
    EXPECT_EQ(screen.get(0, 2).wide, true);
    // 中 lost the right half it was sitting on: its left half must not survive
    // still flagged wide, or col 1 gets skipped and the 語 is never drawn.
    EXPECT_EQ(screen.get(0, 0).ch, U' ') << "中's left half outlived the right half it claimed";
    EXPECT_EQ(screen.get(0, 0).wide, false);
    // 文's right half (col 3) lost its left half at col 2: it must be blank, or
    // redraw_shell skips col 3 and misrenders everything after it.
    EXPECT_EQ(screen.get(0, 3).ch, U' ') << "orphan right half left behind";
    EXPECT_EQ(screen.get(0, 3).wide, false);
}

// Partial erase must clear the whole glyph or none of it. `ESC[1X` (ECH) from
// the cursor used to blank the right half only, leaving a wide left half whose
// skipped column shifted the rest of the row by one on the real terminal.
TEST_F(Utf8Test, PartialEraseDoesNotSplitWidePair) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, utf8::encode(U'中'));
    feed(parser, "AB");
    feed(parser, "\x1b[1;2H");  // onto the right half of 中
    feed(parser, "\x1b[1X");    // ECH 1: erase from here to here
    EXPECT_EQ(screen.get(0, 0).wide, false) << "erase left the left half still claiming a neighbour";
    EXPECT_EQ(screen.get(0, 0).ch, U' ');
    EXPECT_EQ(screen.get(0, 1).wide, false);
}

// EL 0 erases from the cursor to the end of the line. Cursor on the *right*
// half of a wide glyph covers only that half, so the left half has to be pulled
// in or it survives flagged wide: redraw_shell then emits a glyph the erase was
// supposed to remove, and skips the column that was actually cleared.
// (EL 1 through the left half is the mirror image and must not over-reach.)
TEST_F(Utf8Test, EraseInLineFromRightHalfClearsWholePair) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, "AB");
    feed(parser, utf8::encode(U'中'));  // cols 2-3
    feed(parser, "\x1b[1;4H");         // onto the right half
    feed(parser, "\x1b[0K");           // EL 0: erase to end of line
    EXPECT_EQ(screen.get(0, 2).ch, U' ') << "EL from the right half split the pair";
    EXPECT_EQ(screen.get(0, 2).wide, false);
    EXPECT_EQ(screen.get(0, 3).ch, U' ');
    EXPECT_EQ(screen.get(0, 3).wide, false);
    EXPECT_EQ(screen.get(0, 0).ch, U'A') << "erase reached left of the cursor";
    EXPECT_EQ(screen.get(0, 1).ch, U'B');
}

TEST_F(Utf8Test, EraseInLineThroughLeftHalfReachesItsRightHalf) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, "AB");
    feed(parser, utf8::encode(U'中'));  // cols 2-3
    feed(parser, "\x1b[1;3H");         // onto the left half
    feed(parser, "\x1b[1K");           // EL 1: erase from start of line through cursor
    EXPECT_EQ(screen.get(0, 2).ch, U' ');
    EXPECT_EQ(screen.get(0, 2).wide, false);
    EXPECT_EQ(screen.get(0, 3).ch, U' ') << "left half was erased, right half left dangling";
    EXPECT_EQ(screen.get(0, 3).wide, false);
}

// Narrowing across a wide pair drops its right half; the survivor must not stay
// flagged wide, or it renders as a lone glyph two columns wide.
TEST_F(Utf8Test, NarrowingAcrossWidePairBlanksTheOrphan) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, utf8::encode(U'中'));  // cols 0-1
    feed(parser, "AB");
    screen.resize(2, 1);                // cuts the pair at col 1
    EXPECT_EQ(screen.get(0, 0).wide, false);
    EXPECT_EQ(screen.get(0, 0).ch, U' ');
}

// ---- Scroll region (DECSTBM) ----

TEST_F(Utf8Test, ScrollRegionKeepsRowsOutsideIt) {
    Screen screen(4, 6);
    Parser parser(screen);
    // Rows 0 and 3 hold markers; the region is rows 1..2.
    feed(parser, "\x1b[1;1HTOP");
    feed(parser, "\x1b[4;1HBOT");
    feed(parser, "\x1b[2;3r");  // region = rows 2..3 (1-based)
    EXPECT_EQ(screen.scroll_top(), 1);
    EXPECT_EQ(screen.scroll_bottom(), 2);
    feed(parser, "\x1b[3;1H\x1b[3;1Hx\n\ny\n\nz");  // overfill the region
    EXPECT_EQ(row_text(screen, 0).substr(0, 3), "TOP");
    EXPECT_EQ(row_text(screen, 3).substr(0, 3), "BOT");
}

TEST_F(Utf8Test, LineFeedAtBottomMarginStaysInsideRegion) {
    Screen screen(4, 6);
    Parser parser(screen);
    feed(parser, "\x1b[2;3r");  // region rows 1..2
    feed(parser, "\x1b[3;1H");  // cursor on the region's bottom row
    feed(parser, "\n");
    EXPECT_EQ(screen.cursor_row(), 2);
}

TEST_F(Utf8Test, InsertAndDeleteLinesStayInsideRegion) {
    Screen screen(4, 6);
    Parser parser(screen);
    feed(parser, "\x1b[1;1HAAAA");
    feed(parser, "\x1b[2;1HBBBB");
    feed(parser, "\x1b[3;1HCCCC");
    feed(parser, "\x1b[4;1HDDDD");
    feed(parser, "\x1b[2;3r");   // region rows 1..2
    feed(parser, "\x1b[2;1H");   // inside the region
    feed(parser, "\x1b[L");      // insert one line at row 1
    EXPECT_EQ(row_text(screen, 1).substr(0, 4), "    ");
    EXPECT_EQ(row_text(screen, 2).substr(0, 4), "BBBB");
    EXPECT_EQ(row_text(screen, 3).substr(0, 4), "DDDD");
    feed(parser, "\x1b[M");      // delete it again
    EXPECT_EQ(row_text(screen, 1).substr(0, 4), "BBBB");
    // CCCCC sat on row 2, the region's bottom margin, so it had already been
    // scrolled out by the insert -- a blank is what a real terminal leaves too.
    EXPECT_EQ(row_text(screen, 2).substr(0, 4), "    ");
}

TEST_F(Utf8Test, ResetScrollRegionRestoresFullScreen) {
    Screen screen(4, 6);
    Parser parser(screen);
    feed(parser, "\x1b[2;3r");
    feed(parser, "\x1b[r");  // no parameters: full screen again
    EXPECT_EQ(screen.scroll_top(), 0);
    EXPECT_EQ(screen.scroll_bottom(), 3);
}

TEST_F(Utf8Test, ZeroScrollRegionParametersMeanDefaults) {
    Screen screen(4, 6);
    Parser parser(screen);
    feed(parser, "\x1b[2;3r");
    feed(parser, "\x1b[3;4H");   // cursor row 2, col 3
    feed(parser, "\x1b[0;0r");   // 0 reads as the default, not as row 0
    EXPECT_EQ(screen.scroll_top(), 0);
    EXPECT_EQ(screen.scroll_bottom(), 3);
    EXPECT_EQ(screen.cursor_row(), 0);  // an applied DECSTBM homes
    EXPECT_EQ(screen.cursor_col(), 0);
}

TEST_F(Utf8Test, InvalidScrollRegionLeavesMarginsAndCursorAlone) {
    Screen screen(4, 6);
    Parser parser(screen);
    feed(parser, "\x1b[2;4r");  // region rows 1..3
    feed(parser, "\x1b[3;3H");  // cursor row 2, col 2
    feed(parser, "\x1b[4;2r");  // top >= bottom: a real terminal ignores it whole
    EXPECT_EQ(screen.scroll_top(), 1);
    EXPECT_EQ(screen.scroll_bottom(), 3);
    EXPECT_EQ(screen.cursor_row(), 2);
    EXPECT_EQ(screen.cursor_col(), 2);
}

TEST_F(Utf8Test, ShrinkingClampsScrollRegion) {
    Screen screen(4, 6);
    Parser parser(screen);
    feed(parser, "\x1b[2;4r");  // region rows 1..3
    screen.resize(2, 6);
    EXPECT_LE(screen.scroll_bottom(), 1);
    EXPECT_EQ(screen.scroll_top(), 0);
}

// ---- DSR/CPR replies from the shadow model ----

TEST_F(Utf8Test, CursorPositionReportIsOneBased) {
    Screen screen(4, 10);
    Parser parser(screen);
    feed(parser, "\x1b[3;5H\x1b[6n");
    EXPECT_EQ(parser.take_reply(), "\x1b[3;5R");
    EXPECT_EQ(parser.take_reply(), "");  // consumed once
}

TEST_F(Utf8Test, StatusReportAnswersFive) {
    Screen screen(2, 10);
    Parser parser(screen);
    feed(parser, "\x1b[5n");
    EXPECT_EQ(parser.take_reply(), "\x1b[0n");
}

TEST_F(Utf8Test, CprIsRegionRelativeInOriginMode) {
    Screen screen(6, 10);
    Parser parser(screen);
    feed(parser, "\x1b[2;5r");   // region rows 1..4 (0-based)
    feed(parser, "\x1b[?6h");    // origin mode on: CUP 1;1 -> region top
    feed(parser, "\x1b[2;3H\x1b[6n");
    // Origin mode is region-relative by definition: CUP 2 is the second row
    // of the region, i.e. absolute row 2, reported back as 2;3.
    EXPECT_EQ(parser.take_reply(), "\x1b[2;3R");
    // Turning origin mode off homes the cursor, as on a real terminal, so the
    // next report is 1;1 rather than the old position.
    feed(parser, "\x1b[?6l");
    feed(parser, "\x1b[6n");
    EXPECT_EQ(parser.take_reply(), "\x1b[1;1R");
}

TEST_F(Utf8Test, CprClampsToScrollRegionInOriginMode) {
    Screen screen(6, 10);
    Parser parser(screen);
    // Origin mode first: it resets the region, so the region is set after it.
    feed(parser, "\x1b[?6h");
    feed(parser, "\x1b[2;5r");
    feed(parser, "\x1b[99;1H\x1b[6n");  // beyond the region
    // Clamped to the region's bottom margin (absolute row 4 = region row 4).
    EXPECT_EQ(parser.take_reply(), "\x1b[4;1R");
}

TEST_F(Utf8Test, OriginModeIsNotSetByTheOuterLayout) {
    // term-ime sets DECOM on the outer terminal for a top bar; the shadow
    // model only follows the child's own stream.
    Screen screen(3, 10);
    Parser parser(screen);
    EXPECT_FALSE(parser.origin_mode());
    feed(parser, "\x1b[?6h");
    EXPECT_TRUE(parser.origin_mode());
}

// ---- Origin mode resets a running scroll region ----

TEST_F(Utf8Test, OriginModeResetsRegionToWholeScreen) {
    Screen screen(6, 10);
    Parser parser(screen);
    feed(parser, "\x1b[2;5r");  // region rows 1..4
    feed(parser, "\x1b[?6h");   // DECOM: the region is reset to the full screen
    EXPECT_EQ(screen.scroll_top(), 0);
    EXPECT_EQ(screen.scroll_bottom(), 5);
    // CUP now addresses the whole screen, so row 5 is reachable.
    feed(parser, "\x1b[5;1H");
    EXPECT_EQ(screen.cursor_row(), 4);
}

// ---- Nested alternate screen: the primary must still be restored ----
TEST_F(Utf8Test, NestedAlternateScreenRestoresPrimary) {
    Screen screen(3, 10);
    Parser parser(screen);
    feed(parser, "P");            // primary content
    feed(parser, "\x1b[?1049h");  // enter alt (1049 clears)
    feed(parser, "A");
    feed(parser, "\x1b[?1049h");  // a second enter: one alt buffer, not a stack
    feed(parser, "B");
    feed(parser, "\x1b[?1049l");  // first exit restores the primary (as xterm)
    EXPECT_EQ(screen.get(0, 0).ch, U'P')
        << "nested enter overwrote the saved primary; first exit restored alt leftovers";
    feed(parser, "\x1b[?1049l");  // second exit is a no-op
    EXPECT_EQ(screen.get(0, 0).ch, U'P');
}

// ---- utf8 helpers: ends and invalid input ----

TEST_F(Utf8Test, DecodePastEndReturnsNul) {
    const uint8_t data[] = {'A'};
    size_t pos = 1;
    EXPECT_EQ(utf8::decode(data, 1, pos), U'\0');
    EXPECT_EQ(pos, 1u) << "a refused decode must not consume anything";
}

TEST_F(Utf8Test, EncodeRejectsInvalidScalars) {
    EXPECT_EQ(utf8::encode(0), " ");
    EXPECT_EQ(utf8::encode(char32_t(0x110000)), " ");
}

TEST_F(Utf8Test, StringWidthSkipsInvalidBytes) {
    std::string s = "a";
    s.push_back(static_cast<char>(0xFF));  // invalid lead byte
    s += "中";
    EXPECT_EQ(utf8::string_width(s), 1 + 2);
}
