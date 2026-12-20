#include "ui/settings.hpp"
#include "ui/jsx.hpp"
#include "util/i18n.hpp"
#include "core/config.hpp"
#include <ftxui/screen/screen.hpp>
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

    state.focus_index = 0;
    std::cout << (failures == 0 ? "ALL PASS" : std::to_string(failures) + " FAILED") << "\n";
    return failures == 0 ? 0 : 1;
}
