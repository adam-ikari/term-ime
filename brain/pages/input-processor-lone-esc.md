---
id: input-processor-lone-esc
title: "输入状态机：裸 ESC 与未完成 CSI 必须分开判断"
category: decision
status: active
tags: [input, escape, state-machine, app]
created: "2026-12-11T08:44:52"
updated: "2026-12-16T03:57:39"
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
- 定时器只能有一个：重新布防前先清掉旧的（`be2c186`）。否则面板已把 ESC
  当取消键消费之后，旧定时器仍会触发，把一个陈旧 ESC 注入 shell 正在编辑的行
  （现象：命令首字节丢失，`secho: not found`）。

## 已知残留（测试侧）

`test_settings_panel_e2e` 的 ESC 关闭 + 探测命令仍偶发首字节丢失：这需要
ESC 恰好在一次 read 批次的末尾、且与探测行分属两批。e2e 在负载下仍偶发
（全量运行中表现为 flaked-recovered）；修法是探测行自带容错或应用侧把
「面板关闭时的 ESC」直接标记为已处理，不做定时器消歧。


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

- time: 2026-12-16T03:57:39
  kind: decision
  summary: Rewrote compiled_truth to the new best understanding
  source: "2026-12-16 e2e 残留 ESC 定时器排查(be2c186)"
  affects: [input-processor-lone-esc]

- time: 2026-12-16T03:57:39
  kind: evidence
  summary: "e2e 负载复现: stale ESC timer 使 shell 行首字节丢失; be2c186 清旧定时器"
  source: 2026-12-16
  affects: [input-processor-lone-esc]
