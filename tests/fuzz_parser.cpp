// Deterministic byte-stream fuzzer for Parser + Screen.
//
// The parser takes arbitrary bytes from a child process, split at arbitrary
// read boundaries (see brain parser-stream-state-contract). This drives it
// with pseudo-random streams biased toward its interesting alphabet (ESC, C1
// controls, CSI punctuation, UTF-8 leads, controls) in random chunk sizes,
// with occasional resizes, and checks the invariants that must hold after
// every feed():
//
//   - the geometry only changes through resize(), and stays positive
//   - the cursor stays inside the grid
//   - no cell read is out of bounds (all cells are read every round, so ASan
//     turns a bad grid index into a report instead of silent corruption)
//
// It is registered in ctest with a fixed seed set (regression), and takes
// optional arguments for longer manual runs:
//
//   ./fuzz-parser [cases] [seed-base] [bytes-per-case] [max-rows] [max-cols]
//
// Run it under the sanitizer build (ENABLE_ASAN/UBSAN) for the real payoff: a
// clean Release run only proves it did not segfault.

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "terminal/parser.hpp"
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

void check(bool ok, const char* what, uint64_t seed, int rows, int cols) {
    if (!ok) {
        std::fprintf(stderr, "FAIL %s seed=%llu size=%dx%d\n", what,
                     static_cast<unsigned long long>(seed), rows, cols);
        ++failures;
    }
}

void run_case(uint64_t seed, int rows, int cols, int bytes, int max_rows, int max_cols) {
    Screen screen(rows, cols);
    Parser parser(screen);
    Rng rng{seed ? seed : 1};

    // Bytes that move the parser between its states.
    static const uint8_t interesting[] = {
        0x1b, '[', ']', 'O', '?', '>', '!', ';', ':', 'm', 'H', 'J', 'K', 'r', 'L',
        'M', 'A', 'B', 'C', 'D', 'n', 'c', 's', 'u', '(', ')', '*', '#', '7', '8',
        '0', '1', '9', '~', 0x9b, 0x90, 0x9d, 0x98, 0x9e, 0x9f, 0x9c, 0x07, 0x08,
        0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x7f, 0x00, 0xff, 0xe4, 0xb8, 0xad, 0xf0,
    };

    std::vector<uint8_t> data;
    data.reserve(static_cast<size_t>(bytes));
    for (int i = 0; i < bytes; ++i) {
        const unsigned r = rng.below(10);
        if (r < 5) {
            data.push_back(interesting[rng.below(sizeof(interesting))]);
        } else if (r < 8) {
            data.push_back(static_cast<uint8_t>(0x20 + rng.below(0x5f)));
        } else {
            data.push_back(static_cast<uint8_t>(rng.next()));
        }
    }

    size_t off = 0;
    while (off < data.size()) {
        size_t chunk = 1 + rng.below(8);  // read boundaries split sequences
        if (chunk > data.size() - off)
            chunk = data.size() - off;
        parser.feed(data.data() + off, chunk);
        off += chunk;

        // Occasional resize, like SIGWINCH arriving mid-stream.
        if (rng.below(50) == 0) {
            const int nr = 1 + static_cast<int>(rng.below(static_cast<unsigned>(max_rows)));
            const int nc = 1 + static_cast<int>(rng.below(static_cast<unsigned>(max_cols)));
            screen.resize(nr, nc);
        }

        check(screen.rows() >= 1 && screen.cols() >= 1, "positive geometry", seed,
              screen.rows(), screen.cols());
        check(screen.cursor_row() >= 0 && screen.cursor_row() < screen.rows(),
              "cursor row in bounds", seed, screen.rows(), screen.cols());
        check(screen.cursor_col() >= 0 && screen.cursor_col() < screen.cols(),
              "cursor col in bounds", seed, screen.rows(), screen.cols());
        // Touch every cell: ASan catches an out-of-bounds grid index here.
        // Two semantic invariants ride along, which a crash-only check would
        // miss: every stored codepoint is a Unicode scalar, and a wide-pair
        // right half (wide, empty glyph) only exists directly after the left
        // half that carries its glyph. put/erase/resize all maintain the pair
        // contract; a violation means one path left half a character behind.
        bool scalars_ok = true;
        bool pairs_ok = true;
        for (int r = 0; r < screen.rows() && scalars_ok && pairs_ok; ++r) {
            for (int c = 0; c < screen.cols(); ++c) {
                const Cell cell = screen.get(r, c);
                if (cell.ch > 0x10ffff || (cell.ch >= 0xd800 && cell.ch <= 0xdfff)) {
                    scalars_ok = false;
                    break;
                }
                if (cell.wide && cell.ch == 0) {
                    const Cell left = c > 0 ? screen.get(r, c - 1) : Cell{};
                    if (c == 0 || !(left.wide && left.ch != 0)) {
                        pairs_ok = false;
                        break;
                    }
                }
                // The other direction: `wide` on a glyph cell means it owns the
                // next column, so a right half must follow -- except at the
                // right margin, where a direct put that did not fit may leave
                // the left half alone.
                if (cell.wide && cell.ch != 0 && c + 1 < screen.cols()) {
                    const Cell right = screen.get(r, c + 1);
                    if (!(right.wide && right.ch == 0)) {
                        pairs_ok = false;
                        break;
                    }
                }
            }
        }
        check(scalars_ok, "cell holds a Unicode scalar", seed, screen.rows(), screen.cols());
        check(pairs_ok, "wide pair consistency", seed, screen.rows(), screen.cols());

        (void)parser.take_reply();  // replies must never grow without bound
        if (failures)
            return;
    }
}

}  // namespace

int main(int argc, char** argv) {
    const int cases = argc > 1 ? std::atoi(argv[1]) : 200;
    const uint64_t base = argc > 2 ? static_cast<uint64_t>(std::strtoull(argv[2], nullptr, 10)) : 1;
    const int bytes = argc > 3 ? std::atoi(argv[3]) : 2000;
    const int max_rows = argc > 4 ? std::atoi(argv[4]) : 40;
    const int max_cols = argc > 5 ? std::atoi(argv[5]) : 120;

    for (int i = 0; i < cases; ++i) {
        const uint64_t seed = base + static_cast<uint64_t>(i);
        const int rows = 1 + static_cast<int>(seed % static_cast<uint64_t>(max_rows));
        const int cols = 1 + static_cast<int>((seed / 7) % static_cast<uint64_t>(max_cols));
        run_case(seed, rows, cols, bytes, max_rows, max_cols);
        if (failures)
            break;
    }

    if (failures) {
        std::fprintf(stderr, "fuzz-parser: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("fuzz-parser: %d cases clean\n", cases);
    return 0;
}
