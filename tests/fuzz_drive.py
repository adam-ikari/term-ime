#!/usr/bin/env python3
"""Fuzz driver: targeted probes plus random sequences into a real term-ime PTY.

tests/monkey_sequences.py already models the action space (letters, digits,
Ctrl+A chords, malformed CSI, arrows, resize, waits) but nothing drove it —
it was only ever used interactively through the MCP tools, and it is not in CI.

This imports that model rather than reimplementing it, and runs two things:

  1. Every targeted probe in ms.PROBES on every invocation. These are
     hand-written sequences aimed at specific past breakages (escape sequences
     torn apart, mode toggled mid-composition, Esc inside the settings panel,
     exit hanging). Random sequences reach those states only by luck.
  2. Random sequences via ms.weighted_action, alternating en/zh bias.

The invariant checked is the blunt one that matters most: **the process must
survive the sequence**. A crash or an unexpected exit is a finding regardless of
what the user-visible symptom turns out to be.

WHAT THIS DOES NOT CATCH — read before trusting a clean run:

  - Wrong output. Survival says nothing about whether the right bytes reached the
    shell. The behavioural invariants live in the named e2e suites; this only
    covers "did it fall over".
  - Hangs in the middle of a "wait" action longer than the probe's patience:
    a liveness probe (alternating resize, bounded read) runs after every step,
    so a wedged loop is reported as "hung", but a process that blocks for a
    single long syscall can still slip past it.
  - Anything after the sequence: shutdown IS checked now (the quit chord
    Ctrl+A Ctrl+C is sent and the exit status inspected), but a crash on the
    first keystroke after a long idle is still invisible.

Validated by mutation, since a survival check that cannot fail is worthless:
pointing BIN at `exit 3` reports "exited at step 0", pointing it at a
`kill -SEGV` reports "signal 11" (both make all four probes report died), and a
`sleep 600` stand-in is now reported "hung" by the liveness probe (it used to
pass as ok).

Usage:
    python3 tests/fuzz_drive.py [rounds] [steps_per_round] [seed]

FUZZ_REUSE_HOME=1 runs every round in one warm HOME (/tmp/fuzz_home_shared)
instead of a fresh one per seed. The sanitizer build's deploy outlasts the
liveness probe, so without it every ASan round reports a false "no repaint";
pre-warm the home with a Release round first.

Not wired into CI: a round pays the librime deploy (polled until the bar is
painted, ~6s idle) plus 20ms per step, so it is a tool to run deliberately,
not on every push.
"""

import os
import pty
import re
import random
import select
import signal
import struct
import sys
import termios
import fcntl
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import monkey_sequences as ms  # noqa: E402

BIN = str(Path(__file__).resolve().parents[1] / "build" / "term-ime")


def wait_ready(master, timeout=60.0):
    """Wait until the app accepts input; return the output read.

    The bar is painted BEFORE the first rime deploy finishes, and keys sent in
    that readiness window are dropped -- polling the bar alone did not remove
    the race it was written for (the sanitizer build stretches the window past
    every default wait, which surfaced as "no repaint" right after the first
    key). After the bar, an Enter is retried until a SECOND prompt line
    exists: a dropped Enter leaves one prompt, an accepted one adds another.
    The timeout keeps a hung/never-starting app from hanging the driver.
    """
    out = b""
    end = time.time() + timeout
    saw_bar = False
    while time.time() < end and not saw_bar:
        try:
            ready = select.select([master], [], [], 0.1)[0]
        except OSError:
            break
        if not ready:
            continue
        try:
            chunk = os.read(master, 65536)
        except OSError:
            break
        if not chunk:
            break
        out += chunk
        text = re.sub(rb"\x1b\[[0-9;?]*[a-zA-Z]", b"", out)
        saw_bar = b"[EN]" in text or "[\u62fc]".encode() in text
    while saw_bar and time.time() < end:
        try:
            os.write(master, b"\r")
        except OSError:
            break
        pause = time.time() + 0.3
        while time.time() < pause:
            try:
                ready = select.select([master], [], [], 0.05)[0]
            except OSError:
                return out
            if not ready:
                continue
            try:
                chunk = os.read(master, 65536)
            except OSError:
                return out
            if not chunk:
                return out
            out += chunk
        text = re.sub(rb"\x1b\[[0-9;?]*[a-zA-Z]", b"", out)
        # $ for a normal user, # for root: counting only $ made a root run wait
        # out the whole timeout on every round.
        if text.count(b"$ ") + text.count(b"# ") >= 2:
            break
    return out


