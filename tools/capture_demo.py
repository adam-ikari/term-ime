#!/usr/bin/env python3
"""Regenerate docs/demo/index.html from live terminal captures.

Run from anywhere in the repo after a build; needs tmux. The page is generated
on purpose: hand-copied screenshots rot the moment the bar or the panel
changes, and nobody notices a stale picture in a doc.
"""
import html
import os
import pathlib
import shutil
import subprocess
import tempfile
import time

ROOT = pathlib.Path(__file__).resolve().parent.parent
BIN = ROOT / "build" / "term-ime"
SOCK = "term-ime-demo-%d" % os.getpid()
ROWS, COLS = 24, 80


def tmux(*args):
    subprocess.run(["tmux", "-L", SOCK, "-f", "/dev/null", *args],
                   check=False, capture_output=True, text=True)


def start(home, config):
    cfg_dir = pathlib.Path(home) / ".config" / "term-ime"
    cfg_dir.mkdir(parents=True, exist_ok=True)
    (cfg_dir / "config.json").write_text(config)
    tmux("kill-server")
    tmux("new-session", "-d", "-s", "t", "-x", str(COLS), "-y", str(ROWS),
         "env HOME=%s XDG_CONFIG_HOME=%s/.config XDG_DATA_HOME=%s/.local/share "
         "SHELL=/bin/sh %s" % (home, home, home, BIN))
    time.sleep(9)  # the first rime deploy


def capture(home_name):
    out = subprocess.run(["tmux", "-L", SOCK, "-f", "/dev/null", "capture-pane", "-p", "-t", "t"],
                         capture_output=True, text=True).stdout
    lines = out.splitlines()
    while lines and not lines[0].strip():
        lines.pop(0)
    while lines and not lines[-1].strip():
        lines.pop()
    return html.escape("\n".join(lines))


def send(*keys, literal=False):
    args = ["send-keys", "-t", "t"]
    if literal:
        args.append("-l")
    tmux(*(args + list(keys)))


def frames():
    result = {}
    home = tempfile.mkdtemp(prefix="demo-")
    start(home, "{}")
    send("seq 1 20", "Enter")
    time.sleep(1)
    send("C-a", "Space")
    time.sleep(0.5)
    send("nihao", literal=True)
    time.sleep(1)
    result["candidates"] = capture("candidates")
    send("Escape")
    time.sleep(0.4)
    send("C-a", "s")
    time.sleep(1)
    result["settings"] = capture("settings")
    tmux("kill-server")
    shutil.rmtree(home, ignore_errors=True)

    home = tempfile.mkdtemp(prefix="demo-")
    start(home, '{"candidate_bar_position": "top"}')
    send("seq 1 12", "Enter")
    time.sleep(1)
    result["topbar"] = capture("topbar")
    tmux("kill-server")
    shutil.rmtree(home, ignore_errors=True)
    return result


PAGE = """<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>term-ime 演示：5 分钟上手</title>
<style>
  :root {{ color-scheme: dark; }}
  body {{ margin: 0 auto; max-width: 860px; padding: 2rem 1rem 4rem;
         background: #101418; color: #d7dde3;
         font: 16px/1.65 -apple-system, "Segoe UI", "Noto Sans SC", sans-serif; }}
  h1 {{ font-size: 1.7rem; margin-bottom: .2rem; }}
  h2 {{ margin-top: 2.2rem; border-bottom: 1px solid #25303a; padding-bottom: .3rem; }}
  h3 {{ margin-top: 1.6rem; }}
  p.lead {{ color: #9fb0bf; margin-top: 0; }}
  code {{ background: #1a232b; padding: .1em .35em; border-radius: 4px; }}
  pre.term {{ background: #0b0f13; border: 1px solid #25303a; border-radius: 8px;
              padding: .9rem 1rem; overflow-x: auto; line-height: 1.15;
              color: #cfd8e3; font: 13px/1.15 "SFMono-Regular", "Cascadia Mono",
              "Noto Sans Mono CJK SC", monospace; white-space: pre; }}
  pre.cmd {{ background: #1a232b; border-radius: 6px; padding: .6rem .9rem;
             overflow-x: auto; }}
  ol li, ul li {{ margin: .35rem 0; }}
  .muted {{ color: #7d8b98; font-size: .92rem; }}
</style>
</head>
<body>
<h1>term-ime 演示</h1>
<p class="lead">终端里的中文输入法。下面是在真实终端里跑出来的画面，加上一条 5 分钟上手路径。</p>
<p class="muted">本页由 <code>tools/capture_demo.py</code> 从真实运行捕获生成，不要手改。</p>

<h2 id="five-minutes">5 分钟上手</h2>
<ol>
  <li>
    <p>安装（免 sudo，装到 <code>~/.local</code>）：</p>
<pre class="cmd"><code>curl -fsSL https://adam-ikari.github.io/term-ime/install.sh | bash</code></pre>
  </li>
  <li>
    <p>启动：</p>
<pre class="cmd"><code>ti</code></pre>
    <p>短命令 <code>ti</code> 是主命令，<code>term-ime</code> 是等价别名。</p>
  </li>
  <li>
    <p>按 <code>Ctrl+A Space</code> 切到中文，输入拼音（例如 <code>nihao</code>），候选栏出现在终端底部。</p>
  </li>
  <li>
    <p>空格或数字键选词上屏；<code>Enter</code> 提交当前候选。</p>
  </li>
  <li>
    <p><code>Ctrl+A S</code> 打开设置（界面语言、输入语言、模糊音、候选栏位置等），<code>Esc</code> 关闭并保存。</p>
  </li>
  <li>
    <p><code>Ctrl+A Ctrl+C</code> 退出，终端状态会被还原。</p>
  </li>
</ol>
<p class="muted">可选项：系统安装用 <code>--prefix /usr/local</code>；卸载用 <code>--uninstall</code>（保留配置与学习数据）。详见 <a href="../quickstart.md">docs/quickstart.md</a>。</p>

<h2 id="screens">截图</h2>
<p class="muted">以下都是从真实运行中的 term-ime 捕获的终端画面（80×24，纯文本）。</p>

<h3>1. 拼音输入与候选栏</h3>
<p>输入 <code>nihao</code>，候选栏在底部，按终端宽度自适应。</p>
<pre class="term">{candidates}</pre>

<h3>2. 设置面板</h3>
<p><code>Ctrl+A S</code> 打开：每一行都有说明，模糊音分组折叠在一个框里。</p>
<pre class="term">{settings}</pre>

<h3>3. 候选栏在顶部</h3>
<p>设置里把候选栏位置改成「顶部」后，栏占第一行，shell 区从第二行开始。</p>
<pre class="term">{topbar}</pre>

<h2>更多</h2>
<ul>
  <li><a href="https://adam-ikari.github.io/term-ime/">网站</a>（live 动画演示）</li>
  <li><a href="../quickstart.md">快速开始</a>、<a href="../config.md">配置</a>、<a href="../fuzzy.md">模糊音</a></li>
  <li><a href="../licensing/INVENTORY.md">商业分发许可清单</a></li>
</ul>
</body>
</html>
"""


def main():
    if not BIN.exists():
        raise SystemExit("build/term-ime missing: build first")
    if shutil.which("tmux") is None:
        raise SystemExit("tmux is required")
    try:
        shots = frames()
    finally:
        tmux("kill-server")
    out = ROOT / "docs" / "demo" / "index.html"
    out.write_text(PAGE.format(**shots), encoding="utf-8")
    print("wrote", out)


if __name__ == "__main__":
    main()
