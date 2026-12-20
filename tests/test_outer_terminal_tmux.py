#!/usr/bin/env python3
"""Outer-terminal checks against tmux, which actually interprets VT sequences.

The e2e suites drive term-ime through a bare pty: they read the bytes term-ime
emits but nothing executes them, so "the scroll region is set" is asserted on
the sequence, not on its effect. tmux is a real VT interpreter (and a plausible
outer terminal -- people run term-ime inside it), so here the observable is the
rendered screen: capture-pane after tmux has interpreted everything.

Cases:
  1. bottom bar: `seq 1 40` scrolls inside the shell region; the bar row keeps
     the bar instead of being scrolled away.
  2. top bar: the child's CUP 1;1 lands on terminal row 2 (origin mode), while
     the bar owns row 1.
  3. child alternate screen: ?1049h/l from the child must not take the outer
     screen away from term-ime (the bar stays visible), and the primary view
     comes back afterwards.
  4. CPR: the shadow's cursor-position reply must agree with the cursor
     position the outer terminal actually has (verify-bar-top-real-terminal
     items 11/12), in both bar positions -- top mode exercises origin mode.
  5. runtime switch: changing the bar position from the panel moves the bar
     to the last row when the panel closes (checklist item 8).

Needs tmux; run in CI by the outer-terminal step (ci.yml). TERM_IME_OUTER_TIMEOUT_SCALE
scales every wait, for runs against the sanitizer binary.
"""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time

BIN = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "build", "term-ime")
SOCK = "term-ime-outer-%d" % os.getpid()
ROWS, COLS = 24, 80
# Every wait below is scaled by this. The sanitizer binary is an order of
# magnitude slower, and its first deploy alone outlasts the default waits
# (the vim/less cases then time out mid-startup, which reads as a layout bug).
SCALE = float(os.environ.get("TERM_IME_OUTER_TIMEOUT_SCALE", "1"))

RESULTS = []


def check(name, ok, detail=""):
    RESULTS.append((name, bool(ok)))
    print("  [%s] %-52s %s" % ("PASS" if ok else "FAIL", name, detail[:80]), flush=True)


def tmux(*args, **kw):
    return subprocess.run(["tmux", "-L", SOCK, "-f", "/dev/null", *args],
                          capture_output=True, text=True, **kw)


def capture(rows=ROWS):
    out = tmux("capture-pane", "-p", "-t", "t").stdout
    lines = out.splitlines()
    return lines + [""] * (rows - len(lines))


def send(*keys, literal=False):
    args = ["send-keys", "-t", "t"]
    if literal:
        args.append("-l")
    tmux(*(args + list(keys)))


def wait_text(needle, seconds=60, rows=ROWS):
    end = time.time() + seconds * SCALE
    while time.time() < end:
        lines = capture(rows)
        if any(needle in line for line in lines):
            return lines
        time.sleep(0.2)
    return capture(rows)


def wait_settled(needle, seconds=10, rows=ROWS):
    """Poll a row/needle that appears only after a repaint, not after a sleep.

    The fixed sleeps this replaces raced the repaint on a loaded runner and
    would have made the check flaky in CI.
    """
    return wait_text(needle, seconds=seconds, rows=rows)


def bar_in(line):
    """The bar row's marker: the status text, not just any 'EN' substring.

    less's status line ends with '(END)', which contains 'EN' -- matching the
    bare substring made a less screen that covered the bar read as the bar.
    """
    return line.strip().startswith("[EN]") or "切换" in line


def wait_capture(predicate, seconds=10, rows=ROWS):
    """Poll the rendered pane until predicate(lines) holds (or time runs out)."""
    end = time.time() + seconds * SCALE
    lines = capture(rows)
    while time.time() < end:
        lines = capture(rows)
        if predicate(lines):
            return lines
        time.sleep(0.2)
    return lines


def wait_cursor(expected, seconds=5):
    """Poll tmux's cursor position ("x,y", 0-based) until it reaches expected."""
    end = time.time() + seconds * SCALE
    pos = ""
    while time.time() < end:
        pos = tmux("display-message", "-p", "-t", "t", "#{cursor_x},#{cursor_y}").stdout.strip()
        if pos == expected:
            return pos
        time.sleep(0.1)
    return pos


