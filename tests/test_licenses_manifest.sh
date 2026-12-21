#!/usr/bin/env bash
# THIRD-PARTY-LICENSES.md must name every file in LICENSES/: the manifest is
# what a customer reads, the directory is what actually ships, and they drift
# apart the moment one is updated without the other.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
manifest="$root/THIRD-PARTY-LICENSES.md"
[ -f "$manifest" ] || { echo "FAIL: $manifest missing"; exit 1; }

missing=0
for f in "$root"/LICENSES/*.txt; do
    name=$(basename "$f")
    if ! grep -qF "$name" "$manifest"; then
        echo "FAIL: $name is not named in THIRD-PARTY-LICENSES.md"
        missing=1
    fi
done
[ "$missing" -eq 0 ] || exit 1

# And the other direction: a manifest entry that no longer ships is stale.
for name in $(grep -o 'LICENSES/[A-Za-z0-9._-]*\.txt' "$manifest" | sed 's|LICENSES/||' | sort -u); do
    if [ ! -f "$root/LICENSES/$name" ]; then
        echo "FAIL: THIRD-PARTY-LICENSES.md names $name but LICENSES/$name does not exist"
        exit 1
    fi
done

echo "PASS: manifest and LICENSES/ agree"
