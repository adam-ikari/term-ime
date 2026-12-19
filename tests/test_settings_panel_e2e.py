#!/usr/bin/env python3
"""
End-to-end test for term-ime settings panel.
Simulates real user operations via PTY.
"""

import os
import sys
import pty
import select
import time
import struct
import fcntl
import termios
import signal
import re
import shutil
import tempfile

def clean_ansi(text):
    """Remove ANSI escape sequences."""
    text = re.sub(r'\x1b\[[0-9;]*[a-zA-Z]', '', text)
    text = re.sub(r'\x1b\].*?\x07', '', text)
    text = re.sub(r'\x1b\[\?[0-9;]*[a-zA-Z]', '', text)
    return text

def read_all(fd, timeout=0.5):
    """Read all available data with timeout."""
    output = b""
    end_time = time.time() + timeout
    while time.time() < end_time:
        try:
            ready, _, _ = select.select([fd], [], [], 0.1)
            if not ready:
                break
            data = os.read(fd, 4096)
            if data:
                output += data
        except OSError:
            break
    return output

# Why the most recent poll_until stopped, so a failure can print "child died"
# instead of the blind "panel not detected". The one CI flake of this suite
# (v1.1.8 release gate, 2026-10-12) had all three attempts finish in ~6s total
# -- impossible if they had burned their 10s timeout each -- so poll_until must
# have returned early on a closed pty, i.e. the app died while opening the
# panel. That was unreadable from the old output, where every stop cause
# collapsed into "panel detected: False".
LAST_POLL = {"reason": "never ran"}


# Emulated or heavily loaded runs are slower than the readiness gates assume;
# the default keeps native timing. Export TERM_IME_E2E_TIMEOUT_SCALE=4 for a
# qemu cross run (brain aarch64-cross-build-qemu).
TIMEOUT_SCALE = float(os.environ.get("TERM_IME_E2E_TIMEOUT_SCALE", "1"))


def poll_until(fd, buf, pattern, timeout=10.0):
    """Read from fd into buf until the cleaned text matches pattern, or timeout.

    Returns (matched, buf); the stop cause lands in LAST_POLL['reason'].
    """
    rx = re.compile(pattern) if isinstance(pattern, str) else pattern
    timeout *= TIMEOUT_SCALE
    end_time = time.time() + timeout
    while time.time() < end_time:
        try:
            ready, _, _ = select.select([fd], [], [], 0.1)
            if ready:
                data = os.read(fd, 4096)
                if not data:
                    LAST_POLL["reason"] = "EOF: pty closed (child exited?)"
                    return False, buf
                buf += data
        except OSError as exc:
            LAST_POLL["reason"] = f"read error {exc!r} (child exited?)"
            return False, buf
        if rx.search(clean_ansi(buf.decode('utf-8', errors='replace'))):
            # A match can land on a HALF frame: the panel's border is drawn
            # before its rows, so a read boundary in the middle gives a text
            # that contains the label but not the row's closing text (observed:
            # '界面语言' matched while '关闭' was still in flight, and the caller
            # counted the panel as not open). Take one more ready chunk before
            # reporting the match.
            ready, _, _ = select.select([fd], [], [], 0.1)
            if ready:
                try:
                    extra = os.read(fd, 4096)
                except OSError:
                    extra = b""
                buf += extra
            LAST_POLL["reason"] = "match"
            return True, buf
    LAST_POLL["reason"] = f"timeout after {timeout}s"
    return False, buf


# First terminal verdict wins per pid: waitpid reaps, so a second probe must
# not lose the exit code. The finally block below kills and reaps too --
# killing an already-reaped pid raises ProcessLookupError and reaping twice
# raises ChildProcessError; both are OSErrors, so its except stays correct.
_CHILD_STATE = {}  # pid -> terminal verdict


def child_status(pid):
    """Non-blocking liveness probe for the app process."""
    if pid in _CHILD_STATE:
        return _CHILD_STATE[pid]
    try:
        wpid, status = os.waitpid(pid, os.WNOHANG)
    except ChildProcessError:
        _CHILD_STATE[pid] = "reaped elsewhere"
    else:
        if wpid == 0:
            return "still running"
        if os.WIFEXITED(status):
            verdict = f"EXITED code={os.WEXITSTATUS(status)}"
        elif os.WIFSIGNALED(status):
            verdict = f"KILLED signal={os.WTERMSIG(status)}"
        else:
            verdict = f"status={status}"
        _CHILD_STATE[pid] = verdict
    return _CHILD_STATE[pid]