def wait_input_ready(rows=ROWS, seconds=60):
    """Wait until keys are actually accepted, not just until the bar paints.

    The bar is drawn before the first rime deploy finishes, and keys sent in
    that readiness window can be dropped (the sanitizer binary stretches the
    window past every default wait, which made the vim cases fail mid-startup).
    An Enter is retried until a SECOND prompt line exists: a dropped Enter
    leaves one prompt, an accepted one adds another.
    """
    end = time.time() + seconds * SCALE
    while time.time() < end:
        send("Enter")
        time.sleep(0.2)
        lines = capture(rows)
        if sum(1 for line in lines if line.strip().endswith("$")) >= 2:
            return True
    return False


def start(home, config=None, rows=ROWS):
    cfg_dir = os.path.join(home, ".config", "term-ime")
    os.makedirs(cfg_dir, exist_ok=True)
    with open(os.path.join(cfg_dir, "config.json"), "w") as f:
        json.dump(config or {}, f)
    tmux("kill-server")
    cmd = ("env HOME=%s XDG_CONFIG_HOME=%s/.config XDG_DATA_HOME=%s/.local/share "
           "SHELL=/bin/sh %s" % (home, home, home, BIN))
    tmux("new-session", "-d", "-s", "t", "-x", str(COLS), "-y", str(rows), cmd)
    tmux("set", "-g", "status", "off")
    tmux("resize-window", "-t", "t", "-x", str(COLS), "-y", str(rows))
    lines = wait_text("[EN]", rows=rows)
    wait_input_ready(rows)
    return lines


