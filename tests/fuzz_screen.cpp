// Deterministic fuzzer for Screen, the terminal's grid model.
//
// Screen has had the subtle bugs in this project (nested alt screen, resize
// while the alt screen is up, wide pairs split by erase/resize), so this drives
// its public API directly with random operations -- including out-of-range
// coordinates and modes -- and checks two things:
//
//   1. after every operation: positive geometry, cursor in bounds, scroll
//      region ordered and inside the grid, and the shared cell invariants
//      (Unicode scalars, wide pairs in both directions)
//   2. a balanced push_alternate()/pop_alternate() with mutations in between
//      restores the grid, the cursor and the geometry exactly
//
//   ./fuzz-screen [cases] [seed-base] [ops-per-case]
//
// Run it under the sanitizer build: every cell is read after every op, so an
// out-of-bounds grid index becomes an ASan report instead of silent corruption.

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "screen_invariants.hpp"
#include "terminal/screen.hpp"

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

void check(bool ok, const char* what, uint64_t seed) {
    if (!ok) {
        std::fprintf(stderr, "FAIL %s seed=%llu\n", what,
                     static_cast<unsigned long long>(seed));
        ++failures;
    }
}

char32_t random_char(Rng& rng) {
    switch (rng.below(10)) {
        case 0:
        case 1:
        case 2:
            return U'a' + rng.below(26);
        case 3:
        case 4:
        case 5:
        case 6:
            return 0x4e00 + rng.below(0x5000);  // CJK: wide
        case 7:
            return 0x1f600 + rng.below(0x50);  // emoji: wide
        case 8:
            return 0x0300 + rng.below(0x20);  // combining: zero width
        default:
            return rng.below(0x80);
    }
}

Pen random_pen(Rng& rng) {
    Pen pen;
    pen.fg = static_cast<uint8_t>(rng.below(16));
    pen.bg = static_cast<uint8_t>(rng.below(16));
    pen.reverse = rng.below(4) == 0;
    pen.underline = rng.below(4) == 0;
    pen.italic = rng.below(4) == 0;
    // Extended colors too: the alt-screen round trip below must preserve every
    // field, and a plain 16-color pen would leave these untested.
    if (rng.below(3) == 0) {
        pen.fg_extended = true;
        pen.fg_truecolor = rng.below(2) != 0;
        if (pen.fg_truecolor)
            pen.fg_rgb = Rgb{static_cast<uint8_t>(rng.below(256)), static_cast<uint8_t>(rng.below(256)),
                            static_cast<uint8_t>(rng.below(256))};
        else
            pen.fg_index = static_cast<uint8_t>(rng.below(256));
    }
    if (rng.below(3) == 0) {
        pen.bg_extended = true;
        pen.bg_truecolor = rng.below(2) != 0;
        if (pen.bg_truecolor)
            pen.bg_rgb = Rgb{static_cast<uint8_t>(rng.below(256)), static_cast<uint8_t>(rng.below(256)),
                            static_cast<uint8_t>(rng.below(256))};
        else
            pen.bg_index = static_cast<uint8_t>(rng.below(256));
    }
    return pen;
}

void check_screen(const Screen& s, uint64_t seed) {
    check(s.rows() >= 1 && s.cols() >= 1, "positive geometry", seed);
    check(s.cursor_row() >= 0 && s.cursor_row() < s.rows(), "cursor row in bounds", seed);
    check(s.cursor_col() >= 0 && s.cursor_col() < s.cols(), "cursor col in bounds", seed);
    std::string why;
    if (!screen_region_consistent(s, &why))
        check(false, why.c_str(), seed);
    if (!screen_cells_consistent(s, &why))
        check(false, why.c_str(), seed);
}

struct Snap {
    int rows = 0;
    int cols = 0;
    int cursor_row = 0;
    int cursor_col = 0;
    std::vector<Cell> cells;
};

Snap snapshot(const Screen& s) {
    Snap snap;
    snap.rows = s.rows();
    snap.cols = s.cols();
    snap.cursor_row = s.cursor_row();
    snap.cursor_col = s.cursor_col();
    for (int r = 0; r < s.rows(); ++r)
        for (int c = 0; c < s.cols(); ++c)
            snap.cells.push_back(s.get(r, c));
    return snap;
}

bool same_cell(const Cell& a, const Cell& b) {
    // Every rendered field: a round trip that drops extended colors or
    // truecolor values is exactly as wrong as one that drops a glyph.
    return a.ch == b.ch && a.wide == b.wide && a.fg == b.fg && a.bg == b.bg &&
           a.bright == b.bright && a.bg_bright == b.bg_bright && a.reverse == b.reverse &&
           a.italic == b.italic && a.underline == b.underline && a.fg_extended == b.fg_extended &&
           a.bg_extended == b.bg_extended && a.fg_truecolor == b.fg_truecolor &&
           a.bg_truecolor == b.bg_truecolor && a.fg_index == b.fg_index && a.bg_index == b.bg_index &&
           a.fg_rgb.r == b.fg_rgb.r && a.fg_rgb.g == b.fg_rgb.g && a.fg_rgb.b == b.fg_rgb.b &&
           a.bg_rgb.r == b.bg_rgb.r && a.bg_rgb.g == b.bg_rgb.g && a.bg_rgb.b == b.bg_rgb.b;
}

