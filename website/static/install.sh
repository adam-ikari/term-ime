#!/usr/bin/env bash
# term-ime installer — downloads a prebuilt binary from GitHub Releases.
#
# Fully static glibc build, zero runtime shared-library deps. x86_64 and aarch64.
#
# Usage (user install, no sudo):
#   curl -fsSL https://adam-ikari.github.io/term-ime/install.sh | bash
#   curl -fsSL https://adam-ikari.github.io/term-ime/install.sh | bash -s -- --version v1.0.0 --prefix ~/.local
#
# Usage (system install, requires sudo):
#   curl -fsSL https://adam-ikari.github.io/term-ime/install.sh | bash -s -- --prefix /usr/local
#
# Defaults: latest release, prefix ~/.local (no sudo needed).
set -euo pipefail

REPO="adam-ikari/term-ime"
# The default prefix needs HOME, but --prefix does not: leave it empty when
# HOME is unset and only complain after option parsing.
PREFIX=""
[[ -n "${HOME:-}" ]] && PREFIX="${HOME}/.local"
VERSION=""
SUDO=""
UNINSTALL=0

print_usage() {
    cat <<'EOF'
term-ime installer

Options:
  --version <tag>   Release tag to install (default: latest)
  --prefix <dir>    Install prefix (default: ~/.local — no sudo needed)
  --uninstall       Remove an installed copy (user config and learned data stay)
  -h, --help        Show this help

Install modes:
  User install (default):
    curl -fsSL .../install.sh | bash
    # Installs to ~/.local/bin/ti (term-ime is a compatibility alias) — no sudo needed

  System install:
    curl -fsSL .../install.sh | bash -s -- --prefix /usr/local
    # Installs to /usr/local/bin/ti (term-ime is a compatibility alias) — may need sudo
EOF
}

# Sets SUDO when the nearest existing ancestor of $1 is not writable. Done
# before creating anything: `mkdir -p` on a root-owned parent fails under
# `set -e` before a later writability check could run.
determine_sudo() {
    local probe="$1"
    while [[ ! -e "$probe" ]]; do
        probe="$(dirname "$probe")"
    done
    if [[ ! -w "$probe" ]]; then
        SUDO="sudo"
    fi
}

# The rc file this shell reads, or empty when it is neither bash nor zsh.
shell_rc() {
    if [[ -n "${ZSH_VERSION:-}" ]] || [[ "$SHELL" == */zsh ]]; then
        echo "${HOME:-}/.zshrc"
    elif [[ -n "${BASH_VERSION:-}" ]] || [[ "$SHELL" == */bash ]]; then
        echo "${HOME:-}/.bashrc"
    fi
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --version)
            # Non-empty, not merely present: --version "" fell through to
            # "resolve the latest release", which is the opposite of pinned.
            [[ -n "${2:-}" ]] || { echo "error: --version needs a value" >&2; exit 1; }
            VERSION="$2"; shift 2 ;;
        --prefix)
            # Non-empty: --prefix "" used to reach the HOME check below and
            # report "HOME is not set" even when HOME was set.
            [[ -n "${2:-}" ]] || { echo "error: --prefix needs a value" >&2; exit 1; }
            PREFIX="$2";  shift 2 ;;
        --uninstall) UNINSTALL=1; shift ;;
        -h|--help) print_usage; exit 0 ;;
        *) echo "Unknown option: $1" >&2; print_usage; exit 1 ;;
    esac
done

if [[ -z "$PREFIX" ]]; then
    echo "error: HOME is not set; pass --prefix <dir>" >&2
    exit 1
fi
# A trailing slash would make the PATH line differ between install and
# uninstall (and every path double-slashed); normalize once.
PREFIX="${PREFIX%/}"
[[ -n "$PREFIX" ]] || PREFIX="/"

