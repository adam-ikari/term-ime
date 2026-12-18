---
id: passthrough-query-architecture
title: "查询由真实终端应答:term-ime 不自答(反自建响应机制)"
category: decision
status: active
tags: [terminal, parser, architecture, query]
created: "2026-09-17T15:26:24"
updated: "2026-12-18T16:27:23"
---

<!-- compiled_truth -->
## 现状（2026-12-16 起，取代 2026-09-17 的「全部透传」）

查询分两类，边界是「答案是否依赖 shadow 状态」：

1. **由 term-ime 回答（shadow Screen 是权威）**：CPR `ESC[6n` 与 DSR 状态 `ESC[5n`。
   term-ime 独占外层 alt-screen、滚动区与 origin mode（[[status-bar-owns-last-row]]、
   [[child-output-filter]]），子进程问真实终端拿到的坐标不是它看到的坐标。
   `Parser::handle_csi` 的 `'n'` 分支生成回复，`Parser::take_reply()` 取走，
   `App::on_pty_data` 写入子进程 pty 并立即 flush（不在键盘批次里，没有别的
   flush 点）。坐标：Screen 0-based → 1-based；origin mode 下行号相对滚动区，
   并钳制在区域内。
2. **继续透传给真实终端**：DA1/DA2（`ESC[c` / `ESC[>c`，身份）、OSC 4/10/11
   颜色（显示能力）。它们不依赖 shadow 状态。真实终端也不会回答 6n/5n 给
   term-ime 的子进程（term-ime 是唯一写子进程 pty 的一方），所以不存在双重应答。

## 仍然成立的部分

- OSC 字符串体不写内部网格，但字节原样转发（parser 的 swallow 只是不落格）。
- 设置面板打开时 on_pty_data 只 feed parser、不 forward_output：面板是覆盖层。
- 组合态下未认领的转义序列整条转发给子进程（2026-12-18 实测：Delete、Home、F1、Alt-x 都到达子进程；方向键/PageUp/PageDown 在有候选页时由 IME 翻页消费，没有候选页时同样转发，见 6534dfa）。

## 为什么记录

2026-09-17 的原结论是「不自答，真实终端回答」。2026-12-11 起 term-ime 开始独占
外层布局后该前提不再成立，2026-12-16 用户明确改为混合模型。后人不要按旧结论
把 CPR 自答当成 bug 删掉。


## Timeline

- time: 2026-09-17T15:26:24
  kind: decision
  summary: "Created this page: 查询由真实终端应答:term-ime 不自答(反自建响应机制)"
  source: "2026-09-16 M3 勘察"
  affects: [passthrough-query-architecture]

- time: 2026-09-17T15:26:40
  kind: decision
  summary: "记录 passthrough 查询架构:查询由真实终端应答,term-ime 不自答(反自建响应机制)"
  source: "2026-09-16 M3 勘察"
  affects: [passthrough-query-architecture]

- time: 2026-12-16T00:23:46
  kind: reversal
  summary: "2026-12-16 用户决策改写「不自答」的范围：CPR（CSI 6n）与 DSR 状态类（5n）改由 term-ime 按 shadow Screen 自答（0-based 坐标转 1-based，考虑滚动区与 origin mode），因为 term-ime 独占外层 alt-screen/滚动区/origin mode 后，子进程问真实终端拿到的坐标不是它看到的坐标。DA1/DA2 与 OSC 颜色查询仍透传（身份与显示能力不依赖 shadow 状态）。原「不要自建查询响应机制」的约束只对后两类继续成立；双重应答冲突因此不存在（真实终端不回 6n/5n，由 term-ime 写入子进程 pty）。证据：tests/test_display_config.py 的 query 用例与 tests/test_utf8.cpp 的 CPR 单测"
  source: "2026-12-16 积压清理（Quadra 指派）"
  affects: [passthrough-query-architecture]

- time: 2026-12-16T00:24:04
  kind: decision
  summary: "查询分两类：CPR/DSR 由 term-ime 按 shadow Screen 自答，DA/OSC 颜色透传"
  source: "2026-12-16 积压清理（Quadra 指派）"
  affects: [passthrough-query-architecture]

- time: 2026-12-16T00:43:17
  kind: evidence
  summary: "设置面板打开时也自答查询：面板是覆盖层，不转发 shell 输出，但子进程在等 6n 的答案，面板开着不能把它冻住。App::answer_parser_queries 在两个分支共用，回复写入子进程 pty 并立即 flush。e2e tests/test_display_config.py query-in-panel 用例：查询在面板已打开后发出，未修复二进制实测 FAIL、修复后 PASS"
  source: "2026-12-16 积压清理（Quadra 指派）"
  affects: [passthrough-query-architecture]

- time: 2026-12-18T16:27:23
  kind: decision
  summary: "「组合态下非方向键 escape 会被丢掉」的已知限制作废：实测 Delete/Home/F1/Alt-x 均整条转发给子进程（6534dfa 之后），只有有候选页时的翻页键归 IME。"
  source: "2026-12-18 巡检：PTY 探针 + od 实测"
  affects: [passthrough-query-architecture]
