#!/usr/bin/env python3
"""IME round trip in the shells people actually run.

Every other suite pins SHELL=/bin/sh. bash's readline and zsh's ZLE drive the
same PTY with different escape sequences, so a regression there would only
show up for real users. Each shell gets a fresh HOME: type nihao, select the
first candidate, press Enter, and the shell must try to execute 你好 (which
fails as "command not found" -- that is the observable that the committed text
really reached the line editor).
"""
import fcntl
import os
import pty
import re
import select
import shutil
import signal
import struct
import sys
import tempfile
import termios
import time

BIN = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "build", "term-ime")
ANSI = re.compile(rb"\x1b\[[0-9;?]*[a-zA-Z]")
TIMEOUT_SCALE = float(os.environ.get("TERM_IME_E2E_TIMEOUT_SCALE", "1"))
RESULTS = []


def check(name, ok, detail=""):
    RESULTS.append((name, bool(ok)))
    print("  [%s] %-48s %s" % ("PASS" if ok else "FAIL", name, detail[:70]), flush=True)


def run_shell(shell):
    home = tempfile.mkdtemp(prefix="shell-e2e-")
    # zsh runs its new-user wizard on a fresh HOME unless an rc exists.
    for rc in (".zshrc", ".zprofile", ".bashrc", ".profile"):
        open(os.path.join(home, rc), "w").close()
    pid, fd = pty.fork()
    if pid == 0:
        os.environ.update(HOME=home, XDG_CONFIG_HOME=home + "/.config",
                          XDG_DATA_HOME=home + "/.local/share",
                          TERM="xterm-256color", SHELL=shell)
        os.execv(BIN, [BIN])
        os._exit(127)
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", 30, 120, 0, 0))
    fcntl.fcntl(fd, fcntl.F_SETFL, fcntl.fcntl(fd, fcntl.F_GETFL) | os.O_NONBLOCK)

    def read(seconds):
        out = b""
        end = time.time() + seconds * TIMEOUT_SCALE
        while time.time() < end:
            if select.select([fd], [], [], 0.1)[0]:
                try:
                    out += os.read(fd, 65536)
                except OSError:
                    break
        return out

    try:
        # Ready gate: the bar paints before the first rime deploy finishes and
        # keys sent in that window are dropped, so retry an Enter until the
        # shell answers with a second prompt.
        buf = read(20)
        for _ in range(60):
            os.write(fd, b"\r")
            buf += read(0.5)
            if ANSI.sub(b"", buf).count(b"$") >= 2:
                break
        os.write(fd, b"\x01 ")  # Chinese mode
        buf = read(0.8)
        os.write(fd, b"nihao")
        buf += read(1.5)
        text = ANSI.sub(b"", buf).decode("utf-8", "replace")
        showed = "你好" in text
        os.write(fd, b"1")      # select the first candidate
        read(0.8)
        os.write(fd, b"\r")     # execute the committed text
        text = ANSI.sub(b"", read(3.0)).decode("utf-8", "replace")
        executed = "你好" in text and ("not found" in text or "未找到" in text)
        os.write(fd, b"\x01\x03")
        return showed, executed
    finally:
        end = time.time() + 8
        while time.time() < end:
            try:
                wpid, _ = os.waitpid(pid, os.WNOHANG)
            except ChildProcessError:
                break
            if wpid == pid:
                break
            time.sleep(0.1)
        else:
            os.kill(pid, signal.SIGKILL)
            os.waitpid(pid, 0)
        try:
            os.close(fd)
        except OSError:
            pass
        shutil.rmtree(home, ignore_errors=True)


def main():
    if not os.path.exists(BIN):
        print("ERROR: %s not found" % BIN)
        return 1
    for shell in ("/bin/sh", "/bin/bash", "/bin/zsh"):
        if not os.path.exists(shell):
            print("  [SKIP] %s not installed" % shell)
            continue
        print(">> %s" % shell, flush=True)
        showed, executed = run_shell(shell)
        check("%s: candidate bar shows 你好" % shell, showed)
        check("%s: committed text reached the line editor" % shell, executed)

    passed = sum(1 for _, ok in RESULTS if ok)
    print("\n===== %d/%d PASS =====" % (passed, len(RESULTS)))
    for name, ok in RESULTS:
        if not ok:
            print("  FAILED:", name)
    return 0 if passed == len(RESULTS) else 1


if __name__ == "__main__":
    sys.exit(main())