# Uninstall: remove exactly what an install wrote -- the two binaries, the
# shared data and the PATH block this prefix added. The user's config and the
# learned dictionary under the XDG dirs are user data, not install output, so
# they stay (the message says where they are).
if [[ "$UNINSTALL" == "1" ]]; then
    determine_sudo "${PREFIX}/bin"
    echo ">> Uninstalling term-ime from ${PREFIX}"
    ${SUDO} rm -f "${PREFIX}/bin/ti" "${PREFIX}/bin/term-ime"
    ${SUDO} rm -rf "${PREFIX}/share/term-ime"
    entry="export PATH=\"${PREFIX}/bin:\$PATH\""
    # Either rc may hold it: the shell that installed need not be the one
    # running the uninstall.
    for rc in "${HOME:-}/.bashrc" "${HOME:-}/.zshrc"; do
        [[ -f "$rc" ]] || continue
        grep -qF "$entry" "$rc" || continue
        tmp="$(mktemp)"
        # Drop the export line plus the "# term-ime" header and blank line that
        # install.sh writes right before it; anything else in the file stays.
        awk -v want="$entry" '
            { line[NR] = $0 }
            END {
                for (i = 1; i <= NR; i++)
                    if (line[i] == want) {
                        drop[i] = 1
                        if (i > 1 && line[i-1] == "# term-ime") {
                            drop[i-1] = 1
                            if (i > 2 && line[i-2] == "") drop[i-2] = 1
                        }
                    }
                for (i = 1; i <= NR; i++) if (!drop[i]) print line[i]
            }' "$rc" > "$tmp"
        mv "$tmp" "$rc"
        echo ">> Removed ${PREFIX}/bin from PATH in ${rc}"
    done
    echo ">> Kept user data:"
    echo "   config:  ${XDG_CONFIG_HOME:-${HOME:-~}/.config}/term-ime"
    echo "   rime:    ${XDG_DATA_HOME:-${HOME:-~}/.local/share}/term-ime"
    exit 0
fi

# Pick an HTTP client up front, before anything needs the network.
#
# curl is the documented one, but wget is an equally good substitute and this
# script also runs on BusyBox-ish systems where only wget exists. Checking here
# beats letting it blow up later with a bare "curl: command not found" from
# inside a pipeline, where the real cause is invisible.
if command -v curl >/dev/null 2>&1; then
    fetch()    { curl -fsSL "$1"; }
    fetch_to() { curl -fsSL -o "$2" "$1"; }
elif command -v wget >/dev/null 2>&1; then
    fetch()    { wget -q -O - "$1"; }
    fetch_to() { wget -q -O "$2" "$1"; }
else
    echo "error: need curl or wget to download term-ime" >&2
    echo "     install one with your package manager, e.g.:" >&2
    echo "     apt install curl    # or: apk add curl / dnf install curl" >&2
    exit 1
fi

# Resolve latest version via the GitHub API if not pinned.
if [[ -z "$VERSION" ]]; then
    # The `|| true` is load-bearing, not noise. Under `set -euo pipefail` the
    # pipeline's non-zero status propagates into the assignment, and `set -e`
    # aborts the script right there — so without it the "could not determine"
    # branch below is unreachable in precisely the case it exists for: `grep`
    # exits 1 on no match, which is what a failed or unexpected API response
    # produces. The user then sees a bare `curl: (22) ... 403` and nothing else.
    VERSION="$(fetch "https://api.github.com/repos/${REPO}/releases/latest" \
        | grep -m1 '"tag_name"' | sed -E 's/.*"([^"]+)".*/\1/' || true)"
    if [[ -z "$VERSION" ]]; then
        echo "error: could not determine the latest release." >&2
        echo "       GitHub's API allows 60 unauthenticated requests per hour per IP," >&2
        echo "       so this is usually rate limiting (shared/NAT/CI IPs run out fast)." >&2
        echo "       Retry in a few minutes, or pin the version explicitly:" >&2
        echo "           curl -fsSL <this script's URL> | bash -s -- --version <tag>" >&2
        exit 1
    fi
fi
echo ">> Installing term-ime ${VERSION}"

# Detect arch. Prebuilt binaries: x86_64 and aarch64 (see release.yml matrix).
ARCH="$(uname -m)"
case "$ARCH" in
    x86_64|amd64)   ASSET_ARCH="linux-x86_64" ;;
    aarch64|arm64)  ASSET_ARCH="linux-aarch64" ;;
    *) echo "error: unsupported architecture: $ARCH (prebuilt binaries are x86_64/aarch64 only; build from source for other archs)" >&2; exit 1 ;;