def drive(actions, home):
    """Feed `actions` into a fresh term-ime. Returns (status, detail).

    status: "ok" | "died" | "hung"
    """
    pid, master = pty.fork()
    if pid == 0:
        os.environ["HOME"] = home
        os.environ["XDG_CONFIG_HOME"] = os.path.join(home, ".config")
        os.environ["XDG_DATA_HOME"] = os.path.join(home, ".local", "share")
        os.environ["TERM"] = "xterm-256color"
        os.environ["SHELL"] = "/bin/sh"
        os.execv(BIN, [BIN])
        os._exit(127)

    fcntl.ioctl(master, termios.TIOCSWINSZ, struct.pack("HHHH", 30, 120, 0, 0))
    flags = fcntl.fcntl(master, fcntl.F_GETFL)
    fcntl.fcntl(master, fcntl.F_SETFL, flags | os.O_NONBLOCK)

    wait_ready(master)  # librime deploys into the fresh HOME first

    # Liveness: a resize is processed by the same loop that reads keys, and a
    # live app answers it by repainting. A wedged process keeps the pty open and
    # never exits, so "still alive" alone cannot see a hang (a sleep-600
    # stand-in passed). Each step therefore ends with a resize probe and a
    # bounded read: no output at all after it means the loop is not running.
    probe_size = [30, 100]

    def responsive(timeout=3.0):
        # Alternate between two sizes: a resize to the SAME size may be
        # short-circuited (no repaint), which would read as a hang.
        probe_size[1] = 100 if probe_size[1] == 120 else 120
        try:
            fcntl.ioctl(master, termios.TIOCSWINSZ,
                        struct.pack("HHHH", probe_size[0], probe_size[1], 0, 0))
        except OSError:
            return False
        end = time.time() + timeout
        while time.time() < end:
            try:
                ready = select.select([master], [], [], 0.1)[0]
            except OSError:
                return False
            if ready:
                try:
                    if os.read(master, 65536):
                        return True
                except OSError:
                    return False
        # No output is not yet a hang: the app may repaint a moment later, and a
        # resize is only requested (the signal is delivered asynchronously).
        # Probe again -- a hang still answers nothing, so this only removes the
        # false positive, it cannot hide one.
        time.sleep(0.3)
        probe_size[1] = 100 if probe_size[1] == 120 else 120
        try:
            fcntl.ioctl(master, termios.TIOCSWINSZ,
                        struct.pack("HHHH", probe_size[0], probe_size[1], 0, 0))
        except OSError:
            return False
        end = time.time() + timeout
        while time.time() < end:
            try:
                ready = select.select([master], [], [], 0.1)[0]
            except OSError:
                return False
            if ready:
                try:
                    if os.read(master, 65536):
                        return True
                except OSError:
                    return False
        return False

    status, detail = "ok", ""
    tail = bytearray()  # last screen bytes, for the shutdown-timeout report
    for i, act in enumerate(actions):
        try:
            wpid, wstatus = os.waitpid(pid, os.WNOHANG)
        except ChildProcessError:
            wpid, wstatus = pid, 0
        if wpid == pid:
            status = "died"
            detail = "exited at step %d (%s)" % (
                i, "signal %d" % WTERMSIG(wstatus) if os.WIFSIGNALED(wstatus)
                else "code %s" % os.WEXITSTATUS(wstatus))
            break

        if isinstance(act, ms.Resize):
            try:
                fcntl.ioctl(master, termios.TIOCSWINSZ,
                            struct.pack("HHHH", act.rows, act.cols, 0, 0))
            except OSError:
                pass
        elif isinstance(act, ms.Wait):
            time.sleep(act.ms / 1000.0)
        else:
            data = act.to_bytes() if hasattr(act, "to_bytes") else b""
            if not data:
                continue
            try:
                os.write(master, data)
            except OSError:
                status, detail = "died", "write failed at step %d" % i
                break
        time.sleep(0.02)
        try:
            while select.select([master], [], [], 0.0)[0]:
                tail += os.read(master, 65536)
                del tail[:-8000]
        except OSError:
            pass
        if not responsive():
            status, detail = "hung", "no repaint after step %d (%r)" % (i, act)
            break

    # Give it a moment, then check it is still alive and responsive.
    if status == "ok":
        time.sleep(0.5)
        try:
            wpid, _ = os.waitpid(pid, os.WNOHANG)
            if wpid == pid:
                status = "died"
                detail = "exited after the last step"
        except ChildProcessError:
            status, detail = "died", "reaped after the last step"

    # Shutdown is part of the run: a crash while closing handles showed up
    # nowhere while every round ended in SIGKILL. Send the quit chord and wait
    # for a clean exit; anything else (hang, signal, non-zero code) is a finding.
    if status == "ok":
        try:
            # Ctrl+A Ctrl+C is the quit chord (Ctrl+A q is not bound).
            os.write(master, b"\x01\x03")
        except OSError:
            pass
        end = time.time() + 5.0
        while time.time() < end:
            try:
                wpid, wstatus = os.waitpid(pid, os.WNOHANG)
            except ChildProcessError:
                wpid, wstatus = pid, 0
            if wpid == pid:
                if os.WIFSIGNALED(wstatus):
                    status = "died"
                    detail = "shutdown: signal %d" % WTERMSIG(wstatus)
                elif os.WEXITSTATUS(wstatus) != 0:
                    status = "died"
                    detail = "shutdown: exit code %d" % os.WEXITSTATUS(wstatus)
                break
            time.sleep(0.05)
        else:
            text = re.sub(rb"\x1b\[[0-9;?]*[a-zA-Z]", b"", bytes(tail)).decode("utf-8", "replace")
            status, detail = "hung", ("did not exit within 5s of the quit chord; "
                                      "screen tail: %r" % text[-400:])

    try:
        os.kill(pid, signal.SIGKILL)
        os.waitpid(pid, 0)
    except Exception:
        pass
    try:
        os.close(master)
    except Exception:
        pass
    return status, detail


