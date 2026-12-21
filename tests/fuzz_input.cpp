// Deterministic fuzzer for the keyboard InputProcessor state machine.
//
// InputProcessor turns a byte stream into (forwarded bytes | toggle | state),
// with an escape-sequence buffer in between. Its bugs are historically the
// expensive ones (a torn sequence committed half-typed pinyin, a stale lone ESC
// landed in the shell's line, the quit chord was lost inside a CSI), so the
// stream here is biased toward ESC, CSI punctuation, SS3, Ctrl+A and the
// bytes that terminate a sequence.
//
// Invariants after every byte:
//   - lone_escape() implies in_escape()
//   - forward implies non-empty data; toggle carries no data
//   - the escape buffer stays bounded (the SM caps it at ~256 bytes)
// After the stream:
//   - '~' terminates every escape state, so in_escape() must be false
//   - from Normal, Ctrl+A Space must toggle
//
//   ./fuzz-input [cases] [seed-base] [bytes-per-case]
//
// Run it under the sanitizer build for the memory-safety half.

#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "core/input_processor.hpp"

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

void run_case(uint64_t seed, int bytes) {
    InputProcessor proc;
    Rng rng{seed ? seed : 1};

    static const uint8_t interesting[] = {
        0x1b, '[', 'O', '~', 'A', 'H', 'm', ';', '?', 0x01, ' ', 's',
        0x03, 0x04, 0x1a, 0x7f, 0x00, 0x9b, 0xff, '0', '7',
    };

    for (int i = 0; i < bytes; ++i) {
        uint8_t b;
        switch (rng.below(10)) {
            case 0:
            case 1:
            case 2:
            case 3:
                b = interesting[rng.below(sizeof(interesting))];
                break;
            case 4:
                b = 0x1b;
                break;
            case 5:
                b = 0x01;  // chord prefix
                break;
            default:
                b = static_cast<uint8_t>(rng.next());
                break;
        }
        const input_sm::Result r = proc.process(b);
        check(!proc.lone_escape() || proc.in_escape(), "lone implies in_escape", seed);
        check(!r.forward || !r.data.empty(), "forward carries data", seed);
        check(!r.toggle_mode || r.data.empty(), "toggle carries no data", seed);
        check(r.data.size() <= 300, "escape buffer bounded", seed);
        if (failures)
            return;
    }

    // '~' is a CSI final and an ordinary byte everywhere else, so every state
    // (Normal, Escape, EscapeCSI incl. SS3, Prefix) returns to Normal.
    (void)proc.process('~');
    check(!proc.in_escape(), "escape state flushed by '~'", seed);
    if (failures)
        return;

    // From Normal the chord prefix plus Space is the mode toggle.
    (void)proc.process(0x01);
    const input_sm::Result toggle = proc.process(' ');
    check(toggle.toggle_mode, "Ctrl+A Space toggles", seed);
}

}  // namespace

int main(int argc, char** argv) {
    const int cases = argc > 1 ? std::atoi(argv[1]) : 300;
    const uint64_t base = argc > 2 ? static_cast<uint64_t>(std::strtoull(argv[2], nullptr, 10)) : 1;
    const int bytes = argc > 3 ? std::atoi(argv[3]) : 5000;

    for (int i = 0; i < cases; ++i) {
        run_case(base + static_cast<uint64_t>(i), bytes);
        if (failures)
            break;
    }

    if (failures) {
        std::fprintf(stderr, "fuzz-input: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("fuzz-input: %d cases clean\n", cases);
    return 0;
}