esac

# Release tarballs are xz-compressed (.tar.xz) since v1.2.1 — ~24% smaller
# than the prior gzip archive. Extraction needs the `xz` binary (xz-utils),
# which is standard on Debian/Ubuntu/Fedora/Arch but absent on some minimal
# images (Alpine, BusyBox), so fail early with an actionable message.
if ! command -v xz >/dev/null 2>&1; then
    echo "error: 'xz' is required to extract the archive but was not found." >&2
    echo "       Install it: Debian/Ubuntu 'sudo apt install xz-utils'," >&2
    echo "       Fedora 'sudo dnf install xz', Alpine 'apk add xz'." >&2
    exit 1
fi

ASSET="term-ime-${ASSET_ARCH}.tar.xz"
# TERM_IME_DOWNLOAD_BASE lets CI / mirrors point at any HTTP(S) base holding
# the asset + .sha256 (default: the GitHub release for this version).
DOWNLOAD_BASE="${TERM_IME_DOWNLOAD_BASE:-https://github.com/${REPO}/releases/download/${VERSION}}"
URL="${DOWNLOAD_BASE}/${ASSET}"

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

echo ">> Downloading ${URL}"
fetch_to "$URL" "${TMP}/${ASSET}"

# Verify the checksum. A failure here is fatal, but distinguish the two cases:
# the sidecar genuinely not existing (older/mirror) is a soft skip, while a
# network error is NOT — otherwise one flaky TLS read silently downgrades an
# integrity check to nothing, which is exactly when you least want it.
SHA_URL="${URL}.sha256"
SHA_ERR="${TMP}/.sha_err"
if fetch_to "$SHA_URL" "${TMP}/${ASSET}.sha256" 2>"$SHA_ERR"; then
    echo ">> Verifying checksum"
    (cd "$TMP" && sha256sum -c "${ASSET}.sha256" --status)
elif grep -qiE '404|not found' "$SHA_ERR" 2>/dev/null; then
    echo "!! No checksum sidecar published for this asset; skipping verification"
elif [ "${TERM_IME_ALLOW_UNVERIFIED:-0}" = "1" ]; then
    echo "!! Checksum fetch failed and TERM_IME_ALLOW_UNVERIFIED=1; skipping verification" >&2
    cat "$SHA_ERR" >&2 || true
else
    echo "error: could not fetch the checksum sidecar:" >&2
    cat "$SHA_ERR" >&2 || true
    echo "!! Refusing to install unverified. Retry, or set TERM_IME_ALLOW_UNVERIFIED=1 to override." >&2
    exit 1
fi

echo ">> Extracting"
tar -xJf "${TMP}/${ASSET}" -C "$TMP"

# Find the binary inside the extracted dir. Primary name is the short command `ti`.
# `|| true` for the same reason as the version lookup above: if `find` itself
# errors, pipefail would abort before the empty-result check could explain it.
BIN="$(find "$TMP" -type f -name ti -perm -u+x | head -1 || true)"
if [[ -z "$BIN" ]]; then
    # Back-compat: older archives shipped the binary as `term-ime`.
    BIN="$(find "$TMP" -type f -name term-ime -perm -u+x | head -1 || true)"
fi
if [[ -z "$BIN" ]]; then
    echo "error: binary not found in archive" >&2
    exit 1
fi

# Install binary. Decide about sudo BEFORE creating anything (see
# determine_sudo): the documented system install (--prefix /usr/local) only
# worked because /usr/local/bin happened to exist.
determine_sudo "${PREFIX}/bin"
${SUDO} mkdir -p "${PREFIX}/bin"

${SUDO} install -m 0755 "$BIN" "${PREFIX}/bin/ti"
# `term-ime` kept as a compatibility alias for scripts/docs that predate the short command.
${SUDO} ln -sf ti "${PREFIX}/bin/term-ime"

