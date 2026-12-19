#!/usr/bin/env bash
# Line coverage of src/ from the CTest suite, in an instrumented build tree.
#
# The e2e (and tmux) layers are not part of this number: they drive the real
# binary, not the gtest processes, so Renderer/App show up as uncovered here by
# design. Read the table per file -- a low number on a unit-testable module is
# the signal to add tests there.
#
# usage: tools/coverage.sh [build-dir]   (default: /tmp/term-ime-coverage)
set -euo pipefail
cd "$(dirname "$0")/.."

build=${1:-/tmp/term-ime-coverage}

if ! command -v gcovr >/dev/null 2>&1; then
    echo "gcovr not found: pip install gcovr (or use lcov/genhtml)" >&2
    exit 1
fi

cmake -S . -B "$build" -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_C_FLAGS="--coverage -O0" \
    -DCMAKE_CXX_FLAGS="--coverage -O0" \
    -DCMAKE_EXE_LINKER_FLAGS="--coverage"
cmake --build "$build" -j"$(nproc)"

# Run the tests but keep going on failure: the coverage table is exactly what
# tells you where the missing test is. The exit status is still reported.
status=0
ctest --test-dir "$build" -j"$(nproc)" --output-on-failure || status=$?

gcovr -r . --filter 'src/' "$build" --txt-metric line
exit "$status"
