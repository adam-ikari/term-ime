#!/usr/bin/env bash
# Run the python e2e suites against a foreign-architecture binary through an
# emulator (qemu-user).
#
# NOT a gate: emulation changes timing, and several suites' readiness gates are
# tuned for native speed -- a failure here is a lead, not a verdict. The
# reproducible cross-arch gate is ctest under the emulator (see brain
# aarch64-cross-build-qemu for the aarch64 recipe and the measured limits).
#
# usage: tools/run-e2e-cross.sh <term-ime binary> <emulator> [emulator args...]
#                               [-- suite...]
#   tools/run-e2e-cross.sh /tmp/build-aarch64/term-ime \
#       qemu-aarch64-static -L /usr/aarch64-linux-gnu
#   tools/run-e2e-cross.sh ... -- test_candidate_paging
#
# The swap is an atomic rename, not a copy over the path (ETXTBSY while a
# leftover child holds it), like run-e2e-asan.sh: the backup lives in build/ so
# the restore rename stays on the same filesystem. If this run is SIGKILLed the
# trap cannot restore it, and build/.term-ime.release.<pid> is what to move back.
set -euo pipefail
cd "$(dirname "$0")/.."

if [ "$#" -lt 2 ]; then
    echo "usage: $0 <term-ime binary> <emulator> [emulator args...] [-- suite...]" >&2
    exit 1
fi
target=$1
shift

emu_args=()
suites=()
after_sep=0
for arg in "$@"; do
    if [ "$arg" = "--" ] && [ "$after_sep" -eq 0 ]; then
        after_sep=1
        continue
    fi
    if [ "$after_sep" -eq 1 ]; then
        suites+=("$arg")
    else
        emu_args+=("$arg")
    fi
done
if [ "${#emu_args[@]}" -eq 0 ]; then
    echo "missing emulator" >&2
    exit 1
fi
emulator=${emu_args[0]}
if [ ! -x "$target" ]; then
    echo "$target missing or not executable" >&2
    exit 1
fi
if ! command -v "$emulator" >/dev/null 2>&1; then
    echo "emulator $emulator not found" >&2
    exit 1
fi
target=$(cd "$(dirname "$target")" && pwd)/$(basename "$target")

backup="build/.term-ime.release.$$"
cp build/term-ime "$backup"
{
    echo '#!/usr/bin/env bash'
    printf 'exec '
    printf '%q ' "${emu_args[@]}"
    printf '%q "$@"\n' "$target"
} > build/.term-ime.cross
chmod +x build/.term-ime.cross
mv build/.term-ime.cross build/term-ime
restore() { mv "$backup" build/term-ime; }
trap restore EXIT

if [ "${#suites[@]}" -eq 0 ]; then
    ./tools/run-e2e.sh
else
    ./tools/run-e2e.sh "${suites[@]}"
fi