def send(fd, data):
    """Write to the pty, ignoring errors once the session is dead."""
    try:
        os.write(fd, data)
    except OSError:
        pass


def dump_failure_evidence(home, config_home):
    """Print what the next failing run needs to name its own cause.

    The app's log is the only evidence source: librime's LOG(ERROR) is compiled
    out of this build. A CI failure is gone once the job ends, so the tail has
    to be in the job output, not only in the kept temp dir.
    """
    def tail(path, limit=40):
        try:
            with open(path, errors="replace") as f:
                lines = f.readlines()
        except OSError as exc:
            print(f"  (unreadable: {exc})")
            return
        print(f"--- {path} (last {min(len(lines), limit)} of {len(lines)} lines) ---")
        print("".join(lines[-limit:]).rstrip())

    tail(os.path.join(home, ".cache", "term-ime", "term-ime.log"))
    tail(os.path.join(config_home, "term-ime", "config.json"), limit=20)
    rime_user = os.path.join(home, ".local", "share", "term-ime")
    print(f"--- {rime_user} (rime user dir) ---")
    count = 0
    for root, _dirs, files in os.walk(rime_user):
        for name in sorted(files):
            path = os.path.join(root, name)
            print(f"  {os.path.relpath(path, rime_user)} {os.path.getsize(path)}")
            count += 1
            if count >= 30:
                print("  ...")
                return