bool same_snap(const Snap& a, const Snap& b) {
    if (a.rows != b.rows || a.cols != b.cols || a.cursor_row != b.cursor_row ||
        a.cursor_col != b.cursor_col || a.cells.size() != b.cells.size())
        return false;
    for (size_t i = 0; i < a.cells.size(); ++i)
        if (!same_cell(a.cells[i], b.cells[i]))
            return false;
    return true;
}

void alt_round_trip(Rng& rng, uint64_t seed) {
    Screen screen(1 + rng.below(20), 1 + rng.below(60));
    for (int i = 0; i < 60; ++i)
        screen.put(random_char(rng), static_cast<int>(rng.below(static_cast<unsigned>(screen.rows()))),
                   static_cast<int>(rng.below(static_cast<unsigned>(screen.cols()))), random_pen(rng));
    screen.move_cursor(static_cast<int>(rng.below(static_cast<unsigned>(screen.rows()))),
                       static_cast<int>(rng.below(static_cast<unsigned>(screen.cols()))));
    const Snap before = snapshot(screen);

    screen.push_alternate(rng.below(2) != 0);
    for (int i = 0; i < 20; ++i) {
        screen.put(random_char(rng),
                   static_cast<int>(rng.below(static_cast<unsigned>(screen.rows()))),
                   static_cast<int>(rng.below(static_cast<unsigned>(screen.cols()))), random_pen(rng));
        screen.scroll_up(rng.below(3));
    }
    screen.pop_alternate();

    check(same_snap(before, snapshot(screen)), "alt screen round trip", seed);
    check_screen(screen, seed);
}

void op_soup(Rng& rng, uint64_t seed, int ops) {
    Screen screen(1 + rng.below(24), 1 + rng.below(80));
    for (int i = 0; i < ops; ++i) {
        const int rows = screen.rows();
        const int cols = screen.cols();
        const int row = static_cast<int>(rng.below(static_cast<unsigned>(rows + 4))) - 2;
        const int col = static_cast<int>(rng.below(static_cast<unsigned>(cols + 4))) - 2;
        switch (rng.below(18)) {
            case 0:
            case 1:
                screen.put(random_char(rng), row, col, random_pen(rng));
                break;
            case 2:
                screen.put(0x4e00 + rng.below(0x5000), row, col);  // wide, no pen
                break;
            case 3:
                screen.move_cursor(row, col);
                break;
            case 4:
                screen.scroll_up(rng.below(5));
                break;
            case 5:
                screen.set_scroll_region(static_cast<int>(rng.below(static_cast<unsigned>(rows + 2))) - 1,
                                         static_cast<int>(rng.below(static_cast<unsigned>(rows + 2))) - 1);
                break;
            case 6:
                screen.insert_lines(rng.below(5));
                break;
            case 7:
                screen.delete_lines(rng.below(5));
                break;
            case 8:
                screen.clear();
                break;
            case 9:
                screen.clear_line();
                break;
            case 10:
                screen.erase_display(rng.below(6), random_pen(rng));
                break;
            case 11:
                screen.erase_line(rng.below(6), random_pen(rng));
                break;
            case 12:
                screen.erase_cells(row, col, rng.below(10), random_pen(rng));
                break;
            case 13:
                screen.push_alternate(rng.below(2) != 0);
                break;
            case 14:
                screen.pop_alternate();
                break;
            case 15:
                screen.resize(1 + rng.below(30), 1 + rng.below(100));
                break;
            case 16:
                screen.resize(1 + rng.below(4), 1 + rng.below(4));  // tiny screens
                break;
            default: {
                char32_t cp = static_cast<char32_t>(rng.next() % 0x110000);
                if (cp >= 0xd800 && cp <= 0xdfff)
                    cp = 0xfffd;  // put() stores what it is given; feed scalars only
                screen.put(cp, row, col);
                break;
            }
        }
        check_screen(screen, seed);
        if (failures)
            return;
    }
}

void run_case(uint64_t seed, int ops) {
    Rng rng{seed ? seed : 1};
    alt_round_trip(rng, seed);
    if (!failures)
        op_soup(rng, seed, ops);
}

}  // namespace

int main(int argc, char** argv) {
    const int cases = argc > 1 ? std::atoi(argv[1]) : 200;
    const uint64_t base = argc > 2 ? static_cast<uint64_t>(std::strtoull(argv[2], nullptr, 10)) : 1;
    const int ops = argc > 3 ? std::atoi(argv[3]) : 300;

    for (int i = 0; i < cases; ++i) {
        run_case(base + static_cast<uint64_t>(i), ops);
        if (failures)
            break;
    }

    if (failures) {
        std::fprintf(stderr, "fuzz-screen: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("fuzz-screen: %d cases clean\n", cases);
    return 0;
}
