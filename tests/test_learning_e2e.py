#!/usr/bin/env python3
"""A candidate the user picks must rank higher after a restart.

The IME learns from selections into a leveldb userdb under the rime user data
dir. Nothing in the suite ever restarted the app, so that persistence (and the
fact both bundled schemas share one dictionary) had no coverage at all.

Case 1 keeps the config identical across the restart. Case 2 turns the fuzzy
schema off, picks a word, then restarts with it on: the fuzzy schema is a
different schema file but the same luna_pinyin dictionary, so the learned
weight must carry over.
"""
import fcntl
import json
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
ALL_FUZZY = ["zh_z", "n_l", "r", "hu_f", "nose"]
RESULTS = []


def check(name, ok, detail=""):
    RESULTS.append((name, bool(ok)))
    print("  [%s] %-48s %s" % ("PASS" if ok else "FAIL", name, detail[:70]), flush=True)


class Session:
    def __init__(self, home, config):
        cfg_dir = os.path.join(home, ".config", "term-ime")
        os.makedirs(cfg_dir, exist_ok=True)
        with open(os.path.join(cfg_dir, "config.json"), "w") as f:
            json.dump(config, f)
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.environ.update(
                HOME=home,
                XDG_CONFIG_HOME=os.path.join(home, ".config"),
                XDG_DATA_HOME=os.path.join(home, ".local", "share"),
                TERM="xterm-256color",
                SHELL="/bin/sh",
            )
            os.execv(BIN, [BIN])
            os._exit(127)
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack("HHHH", 30, 140, 0, 0))
        fcntl.fcntl(self.fd, fcntl.F_SETFL,
                    fcntl.fcntl(self.fd, fcntl.F_GETFL) | os.O_NONBLOCK)

    def read(self, seconds):
        out = b""
        end = time.time() + seconds * TIMEOUT_SCALE
        while time.time() < end:
            if select.select([self.fd], [], [], 0.1)[0]:
                try:
                    out += os.read(self.fd, 65536)
                except OSError:
                    break
        return out

    def wait_for(self, pattern, seconds=60):
        rx = re.compile(pattern if isinstance(pattern, bytes) else pattern.encode())
        buf = b""
        end = time.time() + seconds * TIMEOUT_SCALE
        while time.time() < end:
            buf += self.read(0.2)
            if rx.search(ANSI.sub(b"", buf)):
                return True
        return False

    def send(self, data):
        try:
            os.write(self.fd, data)
        except OSError:
            pass

    def candidates(self, seconds=2.5):
        """Type nihao and return the candidate texts on the bar, in order."""
        self.wait_for(r"\[EN\]|\[拼\]")
        self.send(b"\x01 ")  # Chinese mode
        self.wait_for(r"\[拼\]", seconds=15)
        self.send(b"nihao")
        text = ANSI.sub(b"", self.read(seconds)).decode("utf-8", "replace")
        line = next((l for l in text.splitlines() if "[" in l and "拼" in l), "")
        return re.findall(r"\d\.([^\s\[]+)", line)

    def close(self):
        self.send(b"\x01\x03")  # quit chord: the userdb is saved on clean exit
        end = time.time() + 10 * TIMEOUT_SCALE
        while time.time() < end:
            try:
                wpid, _ = os.waitpid(self.pid, os.WNOHANG)
            except ChildProcessError:
                break
            if wpid == self.pid:
                break
            time.sleep(0.1)
        else:
            os.kill(self.pid, signal.SIGKILL)
            os.waitpid(self.pid, 0)
        try:
            os.close(self.fd)
        except OSError:
            pass


def pick_and_restart(home, config_a, config_b, choice=None, wanted=None):
    """Pick a candidate under config_a, restart under config_b.

    Returns (before, after, picked, rank_after): the two candidate lists, the
    word that was picked, and its 1-based rank after the restart (None if the
    word is gone).
    """
    s = Session(home, config_a)
    before = s.candidates()
    if wanted is not None:
        choice = before.index(wanted) + 1 if wanted in before else None
    picked = before[choice - 1] if choice and len(before) >= choice else None
    if picked:
        s.send(str(choice).encode())
        s.read(1.0)
    s.close()

    s = Session(home, config_b)
    after = s.candidates()
    s.close()
    rank_after = after.index(picked) + 1 if picked and picked in after else None
    return before, after, picked, rank_after


def main():
    if not os.path.exists(BIN):
        print("ERROR: %s not found" % BIN)
        return 1
    home = tempfile.mkdtemp(prefix="learn-e2e-")
    try:
        # Case 1: same config on both runs. Pick the 5th candidate; without
        # learning it keeps that rank, with it it should be near the top.
        before, after, picked, rank = pick_and_restart(home, {}, {}, choice=5)
        check("same config: at least 5 candidates", picked is not None, str(before[:5]))
        check("same config: picked word ranks in the top 3 after restart",
              rank is not None and rank <= 3, "picked=%s rank=%s" % (picked, rank))
        print("    run 1:", before[:9])
        print("    run 2:", after[:9])

        # Case 2: pick with the fuzzy schema off, restart with it on. Different
        # schema file, same dictionary/userdb -- the weight must carry.
        shutil.rmtree(home, ignore_errors=True)
        home = tempfile.mkdtemp(prefix="learn-e2e-")
        before, after, picked, rank = pick_and_restart(
            home, {"fuzzy_groups": []}, {"fuzzy_groups": ALL_FUZZY}, wanted="拟好")
        check("cross schema: the wanted word was on the first page", picked == "拟好", str(before[:9]))
        check("cross schema: picked word ranks in the top 3 after restart",
              rank is not None and rank <= 3, "picked=%s rank=%s" % (picked, rank))
        print("    run 1 (fuzzy off):", before[:9])
        print("    run 2 (fuzzy on): ", after[:9])
    finally:
        shutil.rmtree(home, ignore_errors=True)

    passed = sum(1 for _, ok in RESULTS if ok)
    print("\n===== %d/%d PASS =====" % (passed, len(RESULTS)))
    for name, ok in RESULTS:
        if not ok:
            print("  FAILED:", name)
    return 0 if passed == len(RESULTS) else 1


if __name__ == "__main__":
    sys.exit(main())
