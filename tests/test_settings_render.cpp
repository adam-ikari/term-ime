#include "ui/settings.hpp"
#include "ui/jsx.hpp"
#include "util/i18n.hpp"
#include "core/config.hpp"
#include <ftxui/screen/screen.hpp>
#include <algorithm>
#include <iostream>
#include <string>
#include <vector>

using namespace ui;

namespace {

int failures = 0;

void check(const std::string& name, bool ok, const std::string& detail = "") {
    std::cout << (ok ? "[PASS] " : "[FAIL] ") << name;
    if (!detail.empty())
        std::cout << "  -- " << detail;
    std::cout << "\n";
    if (!ok)
        ++failures;
}

std::string render(SettingsState& state, int rows, int cols) {
    auto element = SettingsPanel(state, rows);
    auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(cols),
                                       ftxui::Dimension::Fixed(rows));
    ftxui::Render(screen, element);
    return screen.ToString();
}

bool has_line(const std::string& screen, const std::string& needle) {
    return screen.find(needle) != std::string::npos;
}

// ftxui's ToString ends every row with a newline except (apparently) the last
// one of a single-row screen, so counting newlines alone undercounts by one.
int line_count(const std::string& screen) {
    int n = 0;
    for (char c : screen) {
        if (c == '\n')
            ++n;
    }
    if (!screen.empty() && screen.back() != '\n')
        ++n;
    return n;
}

}  // namespace

int main() {
    I18n::init(I18n::Lang::ZH_CN);

    SettingsState state;
    AppConfig config;
    settings_init(state, config);
    state.visible = true;

    // The designed size keeps the full panel: title, every row, close.
    const std::string tall = render(state, 20, 60);
    check("20 rows: title drawn", has_line(tall, I18n::t("settings.title")));
    check("20 rows: close row drawn", has_line(tall, I18n::t("settings.close")));
    check("20 rows: bottom border drawn", has_line(tall, "╰"));

    // A very long display value must not push the frame off the screen. The
    // panel is centered, so an over-wide box loses BOTH corners.
    {
        AppConfig long_cfg;
        LanguageConfig lang;
        lang.id = "xx";
        lang.name = std::string(80, 'L');
        lang.schema = "luna_pinyin_simp";
        long_cfg.languages = {lang};
        long_cfg.active_language = "xx";
        SettingsState long_state;
        settings_init(long_state, long_cfg);
        const std::string screen = render(long_state, 20, 60);
        check("long value: top border complete", has_line(screen, "╭") && has_line(screen, "╮"));
        check("long value: bottom border complete", has_line(screen, "╰") && has_line(screen, "╯"));
    }

    // A short terminal used to clip the panel: the box is 19 rows by design,
    // so at 12 rows the focused row could fall off-screen entirely. The
    // viewport must follow the focus instead -- whichever row is focused, its
    // label has to be on the rendered screen.
    const int last = static_cast<int>(state.items.size());  // close button
    for (int rows : {1, 2, 3, 4, 5, 6, 8, 12, 15}) {
        for (int idx = 0; idx <= last; ++idx) {
            state.focus_index = idx;
            const std::string screen = render(state, rows, 60);
            const std::string label =
                idx < static_cast<int>(state.items.size()) ? state.items[idx].label
                                                           : I18n::t("settings.close");
            check(std::to_string(rows) + " rows: focused row visible (" + label + ")",
                  has_line(screen, label));
            // Below three rows the border would fill the terminal and hide
            // every row, so the panel drops it on purpose.
            if (rows >= 3) {
                check(std::to_string(rows) + " rows: bottom border kept",
                      has_line(screen, "╰"), "focus=" + std::to_string(idx));
            }
        }
    }

    // Size sweep: the panel is a fullscreen overlay, so every terminal size
    // reaches it. The invariant checked here is the blunt one -- it renders a
    // frame of exactly the requested size without falling over -- because the
    // exact layout at 3x2 is not a design target, but a crash there is a bug.
    state.focus_index = 0;
    for (int rows : {1, 2, 3, 12, 24}) {
        for (int cols : {1, 2, 3, 4, 5, 8, 10, 12, 20, 30, 40, 60, 80, 120}) {
            for (int idx : {0, last}) {
                state.focus_index = idx;
                const std::string screen = render(state, rows, cols);
                const int drawn = line_count(screen);
                check(std::to_string(rows) + "x" + std::to_string(cols) +
                          " focus=" + std::to_string(idx) + ": full frame",
                      drawn == rows, "drawn=" + std::to_string(drawn));
            }
        }
    }

    state.focus_index = 0;
    std::cout << (failures == 0 ? "ALL PASS" : std::to_string(failures) + " FAILED") << "\n";
    return failures == 0 ? 0 : 1;
}
