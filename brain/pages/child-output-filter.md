---
id: child-output-filter
title: "子进程输出过滤：外层终端状态由 term-ime 独占"
category: decision
status: active
tags: [terminal, parser, renderer, alt-screen, multiplexer]
created: "2026-12-11T14:23:24"
updated: "2026-12-11T14:23:40"
---

<!-- compiled_truth -->
## 结论

`Renderer::forward_output()` 逐字节转发子进程输出，但会丢弃子进程无权决定的外层终端状态序列：

- alt-screen 开关：DECSET/DECRST 47/1047/1048/1049
- origin mode：`?6h/l`
- 水平边距：`?69h/l`
- 滚动区：`CSI r`（任意参数）
- 软复位：`CSI ! p`
- 硬复位：`ESC c`（RIS）

term-ime 自己拥有外层屏幕、滚动区和 origin mode；子进程（vim 等全屏程序）的 `1049l` 会把外层终端切回主屏，之后的绘制全落在错误的屏上。

## 配套

- `Parser` 在 `?1049h`（以及 47/1047）时 `Screen::push_alternate(clear)`，在 `?1049l` 时 `pop_alternate()`；`?1048h/l` 只存取光标。主屏内容在子进程退出后真的恢复。
- alt-screen 退出被过滤后，Renderer 置 `shell_restored_`；App 在本块解析完后 `redraw_shell(*screen_)` 重画恢复的主屏。
- 过滤器跟踪 OSC/DCS/SOS/PM/APC 字符串体：字符串里出现的同名字节不改写，只认终止符（OSC 为 BEL 或 ST，其余为 ST）。
- 跨 chunk 的不完整 CSI 继续放在 `pending_csi_`（上限 4096），等下一块补齐再决定丢弃或转发。

## 为什么

之前的实现把子进程输出原样转发。alt-screen 是两端都拥有的状态：外层已经在 alt 屏里，子进程再发 `1049l` 就把用户切回主屏。过滤后外层状态只由 term-ime 决定，子进程的“全屏”由阴影模型表达。

## 验证

- gtest：`ParserAlternateScreenRestoresPrimary`、`AlternateScreenSurvivesResize`、`PrivateMode1048SavesCursorOnly`。
- e2e `tests/test_display_config.py`：真 PTY 里让 shell 打印 `1049h` + `2J` + 标记 + `1049l`，断言外层流里没有 1049、alt 内容到达、退出后主屏标记被重画。两条断言都做过回退验证：回退 Parser 处理 → 主屏断言失败；回退过滤 → 转发断言失败。
- 未验证：真实终端上的像素结果；8-bit ST（0x9C）不识别，遇到时停留在字符串态（只影响过滤，不会改写内容）。


## Timeline

- time: 2026-12-11T14:23:24
  kind: decision
  summary: "Created this page: 子进程输出过滤：外层终端状态由 term-ime 独占"
  source: "2026-12-11 未完成功能轮"
  affects: [child-output-filter]

- time: 2026-12-11T14:23:40
  kind: decision
  summary: Rewrote compiled_truth to the new best understanding
  source: "2026-12-11 未完成功能轮"
  affects: [child-output-filter]
