---
id: input-processor-lone-esc
title: "输入状态机：裸 ESC 与未完成 CSI 必须分开判断"
category: decision
status: active
tags: [input, escape, state-machine, app]
created: "2026-12-11T08:44:52"
updated: "2026-12-11T08:45:18"
---

<!-- compiled_truth -->
## 不变量

`InputProcessor::in_escape()` 表示「转义序列还没走完」，包含两种状态：

- `Escape`：只收到裸 ESC，后面没有任何字节；
- `EscapeCSI`：已收到 `ESC [` 或 `ESC O`，终止字节未到。

凡是「用户按了 ESC」的语义（取消组合态、关闭设置面板、孤儿 ESC 定时器）只能看
`lone_escape()`（仅 `Escape` 状态），不能看 `in_escape()`。

## 为什么

一次 `read()` 可能恰好切在方向键中间：`ESC [` 已进状态机，终止字节还在路上。
把 `in_escape()` 当裸 ESC，会在批次结尾直接取消组合态并 reset。
`tests/test_input_processor.cpp` 的 `LoneEscapeIsNotAPartialCsi` 固定判据：
`ESC` → lone=true；`ESC [` → in_escape=true、lone=false；`ESC [ A` → 全 false。

## 边界

- 未完成的 CSI 留在状态机里等下一批补齐，不为它启动 50ms 孤儿 ESC 定时器；
  否则定时器会把 ESC 转发给 shell，并丢掉已收到的 `[`。
- 设置面板同样只在 `lone_escape()` 时把 ESC 当作关闭键。


## Timeline

- time: 2026-12-11T08:44:52
  kind: decision
  summary: "Created this page: 输入状态机：裸 ESC 与未完成 CSI 必须分开判断"
  source: "2026-12-11 src 全量评审修复轮"
  affects: [input-processor-lone-esc]

- time: 2026-12-11T08:45:18
  kind: decision
  summary: Rewrote compiled_truth to the new best understanding
  source: "2026-12-11 src 全量评审修复轮"
  affects: [input-processor-lone-esc]