def test_settings_panel():
    """Test settings panel operations."""
    print("=" * 60)
    print("Settings Panel End-to-End Test")
    print("=" * 60)

    # The binary lives in this repo's build/, not on whichever machine typed the
    # path when the script was written -- CI ran it under /home/runner.
    repo_root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    term_ime_path = os.path.join(repo_root, "build", "term-ime")
    if not os.path.exists(term_ime_path):
        print(f"ERROR: {term_ime_path} not found")
        return False

    # Hermetic environment: keep config/logs out of the real HOME.
    # KEEP_TMP=1 keeps the app's log (it lives under HOME) for a failing run.
    tmp_home = tempfile.mkdtemp(prefix="term-ime-panel-e2e-")
    home = os.path.join(tmp_home, "home")
    config_home = os.path.join(tmp_home, "config")
    os.makedirs(home, exist_ok=True)
    os.makedirs(config_home, exist_ok=True)
    os.environ["HOME"] = home
    os.environ["XDG_CONFIG_HOME"] = config_home
    os.environ["TERM"] = "xterm-256color"
    # Pin the shell the app spawns: otherwise it inherits the caller's $SHELL,
    # and a fresh HOME makes zsh run zsh-newuser-install (a wizard banner, never
    # a prompt), which makes every prompt-based assertion depend on the caller.
    os.environ["SHELL"] = "/bin/sh"

    # Create a new session with proper TTY
    pid, master_fd = pty.fork()
    if pid == 0:
        # Child process - pty.fork() already made us a session leader,
        # so no os.setsid() here (it would fail with EPERM).
        os.chdir(repo_root)
        os.execvp(term_ime_path, [term_ime_path])
        # If exec fails
        print(f"Failed to exec {term_ime_path}", file=sys.stderr)
        os._exit(1)

    # Set terminal size
    winsize = struct.pack('HHHH', 24, 80, 0, 0)
    fcntl.ioctl(master_fd, termios.TIOCSWINSZ, winsize)

    # Non-blocking
    flags = fcntl.fcntl(master_fd, fcntl.F_GETFL)
    fcntl.fcntl(master_fd, fcntl.F_SETFL, flags | os.O_NONBLOCK)

    results = []

    keep_evidence = True  # cleared only when every check passed

    def drain(fd):
        """Discard unread output left over from a previous frame."""
        read_all(fd, 0.2)

    def row_focus_re(label):
        """Regex matching a focused value row: 'label: [value] < n/m'."""
        return re.compile(re.escape(label) + r':\s*\[([^\]]*)\]\s*<\s*(\d+)/(\d+)')

    try:
        # Test 1: Startup. First frame is painted only after librime deploys
        # into the fresh HOME, so poll for the status bar.
        print("\n[Test 1] Startup")
        ok, buf = poll_until(master_fd, b"", r'\[EN\]', timeout=30.0)
        screen = clean_ansi(buf.decode('utf-8', errors='replace'))
        print(f"  Output length: {len(buf)} bytes")
        print(f"  Screen preview: {repr(screen[:100])}")
        has_status = ok and '[EN]' in screen
        print(f"  Status bar [EN] visible: {has_status} (poll: {LAST_POLL['reason']})")
        results.append(("Startup", has_status))

        # Test 2: Open settings panel. '界面语言' only exists inside the panel;
        # the status bar hint '^A S 设置' makes a bare '设置' ambiguous.
        # Retried a few times: a keystroke that lands while the app is still
        # starting up can be swallowed, and a retry pair (close + open) always
        # converges back to the open state.
        print("\n[Test 2] Open settings panel (Ctrl+A, S)")
        has_panel = False
        for attempt in range(3):
            drain(master_fd)
            send(master_fd, b"\x01s")  # Ctrl+A + S
            ok, buf = poll_until(master_fd, b"", r'界面语言', timeout=10.0)
            screen = clean_ansi(buf.decode('utf-8', errors='replace'))
            has_panel = ok and '界面语言' in screen and '关闭' in screen
            print(f"  Attempt {attempt + 1}: panel detected: {has_panel} "
                  f"(poll: {LAST_POLL['reason']})")
            if has_panel:
                break
            # A dead child cannot be retried into opening a panel: the two
            # remaining attempts would only re-read EOF and re-report the same
            # mystery. Stop and let the failure path print the exit status.
            alive = child_status(pid)
            if alive != "still running":
                print(f"  Attempt {attempt + 1}: child is gone ({alive}) -- "
                      "stopping: this is a crash, not a swallowed keystroke")
                break
        print(f"  Output length: {len(buf)} bytes")
        print(f"  Screen preview: {repr(screen[:150])}")
        results.append(("Open settings", has_panel))

        if not has_panel:
            print("  ERROR: Settings panel not opened!")
            print(f"  child: {child_status(pid)}, last poll: {LAST_POLL['reason']}")
            print(f"  Raw output: {repr(buf[:300])}")
            print("\n" + "=" * 60)
            print("RESULTS SUMMARY")
            print("=" * 60)
            for name, r in results:
                print(f"  [{'PASS' if r else 'FAIL'}] {name}")
            print(f"\nTotal: {sum(1 for _, r in results if r)}/{len(results)} passed")
            return False

        # Test 3: Navigate down with 'j'. Focus moves from the ui-language row
        # past the input-language row to the candidates row.
        print("\n[Test 3] Navigate down (j key)")
        drain(master_fd)
        send(master_fd, b"jj")
        ok, buf = poll_until(master_fd, b"", row_focus_re('候选词数量'), timeout=5.0)
        screen = clean_ansi(buf.decode('utf-8', errors='replace'))
        print(f"  Screen preview: {repr(screen[:150])}")
        m = row_focus_re('候选词数量').search(screen)
        cand_focused = ok and bool(m) and m.group(1) == '9' and m.group(2) == '9'
        ui_unfocused = '界面语言:' in screen and '界面语言: [' not in screen
        print(f"  Candidates row focused: {cand_focused}, ui row unfocused: {ui_unfocused}")
        results.append(("Navigate j", cand_focused and ui_unfocused))

        # Test 4: Arrow navigation. Down walks past the two display rows to the
        # first fuzzy row (zh⇄z), then across the five fuzzy rows to Close; up
        # walks back to the candidates row.
        print("\n[Test 4] Navigate with arrow keys")
        drain(master_fd)
        send(master_fd, b"\x1b[B" * 3)  # down -> mode indicator, bar position, zh⇄z
        ok, buf = poll_until(master_fd, b"", row_focus_re('zh⇄z'), timeout=5.0)
        # poll_until returns the moment the focus marker matches, but the frame
        # arrives in several reads and the description line can still be in
        # flight. Asserting on that half-read frame made this check fail on a
        # loaded runner while the focus itself was correct — the two checks that
        # do not look at the description (Close, navigate back) always passed.
        buf += read_all(master_fd, 0.3)
        screen = clean_ansi(buf.decode('utf-8', errors='replace'))
        print(f"  Screen preview: {repr(screen[:150])}")
        # The focused row's description must be on screen, not just in the data:
        # that line is the whole point of the row being selectable.
        desc_shown = '不区分 zh/ch/sh 与 z/c/s' in screen
        fuzzy_focused = ok and bool(row_focus_re('zh⇄z').search(screen)) and desc_shown
        print(f"  Fuzzy description visible: {desc_shown}")
        drain(master_fd)
        send(master_fd, b"\x1b[B" * 5)  # across the 5 fuzzy rows -> Close
        ok, buf = poll_until(master_fd, b"", r'>\s*关闭\s*<', timeout=5.0)
        screen = clean_ansi(buf.decode('utf-8', errors='replace'))
        close_focused = ok and bool(re.search(r'>\s*关闭\s*<', screen))
        drain(master_fd)
        send(master_fd, b"\x1b[A" * 8)  # up eight -> candidates row
        ok, buf = poll_until(master_fd, b"", row_focus_re('候选词数量'), timeout=5.0)
        screen = clean_ansi(buf.decode('utf-8', errors='replace'))
        back_ok = ok and bool(row_focus_re('候选词数量').search(screen))
        print(f"  Fuzzy row: {fuzzy_focused}, close row: {close_focused}, back: {back_ok}")
        results.append(("Arrow down", fuzzy_focused and close_focused and back_ok))

        # Test 5: 'h' on the candidates row lowers the cap (focus is already on
        # that row after test 4).
        print("\n[Test 5] Change value (h key)")
        drain(master_fd)
        send(master_fd, b"h")
        ok, buf = poll_until(master_fd, b"", row_focus_re('候选词数量'), timeout=5.0)
        screen = clean_ansi(buf.decode('utf-8', errors='replace'))
        print(f"  Screen preview: {repr(screen[:150])}")
        m = row_focus_re('候选词数量').search(screen)
        lowered = ok and bool(m) and m.group(1) == '8' and m.group(2) == '8'
        print(f"  Candidate cap lowered to 8: {lowered}")
        results.append(("Change value h", lowered))

        # Test 5b: Enter on a fuzzy row actually flips it. The row labels got
        # shorter in this change (the group name moved to the header), so this is
        # also the check that the panel still maps each row to its fuzzy_* key.
        # Toggled twice so the session ends with all five groups on, like the
        # default the later tests and the config persistence check assume.
        print("\n[Test 5b] Toggle a fuzzy group off and back on")
        drain(master_fd)
        send(master_fd, b"\x1b[B" * 3)  # 候选词数量 -> 模式指示 -> 候选栏位置 -> zh⇄z
        ok, buf = poll_until(master_fd, b"", row_focus_re('zh⇄z'), timeout=5.0)
        screen = clean_ansi(buf.decode('utf-8', errors='replace'))
        drain(master_fd)
        send(master_fd, b"\r")
        ok_off, buf_off = poll_until(master_fd, b"", r'zh⇄z:\s*\[关\]', timeout=5.0)
        drain(master_fd)
        send(master_fd, b"\r")
        ok_on, buf_on = poll_until(master_fd, b"", r'zh⇄z:\s*\[开\]', timeout=5.0)
        toggled = ok and ok_off and ok_on
        print(f"  Row focused: {ok}, flipped to 关: {bool(ok_off)}, back to 开: {bool(ok_on)}")
        results.append(("Toggle fuzzy group", toggled))
        # Back on the candidates row for the next test (three rows up).
        send(master_fd, b"kkk")
        poll_until(master_fd, b"", row_focus_re('候选词数量'), timeout=5.0)

        # Test 6: 'k' back up past the input-language row to the ui-language
        # row, then 'h' switches the UI language; the panel re-labels itself in
        # English.
        print("\n[Test 6] Navigate up (k key) and switch UI language")
        drain(master_fd)
        send(master_fd, b"kk")
        poll_until(master_fd, b"", row_focus_re('界面语言'), timeout=5.0)
        drain(master_fd)
        send(master_fd, b"h")
        ok, buf = poll_until(master_fd, b"", row_focus_re('UI Language'), timeout=10.0)
        screen = clean_ansi(buf.decode('utf-8', errors='replace'))
        print(f"  Screen preview: {repr(screen[:150])}")
        m = row_focus_re('UI Language').search(screen)
        switched = ok and bool(m) and m.group(1) == 'English' and m.group(2) == '1'
        print(f"  Ui language switched to English: {switched}")
        results.append(("Navigate k", switched))

        # Test 7: Close settings with ESC. ESC closes the panel and redraws
        # the shell view. The panel content must be gone and the shell prompt
        # visible again; the changed setting must also be persisted.
        print("\n[Test 7] Close settings (ESC)")
        drain(master_fd)
        # ESC and the probe in ONE write: the ESC is then just the panel's
        # cancel key in this batch, and the rest is processed as ordinary input
        # right after it. Sent separately (old code: ESC, drain, probe), the
        # 50ms orphaned-ESC timer can fire between the two writes and forward a
        # bare ESC into the shell's line -- first byte of the probe lost
        # ("secho: not found"), reproduced at roughly 1 run in 5.
        # Probe the shell rather than matching a prompt string: $SHELL and its
        # startup files decide what a prompt looks like, so only the evaluated
        # probe proves the shell view is live again.
        send(master_fd, b"\x1becho SHELLVIEW$((6*7))\r")
        # Match the shell's answer, not the probe's echo: with the echo in the
        # stream, "SHELLVIEW42" appears even when the shell ran "secho..." and
        # failed, which reported shell_back=True for a dead probe.
        ok, buf = poll_until(master_fd, b"", r'SHELLVIEW42\r', timeout=10.0)
        screen = clean_ansi(buf.decode('utf-8', errors='replace'))
        print(f"  Output length: {len(buf)} bytes")
        print(f"  Screen preview: {repr(screen[:200])}")
        panel_gone = ('Esc/Tab' not in screen
                      and 'UI Language' not in screen
                      and '界面语言' not in screen
                      and 'Close' not in screen)
        shell_back = ok and 'SHELLVIEW42' in screen
        config_file = os.path.join(config_home, "term-ime", "config.json")
        persisted = False
        end_time = time.time() + 5.0
        while time.time() < end_time:
            try:
                with open(config_file) as f:
                    saved = f.read()
                if '"ui_language": "en"' in saved:
                    persisted = True
                    break
            except OSError:
                pass
            time.sleep(0.1)
        closed = shell_back and panel_gone and persisted
        print(f"  Shell view back: {shell_back}, panel gone: {panel_gone}, "
              f"config persisted: {persisted}")
        results.append(("Close settings", closed))

        # Test 8: Closing the panel with the Ctrl+A S chord must not leak the
        # chord's second byte into the shell line. The panel branch stops at
        # the chord byte when the panel closes, and the main loop used to
        # resume AT that byte and forward 's' to the shell -- the probe then ran
        # as "secho ...". Chord and probe go in one write so the batch is not
        # split; the panel is known open from the poll above.
        print("\n[Test 8] Close settings (Ctrl+A S) leaves no stray byte")
        drain(master_fd)
        send(master_fd, b"\x01s")
        ok_open, _ = poll_until(master_fd, b"", r'Close', timeout=5.0)
        drain(master_fd)
        send(master_fd, b"\x01secho CHORDVIEW$((6*7))\r")
        ok, buf = poll_until(master_fd, b"", r'CHORDVIEW42\r', timeout=10.0)
        screen = clean_ansi(buf.decode('utf-8', errors='replace'))
        leaked = bool(re.search(r'secho CHORDVIEW|sCHORDVIEW', screen))
        chord_clean = ok_open and ok and not leaked
        print(f"  panel reopened: {bool(ok_open)}, shell answer: {ok}, "
              f"leaked 's': {leaked}")
        results.append(("Close via chord", chord_clean))

        # Summary
        print("\n" + "=" * 60)
        print("RESULTS SUMMARY")
        print("=" * 60)
        passed = sum(1 for _, r in results if r)
        total = len(results)
        for name, result in results:
            status = "PASS" if result else "FAIL"
            print(f"  [{status}] {name}")
        print(f"\nTotal: {passed}/{total} passed")

        keep_evidence = passed != total
        return passed == total

    finally:
        if keep_evidence:
            dump_failure_evidence(home, config_home)
        try:
            os.kill(pid, signal.SIGKILL)
            os.waitpid(pid, 0)
        except OSError:
            pass
        try:
            os.close(master_fd)
        except OSError:
            pass
        if not os.environ.get("KEEP_TMP"):
            shutil.rmtree(tmp_home, ignore_errors=True)
        else:
            print(f"  kept: {tmp_home}")

if __name__ == "__main__":
    success = test_settings_panel()
    sys.exit(0 if success else 1)
