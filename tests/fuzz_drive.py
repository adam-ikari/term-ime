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

Not wired into CI: a round pays ~6s of librime deploy plus 20ms per step, so it
is a tool to run deliberately, not on every push.
"""

import os
import pty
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

    time.sleep(6.0)  # let librime deploy into the fresh HOME
    try:
        while select.select([master], [], [], 0.0)[0]:
            os.read(master, 65536)
    except OSError:
        pass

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
                os.read(master, 65536)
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
            status, detail = "hung", "did not exit within 5s of the quit chord"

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

    findings = []
    for r in range(rounds):
        seed = base_seed + r
        rng = random.Random(seed)
        bias = "zh" if r % 2 else "en"
        acts = [ms.weighted_action(rng, bias) for _ in range(steps)]
        # Fresh HOME per round: reusing one would let a crashed round poison the
        # next, and a half-deployed dictionary looks like a startup failure.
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
    print("\n%d/%d probes clean, %d/%d random rounds clean"
          % (total_probes - len(probe_failures), total_probes,
             rounds - len(findings), rounds))
    for name, acts, detail in probe_failures:
        print("\n=== PROBE FINDING %s: %s" % (name, detail))
        print("    " + " ".join(repr(a) for a in acts))
    for seed, bias, acts, detail in findings:
        print("\n=== FINDING seed=%d bias=%s: %s" % (seed, bias, detail))
        print("    " + " ".join(repr(a) for a in acts))
    return 1 if (findings or probe_failures) else 0


if __name__ == "__main__":
    sys.exit(main())