# Install rime-data (shared data: schemas + essay.txt + dict) and translations.
EXTRACT_ROOT="$(dirname "$(dirname "$BIN")")"
SHARED_SRC="${EXTRACT_ROOT}/share/term-ime/rime-data"
if [[ -d "$SHARED_SRC" ]]; then
    DATA_DEST="${PREFIX}/share/term-ime/rime-data"
    ${SUDO} mkdir -p "$DATA_DEST"
    ${SUDO} cp -r "$SHARED_SRC"/* "$DATA_DEST/"
    echo ">> Installed rime-data to ${DATA_DEST}"
fi

# UI translation catalogs (data/translations/*.json). Without these the panel
# falls back to built-in strings and any newer key renders as its raw id.
TRANS_SRC="${EXTRACT_ROOT}/share/term-ime/translations"
if [[ -d "$TRANS_SRC" ]]; then
    TRANS_DEST="${PREFIX}/share/term-ime/translations"
    ${SUDO} mkdir -p "$TRANS_DEST"
    ${SUDO} cp -r "$TRANS_SRC"/* "$TRANS_DEST/"
    echo ">> Installed translations to ${TRANS_DEST}"
fi

# License texts. The binary statically links several third-party libraries and
# the rime-data ships LGPL-3.0/Apache-2.0 files, so an installed copy (not just
# the tarball) has to carry the grants and notices.
LIC_SRC="${EXTRACT_ROOT}/LICENSES"
LIC_DEST="${PREFIX}/share/term-ime"
if [[ -d "$LIC_SRC" ]]; then
    ${SUDO} mkdir -p "$LIC_DEST/LICENSES"
    ${SUDO} cp -r "$LIC_SRC"/* "$LIC_DEST/LICENSES/"
    # Project's own MIT license, the overall NOTICE and the third-party
    # manifest sit next to the binary, mirroring the tarball.
    for doc in LICENSE NOTICE THIRD-PARTY-LICENSES.md; do
        if [[ -f "${EXTRACT_ROOT}/${doc}" ]]; then
            ${SUDO} cp "${EXTRACT_ROOT}/${doc}" "$LIC_DEST/${doc}"
        fi
    done
    echo ">> Installed license texts to ${LIC_DEST}"
fi

# Ensure the install prefix is on PATH; if not, append to the user's shell rc.
BIN_DIR="${PREFIX}/bin"
case ":${PATH}:" in
    *":${BIN_DIR}:"*) ;;
    *)
        RC="$(shell_rc)"
        if [[ -n "$RC" && -d "${HOME:-}" ]]; then
            if grep -qF "export PATH=\"${BIN_DIR}:" "$RC" 2>/dev/null; then
                # Re-running the installer used to append the same block again:
                # the PATH check above sees this shell's PATH, not the rc's.
                echo ">> ${BIN_DIR} already on PATH in ${RC}"
            else
                # One grouped append rather than three separate ones: a shell rc is
                # read by every future shell, so a partially-written line (interrupted
                # mid-install) is worse than the trivial cost of one open().
                {
                    echo ""
                    echo "# term-ime"
                    echo "export PATH=\"${BIN_DIR}:\$PATH\""
                } >> "$RC"
                echo ">> Added ${BIN_DIR} to PATH in ${RC}"
            fi
            echo ">> Start a new shell or run: source ${RC}"
        else
            echo ">> Add to PATH manually: export PATH=\"${BIN_DIR}:\$PATH\""
        fi
        ;;
esac

INSTALLED="${BIN_DIR}/ti"
if [[ ":${PATH}:" == *":${BIN_DIR}:"* ]]; then INSTALLED="ti"; fi
echo ">> Installed: ${INSTALLED} (alias: term-ime)"

# Verify the installed binary matches the platform it was built for: the Linux
# package is fully static, so a dynamic dependency means something went wrong.
echo ">> Verifying binary..."
if ! command -v file >/dev/null 2>&1; then
    echo ">> 'file' not installed; skipping the static-link check"
else
    if ! file "${PREFIX}/bin/ti" | grep -q "statically linked"; then
        echo "!! WARNING: Binary does not appear to be fully statically linked."
        echo "!! This may indicate a build issue. Please report at:"
        echo "!! https://github.com/${REPO}/issues"
        echo "!!"
        echo "!! Dynamic dependencies detected:"
        ldd "${PREFIX}/bin/ti" 2>/dev/null || true
    fi
fi

echo ">> Run: ti"
