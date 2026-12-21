#!/usr/bin/env bash
# Pack the release tarball reproducibly.
#
#   tools/pack-release.sh <arch> <dist-dir> <out-dir> [epoch]
#
# <dist-dir> holds the `term-ime/` tree that goes into the archive (bin,
# share, LICENSE, ...). The archive is deterministic: entries sorted, mtime
# pinned to the commit time (or <epoch>), owner/group 0. Without that tar
# records the copy step's mtimes, and two packs of the same content differed
# (verified: da54e761 vs 0020d649; with the flags both are 64c6909a).
#
# Writes <out-dir>/term-ime-linux-<arch>.tar.xz and its .sha256 sidecar.
set -euo pipefail

usage() {
    cat <<'EOF'
usage: pack-release.sh <arch> <dist-dir> <out-dir> [epoch]

Packs <dist-dir>/term-ime into <out-dir>/term-ime-linux-<arch>.tar.xz and
writes a .sha256 sidecar next to it. The archive is reproducible: entries
sorted, mtime pinned to [epoch] (default: the repository's last commit
time), owner/group 0.

  -h, --help    show this help

examples:
  tools/pack-release.sh x86_64 dist out
  tools/pack-release.sh aarch64 dist-arm /tmp/release 1700000000
EOF
}

case "${1:-}" in
    -h|--help) usage; exit 0 ;;
esac

if [[ $# -lt 3 ]]; then
    usage >&2
    exit 1
fi

arch=$1
dist=$2
out=$3
epoch=${4:-$(git -C "$(dirname "$0")/.." log -1 --format=%ct)}

if [[ ! -d "${dist}/term-ime" ]]; then
    echo "error: ${dist}/term-ime does not exist (expected the unpacked release tree)" >&2
    exit 1
fi
if [[ ! "$epoch" =~ ^[0-9]+$ ]]; then
    echo "error: epoch must be a unix timestamp, got '${epoch}'" >&2
    exit 1
fi

name="term-ime-linux-${arch}.tar.xz"
mkdir -p "$out"
tar --sort=name --mtime="@${epoch}" --owner=0 --group=0 --numeric-owner \
    -cJf "${out}/${name}" -C "$dist" term-ime
# The sidecar must name the archive by its BASENAME: install.sh verifies it
# from inside the extraction dir (sha256sum -c), so an "out/" prefix made the
# published installer fail with "No such file or directory".
(cd "$out" && sha256sum "$name" > "${name}.sha256")
echo "packed ${out}/${name}"
