#include <gtest/gtest.h>

#include "ime/engine.hpp"
#include "ime/rime_engine.hpp"
#include "util/utf8.hpp"

#include <cstdlib>
#include <unistd.h>
#include <filesystem>
#include <string>

// The ImeEngine contract, tested directly rather than through the TUI.
//
// The interface is advertised as embeddable (term-ime-lib), so its guarantees
// are a public promise, not an internal detail — but nothing asserted them
// before. The e2e suites drive the whole app, which means a contract change
// would show up as some unrelated screen assertion failing, or not at all.
//
// These are the invariants a caller is entitled to rely on:
//   - a fresh engine is Inactive and in English mode
//   - input() is refused outside a composition, and refusal is distinguishable
//     from acceptance (the app relies on exactly that distinction)
//   - state() advances Composing -> Selecting once candidates exist
//   - select() commits and reports what it committed
//   - cancel() returns to Inactive and takes the buffer with it
//   - page_up/page_down change the visible page
//   - paging() reports whether page_up/page_down WOULD move the menu, without
//     moving it (the bar draws its paging arrows from that, and probing by
//     paging would move the page under the user)

namespace {

std::u32string utf8_to_utf32(const std::string& s) {
    std::u32string out;
    size_t pos = 0;
    while (pos < s.size())
        out.push_back(utf8::decode(reinterpret_cast<const uint8_t*>(s.data()), s.size(), pos));
    return out;
}

std::string to_utf8(const std::u32string& s) {
    std::string out;
    for (char32_t ch : s)
        out += utf8::encode(ch);
    return out;
}

// Each fixture gets its own HOME so librime deploys into a clean user dir and
// one test's dictionary cannot satisfy another's.
class ImeEngineContract : public ::testing::Test {
   protected:
    void SetUp() override {
        home_ = std::filesystem::temp_directory_path() /
                ("ti-ime-contract-" + std::to_string(::getpid()) + "-" + std::to_string(counter_++));
        std::filesystem::create_directories(home_);
        setenv("HOME", home_.c_str(), 1);
        setenv("XDG_CONFIG_HOME", (home_ / ".config").c_str(), 1);
        setenv("XDG_DATA_HOME", (home_ / ".local" / "share").c_str(), 1);
        engine_ = std::make_unique<RimeIme>();
        // Initialisation deploys the dictionary; a failure here would make every
        // assertion below meaningless, so require it.
        ASSERT_TRUE(engine_->initialize()) << "rime failed to initialize";
    }

    void TearDown() override {
        engine_.reset();
        std::error_code ec;
        std::filesystem::remove_all(home_, ec);
    }

