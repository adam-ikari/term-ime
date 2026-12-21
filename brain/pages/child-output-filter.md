---
id: child-output-filter
title: "子进程输出过滤：外层终端状态由 term-ime 独占"
category: decision
status: active
tags: [terminal, parser, renderer, alt-screen, multiplexer]
created: "2026-12-11T14:23:24"
updated: "2026-12-19T06:06:06"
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
- 过滤器跟踪 OSC/DCS/SOS/PM/APC 字符串体。终止语义以真实终端为准（tmux 实测）：
  - BEL 只终止 OSC；DCS/SOS/PM/APC 里 BEL 是正文。
  - ST 是 `ESC \`，也是 8-bit `0x9C` 与 UTF-8 形式的 `C2 9C`。
  - 字符串体按 UTF-8 解码：`0x9C` 作为多字节字符的续字节时是正文（`东` = `E4 B8 9C`），不是 ST。
  - 字符串里的 ESC 不是正文：真实终端在 ESC 处结束字符串并开始新转义序列。过滤器先补一个 ST 关掉外层字符串，再把后续字节按正常序列过滤，所以 `?1049l` 仍会被丢弃。
- 跨 chunk 的不完整 CSI 放在 `pending_csi_`（上限 4096），等下一块补齐再决定丢弃或转发；字符串体里 chunk 末尾的 ESC 同样等下一块。

## 为什么

之前的实现把子进程输出原样转发。alt-screen 是两端都拥有的状态：外层已经在 alt 屏里，子进程再发 `1049l` 就把用户切回主屏。过滤后外层状态只由 term-ime 决定，子进程的“全屏”由阴影模型表达。

## 验证

- gtest：`ParserAlternateScreenRestoresPrimary`、`AlternateScreenSurvivesResize`、`PrivateMode1048SavesCursorOnly`；字符串终止语义：`ParserOscBodyDoesNotEndOnUtf8ContinuationByte`、`ParserBelDoesNotEndDcs`、`ParserEscInsideStringStartsANewSequence`、`ParserUtf8EncodedStTerminatesString`。
- e2e `tests/test_display_config.py`：真 PTY 里让 shell 打印 `1049h` + `2J` + 标记 + `1049l`，断言外层流里没有 1049、alt 内容到达、退出后主屏标记被重画。两条断言都做过回退验证：回退 Parser 处理 → 主屏断言失败；回退过滤 → 转发断言失败。
- e2e 字符串终止（2026-12-18）：`printf '\033]0;t\234\033[?1049l'`（8-bit ST 终止）与 `printf '\033]0;u\033[?1049l'`（未终止 OSC）都不得把 `?1049l` 漏进外层流。旧二进制 30/32、新二进制 32/32。
- 未验证：真实终端上的像素结果。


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

- time: 2026-12-18T21:19:44
  kind: decision
  summary: Rewrote compiled_truth to the new best understanding
  source: brain update-truth
  affects: [child-output-filter]

- time: 2026-12-18T21:28:42
  kind: evidence
  summary: "2026-12-18：ASan+UBSan 下 Utf8Test 83 例、五个 fuzzer（parser/input/screen/settings/config）各 2000 例干净；字符串状态机吃不可信字节的路径无内存/UB 报告。"
  source: "本次巡检：build-asan 验证"
  affects: [child-output-filter]

- time: 2026-12-18T22:21:11
  kind: evidence
  summary: "2026-12-18：补 C1 引导的字符串跟踪。过滤器原先只认 ESC 引导的 OSC/DCS/...；外层终端把 raw C1（0x9D）与 UTF-8 C1（C2 9D）也当字符串打开，过滤器不知道，字符串里的 ESC 之后整条 CSI 被丢掉，外层终端收不到结束符，后续输出被吞。现在普通状态记 UTF-8 续字节数（raw C1 只在字符外才是引导符，C2 跨 chunk 留 pending 等下一字节），进入字符串同步「BEL 只终止 OSC」。e2e：C2 9D / raw 0x9D 后跟 ?1049l，断言出现补救 ST 且不漏 ?1049l；旧二进制 32/34、新二进制 34/34。"
  source: "本次巡检：test_display_config.py"
  affects: [child-output-filter]

- time: 2026-12-18T22:57:49
  kind: evidence
  summary: "2026-12-18：补 C1 CSI。raw 0x9B 与 UTF-8 C2 9B 也是 CSI，外层终端会执行；过滤器原先只认 ESC [，子进程用 C1 terminfo 发 ?1049l 就能绕过备用屏保护。现在 CSI 解析统一从三种引导符进入（ESC[ / 0x9B / C2 9B），跨 chunk 仍走 pending。e2e：两种形式的 ?1049l 都不得出现在外层流；旧二进制 35/37、新二进制 37/37。"
  source: "本次巡检：test_display_config.py"
  affects: [child-output-filter]

- time: 2026-12-19T00:38:53
  kind: evidence
  summary: "2026-12-18：tmux 外层验证补三条越权序列：子进程发 ?6l / RIS / CSI 5;10r 后，外层 origin 不跟着动（CUP 1;1 仍落第 2 行）、RIS 不重置屏幕（栏还在）、滚动区仍是 term-ime 的（seq 1 20 的最后一行在第 11 行以下）。变异：去掉 ?6 丢弃规则后 origin 用例失败（19/20），还原 20/20。"
  source: "本次巡检：test_outer_terminal_tmux.py"
  affects: [child-output-filter]

- time: 2026-12-19T06:06:06
  kind: evidence
  summary: "2026-12-19：字符串体扫描收敛为 terminal::StringBody（src/terminal/string_body.hpp），Parser 与输出过滤器共用同一份 UTF-8 续字节/ST/BEL 规则，避免两处漂移；新增 4 个直接单测，CTest 182/182、test_display_config 39/39、全量 e2e 0 failed（5449888）。"
  source: "本次巡检：共享状态机重构"
  affects: [child-output-filter]
