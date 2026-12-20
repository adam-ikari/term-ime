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

arch=${1:?usage: pack-release.sh <arch> <dist-dir> <out-dir> [epoch]}
dist=${2:?dist dir}
out=${3:?output dir}
epoch=${4:-$(git -C "$(dirname "$0")/.." log -1 --format=%ct)}

name="term-ime-linux-${arch}.tar.xz"
mkdir -p "$out"
tar --sort=name --mtime="@${epoch}" --owner=0 --group=0 --numeric-owner \
    -cJf "${out}/${name}" -C "$dist" term-ime
# The sidecar must name the archive by its BASENAME: install.sh verifies it
# from inside the extraction dir (sha256sum -c), so an "out/" prefix made the
# published installer fail with "No such file or directory".
(cd "$out" && sha256sum "$name" > "${name}.sha256")
echo "packed ${out}/${name}"
