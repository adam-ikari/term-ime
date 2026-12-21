#!/usr/bin/env bash
# Regression test for tools/pack-release.sh: same content + refreshed mtimes
# must produce the same archive hash, and the archive must extract back to the
# tree that was packed.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

mkdir -p "$work/dist/term-ime/bin" "$work/dist/term-ime/share/term-ime/rime-data"
printf 'binary\n' > "$work/dist/term-ime/bin/ti"
chmod +x "$work/dist/term-ime/bin/ti"
printf 'schema\n' > "$work/dist/term-ime/share/term-ime/rime-data/a.yaml"

# The interface itself: --help succeeds, missing args and a dist without
# term-ime/ fail instead of producing a half-empty archive.
"$root/tools/pack-release.sh" --help | grep -q "usage:" || {
    echo "FAIL: --help does not print usage"
    exit 1
}
"$root/tools/pack-release.sh" --help | grep -q "pack-release.sh x86_64 dist out" || {
    echo "FAIL: --help does not show an example"
    exit 1
}
if "$root/tools/pack-release.sh" >/dev/null 2>&1; then
    echo "FAIL: no arguments must exit non-zero"
    exit 1
fi
mkdir -p "$work/empty-dist"
if "$root/tools/pack-release.sh" x86_64 "$work/empty-dist" "$work/out3" 1700000000 >/dev/null 2>&1; then
    echo "FAIL: a dist without term-ime/ must exit non-zero"
    exit 1
fi
if "$root/tools/pack-release.sh" x86_64 "$work/dist" "$work/out3" not-a-timestamp >/dev/null 2>&1; then
    echo "FAIL: a non-numeric epoch must exit non-zero"
    exit 1
fi

epoch=1700000000
"$root/tools/pack-release.sh" x86_64 "$work/dist" "$work/out1" "$epoch" >/dev/null
# A rebuild copies the tree again: every mtime changes, the content does not.
# Sleep first: tar stores whole seconds, so a touch in the same second as the
# first pack would leave the mtimes unchanged and the test could not tell a
# deterministic pack from a plain one (mutation check: plain tar passed).
sleep 1.1
find "$work/dist" -exec touch {} +
"$root/tools/pack-release.sh" x86_64 "$work/dist" "$work/out2" "$epoch" >/dev/null

sidecar="$work/out1/term-ime-linux-x86_64.tar.xz.sha256"
h1=$(cut -d' ' -f1 "$sidecar")
h2=$(cut -d' ' -f1 "$work/out2/term-ime-linux-x86_64.tar.xz.sha256")
if [ "$h1" != "$h2" ]; then
    echo "FAIL: pack is not reproducible: $h1 != $h2"
    exit 1
fi
# The sidecar must name the archive by its bare basename: install.sh runs
# `sha256sum -c` from inside the extraction dir, so any directory prefix makes
# the published installer fail (the "out/" prefix did exactly that).
expected="$(cut -d' ' -f1 "$sidecar")  term-ime-linux-x86_64.tar.xz"
[ "$(cat "$sidecar")" = "$expected" ] || {
    echo "FAIL: sidecar is not '<hash>  <basename>': $(cat "$sidecar")"
    exit 1
}

mkdir "$work/x"
tar -xJf "$work/out1/term-ime-linux-x86_64.tar.xz" -C "$work/x"
cmp "$work/x/term-ime/bin/ti" "$work/dist/term-ime/bin/ti"
cmp "$work/x/term-ime/share/term-ime/rime-data/a.yaml" \
    "$work/dist/term-ime/share/term-ime/rime-data/a.yaml"

echo "PASS: reproducible pack ($h1)"
