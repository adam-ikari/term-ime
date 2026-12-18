// Deterministic fuzzer for the settings panel state machine.
//
// settings_handle_key() is driven byte by byte from real keyboard input, and
// the panel indexes state.items[focus_index] on several paths. The invariants:
//
//   - focus_index stays in [0, items.size()] (items.size() is the Close row)
//   - every item with options keeps selected_index inside its options
//   - arbitrary key values (negative, huge, control) never crash
//   - after any key stream, settings_apply() yields a config the rest of the
//     program can use: max_candidates in [1,9]
//
//   ./fuzz-settings [cases] [seed-base] [keys-per-case]
//
// Run it under the sanitizer build for the memory-safety half.

#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "core/config.hpp"
#include "ui/settings.hpp"

namespace {

// xorshift64: deterministic across machines, no <random> distribution drift.
struct Rng {
    uint64_t s;
    uint64_t next() {
        s ^= s << 13;
        s ^= s >> 7;
        s ^= s << 17;
        return s;
    }
    unsigned below(unsigned n) { return n ? static_cast<unsigned>(next() % n) : 0; }
};

int failures = 0;

void check(bool ok, const std::string& what, uint64_t seed) {
    if (!ok) {
        std::fprintf(stderr, "FAIL %s seed=%llu\n", what.c_str(),
                     static_cast<unsigned long long>(seed));
        ++failures;
    }
}

AppConfig random_config(Rng& rng) {
    AppConfig cfg;
    cfg.ui_language = rng.below(2) ? "en" : "zh-CN";
    cfg.max_candidates = 1 + static_cast<int>(rng.below(9));
    cfg.show_mode_indicator = rng.below(2) != 0;
    cfg.candidate_bar_position = rng.below(2) ? "top" : "bottom";
    cfg.languages = AppConfig::default_languages();
    if (rng.below(2)) {
        cfg.languages.push_back(
            {"en", "English", "luna_pinyin", rng.below(2) != 0});
    }
    static const char* groups[] = {"zh_z", "n_l", "r", "hu_f", "nose"};
    cfg.fuzzy_groups.clear();
    for (const char* g : groups)
        if (rng.below(2))
            cfg.fuzzy_groups.push_back(g);
    return cfg;
}

void check_state(const ui::SettingsState& state, uint64_t seed) {
    check(state.focus_index >= 0 &&
              state.focus_index <= static_cast<int>(state.items.size()),
          "focus_index in [0, items.size()]", seed);
    for (const auto& item : state.items) {
        if (!item.options.empty()) {
            check(item.selected_index >= 0 &&
                      item.selected_index < static_cast<int>(item.options.size()),
                  "selected_index inside options of '" + item.key + "'", seed);
        }
    }
}

void run_case(uint64_t seed, int keys) {
    Rng rng{seed ? seed : 1};
    const AppConfig cfg = random_config(rng);

    ui::SettingsState state;
    ui::settings_init(state, cfg);
    state.visible = true;  // the App opens the panel before forwarding keys
    check(!state.items.empty(), "settings_init produced rows", seed);
    check_state(state, seed);

    int changes = 0;
    int closes = 0;
    state.on_change = [&](const std::string&, const std::string&) { ++changes; };
    state.on_close = [&]() { ++closes; };

    // Keys the App can actually deliver: arrow finals, vim keys, Space/Enter/
    // Tab/Esc, digits, plus garbage values the type system allows.
    static const int interesting[] = {'A', 'B', 'C', 'D', 'j', 'k', 'h', 'l',
                                      ' ', '\r', '\t', 27, '0', '1', '9', 'q',
                                      's', 0, 127, -1, 0x10ffff, INT_MIN, INT_MAX};
    for (int i = 0; i < keys; ++i) {
        int key;
        if (rng.below(4) != 0)
            key = interesting[rng.below(sizeof(interesting) / sizeof(interesting[0]))];
        else
            key = static_cast<int>(rng.next() % 0x200000) - 0x100000;
        (void)ui::settings_handle_key(state, key);
        check_state(state, seed);
        check(state.visible || closes > 0, "hidden only through on_close", seed);
        if (failures)
            return;
    }

    AppConfig out = cfg;
    ui::settings_apply(state, out);
    check(out.max_candidates >= 1 && out.max_candidates <= 9,
          "settings_apply leaves max_candidates in [1,9]", seed);
    check(out.candidate_bar_position == "bottom" || out.candidate_bar_position == "top",
          "settings_apply leaves a legal bar position", seed);
    (void)changes;
}

}  // namespace

int main(int argc, char** argv) {
    const int cases = argc > 1 ? std::atoi(argv[1]) : 200;
    const uint64_t base = argc > 2 ? static_cast<uint64_t>(std::strtoull(argv[2], nullptr, 10)) : 1;
    const int keys = argc > 3 ? std::atoi(argv[3]) : 500;

    for (int i = 0; i < cases; ++i) {
        run_case(base + static_cast<uint64_t>(i), keys);
        if (failures)
            break;
    }

    if (failures) {
        std::fprintf(stderr, "fuzz-settings: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("fuzz-settings: %d cases clean\n", cases);
    return 0;
}