    std::filesystem::path home_;
    std::unique_ptr<RimeIme> engine_;
    static inline int counter_ = 0;
};

TEST_F(ImeEngineContract, FreshEngineIsIdleAndInEnglish) {
    EXPECT_EQ(engine_->state(), ImeState::Inactive);
    EXPECT_EQ(engine_->mode(), ImeMode::English);
    EXPECT_TRUE(engine_->buffer().empty());
    EXPECT_TRUE(engine_->candidates().empty());
}

TEST_F(ImeEngineContract, InputOutsideACompositionIsRefused) {
    // The app's key dispatch branches on this: `input()` returning false is what
    // tells it the byte is not ours and must be forwarded to the shell. If this
    // ever started returning true outside a composition, keys would be silently
    // swallowed instead.
    EXPECT_FALSE(engine_->input('n'));
    EXPECT_EQ(engine_->state(), ImeState::Inactive);
}

TEST_F(ImeEngineContract, CompositionAdvancesToSelectingWithCandidates) {
    // input() is refused in English mode by contract, so opt in first.
    engine_->set_mode(ImeMode::Chinese);
    ASSERT_TRUE(engine_->input('n'));
    ASSERT_TRUE(engine_->input('i'));
    ASSERT_TRUE(engine_->input('h'));
    ASSERT_TRUE(engine_->input('a'));
    ASSERT_TRUE(engine_->input('o'));

    EXPECT_EQ(engine_->state(), ImeState::Selecting) << "buffer: " << engine_->buffer();
    EXPECT_FALSE(engine_->candidates().empty());
    EXPECT_EQ(engine_->buffer(), "ni hao");
}

TEST_F(ImeEngineContract, SelectCommitsAndReportsTheText) {
    engine_->set_mode(ImeMode::Chinese);
    for (char c : std::string("nihao"))
        ASSERT_TRUE(engine_->input(c));
    ASSERT_FALSE(engine_->candidates().empty());

    const std::u32string committed = engine_->select(0);
    EXPECT_FALSE(committed.empty()) << "select(0) committed nothing";

    // select() already drains the commit internally, so the queue must be empty
    // afterwards. This is the anti-double-commit invariant: the app forwards
    // select()'s return value to the shell, and if the commit were still queued
    // here the next key that called take_commit() would put the same text on the
    // wire a second time.
    EXPECT_TRUE(engine_->take_commit().empty())
        << "select() left the commit queued — it would reach the shell twice";
}

TEST_F(ImeEngineContract, CancelClearsBufferAndReturnsToInactive) {
    engine_->set_mode(ImeMode::Chinese);
    for (char c : std::string("nihao"))
        ASSERT_TRUE(engine_->input(c));
    ASSERT_NE(engine_->state(), ImeState::Inactive);

    engine_->cancel();

    EXPECT_EQ(engine_->state(), ImeState::Inactive);
    EXPECT_TRUE(engine_->buffer().empty());
    EXPECT_TRUE(engine_->candidates().empty());
}

TEST_F(ImeEngineContract, ModeToggleIsSymmetric) {
    ASSERT_EQ(engine_->mode(), ImeMode::English);
    engine_->toggle_mode();
    EXPECT_EQ(engine_->mode(), ImeMode::Chinese);
    engine_->toggle_mode();
    EXPECT_EQ(engine_->mode(), ImeMode::English);

    engine_->set_mode(ImeMode::Chinese);
    EXPECT_EQ(engine_->mode(), ImeMode::Chinese);
}

TEST_F(ImeEngineContract, ModeChangeEndsTheComposition) {
    // set_mode() and toggle_mode() are the two public ways to change mode, so a
    // composition must not survive either: in English mode input() is refused
    // by contract, and a live rime composition would keep the app's composing
    // branch swallowing every key (monkey finding F1). toggle_mode() already
    // clears; set_mode() used to only assign the member.
    engine_->set_mode(ImeMode::Chinese);
    for (char c : std::string("nihao"))
        ASSERT_TRUE(engine_->input(c));
    ASSERT_NE(engine_->state(), ImeState::Inactive);

    engine_->set_mode(ImeMode::English);
    EXPECT_EQ(engine_->mode(), ImeMode::English);
    EXPECT_EQ(engine_->state(), ImeState::Inactive) << "the rime composition survived the mode change";
    EXPECT_TRUE(engine_->buffer().empty());
    EXPECT_TRUE(engine_->candidates().empty());
}

TEST_F(ImeEngineContract, PreeditCacheDoesNotLeakAcrossSetMode) {
    // Same lifecycle rule as PreeditCacheDoesNotLeakAcrossCompositions, but
    // the composition ends through set_mode() instead of cancel(): a mode
    // switch is a composition boundary too.
    engine_->set_mode(ImeMode::Chinese);
    for (char c : std::string("nihao"))
        ASSERT_TRUE(engine_->input(c));
    while (engine_->paging().next_page)
        engine_->page_down();
    ASSERT_FALSE(engine_->candidates().empty());
    ASSERT_TRUE(engine_->select_page_head(0).empty()) << "expected a partial candidate";
    (void)engine_->buffer();  // what the caller's render would cache

    engine_->set_mode(ImeMode::English);
    engine_->set_mode(ImeMode::Chinese);

    for (char c : std::string("nihao"))
        ASSERT_TRUE(engine_->input(c));
    EXPECT_EQ(engine_->buffer(), "ni hao") << "a new composition reused the preedit cached for the old one";
}

TEST_F(ImeEngineContract, SelectOutOfRangeCommitsNothing) {
    engine_->set_mode(ImeMode::Chinese);
    for (char c : std::string("nihao"))
        ASSERT_TRUE(engine_->input(c));

    // Documented refusal: librime's select_keys map single digits to at most
    // ten candidates, so index 10+ has no key. Silently selecting candidate 0
    // here would commit the wrong word.
    EXPECT_TRUE(engine_->select(10).empty());
    EXPECT_TRUE(engine_->select(-1).empty());
}

TEST_F(ImeEngineContract, BackspaceRemovesOneSyllableCharacter) {
    engine_->set_mode(ImeMode::Chinese);
    for (char c : std::string("nihao"))
        ASSERT_TRUE(engine_->input(c));
    ASSERT_EQ(engine_->buffer(), "ni hao");

    engine_->backspace();

    // One character, not the whole composition — that is the documented
    // behaviour, and the app relies on it to let the user fix a typo.
    EXPECT_NE(engine_->buffer(), "ni hao");
    EXPECT_FALSE(engine_->buffer().empty()) << "backspace cleared the whole buffer";
}

TEST_F(ImeEngineContract, PagingReportsReachablePagesWithoutMovingTheMenu) {
    // No menu up: nothing to page, both flags false.
    EXPECT_FALSE(engine_->paging().prev_page);
    EXPECT_FALSE(engine_->paging().next_page);

    engine_->set_mode(ImeMode::Chinese);
    for (char c : std::string("nihao"))
        ASSERT_TRUE(engine_->input(c));

    // A word this common has more than one page of candidates behind it, and a
    // fresh composition is on the first one. The bar's arrows are drawn straight
    // from these two flags, so a constant `false` here is not "no hint", it is
    // a user who cannot see that paging is possible.
    EXPECT_FALSE(engine_->paging().prev_page);
    EXPECT_TRUE(engine_->paging().next_page);

    engine_->page_down();

    // Reading the flags must not move the menu itself: the page page_down() put
    // it on is what a second read still sees, and nothing was committed on the
    // way (state() is still Selecting, buffer intact).
    const ImeMenuPaging after_page_down = engine_->paging();
    EXPECT_TRUE(after_page_down.prev_page);
    EXPECT_EQ(engine_->paging().prev_page, after_page_down.prev_page);
    EXPECT_EQ(engine_->state(), ImeState::Selecting);
    EXPECT_FALSE(engine_->buffer().empty());
}

TEST_F(ImeEngineContract, SelectPageHeadTakesTheShownPageInOnePress) {
    // One press on a later page must take the candidate the bar shows.
    // select_page_head() is the path the bar's digits, Space and Enter take.
    //
    // "Taken" is not "composition closed": the shown head can be a PARTIAL
    // candidate (one syllable of the input), and then the composition stays
    // open with the rest of the input by design. What is always observable is
    // which candidate was taken -- it becomes the prefix of the commit or of
    // the preedit -- so that is the assertion.
    //
    // Walked to the LAST page on purpose: the previous implementation
    // resynchronised with Page_Down+Page_Up, and on the last page Page_Down is
    // a no-op while Page_Up steps back one page, so the press took the
    // previous page's candidate while the bar showed the last page's.
    engine_->set_mode(ImeMode::Chinese);
    for (char c : std::string("nihao"))
        ASSERT_TRUE(engine_->input(c));
    while (engine_->paging().next_page)
        engine_->page_down();
    ASSERT_TRUE(engine_->paging().prev_page) << "expected to end on a later page";
    ASSERT_FALSE(engine_->candidates().empty());
    const std::u32string shown_head = engine_->candidates().front().text;

    const std::u32string committed = engine_->select_page_head(0);
    const std::u32string preedit = utf8_to_utf32(engine_->buffer());
    EXPECT_TRUE(committed.rfind(shown_head, 0) == 0 || preedit.rfind(shown_head, 0) == 0)
        << "the press took a candidate the bar was not showing; shown head=" << to_utf8(shown_head)
        << " committed=" << to_utf8(committed) << " preedit=" << to_utf8(preedit);
}

TEST_F(ImeEngineContract, PreeditCacheDoesNotLeakAcrossCompositions) {
    // buffer() caches the delimiters of the pinyin area for one raw input,
    // because rime re-spells the preedit on every page and the area must not
    // change shape while paging. The cache key is only the raw input, so it
    // has to be dropped whenever the composition it was taken from ends --
    // otherwise the next composition that happens to start with the same raw
    // input gets the old one's preedit back.
    engine_->set_mode(ImeMode::Chinese);

    // A partial selection from a page of single-character candidates commits
    // one character and leaves "hao" in the composition. Its preedit carries
    // the committed character, and it is cached under the remaining input.
    for (char c : std::string("nihao"))
        ASSERT_TRUE(engine_->input(c));
    while (engine_->paging().next_page)
        engine_->page_down();
    ASSERT_FALSE(engine_->candidates().empty());
    ASSERT_TRUE(engine_->select_page_head(0).empty()) << "expected a partial candidate";
    (void)engine_->buffer();  // what the caller's render would cache
    engine_->cancel();

    for (char c : std::string("nihao"))
        ASSERT_TRUE(engine_->input(c));
    EXPECT_EQ(engine_->buffer(), "ni hao") << "a new composition reused the preedit cached for the old one";
}
}  // namespace
