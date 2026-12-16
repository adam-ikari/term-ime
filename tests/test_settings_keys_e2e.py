#!/usr/bin/env python3
"""设置面板按键真的改变焦点（跑真实二进制，PTY + 一次性 HOME）。

契约：面板提示行写的是「选择 ↑↓」，而 settings_handle_key 同时接受 vim 键
j/k/h/l。单元测试（test-settings）直接调函数，绕过了 App 的分发；这里走真实
按键路径，断言按键之后**下一帧的焦点标记移动了**，而不只是「按键没崩」。

判据是可区分性：如果 j/k 被 App 吞掉或没送到面板，焦点标记不会变，用例失败。
"""
import fcntl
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

ANSI = re.compile(r"\x1b\[[0-9;?]*[a-zA-Z]")
OSC = re.compile(r"\x1b\][^\x07]*\x07")

RESULTS = []


def check(name, ok, detail=""):
    RESULTS.append((name, bool(ok)))
    print("  [%s] %-52s %s" % ("PASS" if ok else "FAIL", name, detail[:80]), flush=True)


def strip_ansi(data: bytes) -> str:
    return OSC.sub("", ANSI.sub("", data.decode("utf-8", "replace")))


class Session:
    def __init__(self) -> None:
        self.home = tempfile.mkdtemp(prefix="sk-")
        env = dict(os.environ)
        env.update(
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

    def read(self, seconds=1.0, quiet=0.10) -> bytes:
        out = b""
        end = time.time() + seconds
        while time.time() < end:
            ready, _, _ = select.select([self.fd], [], [], quiet)
            if not ready:
                break
            try:
                chunk = os.read(self.fd, 65536)
            except BlockingIOError:
                continue
            except OSError:
                break
            if not chunk:
                break
            out += chunk
        return out

    def wait_for(self, pattern: str, seconds=120.0) -> str:
        """Read until `pattern` appears; returns the text read ('' on failure)."""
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
            text = strip_ansi(buf)
            if rx.search(text):
                return text
        return ""

    def send(self, data: bytes) -> None:
        try:
            os.write(self.fd, data)
        except OSError:
            pass

    def close(self) -> None:
        try:
            os.kill(self.pid, 9)
            os.waitpid(self.pid, 0)
        except Exception:
            pass
        shutil.rmtree(self.home, ignore_errors=True)


# 焦点行：值被方括号包住（SettingsRow 只给焦点项加 [ ]），关闭按钮是 '> 关闭 <'。
FOCUSED = re.compile(r"([^\s>][^:\n]*?):\s*\[")


def focused_labels(frame: str):
    labels = FOCUSED.findall(frame)
    # 关闭按钮的焦点标记不同：'> 关闭 <'。
    if re.search(r">\s*关闭\s*<", frame):
        labels.append("关闭")
    return [l.strip() for l in labels]


def frame_after(s: Session, key: bytes, settle=0.8) -> str:
    s.send(key)
    return strip_ansi(s.read(settle))


def main() -> int:
    s = Session()
    try:
        if not s.wait_for(r"\[EN\]|\[拼\]"):
            check("startup: status bar painted", False)
            return 1
        s.send(b"\x01s")  # Ctrl+A S 打开面板
        # 等到焦点行真的画出来：单次 read 会停在半帧上（面板分行输出）。
        opened = s.wait_for(r"界面语言:\s*\[", seconds=15.0)
        if not opened:
            check("panel: opens with a focused row", False)
            return 1
        first = focused_labels(opened)

        after_j = focused_labels(frame_after(s, b"j"))
        after_k = focused_labels(frame_after(s, b"k"))
        after_down = focused_labels(frame_after(s, b"\x1b[B"))
        after_up = focused_labels(frame_after(s, b"\x1b[A"))

        check("panel: opens with a focused row", bool(first), str(first))
        check("'j' moves focus down", after_j and after_j != first, f"{first} -> {after_j}")
        check("'k' moves focus back", after_k and after_k != after_j, f"{after_j} -> {after_k}")
        check("Down arrow moves focus down", after_down and after_down != after_k, f"{after_k} -> {after_down}")
        check("Up arrow moves focus back", after_up and after_up != after_down, f"{after_down} -> {after_up}")

        s.send(b"\x1b")  # 关闭面板
        s.send(b"echo KEYSBACK\r")
        out = strip_ansi(s.read(1.5))
        check("panel: Esc closes and shell still runs", "KEYSBACK" in out, out[-60:].replace("\n", " "))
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
