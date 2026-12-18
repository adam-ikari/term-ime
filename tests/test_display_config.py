#!/usr/bin/env python3
"""Display settings must reach their consumers.

show_mode_indicator and candidate_bar_position were parsed and saved but read
by nothing (brain config-runtime-binding). The outer terminal here is a bare
pty with no VT interpretation, so the observable is the sequence stream
term-ime emits: the reserved scroll region, origin mode, and whether the
[EN] segment is part of the bar.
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

ANSI = re.compile(rb"\x1b\[[0-9;?]*[a-zA-Z]")

RESULTS = []


def clean(data):
    """Drop CSI sequences so text split by SGR heads reads as one string."""
    return ANSI.sub(b"", data).decode("utf-8", "replace")


def check(name, ok, detail=""):
    RESULTS.append((name, bool(ok)))
    print("  [%s] %-48s %s" % ("PASS" if ok else "FAIL", name, detail[:70]), flush=True)


class Session:
    """One app instance with a hermetic HOME and the given config."""

    def __init__(self, config):
        self.home = tempfile.mkdtemp(prefix="disp-")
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
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack("HHHH", 24, 80, 0, 0))
        flags = fcntl.fcntl(self.fd, fcntl.F_GETFL)
        fcntl.fcntl(self.fd, fcntl.F_SETFL, flags | os.O_NONBLOCK)

    def read(self, seconds=1.0, quiet=0.10):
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

    def wait_for(self, pattern, seconds=120.0):
        """Read until the byte stream matches, or time out. Returns (ok, buffer)."""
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


def run_case(name, config, assertion):
    s = Session(config)
    try:
        # ^A is in the bar's hint text, so matching it means the first frame
        # (region + bar) is fully out.
        ok, out = s.wait_for(rb"\^A")
        check(f"{name}: first frame", ok)
        if ok:
            assertion(out)
    finally:
        s.close()


def run_alt_screen_case():
    """The child's alternate-screen toggles must not reach the outer terminal.

    term-ime already owns the outer alternate screen; forwarding the child's
    1049l used to drop the outer terminal back to its main screen. The shadow
    Parser models the alt screen instead, so the primary screen comes back and
    is repainted after the exit.
    """
    s = Session({})
    try:
        ok, _ = s.wait_for(rb"\^A")
        check("alt: ready", ok)
        s.read(0.3)  # drop the startup frame (it carries term-ime's own 1049h)
        s.send(b"echo PRIMARY$((40+2))\r")
        time.sleep(0.7)
        s.read(0.5)  # drain it: the exit check below must only see post-1049l output
        # Double quotes: single quotes would hand $((40+2)) to printf literally.
        s.send(b'printf "\\033[?1049h\\033[2JALT_$((40+2))"\r')
        time.sleep(0.8)
        entered = s.read(0.5)
        s.send(b"printf '\\033[?1049l'\r")
        time.sleep(0.8)
        exited = s.read(1.0)
        toggles = entered + exited
        check("alt: child toggles not forwarded",
              b"\x1b[?1049h" not in toggles and b"\x1b[?1049l" not in toggles)
        check("alt: alt content reached the terminal", b"ALT_42" in entered)
        # The primary grid is repainted from the shadow model after the exit:
        # PRIMARY42 was on it before the alt screen and must be back now.
        check("alt: primary screen repainted after exit", b"PRIMARY42" in exited)
    finally:
        s.close()


def run_sgr_redraw_case():
    """Attributes the child sets survive into the shadow-screen repaint.

    The child's own ESC[3;4m is forwarded once; after the settings overlay
    closes, redraw_shell re-emits the row from the Screen model. Without
    italic/underline in the Cell that repaint loses them.
    """
    s = Session({})
    try:
        ok, _ = s.wait_for(rb"\^A")
        check("sgr: ready", ok)
        s.read(0.3)  # drop the startup frame
        s.send(b"printf '\\033[3;4mATTR\\033[0m'\r")
        time.sleep(0.8)
        s.read(0.5)  # drain the child's own SGR: only the repaint is inspected
        s.send(b"\x01s")
        ok, _ = s.wait_for("界面语言".encode(), seconds=10.0)
        check("sgr: panel open", ok)
        s.send(b"\x1b")
        time.sleep(0.8)
        out = s.read(1.0)
        # sgr_for() order is italic, underline, then fg/bg (default 37;40).
        check("sgr: repaint keeps italic+underline", b"3;4;37;40mATTR" in out)
    finally:
        s.close()


def run_reverse_redraw_case():
    """Reverse video survives into the shadow-screen repaint.

    SGR 7 is parsed into the Cell (Pen::reverse), but sgr_for() had no branch
    for it: any repaint of the row silently dropped the attribute. The child
    prints with ESC[7m, the settings overlay is opened and closed (which
    re-emits the row from the Screen model), and the repaint must carry 7 --
    next to the default colors, 7;37;40.
    """
    s = Session({})
    try:
        ok, _ = s.wait_for(rb"\^A")
        check("reverse: ready", ok)
        s.read(0.3)  # drop the startup frame
        s.send(b"printf '\\033[7mREV\\033[0m'\r")
        time.sleep(0.8)
        s.read(0.5)  # drain the child's own SGR: only the repaint is inspected
        s.send(b"\x01s")
        ok, _ = s.wait_for("界面语言".encode(), seconds=10.0)
        check("reverse: panel open", ok)
        s.send(b"\x1b")
        time.sleep(0.8)
        out = s.read(1.0)
        check("reverse: repaint keeps reverse video", b"7;37;40mREV" in out)
    finally:
        s.close()


def run_chord_close_case():
    """Ctrl+A S must toggle the panel, not move its focus.

    The panel branch of on_keyboard_data() fed the chord to
    settings_handle_key() byte by byte: Ctrl+A is a no-op there and 's' only
    jumped to the next row, so the chord could not close the panel. The
    observable is the panel itself: it has to disappear.
    """
    s = Session({"show_mode_indicator": True})
    try:
        ok, _ = s.wait_for(rb"\^A")
        check("chord: ready", ok)
        s.read(0.3)
        s.send(b"\x01s")
        ok, _ = s.wait_for("界面语言".encode(), seconds=10.0)
        check("chord: panel open", ok)
        s.read(0.5)
        s.send(b"\x01s")
        time.sleep(1.2)
        out = s.read(1.0)
        panel_gone = not re.search("界面语言|hint".encode(), out) and b"\x1b[?1049l" not in out
        check("chord: same chord closes the panel", panel_gone)
    finally:
        s.close()

def run_string_terminator_case():
    """A child's control string must not hide the sequences that follow it.

    The filter tracks OSC/DCS bodies to know what not to filter, but it ended a
    string only on BEL or ESC backslash. A real terminal also ends it at ESC
    (tmux executes ESC [ ? 1049 h after an unterminated OSC) and at 8-bit ST
    (0x9C), so after either the filter was still in string state and forwarded
    a later ?1049l verbatim -- dropping the outer terminal out of the alternate
    screen term-ime owns. Both are observable in the forwarded byte stream.
    """
    s = Session({})
    try:
        ok, _ = s.wait_for(rb"\^A")
        check("string: ready", ok)
        s.read(0.3)  # drop the startup frame
        # 8-bit ST terminates the OSC; the child then asks to leave alt screen.
        s.send(b"printf '\\033]0;t\\234\\033[?1049l'\r")
        time.sleep(0.8)
        out = s.read(0.6)
        check("string: 8-bit ST ends the string, ?1049l filtered",
              b"\x1b[?1049l" not in out)
        # Unterminated OSC: ESC starts a new sequence in a real terminal.
        s.send(b"printf '\\033]0;u\\033[?1049l'\r")
        time.sleep(0.8)
        out = s.read(0.6)
        check("string: unterminated OSC still filters ?1049l",
              b"\x1b[?1049l" not in out)
        # C1 introducers are strings for the outer terminal too (tmux decodes
        # C2 9D as OSC). The filter must track them and close them with ST
        # before dropping the CSI that follows, or the outer terminal stays in
        # the string and swallows everything after. The ST right after the
        # introducer is the observable: without tracking there is none.
        s.send(b"printf '\\302\\235\\033[?1049l'\r")  # C2 9D = UTF-8 OSC
        time.sleep(0.8)
        out = s.read(0.6)
        check("string: UTF-8 C1 OSC closed with ST, ?1049l filtered",
              b"\x1b[?1049l" not in out and b"\xc2\x9d\x1b\\" in out)
        s.send(b"printf '\\235\\033[?1049l'\r")  # raw 8-bit OSC
        time.sleep(0.8)
        out = s.read(0.6)
        check("string: 8-bit C1 OSC closed with ST, ?1049l filtered",
              b"\x1b[?1049l" not in out and b"\x9d\x1b\\" in out)
    finally:
        s.close()


def run_c1_csi_case():
    """Raw and UTF-8 C1 CSI must be filtered like ESC [.

    A child using a C1-capable terminfo emits 0x9B instead of ESC [. The outer
    terminal executes it (tmux does), so a ?1049l sent that way would drop the
    alternate screen term-ime owns -- unless the filter parses C1 CSI too.
    """
    s = Session({})
    try:
        ok, _ = s.wait_for(rb"\^A")
        check("c1csi: ready", ok)
        s.read(0.3)
        s.send(b"printf '\\233?1049l'\r")  # raw 8-bit CSI
        time.sleep(0.8)
        out = s.read(0.6)
        check("c1csi: raw 0x9B ?1049l filtered", b"\x9b?1049l" not in out)
        s.send(b"printf '\\302\\233?1049l'\r")  # UTF-8 C2 9B
        time.sleep(0.8)
        out = s.read(0.6)
        check("c1csi: UTF-8 C1 CSI ?1049l filtered", b"\xc2\x9b?1049l" not in out)
    finally:
        s.close()


def run_exit_hang_case():
    """A shell that ignores SIGTERM must not hang term-ime on exit.

    ~Pty used to waitpid(pid, 0) after SIGTERM, so a shell that trapped TERM
    kept the whole app alive forever (monkey finding F2). The observable is the
    app process itself: after the quit chord it must exit within the 2 s grace
    plus a margin, and with status 0.
    """
    shell = tempfile.NamedTemporaryFile("w", prefix="stubborn-shell-", suffix=".sh", delete=False)
    # HUP too: closing the master half hangs the pty up, and a shell that only
    # ignored TERM would die of the hangup before the exit path is tested.
    # It lives exactly as long as its parent, so a failed run leaves nothing
    # behind once the test kills the app.
    shell.write("#!/bin/sh\nparent=$PPID\ntrap '' TERM HUP\n"
                "while kill -0 \"$parent\" 2>/dev/null; do sleep 0.1; done\n")
    shell.close()
    os.chmod(shell.name, 0o755)
    s = Session({"shell": shell.name})
    try:
        ok, _ = s.wait_for(rb"\^A")
        check("hang: ready", ok)
        s.send(b"\x01\x03")  # quit chord
        status = None
        end = time.time() + 5.0
        while time.time() < end:
            wpid, st = os.waitpid(s.pid, os.WNOHANG)
            if wpid == s.pid:
                status = os.WEXITSTATUS(st) if os.WIFEXITED(st) else -os.WTERMSIG(st)
                break
            time.sleep(0.05)
        check("hang: exits within 5 s despite a SIGTERM-ignoring shell", status == 0, f"status={status}")
    finally:
        s.close()
        os.unlink(shell.name)


def run_query_case():
    """CPR is answered from the shadow model; OSC colour queries pass through.

    The child's coordinate space is the shadow Screen (scroll region, origin
    mode), not the outer terminal's, so CSI 6n must be answered by term-ime.
    OSC 10/11 (foreground/background colour) is a display capability of the
    real terminal and must still reach it unchanged.

    Scripted the way a program really does it: the child emits CUP + 6n and
    reads the reply on its own stdin (raw mode, fixed byte count). A bare pty
    echoes what we type, so only the od lines of the reply are asserted.
    """
    s = Session({})
    try:
        ok, _ = s.wait_for(rb"\^A")
        check("query: ready", ok)
        s.read(0.3)
        # cat -v instead of od: the WHOLE reply stays readable as one token
        # ("^[[3;5R"), so a wrong row or column cannot hide behind od's
        # column layout.
        s.send(b"stty -icanon -echo; printf '\\033[3;5H\\033[6n'; dd bs=6 count=1 2>/dev/null | cat -v; stty icanon echo\r")
        time.sleep(1.5)
        out = clean(s.read(1.0))
        check("cpr: shadow coordinates answered", "^[[3;5R" in out, out[-60:].replace("\n", " "))
        # OSC 11 query: the outer terminal (a bare pty here) never answers, so
        # the observable is that the bytes were forwarded unchanged. clean()
        # turns BEL and ESC into ^G / ^[, hence the textual form.
        s.read(0.3)
        s.send(b"\x1b]11;?\x07OSC_MARK")
        time.sleep(0.5)
        out = clean(s.read(0.6))
        check("osc11: colour query forwarded to the real terminal",
              "^[]11;?^GOSC_MARK" in out, out[-40:].replace("\n", " "))
    finally:
        s.close()

def run_query_during_settings_case():
    """A query the child is blocked on is answered even while the panel is open.

    The settings panel is a fullscreen overlay that hides shell output, but it
    must not hide the ANSWER: a program waiting on 6n would hang for as long as
    the user keeps the panel open. The query is emitted by the child after a
    delay, so the panel is already open when it arrives.
    """
    s = Session({})
    try:
        ok, _ = s.wait_for(rb"\^A")
        check("query-in-panel: ready", ok)
        s.read(0.3)
        s.send(b"stty -icanon -echo; sleep 2; printf '\\033[4;2H\\033[6n'; od -An -c -N 6; stty icanon echo\r")
        time.sleep(0.5)
        s.send(b"\x01s")  # panel opens before the query is emitted
        time.sleep(3.5)   # query arrives (and is answered) while it is open
        s.send(b"\x01s")  # close it
        time.sleep(1.5)
        out = clean(s.read(1.5))
        # Without the fix the reply never reaches od, so this line is absent.
        check("query-in-panel: shadow coordinates answered", "033   [   4   ;   2   R" in out,
              out[-60:].replace("\n", " "))
    finally:
        s.close()

def main():
    if not os.path.exists(BIN):
        print(f"Error: {BIN} not found")
        return 1

    # Default: the bar owns the LAST row, so the shell keeps rows 1..23 of a
    # 24-row terminal and origin mode stays off (the child's coordinates
    # already match the outer ones).
    run_case(
        "default",
        {},
        lambda out: (
            check("default: bottom scroll region 1..23", b"\x1b[1;23r" in out),
            check("default: origin mode off", b"\x1b[?6h" not in out),
            check("default: [EN] indicator drawn", "[EN]" in clean(out)),
        ),
    )

    # Top: row 1 is reserved, the shell gets rows 2..24, and origin mode makes
    # the child's row 1 land on row 2.
    run_case(
        "top",
        {"candidate_bar_position": "top"},
        lambda out: (
            check("top: scroll region 2..24", b"\x1b[2;24r" in out),
            check("top: origin mode enabled", b"\x1b[?6h" in out),
            check("top: bar drawn at row 1", b"\x1b[?6l\x1b[1;1H" in out),
        ),
    )

    # Indicator off: the bar is still drawn (its hints), minus the mode segment.
    run_case(
        "no-indicator",
        {"show_mode_indicator": False},
        lambda out: (
            check("no-indicator: [EN] absent", "[EN]" not in clean(out)),
            check("no-indicator: bar still drawn", "^A" in clean(out)),
        ),
    )

    run_alt_screen_case()
    run_sgr_redraw_case()
    run_reverse_redraw_case()
    run_chord_close_case()
    run_string_terminator_case()
    run_c1_csi_case()
    run_exit_hang_case()
    run_query_case()
    run_query_during_settings_case()

    passed = sum(1 for _, ok in RESULTS if ok)
    print("\n===== %d/%d PASS =====" % (passed, len(RESULTS)))
    for name, ok in RESULTS:
        if not ok:
            print("  FAILED:", name)
    return 0 if passed == len(RESULTS) else 1


if __name__ == "__main__":
    sys.exit(main())