def main():
    if not os.path.exists(BIN):
        print("binary not found:", BIN)
        return 1
    if shutil.which("tmux") is None:
        print("tmux not installed; this check is manual-only")
        return 1

    try:
        # ---- 1. bottom bar: shell scrolling never reaches the bar row ----
        home = tempfile.mkdtemp(prefix="tmux-outer-")
        lines = start(home)
        check("bottom: starts with the bar painted", any("[EN]" in l for l in lines))
        send("seq 1 40", "Enter")
        lines = wait_text("40")
        bar = lines[ROWS - 1]
        check("bottom: bar still on the last row after scrolling",
              "切换" in bar or "^A" in bar or "EN" in bar, repr(bar.strip()[:60]))
        shell_rows = lines[: ROWS - 1]
        check("bottom: the scrolled output stayed above the bar",
              any("40" == l.strip() for l in shell_rows))
        tmux("kill-server")
        shutil.rmtree(home, ignore_errors=True)

        # ---- 2. top bar: origin mode maps the child's row 1 onto row 2 ----
        home = tempfile.mkdtemp(prefix="tmux-outer-")
        lines = start(home, {"candidate_bar_position": "top"})
        check("top: starts with the bar painted", any("[EN]" in l for l in lines))
        send("printf '\\033[1;1HTOPX'", "Enter")
        lines = wait_text("TOPX")
        check("top: CUP 1;1 landed on terminal row 2", lines[1].startswith("TOPX"), repr(lines[1][:20]))
        check("top: bar keeps row 1", "EN" in lines[0] or "切换" in lines[0], repr(lines[0][:40]))
        tmux("kill-server")
        shutil.rmtree(home, ignore_errors=True)

        # ---- 3. child alternate screen: outer ownership stays with term-ime ----
        home = tempfile.mkdtemp(prefix="tmux-outer-")
        lines = start(home)
        send("echo PRIMARY_MARK", "Enter")
        lines = wait_text("PRIMARY_MARK")
        check("alt: primary marker before entering alt", any("PRIMARY_MARK" in l for l in lines))
        send("printf '\\033[?1049hALT_MARK'", "Enter")
        lines = wait_text("ALT_MARK")
        check("alt: child alt content reached the outer screen", any("ALT_MARK" in l for l in lines))
        bar = lines[ROWS - 1]
        check("alt: bar survived the child's ?1049h", "切换" in bar or "EN" in bar, repr(bar.strip()[:60]))
        send("printf '\\033[?1049l'", "Enter")
        lines = wait_settled("PRIMARY_MARK")
        check("alt: primary view repainted after ?1049l", any("PRIMARY_MARK" in l for l in lines))
        tmux("kill-server")
        shutil.rmtree(home, ignore_errors=True)

        # ---- 4. settings overlay: fullscreen panel, then the shell view back ----
        home = tempfile.mkdtemp(prefix="tmux-outer-")
        lines = start(home)
        send("C-a", "s")
        lines = wait_text("界面语言", seconds=10)
        check("panel: opens over the shell", any("界面语言" in l for l in lines))
        send("Escape")
        lines = wait_settled("$")
        check("panel: closes and the shell prompt is back", any(l.strip().endswith("$") for l in lines))
        tmux("kill-server")
        shutil.rmtree(home, ignore_errors=True)

        # ---- 5. the settings panel's position must not depend on the bar ----
        # render_settings turns origin mode off before drawing the fullscreen
        # overlay; with a top bar origin mode is otherwise on, so a missing
        # toggle would shift the whole panel down one row (and cut its bottom).
        def panel_first_row(config):
            home = tempfile.mkdtemp(prefix="tmux-outer-")
            start(home, config)
            send("C-a", "s")
            lines = wait_text("界面语言", seconds=10)
            tmux("kill-server")
            shutil.rmtree(home, ignore_errors=True)
            rows = [idx for idx, line in enumerate(lines) if "╭" in line]
            return rows[0] if rows else None

        bottom_row = panel_first_row({})
        top_row = panel_first_row({"candidate_bar_position": "top"})
        check("panel: same row with the bar on top", bottom_row is not None and bottom_row == top_row,
              "bottom=%s top=%s" % (bottom_row, top_row))

        # ---- 6. switching the bar position from the panel at runtime ----
        # Real-terminal checklist item 8. The row applies immediately
        # (on_settings_change -> Renderer::set_bar_position), so after closing
        # the panel the shell view must be redrawn for a bottom bar. The focused
        # row is the only one whose value is bracketed, so '[顶部]' also proves
        # the four Downs landed on the right row.
        home = tempfile.mkdtemp(prefix="tmux-outer-")
        lines = start(home, {"candidate_bar_position": "top"})
        check("switch: starts with the bar on row 1", "EN" in lines[0] or "切换" in lines[0],
              repr(lines[0][:40]))
        send("C-a", "s")
        wait_text("界面语言", seconds=10)
        send("Down", "Down", "Down", "Down")
        lines = wait_text("候选栏位置: [顶部]", seconds=5)
        check("switch: panel row shows the current value", any("候选栏位置: [顶部]" in l for l in lines))
        send("h")
        lines = wait_text("候选栏位置: [底部]", seconds=5)
        check("switch: h flips the value to bottom", any("候选栏位置: [底部]" in l for l in lines))
        send("Escape")
        lines = wait_capture(lambda ls: any(l.strip().endswith("$") for l in ls[: ROWS - 1])
                             and bar_in(ls[ROWS - 1]), seconds=10)
        bar = lines[ROWS - 1]
        check("switch: bar moved to the last row after closing", bar_in(bar),
              repr(bar.strip()[:60]))
        check("switch: shell prompt is above the new bar",
              any(l.strip().endswith("$") for l in lines[: ROWS - 1]))
        tmux("kill-server")
        shutil.rmtree(home, ignore_errors=True)

        # ---- 6. outer resize: the bar follows the new last row ----
        home = tempfile.mkdtemp(prefix="tmux-outer-")
        lines = start(home)
        tmux("resize-window", "-t", "t", "-x", "40", "-y", "20")
        # Poll the repaint instead of sleeping: a fixed wait races it on a
        # loaded runner (the discipline 64515e8 established for this suite).
        lines = wait_capture(lambda ls: bar_in(ls[19]), seconds=10, rows=20)
        bar = lines[19]
        check("resize: bar moved to the new last row", bar_in(bar), repr(bar.strip()[:60]))
        check("resize: shell area is above the bar", any(l.strip().endswith("$") for l in lines[:19]))
        tmux("kill-server")
        shutil.rmtree(home, ignore_errors=True)

        # ---- 7. sequences the child may not impose on the outer terminal ----
        # The filter's contract (child-output-filter): the child may not change
        # the outer origin mode, scroll region or reset it. Here the outer is a
        # real VT interpreter, so a leaked sequence has a visible effect.
        home = tempfile.mkdtemp(prefix="tmux-outer-")
        start(home, {"candidate_bar_position": "top"})
        send("printf '\\033[?6l\\033[1;1HOWNX'", "Enter")
        lines = wait_text("OWNX")
        check("child ?6l does not move the outer origin", lines[1].startswith("OWNX"), repr(lines[1][:20]))
        send("printf '\\033c'", "Enter")  # RIS
        lines = wait_settled("切换")
        check("child RIS does not reset the outer screen",
              any("EN" in l or "切换" in l for l in lines[:2]))
        send("printf '\\033[5;10r'; seq 1 20", "Enter")
        lines = wait_text("20")
        check("child DECSTBM does not shrink the outer region",
              any(l.strip() == "20" for l in lines[11:]))
        tmux("kill-server")
        shutil.rmtree(home, ignore_errors=True)

        # ---- 8. a real fullscreen child (vim) ----
        # vim takes the alternate screen from terminfo. The filter owns the outer
        # one, so the bar must stay visible while it runs, and on :q! the shadow
        # restores the primary view -- BEFORE_MARK is only back if the alt round
        # trip really happened, since vim drew over those rows.
        home = tempfile.mkdtemp(prefix="tmux-outer-")
        start(home)
        send("echo BEFORE_MARK", "Enter")
        wait_text("BEFORE_MARK")
        send("vim -u NONE", "Enter")
        lines = wait_capture(lambda ls: any("~" in l for l in ls[1:]) and bar_in(ls[ROWS - 1]))
        check("vim: bar stays while a fullscreen child runs",
              bar_in(lines[ROWS - 1]), repr(lines[ROWS - 1].strip()[:40]))
        send("Escape", ":q!", "Enter")
        lines = wait_text("BEFORE_MARK", seconds=15)
        check("vim: primary view restored after :q!", any("BEFORE_MARK" in line for line in lines))
        tmux("kill-server")
        shutil.rmtree(home, ignore_errors=True)

        # ---- 9. settings overlay over a running fullscreen child ----
        # The panel hides the child's output while the shadow keeps parsing it;
        # on close redraw_shell must bring the child's screen back, and the
        # child must still be alive to quit normally afterwards.
        home = tempfile.mkdtemp(prefix="tmux-outer-")
        start(home)
        send("echo BEFORE_MARK", "Enter")
        wait_text("BEFORE_MARK")
        marker = os.path.join(home, "vim-marker.txt")
        with open(marker, "w") as fh:
            fh.write("VIMFILE_MARK\n")
        send("vim -u NONE " + marker, "Enter")
        # vim must have drawn before the panel is opened over it, otherwise the
        # panel covers the shell prompt and the restore checks assert nothing.
        wait_capture(lambda ls: any("VIMFILE_MARK" in l for l in ls), seconds=15)
        send("C-a", "s")
        lines = wait_text("界面语言", seconds=10)
        check("overlay: panel opens over a fullscreen child", any("界面语言" in l for l in lines))
        send("Escape")
        lines = wait_text("VIMFILE_MARK", seconds=10)
        check("overlay: child screen restored after closing", any("VIMFILE_MARK" in l for l in lines))
        send("Escape", ":q!", "Enter")
        lines = wait_text("BEFORE_MARK", seconds=15)
        check("overlay: child still quits cleanly afterwards", any("BEFORE_MARK" in l for l in lines))
        os.unlink(marker)
        tmux("kill-server")
        shutil.rmtree(home, ignore_errors=True)

        # ---- 10. 20-row terminal: the panel is exactly full height ----
        # The frame is as tall as the terminal, so a shell scroll region left
        # in place made the last line feed scroll its top border away. The
        # top border is the observable.
        home = tempfile.mkdtemp(prefix="tmux-outer-")
        start(home, rows=20)
        send("C-a", "s")
        lines = wait_text("界面语言", seconds=10, rows=20)
        check("20 rows: panel keeps its top border", any("╭" in l for l in lines[:20]))
        check("20 rows: panel keeps its bottom border", any("╰" in l for l in lines[:20]))
        tmux("kill-server")
        shutil.rmtree(home, ignore_errors=True)

        # ---- 11/12. CPR: the reply must match where the outer cursor is ----
        # verify-bar-top-real-terminal.md items 11/12 need a real terminal
        # because a bare pty only sees the reply bytes. Here the outer terminal
        # is a real VT interpreter, so the observable is the cursor position
        # tmux actually holds while the child waits: the shadow's answer is
        # only right if it agrees with that. Top mode repeats it with origin
        # mode on, where child row 3 must map to screen row 4 while the reply
        # stays in child coordinates.
        def cpr_evidence(config):
            home = tempfile.mkdtemp(prefix="tmux-outer-")
            start(home, config)
            send("printf '\\033[3;5H'; sleep 30", "Enter")
            expected = "4,3" if config.get("candidate_bar_position") == "top" else "4,2"
            pos = wait_cursor(expected)
            send("C-c")
            wait_settled("$")
            send("stty -icanon -echo; printf '\\033[3;5H\\033[6n'; "
                 "dd bs=6 count=1 2>/dev/null | cat -v; stty icanon echo", "Enter")
            lines = wait_text("[3;5R")
            replied = any("[3;5R" in l for l in lines)
            tmux("kill-server")
            shutil.rmtree(home, ignore_errors=True)
            return pos, replied

        pos, replied = cpr_evidence({})
        check("cpr bottom: ESC[3;5H really puts the cursor at row 3 col 5",
              pos == "4,2", "cursor_x,cursor_y=%s" % pos)
        check("cpr bottom: the reply says 3;5", replied)
        pos, replied = cpr_evidence({"candidate_bar_position": "top"})
        check("cpr top: ESC[3;5H lands on screen row 4 (origin mode)",
              pos == "4,3", "cursor_x,cursor_y=%s" % pos)
        check("cpr top: the reply stays in child coordinates 3;5", replied)

        # ---- 13/14. fullscreen child with the bar on top (checklist 5/6) ----
        # Origin mode plus a scroll region plus a child that takes the alt
        # screen is the riskiest combination: vim/less draw rows 1..N in their
        # own coordinates, and the bar must keep the outer row 1.
        home = tempfile.mkdtemp(prefix="tmux-outer-")
        start(home, {"candidate_bar_position": "top"})
        send("echo BEFORE_MARK", "Enter")
        wait_text("BEFORE_MARK")
        send("vim -u NONE", "Enter")
        lines = wait_capture(lambda ls: any("~" in l for l in ls[1:]) and bar_in(ls[0]))
        check("vim top: bar keeps row 1 while vim runs",
              bar_in(lines[0]), repr(lines[0].strip()[:40]))
        send("Escape", ":q!", "Enter")
        lines = wait_text("BEFORE_MARK", seconds=15)
        check("vim top: primary view restored after :q!",
              any("BEFORE_MARK" in l for l in lines))
        check("vim top: bar still on row 1 after the child exits",
              bar_in(lines[0]), repr(lines[0].strip()[:40]))

        marker = os.path.join(home, "less-marker.txt")
        with open(marker, "w") as fh:
            fh.write("LESSFILE_MARK\n")
        send("less " + marker, "Enter")
        lines = wait_capture(lambda ls: any("(END)" in l for l in ls))
        check("less top: bar keeps row 1 while less runs",
              bar_in(lines[0]), repr(lines[0].strip()[:40]))
        check("less top: less shows the file below row 1",
              any("LESSFILE_MARK" in l for l in lines[1:]))
        send("q")
        lines = wait_settled("$", seconds=10)
        check("less top: shell view back after q",
              any(l.strip().endswith("$") for l in lines[1:]))
        os.unlink(marker)
        tmux("kill-server")
        shutil.rmtree(home, ignore_errors=True)

        # ---- 15. top bar: shell output scrolls in rows 2..N (checklist 3/4) ----
        # With the bar on top the shell owns a region that starts at row 2, so
        # the observable is that row 1 keeps the bar while the output fills and
        # scrolls below it.
        home = tempfile.mkdtemp(prefix="tmux-outer-")
        start(home, {"candidate_bar_position": "top"})
        send("seq 1 40", "Enter")
        lines = wait_text("40")
        check("scroll top: bar keeps row 1 after scrolling",
              bar_in(lines[0]), repr(lines[0].strip()[:40]))
        check("scroll top: the output scrolled inside rows 2..N",
              any(l.strip() == "40" for l in lines[1:]))
        check("scroll top: row 1 is not shell output", "40" not in lines[0])
        tmux("kill-server")
        shutil.rmtree(home, ignore_errors=True)

        # ---- 16. less at the bottom: its status line stays above the bar ----
        # Checklist item 9's less half. The screen is filled first so less puts
        # its status line on the terminal's last row -- the row the bar owns.
        home = tempfile.mkdtemp(prefix="tmux-outer-")
        start(home)
        send("seq 1 40", "Enter")
        wait_text("40")
        marker = os.path.join(home, "less-marker.txt")
        with open(marker, "w") as fh:
            fh.write("LESSBOTTOM_MARK\n")
        send("less " + marker, "Enter")
        lines = wait_capture(lambda ls: any("(END)" in l for l in ls))
        check("less bottom: bar keeps the last row", bar_in(lines[ROWS - 1]),
              repr(lines[ROWS - 1].strip()[:40]))
        check("less bottom: less status line is above the bar",
              any("(END)" in l for l in lines[: ROWS - 1]))
        check("less bottom: file shown above the bar",
              any("LESSBOTTOM_MARK" in l for l in lines[: ROWS - 1]))
        send("q")
        wait_settled("$", seconds=10)
        os.unlink(marker)
        tmux("kill-server")
        shutil.rmtree(home, ignore_errors=True)

        # ---- 17. settings overlay over a fullscreen child, bar on top ----
        # The deepest combination: origin mode and margins are on for the top
        # bar, the panel drawing turns origin mode off, and the child owns the
        # alternate screen. Closing must restore the child's screen and the top
        # layout; quitting the child must restore the shell.
        home = tempfile.mkdtemp(prefix="tmux-outer-")
        start(home, {"candidate_bar_position": "top"})
        marker = os.path.join(home, "vim-marker.txt")
        with open(marker, "w") as fh:
            fh.write("TOPOVERLAY_MARK\n")
        send("vim -u NONE " + marker, "Enter")
        wait_capture(lambda ls: any("TOPOVERLAY_MARK" in l for l in ls))
        send("C-a", "s")
        lines = wait_text("界面语言", seconds=10)
        check("overlay top: panel opens over the child", any("界面语言" in l for l in lines))
        send("Escape")
        lines = wait_capture(lambda ls: any("TOPOVERLAY_MARK" in l for l in ls) and bar_in(ls[0]),
                             seconds=10)
        check("overlay top: child screen restored after closing",
              any("TOPOVERLAY_MARK" in l for l in lines))
        check("overlay top: bar back on row 1", bar_in(lines[0]), repr(lines[0].strip()[:40]))
        send("Escape", ":q!", "Enter")
        lines = wait_settled("$", seconds=15)
        check("overlay top: child quits cleanly", any(l.strip().endswith("$") for l in lines))
        tmux("kill-server")
        shutil.rmtree(home, ignore_errors=True)

        # ---- 18. terminal shrinks while the settings panel is open ----
        # render_settings passes the terminal rows to the panel, which turns
        # into a scrollable viewport under 19 rows. The element test renders
        # SettingsPanel directly, so this is the only check of that wiring:
        # if the row count were not passed, the 19-row box would be clipped
        # and the bottom border would be missing at 12 rows.
        home = tempfile.mkdtemp(prefix="tmux-outer-")
        start(home)
        send("C-a", "s")
        wait_text("界面语言", seconds=10)
        tmux("resize-window", "-t", "t", "-x", "60", "-y", "12")
        lines = wait_capture(lambda ls: any("╰" in l for l in ls[11:12]), seconds=10, rows=12)
        check("panel shrink: content still drawn at 12 rows",
              any("界面语言" in l for l in lines[:12]))
        check("panel shrink: bottom border on the last row",
              any("╰" in l for l in lines[11:12]), repr(lines[11][:40]))
        tmux("resize-window", "-t", "t", "-x", str(COLS), "-y", str(ROWS))
        lines = wait_capture(lambda ls: any("界面语言" in l for l in ls), seconds=10)
        check("panel grow: content back at 24 rows", any("界面语言" in l for l in lines))
        send("Escape")
        wait_settled("$")
        tmux("kill-server")
        shutil.rmtree(home, ignore_errors=True)
    finally:
        tmux("kill-server")

    passed = sum(1 for _, ok in RESULTS if ok)
    print("\n===== %d/%d PASS =====" % (passed, len(RESULTS)))
    return 0 if passed == len(RESULTS) else 1


if __name__ == "__main__":
    sys.exit(main())
