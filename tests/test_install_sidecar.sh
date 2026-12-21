#!/usr/bin/env bash
# install.sh must accept the sidecar format tools/pack-release.sh writes
# ("<hash>  <basename>"): it verifies from inside the extraction dir with
# `sha256sum -c`. Regression for the "out/" prefix that broke every fresh
# install from the manually published v1.3.1 until it was fixed.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

mkdir -p "$work/dist/term-ime/bin" "$work/dist/term-ime/share/term-ime/rime-data" \
         "$work/dist/term-ime/share/term-ime/translations" "$work/dist/term-ime/LICENSES" \
         "$work/home"
printf '#!/bin/sh\necho fake ti\n' > "$work/dist/term-ime/bin/ti"
chmod +x "$work/dist/term-ime/bin/ti"
ln -sf ti "$work/dist/term-ime/bin/term-ime"
printf 'schema\n' > "$work/dist/term-ime/share/term-ime/rime-data/a.yaml"
printf '{}\n' > "$work/dist/term-ime/share/term-ime/translations/zh-CN.json"
printf 'MIT\n' > "$work/dist/term-ime/LICENSE"
printf 'LGPL\n' > "$work/dist/term-ime/LICENSES/LGPL-3.0.txt"

# The sidecar comes from the packer itself: that is the format install.sh eats.
"$root/tools/pack-release.sh" x86_64 "$work/dist" "$work/release" 1700000000 >/dev/null

install_into() { # install_into <prefix> <log>
    HOME="$work/home" SHELL=/bin/bash TERM_IME_DOWNLOAD_BASE="file://$work/release" \
        bash "$root/website/static/install.sh" --version v0.0.0-test --prefix "$1" \
        >"$2" 2>&1
}

if ! install_into "$work/prefix" "$work/install.log"; then
    echo "FAIL: install.sh rejected the packed sidecar"
    tail -20 "$work/install.log"
    exit 1
fi
[ -x "$work/prefix/bin/ti" ] || { echo "FAIL: ti not installed"; exit 1; }
[ -L "$work/prefix/bin/term-ime" ] || { echo "FAIL: term-ime alias missing"; exit 1; }

# Negative: the old prefixed form must be rejected, not silently skipped.
# Rewritten unconditionally -- a sed on the basename quietly did nothing (and
# then the case "passed") once the sidecar held an absolute path instead.
hash=$(cut -d' ' -f1 "$work/release/term-ime-linux-x86_64.tar.xz.sha256")
printf '%s  out/term-ime-linux-x86_64.tar.xz\n' "$hash" \
    > "$work/release/term-ime-linux-x86_64.tar.xz.sha256"
if install_into "$work/prefix2" "$work/install2.log"; then
    echo "FAIL: install.sh accepted a sidecar naming out/<archive>"
    exit 1
fi
[ ! -e "$work/prefix2/bin/ti" ] || { echo "FAIL: installed despite a failed check"; exit 1; }

# Negative: a sidecar that names a file which does not exist must abort too.
printf '%s  some-other-archive.tar.xz\n' "$hash" \
    > "$work/release/term-ime-linux-x86_64.tar.xz.sha256"
if install_into "$work/prefix3" "$work/install3.log"; then
    echo "FAIL: install.sh accepted a sidecar naming a missing file"
    exit 1
fi

# Negative: a wrong hash is the integrity guarantee itself -- it must abort.
printf '%064d  term-ime-linux-x86_64.tar.xz\n' 0 \
    > "$work/release/term-ime-linux-x86_64.tar.xz.sha256"
if install_into "$work/prefix4" "$work/install4.log"; then
    echo "FAIL: install.sh accepted a wrong checksum"
    exit 1
fi
[ ! -e "$work/prefix4/bin/ti" ] || { echo "FAIL: installed despite a bad hash"; exit 1; }

echo "PASS: install.sh verifies the packed sidecar and rejects a prefixed name"