def run_expect(acts, expect, home):
    """Like drive(), but the collected output must contain `expect`.

    The survival check says nothing about whether the right bytes came out;
    these cases pin the three swallowing bugs that were fixed by hand (Enter
    not committing, `[7` losing the 7, a torn escape sequence) as observable
    output: the shell must actually receive what the user typed.
    """
    pid, master = pty.fork()
    if pid == 0:
        os.environ["HOME"] = home
        os.environ["XDG_CONFIG_HOME"] = os.path.join(home, ".config")
        os.environ["XDG_DATA_HOME"] = os.path.join(home, ".local", "share")
        os.environ["TERM"] = "xterm-256color"
        os.environ["SHELL"] = "/bin/sh"
        os.execv(BIN, [BIN])
        os._exit(127)
    fcntl.ioctl(master, termios.TIOCSWINSZ, struct.pack("HHHH", 30, 120, 0, 0))
    fcntl.fcntl(master, fcntl.F_SETFL,
                fcntl.fcntl(master, fcntl.F_GETFL) | os.O_NONBLOCK)
    out = wait_ready(master)
    for act in acts:
        if isinstance(act, ms.Wait):
            time.sleep(act.ms / 1000.0)
        else:
            data = act.to_bytes() if hasattr(act, "to_bytes") else b""
            if data:
                try:
                    os.write(master, data)
                except OSError:
                    break
        time.sleep(0.05)
        try:
            while select.select([master], [], [], 0)[0]:
                out += os.read(master, 65536)
        except OSError:
            pass
    end = time.time() + 2.0
    while time.time() < end:
        try:
            ready = select.select([master], [], [], 0.1)[0]
            if ready:
                out += os.read(master, 65536)
        except OSError:
            break
    try:
        os.kill(pid, signal.SIGKILL)
        os.waitpid(pid, 0)
    except Exception:
        pass
    try:
        os.close(master)
    except Exception:
        pass
    # Match on the screen text: the raw stream interleaves SGR between a
    # character and what follows it, so a byte-exact match of visible text is
    # a false negative waiting to happen.
    text = re.sub(rb"\x1b\[[0-9;?]*[a-zA-Z]", b"", out)
    expect = expect.encode() if isinstance(expect, str) else expect
    if expect in text:
        return "ok", ""
    return "wrong", "missing %r in %d bytes of output" % (expect, len(out))


