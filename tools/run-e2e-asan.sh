#!/usr/bin/env bash
# Run the python e2e suites against the ASan+UBSan build.
#
# NOT a gate. The sanitizer gate is ctest on build-asan: ASan makes startup
# slow enough that some suites' readiness gates time out, and
# test_fuzzy_pinyin can outlast a reasonable run cap. Use this to inspect one
# interaction by hand, not to decide whether a change is good.
#
# The swap is an atomic rename, not a copy over the path: overwriting
# build/term-ime in place fails with ETXTBSY while a leftover child still
# holds it. The backup lives in build/ so the restore rename stays on the
# same filesystem; if this run is SIGKILLed the trap cannot restore it, and
# build/.term-ime.release.<pid> is what to move back.
set -euo pipefail
cd "$(dirname "$0")/.."

if [ ! -x build-asan/term-ime ]; then
    echo "build-asan/term-ime missing: configure and build the sanitizer tree first" >&2
    exit 1
fi

backup="build/.term-ime.release.$$"
cp build/term-ime "$backup"
cp build-asan/term-ime build/.term-ime.asan
mv build/.term-ime.asan build/term-ime
restore() { mv "$backup" build/term-ime; }
trap restore EXIT

ASAN_OPTIONS=detect_leaks=1:abort_on_error=1 \
UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
    ./tools/run-e2e.sh "$@"
