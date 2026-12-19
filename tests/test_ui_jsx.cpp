#include "ui/jsx.hpp"
#include "ui/components.hpp"
#include "util/i18n.hpp"
#include "util/utf8.hpp"
#include "ime/engine.hpp"
#include <cstdint>
#include <ftxui/screen/screen.hpp>
#include <iostream>
#include <string>
#include <vector>

using namespace ui;

namespace {

// This program used to print "=== All Tests Passed ===" unconditionally, which
// is a test that cannot fail. Assertions added here go through expect_eq so a
// regression exits non-zero (CTest runs this binary).
int g_failures = 0;

void expect_eq(const std::string& what, const std::string& got, const std::string& want) {
    if (got == want) {
        std::cout << "  ok   " << what << "\n";
        return;
    }
    std::cout << "  FAIL " << what << ": got \"" << got << "\", want \"" << want << "\"\n";
    ++g_failures;
}

int failures() {
    return g_failures == 0 ? 0 : 1;
}

// Drop SGR escape sequences ("ESC [ … m") from a rendered row.
std::string strip_sgr(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\x1b') {
            while (i < s.size() && s[i] != 'm')
                ++i;
            continue;
        }
        out += s[i];
    }
    return out;
}

}  // namespace

int main() {
    // Initialize i18n with default translations
    I18n::init(I18n::Lang::ZH_CN);

    std::cout << "=== JSX Style UI Framework Test ===\n\n";

    // Test 1: Basic elements
    std::cout << "Test 1: Basic Elements\n";
    auto text_el = Text("Hello World");
    auto hbox_el = HBox({Text("Left"), Filler(), Text("Right")});
    auto vbox_el = VBox({Text("Top"), Text("Bottom")});

    auto screen1 = ftxui::Screen::Create(ftxui::Dimension::Fixed(40), ftxui::Dimension::Fixed(1));
    ftxui::Render(screen1, hbox_el);
    std::cout << "HBox: " << screen1.ToString() << "\n\n";

    // Test 2: Styled text with decorators
    std::cout << "Test 2: Styled Text\n";
    auto bold_el = Text("Bold Text") | Bold();
    auto dim_el = Text("Dim Text") | Dim();
    auto colored_el = Text("Green Text") | TextColor(FtxuiColor::Green);

    auto screen2 = ftxui::Screen::Create(ftxui::Dimension::Fixed(20), ftxui::Dimension::Fixed(1));
    ftxui::Render(screen2, colored_el);
    std::cout << "Colored: " << screen2.ToString() << "\n\n";

    // Test 3: ModeIndicator component
    std::cout << "Test 3: ModeIndicator Component\n";
    auto mode_cn = ModeIndicator({.mode = "中文", .is_chinese = true});
    auto mode_en = ModeIndicator({.mode = "EN", .is_chinese = false});

    auto screen3 = ftxui::Screen::Create(ftxui::Dimension::Fixed(20), ftxui::Dimension::Fixed(1));
    ftxui::Render(screen3, mode_cn);
    std::cout << "Chinese mode: " << screen3.ToString() << "\n";

    auto screen3b = ftxui::Screen::Create(ftxui::Dimension::Fixed(20), ftxui::Dimension::Fixed(1));
    ftxui::Render(screen3b, mode_en);
    std::cout << "English mode: " << screen3b.ToString() << "\n\n";

    // Test 4: CandidateItem component
    std::cout << "Test 4: CandidateItem Component\n";
    auto item_selected = CandidateItem({.index = 1, .text = U"你好", .selected = true});
    auto item_normal = CandidateItem({.index = 2, .text = U"世界", .selected = false});

    auto screen4 = ftxui::Screen::Create(ftxui::Dimension::Fixed(15), ftxui::Dimension::Fixed(1));
    ftxui::Render(screen4, item_selected);
    std::cout << "Selected: " << screen4.ToString() << "\n";

    auto screen4b = ftxui::Screen::Create(ftxui::Dimension::Fixed(15), ftxui::Dimension::Fixed(1));
    ftxui::Render(screen4b, item_normal);
    std::cout << "Normal: " << screen4b.ToString() << "\n\n";

    // Test 5: Full MainBar component
    std::cout << "Test 5: MainBar Component (Full UI)\n";
    std::vector<Candidate> candidates;
    Candidate c1;
    c1.text = U"你好";
    c1.code = "nihao";
    candidates.push_back(c1);

    Candidate c2;
    c2.text = U"您好";
    c2.code = "nihao";
    candidates.push_back(c2);

    Candidate c3;
    c3.text = U"你好啊";
    c3.code = "nihaoa";
    candidates.push_back(c3);

    auto main_bar =
        MainBar({.mode = "中文", .lang_name = "简体中文", .candidates = candidates, .selected = 0, .buffer = "nihao"});

    auto screen6 = ftxui::Screen::Create(ftxui::Dimension::Fixed(80), ftxui::Dimension::Fixed(1));
    ftxui::Render(screen6, main_bar);
    std::cout << "MainBar: " << screen6.ToString() << "\n\n";

    // Test 6: EmptyBar (no candidates)
    std::cout << "Test 6: EmptyBar Component\n";
    auto empty_bar = EmptyBar({.mode = "EN"});

    auto screen7 = ftxui::Screen::Create(ftxui::Dimension::Fixed(80), ftxui::Dimension::Fixed(1));
    ftxui::Render(screen7, empty_bar);
    std::cout << "EmptyBar: " << screen7.ToString() << "\n\n";

    // Test 7: HintsBar
    std::cout << "Test 7: HintsBar Component\n";
    auto hints = HintsBar();

    auto screen8 = ftxui::Screen::Create(ftxui::Dimension::Fixed(60), ftxui::Dimension::Fixed(1));
    ftxui::Render(screen8, hints);
    std::cout << "HintsBar: " << screen8.ToString() << "\n\n";

    // Test 8: paging hint geometry. The drawn arrows and the columns
    // reserved for them are the same function pair (ui::page_hint_prev_text /
    // page_hint_next_text) on both sides — App budgets with it and MainBar
    // draws it — so a mismatch here means either a bar that runs past the
    // right edge or a window that skips a candidate.
    std::cout << "Test 8: Paging Hint Geometry\n";
    // Both sides are SLOTS: an arrow when that direction can move, a blank when
    // it cannot. The column is paid for either way, which is what keeps the
    // candidates from shifting sideways when an arrow appears or disappears.
    expect_eq("blank slot when nothing is behind", ui::page_hint_prev_text(false), " ");
    expect_eq("‹ when something is behind", ui::page_hint_prev_text(true), "‹");
    expect_eq("blank slot when nothing follows", ui::page_hint_next_text(false), " ");
    expect_eq("› when something follows", ui::page_hint_next_text(true), "›");
    // The reserve does not depend on the flags, so the fit is one computation
    // and the budget cannot disagree with what ends up drawn.
    expect_eq("both slots cost 2 columns", std::to_string(ui::page_hint_width()), "2");

    auto render_hint = [&](bool prev, bool next) {
        auto bar = MainBar({.mode = "拼",
                            .lang_name = "",
                            .candidates = candidates,
                            .selected = 0,
                            .buffer = "ni hao",
                            .term_width = 46,
                            .max_items = 9,
                            .page_prev = prev,
                            .page_next = next});
        auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(46), ftxui::Dimension::Fixed(1));
        ftxui::Render(screen, bar);
        // Screen::ToString() carries the styling escapes, which would sit in the
        // row's tail and hide where the arrows actually are.
        return strip_sgr(screen.ToString());
    };
    const std::string row = render_hint(true, true);
    const std::string quiet = render_hint(false, false);

    // Geometry: the arrows flank the CANDIDATE run, not the ends of the line.
    // All three candidates fit at 46 cols with both slots reserved; the item
    // overhead used to be counted as 6 columns (a bracketed selected form that
    // CandidateItem no longer draws), which hid the third one.
    const int fit_count = ui::FitCandidateBar(46 - ui::page_hint_width(), "拼", "ni hao", candidates, 9).count;
    expect_eq("3 of 3 candidates fit at 46 cols with the slots reserved", std::to_string(fit_count), "3");
    const std::string last_marker = std::to_string(fit_count) + ".";
    const size_t before_item = row.find("‹");
    const size_t first_item = row.find("1.");
    const size_t last_item = row.rfind(last_marker);
    const size_t after_item = row.find("›", last_item);
    const bool prev_flanks = before_item != std::string::npos && first_item != std::string::npos &&
                             before_item < first_item;
    const bool next_flanks =
        last_item != std::string::npos && after_item != std::string::npos && last_item < after_item;
    expect_eq("‹ sits before the first candidate", prev_flanks ? "yes" : "no", "yes");
    expect_eq("› sits after the last candidate", next_flanks ? "yes" : "no", "yes");

    // The slot is occupied either way, so the candidates sit on the SAME columns
    // with and without arrows. Blank the arrows and the two rows must be
    // identical — a row that shifts under the user is how "1." stops meaning the
    // candidate it meant one keystroke ago.
    std::string blanked = row;
    for (size_t at; (at = blanked.find("‹")) != std::string::npos;)
        blanked.replace(at, 3, " ");
    for (size_t at; (at = blanked.find("›")) != std::string::npos;)
        blanked.replace(at, 3, " ");
    expect_eq("candidates keep their columns when the arrows leave", blanked, quiet);

    // Test 9: deterministic layout fuzz. The bar is the one place a candidate
    // list becomes a single line of cells, so whatever the width and whatever
    // the texts (CJK, emoji, combining marks), the rendered row must never be
    // wider than the terminal, must draw exactly the prefix FitCandidateBar
    // decided on, and must be deterministic. The 10/20/30-column e2e cases
    // cannot enumerate the boundaries this walks.
    std::cout << "Test 9: MainBar Layout Fuzz\n";
    struct Rng {
        uint64_t s;
        uint64_t next() {
            s ^= s << 13;
            s ^= s >> 7;
            s ^= s << 17;
            return s;
        }
        unsigned below(unsigned n) { return n ? static_cast<unsigned>(next() % n) : 0; }
    } rng{0x9e3779b97f4a7c15ULL};
    const std::vector<std::u32string> pool = {U"", U"你", U"你好", U"你好世界", U"a", U"abcde",
                                              U"中a文b", U"😀", U"😀你", U"e\u0301", U"ＡＢＣ",
                                              U"한", U"𠀀", U"长词长词长词长词长词"};
    auto to_utf8 = [](const std::u32string& s) {
        std::string out;
        for (char32_t ch : s)
            out += utf8::encode(ch);
        return out;
    };
    auto render_row = [](const MainBarProps& props, int width) {
        auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(width), ftxui::Dimension::Fixed(1));
        ftxui::Render(screen, MainBar(props));
        std::string row = strip_sgr(screen.ToString());
        const size_t nl = row.find('\n');
        return nl == std::string::npos ? row : row.substr(0, nl);
    };
    int fuzz_failures = 0;
    auto expect_true = [&](const char* what, bool ok, int width, int iter) {
        if (!ok) {
            std::cout << "  FAIL " << what << " (width " << width << ", iter " << iter << ")\n";
            ++fuzz_failures;
        }
    };
    for (int iter = 0; iter < 500; ++iter) {
        const int width = 1 + static_cast<int>(rng.below(160));
        std::vector<Candidate> cs;
        const int n = static_cast<int>(rng.below(12));
        for (int i = 0; i < n; ++i) {
            Candidate c;
            c.text = pool[rng.below(static_cast<unsigned>(pool.size()))] +
                     std::u32string(1, static_cast<char32_t>(U'0' + i % 10));
            c.code = "x";
            cs.push_back(c);
        }
        const std::string buffer(rng.below(8), 'a');
        const std::string mode = rng.below(2) ? "拼" : "EN";
        const int max_items = 1 + static_cast<int>(rng.below(9));
        const bool show_mode = rng.below(2) != 0;
        const MainBarProps props{.mode = mode,
                                 .lang_name = "",
                                 .candidates = cs,
                                 .selected = 0,
                                 .buffer = buffer,
                                 .term_width = width,
                                 .max_items = max_items,
                                 .page_prev = rng.below(2) != 0,
                                 .page_next = rng.below(2) != 0,
                                 .show_mode_indicator = show_mode};

        const std::string row = render_row(props, width);
        expect_true("row fits the terminal", utf8::string_width(row) <= width, width, iter);
        expect_true("render is deterministic", render_row(props, width) == row, width, iter);

        // The displayed set is the selectable set: every candidate the fit
        // keeps with full text must appear in the row, in order.
        const CandidateBarFit fit = FitCandidateBar(std::max(1, width - page_hint_width()), mode, buffer,
                                                    cs, max_items, show_mode);
        expect_true("fit count within list", fit.count >= 0 && fit.count <= static_cast<int>(cs.size()),
                    width, iter);
        if (fit.text_cols == 0) {
            size_t at = 0;
            for (int i = 0; i < fit.count; ++i) {
                const std::string text = to_utf8(cs[static_cast<size_t>(i)].text);
                const size_t pos = row.find(text, at);
                expect_true("drawn candidate is in the row, in order", pos != std::string::npos, width, iter);
                if (pos == std::string::npos)
                    break;
                at = pos + text.size();
            }
        }

        // More width never shows fewer candidates.
        const CandidateBarFit wider = FitCandidateBar(std::max(1, width + 1 - page_hint_width()), mode, buffer,
                                                      cs, max_items, show_mode);
        expect_true("fit count is monotone in width", wider.count >= fit.count, width, iter);
    }
    if (fuzz_failures == 0)
        std::cout << "  500 random layouts clean\n";
    g_failures += fuzz_failures;

    // Test 10: degenerate geometry. The fuzz above only generates legal inputs;
    // these clamps are the ones a caller with an unset config or a 0-width tty
    // hits. Each assertion compares against the clamped equivalent, so it
    // fails if the clamp disappears.
    std::cout << "Test 10: Geometry Clamps\n";
    expect_eq("width 0 behaves as 80",
              std::to_string(ui::FitCandidateBar(0, "拼", "ni", candidates, 9).count),
              std::to_string(ui::FitCandidateBar(80, "拼", "ni", candidates, 9).count));
    expect_eq("max_items 0 behaves as 1",
              std::to_string(ui::FitCandidateBar(80, "拼", "ni", candidates, 0).count),
              std::to_string(ui::FitCandidateBar(80, "拼", "ni", candidates, 1).count));
    std::vector<Candidate> many;
    for (int i = 0; i < 12; ++i) {
        Candidate c;
        c.text = U"a";
        c.code = "x";
        many.push_back(c);
    }
    expect_eq("max_items 99 still caps at 9 (single-digit selector)",
              std::to_string(ui::FitCandidateBar(200, "拼", "ni", many, 99).count), "9");
    auto render_main = [&](int term_w) {
        auto bar = MainBar({.mode = "拼",
                            .lang_name = "",
                            .candidates = candidates,
                            .selected = 0,
                            .buffer = "ni hao",
                            .term_width = term_w});
        auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(80), ftxui::Dimension::Fixed(1));
        ftxui::Render(screen, bar);
        return strip_sgr(screen.ToString());
    };
    expect_eq("MainBar width 0 renders like 80", render_main(0), render_main(80));

    if (g_failures)
        std::cout << g_failures << " check(s) FAILED\n";
    else
        std::cout << "=== All Tests Passed ===\n";
    return failures();
}