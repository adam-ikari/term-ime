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

#include "screen_invariants.hpp"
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

void append_utf8(std::vector<uint8_t>& out, uint32_t cp) {
    if (cp < 0x80) {
        out.push_back(static_cast<uint8_t>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<uint8_t>(0xc0 | (cp >> 6)));
        out.push_back(static_cast<uint8_t>(0x80 | (cp & 0x3f)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<uint8_t>(0xe0 | (cp >> 12)));
        out.push_back(static_cast<uint8_t>(0x80 | ((cp >> 6) & 0x3f)));
        out.push_back(static_cast<uint8_t>(0x80 | (cp & 0x3f)));
    } else {
        out.push_back(static_cast<uint8_t>(0xf0 | (cp >> 18)));
        out.push_back(static_cast<uint8_t>(0x80 | ((cp >> 12) & 0x3f)));
        out.push_back(static_cast<uint8_t>(0x80 | ((cp >> 6) & 0x3f)));
        out.push_back(static_cast<uint8_t>(0x80 | (cp & 0x3f)));
    }
}

// Append one token. Grammar-shaped tokens reach the parser's semantic handlers
// (scroll regions, SGR, alt screen, ED/EL, OSC bodies); uniformly random bytes
// almost never form a complete CSI with parameters, so the handlers would stay
// untouched.
void append_token(Rng& rng, std::vector<uint8_t>& data) {
    static const char csi_finals[] = "ABCDEFGHJKLMPSXZ@`dfghlmnrsu~";
    const auto put = [&](uint8_t b) { data.push_back(b); };
    const auto digits = [&](unsigned n) {
        char buf[8];
        const int len = std::snprintf(buf, sizeof buf, "%u", n);
        for (int i = 0; i < len; ++i)
            put(static_cast<uint8_t>(buf[i]));
    };
    const auto params = [&](bool allow_private) {
        if (allow_private && rng.below(4) == 0)
            put('?');
        const unsigned n = rng.below(5);
        for (unsigned i = 0; i < n; ++i) {
            if (i)
                put(';');
            if (rng.below(3) != 0)
                digits(rng.below(4) == 0 ? rng.below(100000) : rng.below(100));
        }
    };
    const auto body = [&]() {
        const unsigned n = rng.below(20);
        for (unsigned i = 0; i < n; ++i) {
            if (rng.below(3) == 0)
                append_utf8(data, 0x4e00 + rng.below(0x5000));
            else
                put(static_cast<uint8_t>(0x20 + rng.below(0x5f)));
        }
    };
    const auto final_byte = [&]() {
        put(static_cast<uint8_t>(csi_finals[rng.below(sizeof(csi_finals) - 1)]));
    };

    switch (rng.below(12)) {
        case 0:
        case 1:
        case 2: {  // text run
            const unsigned n = 1 + rng.below(16);
            for (unsigned i = 0; i < n; ++i) {
                if (rng.below(4) == 0)
                    append_utf8(data, 0x4e00 + rng.below(0x5000));
                else
                    put(static_cast<uint8_t>(0x20 + rng.below(0x5f)));
            }
            break;
        }
        case 3:
        case 4:  // ESC [ params final
            put(0x1b);
            put('[');
            params(true);
            final_byte();
            break;
        case 5:  // 8-bit C1 CSI
            put(0x9b);
            params(true);
            final_byte();
            break;
        case 6:  // OSC body, BEL or ST terminated
            put(0x1b);
            put(']');
            body();
            if (rng.below(2)) {
                put(0x07);
            } else {
                put(0x1b);
                put('\\');
            }
            break;
        case 7:  // C1 OSC with 8-bit ST
            put(0x9d);
            body();
            put(0x9c);
            break;
        case 8: {  // DCS / SOS / PM / APC, ESC-terminated
            static const char intro[] = {'P', 'X', '^', '_'};
            put(0x1b);
            put(static_cast<uint8_t>(intro[rng.below(4)]));
            body();
            put(0x1b);
            put('\\');
            break;
        }
        case 9:  // SCS charset designation, ESC ( X and friends
            put(0x1b);
            put(static_cast<uint8_t>("()*+#%"[rng.below(6)]));
            put(static_cast<uint8_t>("0AB"[rng.below(3)]));
            break;
        case 10:  // ESC 7/8, RIS, DECALN
            put(0x1b);
            put(static_cast<uint8_t>("78c"[rng.below(3)]));
            break;
        default: {  // raw noise: malformed sequences, split UTF-8
            const unsigned n = 1 + rng.below(6);
            for (unsigned i = 0; i < n; ++i)
                put(static_cast<uint8_t>(rng.next()));
            break;
        }
    }
}

void run_case(uint64_t seed, int rows, int cols, int bytes, int max_rows, int max_cols) {
    Screen screen(rows, cols);
    Parser parser(screen);
    Rng rng{seed ? seed : 1};

    std::vector<uint8_t> data;
    data.reserve(static_cast<size_t>(bytes));
    while (static_cast<int>(data.size()) < bytes)
        append_token(rng, data);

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
        // The shared cell invariants (Unicode scalars, wide pairs in both
        // directions) ride along, which a crash-only check would miss: a
        // violation means one put/erase/resize path left half a character.
        std::string why;
        // The parser is what sets the region (CSI r, origin mode); a region
        // outside the grid would corrupt every later scroll and wrap.
        if (!screen_region_consistent(screen, &why))
            check(false, why.c_str(), seed, screen.rows(), screen.cols());
        if (!screen_cells_consistent(screen, &why))
            check(false, why.c_str(), seed, screen.rows(), screen.cols());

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
