#!/usr/bin/env python3
"""Verify the `cmake --install` tree is self-contained and runnable.

The install target is one of the three distribution paths (Release tarball,
install.sh, cmake --install), and the only one nothing repeats automatically:
ci.yml's install-test covers the tarball installer. The install tree has been
checked by hand once (2026-10-10, brain install-target-incomplete), which does
not survive the next CMakeLists change.

What this checks, driving the installed binary in a PTY with a fresh HOME:

  1. `cmake --install` succeeds into a throwaway prefix.
  2. The binary resolves translations and rime data from <prefix>/bin/../share,
     read from its own log, and does NOT fall back to the build tree.
  3. Typing pinyin produces candidates (the bundled dictionary deployed).
  4. The quit chord exits 0.

Usage:
    python3 tools/verify-install-tree.py [build-dir] [--keep]
"""
import argparse
import fcntl
import os
import pty
import re
import select
import shutil
import struct
import subprocess
import sys
import tempfile
import termios
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ANSI = re.compile(rb"\x1b\[[0-9;?]*[a-zA-Z]")


def read_until(fd, buf, predicate, seconds):
    """Read from fd into buf until predicate(stripped text) or the deadline."""
    end = time.time() + seconds
    while time.time() < end:
        ready, _, _ = select.select([fd], [], [], 0.1)
        if not ready:
            if predicate(ANSI.sub(b"", buf)):
                return True
            continue
        try:
            chunk = os.read(fd, 65536)
        except OSError:
            break
        if not chunk:
            break
        buf += chunk
        if predicate(ANSI.sub(b"", buf)):
            return True
    return predicate(ANSI.sub(b"", buf))


def wait_log(home, needle, seconds):
    """Wait for a line containing `needle` in the app log; return the line."""
    log = Path(home) / ".cache" / "term-ime" / "term-ime.log"
    end = time.time() + seconds
    while time.time() < end:
        if log.exists():
            for line in log.read_text(errors="replace").splitlines():
                if needle in line:
                    return line
        time.sleep(0.1)
    return ""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("build_dir", nargs="?", default=str(ROOT / "build"))
    ap.add_argument("--prefix",
                    help="verify an existing install tree instead of running cmake --install "
                         "(e.g. the prefix install.sh just populated)")
    ap.add_argument("--keep", action="store_true", help="keep the prefix and HOME for debugging")
    args = ap.parse_args()

    binary = Path(args.build_dir) / "term-ime"
    if args.prefix is None and not binary.exists():
        print(f"FAIL: {binary} not built")
        return 1

    prefix = args.prefix or tempfile.mkdtemp(prefix="term-ime-install-")
    home = tempfile.mkdtemp(prefix="term-ime-install-home-")
    failures = 0

    def check(name, ok, detail=""):
        nonlocal failures
        print(f"  [{'PASS' if ok else 'FAIL'}] {name:<52} {detail[:90]}")
        if not ok:
            failures += 1

    try:
        if args.prefix is None:
            inst = subprocess.run(["cmake", "--install", args.build_dir, "--prefix", prefix],
                                  capture_output=True, text=True)
            check("cmake --install succeeds", inst.returncode == 0, inst.stderr.strip()[-90:])
        check("bin/term-ime installed", (Path(prefix) / "bin" / "term-ime").exists())
        # ti is the documented primary command; the tarball ships it and the
        # install tree must agree.
        check("bin/ti installed", (Path(prefix) / "bin" / "ti").exists())
        check("translations installed", (Path(prefix) / "share" / "term-ime" / "translations").is_dir())
        check("rime data installed", (Path(prefix) / "share" / "term-ime" / "rime-data").is_dir())
        # The binary statically links third-party code and ships LGPL/Apache
        # data: the licence texts must travel with the installed copy.
        check("LICENSE installed", (Path(prefix) / "share" / "term-ime" / "LICENSE").exists())
        licenses = Path(prefix) / "share" / "term-ime" / "LICENSES"
        check("LICENSES/ installed", licenses.is_dir() and any(licenses.iterdir()))
        rime = Path(prefix) / "share" / "term-ime" / "rime-data"
        check("rime-data per-file grants installed",
              (rime / "LICENSE").exists() and (rime / "LICENSE-schemas.txt").exists())

        pid, fd = pty.fork()
        if pid == 0:
            os.environ.update(
                HOME=home,
                XDG_CONFIG_HOME=os.path.join(home, ".config"),
                XDG_DATA_HOME=os.path.join(home, ".local", "share"),
                SHELL="/bin/sh",
                TERM="xterm-256color",
            )
            try:
                # Exec the documented short command, not the compatibility alias.
                os.execv(str(Path(prefix) / "bin" / "ti"),
                         [str(Path(prefix) / "bin" / "ti")])
            except Exception:
                os._exit(127)
        fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", 24, 80, 0, 0))

        ready = read_until(fd, b"", lambda t: b"[EN]" in t or "[拼]".encode() in t, 60)
        check("startup frame painted", ready)

        data_line = wait_log(home, "rime shared data dir:", 10)
        yes_line = wait_log(home, "I18n initialized with language:", 10)
        check("translations resolved from the install tree",
              f"{prefix}/bin/../share/term-ime/translations" in yes_line, yes_line[-90:])
        check("rime data resolved from the install tree",
              f"{prefix}/bin/../share/term-ime/rime-data" in data_line, data_line[-90:])
        check("no fallback to the build tree",
              str(ROOT / "build" / "share" / "rime-data") not in data_line)

        try:
            os.write(fd, b"\x01 ")  # Ctrl+A Space -> Chinese
            time.sleep(0.5)
            os.write(fd, b"nihao")
        except OSError:
            pass
        got_candidates = read_until(fd, b"", lambda t: "你好".encode() in t, 10)
        check("pinyin produces candidates", got_candidates)

        try:
            os.write(fd, b"\x01\x03")  # quit chord
        except OSError:
            pass
        status = None
        end = time.time() + 10
        while time.time() < end:
            wpid, st = os.waitpid(pid, os.WNOHANG)
            if wpid == pid:
                status = os.WEXITSTATUS(st) if os.WIFEXITED(st) else -os.WTERMSIG(st)
                break
            time.sleep(0.05)
        if status is None:
            os.kill(pid, 9)
            os.waitpid(pid, 0)
        check("quit chord exits 0", status == 0, f"status={status}")
    finally:
        if not args.keep:
            if args.prefix is None:
                shutil.rmtree(prefix, ignore_errors=True)
            shutil.rmtree(home, ignore_errors=True)
        else:
            print(f"kept: prefix={prefix} home={home}")

    print("PASS" if failures == 0 else f"FAIL ({failures})")
    return 0 if failures == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