# The three bugs fixed by hand, each as the observable the shell sees:
#   enter-commits : "nihao" + Enter puts 你好 on the shell line; the second
#                   Enter executes it, so the shell answers "not found".
#   digit-7       : in Chinese mode `[7` opens a CSI with the IME still owning
#                   the preedit; the 7 must stay visible in the pinyin line
#                   ("7 [拼]") instead of being dropped (fixed in 34710c7).
#   torn-sequence : Delete (ESC [ 3 ~) with a composition up must leave the
#                   composition alone and must not be committed as pinyin plus
#                   a literal "[3~" injected into the input line.
EXPECT_CASES = {
    "enter-commits": (
        [ms.CtrlA(next="space", other_byte=95),
         ms.Printable("nihao"), ms.Enter(), ms.Enter()],
        "not found",
    ),
    # In Chinese mode '[' opens a CSI, so the 7 is the sequence's payload and
    # the pair only reaches the shell once something terminates it: Enter
    # completes it, and the shell must receive BOTH bytes.
    "digit-7": (
        [ms.CtrlA(next="space", other_byte=95),
         ms.Printable("[7"), ms.Enter(), ms.Wait(ms=300)],
        "7 [拼]",
    ),
    # The panel is a fullscreen overlay, but it must not hide the ANSWER to a
    # query the child is blocked on: a program waiting on 6n would hang while
    # the user keeps the panel open. The child asks after a delay, od prints
    # the reply, and the panel is closed again.
    "query-in-panel": (
        [ms.Printable("stty -icanon -echo; sleep 1; printf '\\033[4;2H\\033[6n'; "
                      "od -An -tx1 -N 6; stty icanon echo"),
         ms.Enter(),
         ms.Wait(ms=300),
         ms.CtrlA(next="s", other_byte=115),
         ms.Wait(ms=2500),
         ms.CtrlA(next="s", other_byte=115),
         ms.Wait(ms=500)],
        "1b 5b 34 3b 32 52",
    ),
    # A paste must arrive byte for byte and in order: the marker bytes sit at
    # both ends and in the middle, so a reordered or truncated paste misses one.
    # (Mutation-checked on the input side -- feeding "BDCEF" instead of
    # "BCDEF" fails this case -- because no pre-fix build reproduces the old
    # byte-at-a-time reordering: that needed queue overflow under load, which
    # a 133-byte paste does not reach.)
    "paste-order": (
        # cat accumulates the paste, then od prints it: od reads ALL of its
        # input before writing anything, so the markers cannot be printed
        # before the tail has arrived.
        # The reader gets the expected length up front, so it stops after
        # exactly that many bytes: waiting for Ctrl-D would need a second,
        # separate write (a paste and the EOF must not share a batch), and a
        # timed read could truncate the paste.
        [ms.Printable("stty -icanon -echo; head -c %d > /tmp/fuzz_paste.$$; "
                      "od -An -tx1 -v /tmp/fuzz_paste.$$ | tr -d ' \\n'; "
                      "rm -f /tmp/fuzz_paste.$$; stty icanon echo" % (64 + 5 + 64)),
         ms.Enter(),
         ms.Wait(ms=300),
         ms.Printable("A" * 64 + "BCDEF" + "G" * 64),
         ms.Wait(ms=800)],
        # One percent of the paste reordered breaks the run; the old byte-at-a-
        # time writer could reorder, so an exact run is the discriminator.
        "41" * 64 + "4243444546" + "47" * 64,
    ),
    # A digit the IME has no slot for is not a selection: in Chinese mode
    # "[7" opens the bracket menu (4 entries), so "9" must reach the shell --
    # it used to vanish. Observed by letting the shell execute the line.
    # Mutation: fails on the dc053d6^ build (before the width-aware candidate
    # window). No single later commit claims this fix, so the mutation is
    # pinned to an old binary rather than to the exact change.
    "digit-past-page": (
        [ms.CtrlA(next="space", other_byte=95),
         ms.Printable("[7"), ms.Wait(ms=800),
         ms.Printable("9"), ms.Wait(ms=600),
         ms.Byte(0x1b), ms.Wait(ms=400),
         ms.Enter(), ms.Wait(ms=600)],
        "79: not found",
    ),
    # A resize while composing must not reset the IME: the composition (its
    # preedit and its candidate page) survives the geometry change.
    "resize-keeps-composition": (
        [ms.CtrlA(next="space", other_byte=95),
         ms.Printable("shijie"), ms.Wait(ms=900),
         ms.Resize(rows=30, cols=46), ms.Wait(ms=600),
         # Back to a wider page: the pre-width code showed 5 candidates here
         # (it kept the width it read when the bar was first drawn), the
         # current code shows the full page -- the 9th is the discriminator.
         # Mutation: fails on the dc053d6^ build, passes on the current one.
         ms.Resize(rows=30, cols=200), ms.Wait(ms=600)],
        "9.四节",
    ),
    "torn-sequence": (
        [ms.CtrlA(next="space", other_byte=95),
         ms.Printable("ni"),
         ms.Byte(0x1b), ms.Byte(ord("[")), ms.Byte(ord("3")), ms.Byte(ord("~")),
         ms.Wait(ms=300)],
        # The IME leaves the composition alone and does not inject a literal
        # "[3~" into the input line; the sequence is forwarded and the shell's
        # line editor eats it, which is why this checks the IME's side only.
        # The preedit after the sequence must still be ni's candidates -- the
        # broken version showed "3 [拼]" with 「 candidates (it fed the '3' to
        # the IME and dropped the rest), so the absence of that marker is the
        # discriminating part.
        "9.利",
    ),
    # A non-paging escape sequence while composing belongs to the child, not
    # to the IME: Home (ESC [ H) must arrive at od byte for byte. The brain
    # page used to claim these were dropped; a PTY probe showed Delete, Home,
    # F1 and Alt-x all arrive. Mutation: deleting the queue_for_shell call in
    # the composing branch makes od see nothing and this case fails.
    "compose-forwards-home": (
        [ms.Printable("od -An -tx1"), ms.Enter(), ms.Wait(ms=400),
         ms.CtrlA(next="space", other_byte=95),
         ms.Printable("ni"), ms.Wait(ms=800),
         ms.Bytes(b"\x1b[H"),
         ms.Wait(ms=400),
         ms.Byte(0x04), ms.Wait(ms=300), ms.Byte(0x04), ms.Wait(ms=600)],
        "1b 5b 48",
    ),
    # Closing the panel with the Ctrl+A S chord consumes the chord's second
    # byte; it must not be re-processed as a literal 's', which ran the probe
    # as "secho ...". The expected text is the shell's ANSWER, not the echoed
    # command line (the echo contains the expression, not its value), so a
    # leaked 's' cannot satisfy it. Mutation: fails on the build before 64e6629.
    "panel-chord-close": (
        [ms.CtrlA(next="s", other_byte=115),
         ms.Wait(ms=700),
         ms.CtrlA(next="s", other_byte=115),
         ms.Printable("echo CHORD$((6*7))"), ms.Enter(), ms.Wait(ms=500)],
        "CHORD42",
    ),
}


