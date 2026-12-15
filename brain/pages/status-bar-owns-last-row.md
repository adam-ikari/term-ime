---
id: status-bar-owns-last-row
title: "状态栏占用终端最后一行：可用区 = rows-1，resize 后必须清 Renderer::last_bar_sig_"
category: decision
status: active
tags: [terminal, layout, resize, renderer]
created: "2026-09-14T15:18:16"
updated: "2026-12-11T11:59:32"
---

<!-- compiled_truth -->
候选/状态栏默认渲染在终端**最后一行**（`candidate_bar_position: "bottom"`），也可配置到**第一行**（`"top"`）。无论哪种，它都属于 UI 保留区，不属于 shell/PTY 的绘制区。

## 规则

1. 可用行数 = `rows - 1`。`Pty`（winsize 下发）与 `Screen`（网格分配）**都**按 `rows - 1`，两处必须一致，否则光标行归属错位、内容被栏覆盖。
2. 栏的位置决定 shell 区起点与 origin mode（`Renderer::apply_layout`）：
   - `bottom`：shell 区 1..rows-1，滚动区 `ESC[1;rows-1r`，origin mode 关。
   - `top`：shell 区 2..rows，滚动区 `ESC[2;rowsr`，origin mode 开（`ESC[?6h`）。origin mode 让子进程的 1-based 行寻址整体落到 2..rows；没有它，verbatim 转发的绝对光标序列会整体上移一行并压到栏上。
3. `Renderer` 用 `last_bar_sig_` 做栏重绘去重。任何尺寸变化（`SIGWINCH` / resize 路径）之后**必须清 `last_bar_sig_`**，否则新宽度下签名未变，栏保持旧宽度不再重绘。
4. PTY 的 winsize 必须取真实终端尺寸（`ioctl(TIOCGWINSZ)` 结果），不要用硬编码或上一次缓存的尺寸；尺寸变化后同步给 PTY，shell 才知道真实可用区。
5. 栏在顶部时，画栏本身要临时退出 origin mode（origin mode 下 CUP 到不了滚动区之外），用 DECSC/DECRC 恢复光标与模式；设置面板是全屏覆盖，绘制前退出 origin mode，关闭时 `redraw_shell()` 再恢复。
6. 子进程若重置滚动区（`ESC[r`）、切 origin mode（`ESC[?6h/l`）或 RIS（`ESC c`），顶栏的坐标映射会失效。`forward_output` 只置标记，App 在本块解析完后重新断言布局并从 `Screen` 模型重绘。

## 为什么难自己读出来

规则分散在 `src/terminal/pty.cpp`、`src/terminal/screen.cpp`、`src/ui/renderer.cpp`、`src/core/app.cpp`；任一处的 `rows - 1` 漏改、`last_bar_sig_` 漏清或 origin mode 漏切都只在 resize / 覆盖层场景下才暴露。

## 验证边界

origin-mode 映射依赖外层终端实现标准 DECOM 语义。仓库的 e2e 用的是一条裸 pty，不做 VT 解释，所以能验证的是发出的序列（滚动区参数、`?6h`、栏在 row 1 的寻址）与阴影模型的重绘，不是真实终端上的像素结果。全屏程序（vim 等）自身会改滚动区/origin mode，靠规则 6 的修复路径兜底，但未在真机验证。

## 影响面

`src/terminal/pty.cpp`、`src/terminal/screen.cpp`、`src/ui/renderer.cpp`、`src/core/app.cpp`（尺寸同步与布局）。相关：[[parser-stream-state-contract]]、[[config-runtime-binding]]。


## Timeline

- time: 2026-09-14T15:18:16
  kind: decision
  summary: "Created this page: 状态栏占用终端最后一行：可用区 = rows-1，resize 后必须清 Renderer::last_bar_sig_"
  source: "2026-09-14 终端/输入法缺陷修复"
  affects: [status-bar-owns-last-row]

- time: 2026-09-14T15:18:16
  kind: decision
  summary: "状态栏固定占最后一行 → shell 可用区为 rows-1，Pty 与 Screen 都按 rows-1；任何 resize 后必须清 Renderer::last_bar_sig_，否则状态栏不会按新宽度重绘"
  source: "2026-09-14 终端/输入法缺陷修复"
  affects: [status-bar-owns-last-row]

- time: 2026-09-28T19:36:10
  kind: decision
  summary: "Pty::resize 对 rows/cols 做 1..65535 钳制后再 static_cast<unsigned short>：原先直接窄化，越界值会回绕成另一个合法尺寸（winsize 两个字段都是 unsigned short）。这是兜底而非活 bug——两个调用方（SIGWINCH 路径与启动路径）都已做过范围检查，钳制的价值在于新增调用方不必重复实现检查，越界时会打一条 warn 而不是悄悄换个尺寸。"
  source: "2026-09-28 代码评审修复轮（第 4 提交）"
  affects: [status-bar-owns-last-row]

- time: 2026-12-11T11:59:32
  kind: decision
  summary: "栏不再固定最后一行：默认 bottom，可配置 top（滚动区 2..rows + origin mode）"
  source: "2026-12-11 显示配置接线"
  affects: [status-bar-owns-last-row]
