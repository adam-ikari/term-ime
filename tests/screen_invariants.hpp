#pragma once
// Cell-level invariants shared by the Screen-touching fuzzers.
#include <string>

#include "terminal/screen.hpp"

// Every stored codepoint is a Unicode scalar, and wide cells come in pairs: a
// right half (wide, empty glyph) sits directly after the left half that carries
// its glyph, and a left half owns the next column -- except at the right
// margin, where a direct put that did not fit may leave it alone.
inline bool screen_cells_consistent(const Screen& screen, std::string* why) {
    for (int r = 0; r < screen.rows(); ++r) {
        for (int c = 0; c < screen.cols(); ++c) {
            const Cell cell = screen.get(r, c);
            if (cell.ch > 0x10ffff || (cell.ch >= 0xd800 && cell.ch <= 0xdfff)) {
                *why = "cell holds a non-scalar";
                return false;
            }
            if (cell.wide && cell.ch == 0) {
                const Cell left = c > 0 ? screen.get(r, c - 1) : Cell{};
                if (c == 0 || !(left.wide && left.ch != 0)) {
                    *why = "wide right half without a left half";
                    return false;
                }
            }
            if (cell.wide && cell.ch != 0 && c + 1 < screen.cols()) {
                const Cell right = screen.get(r, c + 1);
                if (!(right.wide && right.ch == 0)) {
                    *why = "wide left half without a right half";
                    return false;
                }
            }
        }
    }
    return true;
}

// The scroll region is always an ordered sub-range of the grid (one row when
// nothing was set explicitly is still valid: top <= bottom).
inline bool screen_region_consistent(const Screen& screen, std::string* why) {
    if (!(screen.scroll_top() >= 0 && screen.scroll_top() <= screen.scroll_bottom() &&
          screen.scroll_bottom() < screen.rows())) {
        *why = "scroll region not ordered inside the grid";
        return false;
    }
    return true;
}
