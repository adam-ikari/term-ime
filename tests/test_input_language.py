#!/usr/bin/env python3
"""The input-language row must actually switch language and persist it.

The language machinery (LanguageManager, the on_language_change callback) was
implemented long before any UI could reach it. This drives the real binary with
two configured languages and checks the two observable effects: the rime schema
selection logged by the callback, and the saved config.
"""
import fcntl
import json
import os
import pty
import re
import select
import shutil
import struct
import sys
import tempfile
import termios
import time

BIN = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "build", "term-ime")

RESULTS = []


def check(name, ok, detail=""):
    RESULTS.append((name, bool(ok)))
    print("  [%s] %-48s %s" % ("PASS" if ok else "FAIL", name, detail[:70]), flush=True)


class Session:
    def __init__(self, config):
        self.home = tempfile.mkdtemp(prefix="lang-")
        cfg_dir = os.path.join(self.home, ".config", "term-ime")
        os.makedirs(cfg_dir, exist_ok=True)
        with open(os.path.join(cfg_dir, "config.json"), "w") as f:
            json.dump(config, f)
        env = dict(
            os.environ,
            HOME=self.home,
            XDG_CONFIG_HOME=os.path.join(self.home, ".config"),
            XDG_DATA_HOME=os.path.join(self.home, ".local", "share"),
            SHELL="/bin/sh",
            TERM="xterm-256color",
        )
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            try:
                os.execvpe(BIN, [BIN], env)
            except Exception:
                os._exit(127)
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack("HHHH", 30, 140, 0, 0))
        flags = fcntl.fcntl(self.fd, fcntl.F_GETFL)
        fcntl.fcntl(self.fd, fcntl.F_SETFL, flags | os.O_NONBLOCK)

    def wait_for(self, pattern, seconds=120.0):
        rx = re.compile(pattern)
        buf = b""
        end = time.time() + seconds
        while time.time() < end:
            ready, _, _ = select.select([self.fd], [], [], 0.1)
            if not ready:
                continue
            try:
                chunk = os.read(self.fd, 65536)
            except BlockingIOError:
                continue
            except OSError:
                break
            if not chunk:
                break
            buf += chunk
            if rx.search(buf):
                return True, buf
        return False, buf

    def send(self, data):
        try:
            os.write(self.fd, data)
        except OSError:
            pass

    def close(self):
        try:
            os.kill(self.pid, 9)
            os.waitpid(self.pid, 0)
        except Exception:
            pass
        try:
            os.close(self.fd)
        except OSError:
            pass
        shutil.rmtree(self.home, ignore_errors=True)


def wait_file(path, needle, seconds=5.0):
    end = time.time() + seconds
    while time.time() < end:
        try:
            with open(path, encoding="utf-8", errors="replace") as f:
                text = f.read()
            if needle in text:
                return text
        except OSError:
            pass
        time.sleep(0.1)
    return ""


def main():
    if not os.path.exists(BIN):
        print(f"Error: {BIN} not found")
        return 1

    config = {
        "languages": [
            {"id": "zh-Hans", "name": "简体中文", "schema": "luna_pinyin_simp", "enabled": True},
            {"id": "zh-Hant", "name": "繁體中文", "schema": "luna_pinyin", "enabled": True},
        ],
        "active_language": "zh-Hans",
        "log_level": "info",
    }
    s = Session(config)
    try:
        ok, _ = s.wait_for(rb"\^A")
        check("ready", ok)
        s.send(b"\x01s")  # open settings
        ok, _ = s.wait_for("界面语言".encode(), seconds=15.0)
        check("settings opened", ok)
        s.send(b"j")  # ui language -> input language
        time.sleep(0.3)
        s.send(b"l")  # next input language (zh-Hans -> zh-Hant)
        ok, _ = s.wait_for("繁體中文".encode(), seconds=10.0)
        check("row shows the second language", ok)
        s.send(b"\x1b")  # close (saves)

        # Switching the schema deploys synchronously and can take far longer
        # than a few seconds on a loaded machine; the save on panel close is
        # queued behind it. Both waits poll, so a larger bound costs nothing on
        # a fast run and stops the loaded-run flake (2/24 in an 8-way stress).
        log = wait_file(os.path.join(s.home, ".cache", "term-ime", "term-ime.log"),
                        "Language changed to", seconds=30.0)
        check("engine callback ran", "Language changed to: 繁體中文" in log and "luna_pinyin" in log,
              next((l for l in log.splitlines() if "Language changed" in l), "")[-70:])

        cfg = wait_file(os.path.join(s.home, ".config", "term-ime", "config.json"), "zh-Hant",
                        seconds=30.0)
        check("choice persisted", '"active_language": "zh-Hant"' in cfg)
    finally:
        s.close()

    passed = sum(1 for _, ok in RESULTS if ok)
    print("\n===== %d/%d PASS =====" % (passed, len(RESULTS)))
    for name, ok in RESULTS:
        if not ok:
            print("  FAILED:", name)
    return 0 if passed == len(RESULTS) else 1


if __name__ == "__main__":
    sys.exit(main())
