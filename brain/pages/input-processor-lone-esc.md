---
id: input-processor-lone-esc
title: "输入状态机：裸 ESC 与未完成 CSI 必须分开判断"
category: decision
status: active
tags: [input, escape, state-machine, app]
created: "2026-12-11T08:44:52"
updated: "2026-12-18T19:33:12"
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
- 例外：`Escape` / `EscapeCSI` 状态下 Ctrl+A 重新开始 chord 前缀
  （`b38fb5d`、`3bd9564`）。Ctrl+A 是应用级前缀，且新输入本来就会清掉孤儿
  ESC 定时器（「新输入取代待定 ESC」）；若把它粘进序列转发，chord 与它的
  定时器同时丢失：Ctrl+A Space 不切换、Ctrl+A Ctrl+C 不退出（fuzz seed
  1024/1036 卡死就是后者的 CSI 形态）。
- 设置面板同样只在 `lone_escape()` 时把 ESC 当作关闭键。
- 定时器只能有一个：重新布防前先清掉旧的（`be2c186`）。否则面板已把 ESC
  当取消键消费之后，旧定时器仍会触发，把一个陈旧 ESC 注入 shell 正在编辑的行
  （现象：命令首字节丢失，`secho: not found`）。
- 面板分支里 Ctrl+A chord 的第二个字节只能处理一次：chord 关闭面板后循环下标
  必须越过它（`64e6629`），否则 `s` 被主循环当普通按键再处理，shell 行同样变成
  `secho ...`。这与孤儿 ESC 定时器是同一现象的两个来源，别只查一个。

## 已知残留（测试侧）

无。旧的「ESC 关闭 + 探测命令偶发首字节丢失」记录写于 `cadded4` 之前，之后不可
复现：24 忙循环下连跑 8 次全过（cadded4 提交信息），2026-12-16 再压测 6/6 全过，
同日全量 e2e 0 failed、0 flaked。若再出现，先看日志里的 poll 停止原因与 child
退出码，不要先假定是 ESC 定时器。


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

- time: 2026-12-16T17:14:38
  kind: decision
  summary: "ESC 关闭面板的 e2e 残留已不可复现（压载 6/6、全量 e2e 0 flaked）；补记 chord 字节二次处理是 secho 的第二个来源"
  source: "2026-12-16 压测与全量 e2e"
  affects: [input-processor-lone-esc]

- time: 2026-12-16T17:14:38
  kind: decision
  summary: "确认测试侧残留已消失：cadded4 后压载 8/8，本轮 24 忙循环 6/6，全量 e2e 0 flaked；记录 chord 字节二次处理为 secho 的第二来源"
  source: "2026-12-16 压测与全量 e2e"
  affects: [input-processor-lone-esc]

- time: 2026-12-16T17:38:13
  kind: decision
  summary: "补记 EscapeCSI 状态下 Ctrl+A 重新开始 chord 前缀（quit chord 不再被吞）"
  source: 2026-12-16 fuzz seed 1024/1036
  affects: [input-processor-lone-esc]

- time: 2026-12-16T18:15:00
  kind: decision
  summary: "Ctrl+A 在 Escape/EscapeCSI 两种待定转义状态下都重新开始 chord 前缀（b38fb5d、3bd9564）"
  source: "2026-12-16 fuzz 与 SM 修复"
  affects: [input-processor-lone-esc]

- time: 2026-12-18T19:33:12
  kind: evidence
  summary: "2026-12-18：新增键盘状态机确定性 fuzzer（tests/fuzz_input.cpp，ctest 名 fuzz-input）。不变量：lone⇒in_escape、forward 必带数据、toggle 无数据、转义缓冲≤300、'~' 清空任何状态、Ctrl+A Space 必切换。变异验证：删掉 Prefix+Space 转移后 seed=1 报错；Release 5000 cases、ASan+UBSan 1000 cases clean。"
  source: "本次巡检：fuzz-input"
  affects: [input-processor-lone-esc]