def run_expect_cases():
    findings = []
    for name, (acts, expect) in EXPECT_CASES.items():
        home = "/tmp/fuzz_expect_%s" % name
        os.system("rm -rf %s && mkdir -p %s" % (home, home))
        status, detail = run_expect(acts, expect, home)
        if status == "ok":
            print("  ok   expect %s" % name, flush=True)
        else:
            print("  %-4s expect %s -- %s" % (status, name, detail), flush=True)
            findings.append((name, acts, detail))
    return findings


def WTERMSIG(st):
    return os.WTERMSIG(st) if hasattr(os, "WTERMSIG") else (st & 0x7F)


def run_probes():
    """Run the targeted probe sequences from the model, before any random rounds.

    These are hand-written sequences aimed at specific past breakages (escape
    sequences torn apart, mode toggled mid-composition, Esc inside the settings
    panel, exit hanging). Random sequences reach those states only by luck, so
    without this step the driver would look thorough while covering none of them
    deliberately.

    Every probe runs on every invocation: the point is that they are cheap and
    that a claim of "probes passed" means the probes actually executed.
    """
    findings = []
    for name, acts in ms.PROBES.items():
        home = "/tmp/fuzz_probe_%s" % name
        os.system("rm -rf %s && mkdir -p %s" % (home, home))
        status, detail = drive(acts, home)
        if status == "ok":
            print("  ok   probe %s (%d actions)" % (name, len(acts)), flush=True)
        else:
            print("  %-4s probe %s -- %s" % (status, name, detail), flush=True)
            findings.append((name, acts, detail))
    return findings


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 25
    steps = int(sys.argv[2]) if len(sys.argv) > 2 else 60
    base_seed = int(sys.argv[3]) if len(sys.argv) > 3 else 1

    if not Path(BIN).exists():
        print("binary not found:", BIN)
        return 1

    probe_failures = run_probes()
    expect_failures = run_expect_cases()

    findings = []
    for r in range(rounds):
        seed = base_seed + r
        rng = random.Random(seed)
        bias = "zh" if r % 2 else "en"
        acts = [ms.weighted_action(rng, bias) for _ in range(steps)]
        # Fresh HOME per round: reusing one would let a crashed round poison the
        # next, and a half-deployed dictionary looks like a startup failure.
        # FUZZ_REUSE_HOME=1 keeps ONE warm home instead: the sanitizer build's
        # deploy takes far longer than the liveness probe's patience, so every
        # fresh-home round would report a false "no repaint". Pre-warm that home
        # with one Release round first; a crashed round poisoning the next is
        # the accepted trade when inspecting under ASan.
        if os.environ.get("FUZZ_REUSE_HOME") == "1":
            home = "/tmp/fuzz_home_shared"
            os.makedirs(home, exist_ok=True)
        else:
            home = "/tmp/fuzz_home_%d" % seed
            os.system("rm -rf %s && mkdir -p %s" % (home, home))
        status, detail = drive(acts, home)
        label = "round %d seed=%d bias=%s" % (r, seed, bias)
        if status == "ok":
            print("  ok   %s" % label, flush=True)
        else:
            print("  %-4s %s -- %s" % (status, label, detail), flush=True)
            findings.append((seed, bias, acts, detail))

    total_probes = len(ms.PROBES)
    total_expect = len(EXPECT_CASES)
    print("\n%d/%d probes clean, %d/%d expect cases clean, %d/%d random rounds clean"
          % (total_probes - len(probe_failures), total_probes,
             total_expect - len(expect_failures), total_expect,
             rounds - len(findings), rounds))
    for name, acts, detail in expect_failures:
        print("\n=== EXPECT FINDING %s: %s" % (name, detail))
        print("    " + " ".join(repr(a) for a in acts))
    for name, acts, detail in probe_failures:
        print("\n=== PROBE FINDING %s: %s" % (name, detail))
        print("    " + " ".join(repr(a) for a in acts))
    for seed, bias, acts, detail in findings:
        print("\n=== FINDING seed=%d bias=%s: %s" % (seed, bias, detail))
        print("    " + " ".join(repr(a) for a in acts))
    return 1 if (findings or probe_failures or expect_failures) else 0


if __name__ == "__main__":
    sys.exit(main())