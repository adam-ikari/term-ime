---
id: sgr-color-support
title: "SGR 16 色 + ED/EL 擦除：Pen 接口与渲染契约"
category: decision
status: active
tags: [terminal, parser, renderer, sgr]
created: "2026-09-17T04:10:38"
updated: "2026-12-11T20:27:24"
---

<!-- compiled_truth -->
## 支持范围（2026-12-11）

`Pen` 是当前的 SGR 状态，`Cell` 是写入网格时的一份拷贝。两者都带：

- fg/bg：0-7 调色板，`bright` 把前景提升到 90-97，`bg_bright` 把背景提升到 100-107
- reverse（渲染时交换）
- italic（SGR 3/23）、underline（SGR 4/24）
- 256 色（38;5;n / 48;5;n）与 truecolor（38;2;r;g;b / 48;2;r;g;b），由 `*_extended`/`*_truecolor` 选择

不建模：blink（5/25 明确忽略，不能落进背景亮色）、dim、strikethrough、double underline、上划线等。

## 擦除

ED/EL/ECH 用当前 pen 填充空白格（`blank_cell`），所以彩色擦除是均匀的一块。ED 3 只清 scrollback：本终端没有 scrollback，等同 no-op；ED 2/5 清整屏。范围扩展不会跨过右边界，也不会拆开宽字符对。

## 渲染

`redraw_shell` 把 Cell 映射成 `Attr`，连续相同属性只发一个 SGR 头；每个属性都必须进相等比较，漏一个就会让相邻不同属性的格子合并。`sgr_for` 的输出顺序固定：italic、underline、reverse、前景、背景。e2e `tests/test_display_config.py` 的 `sgr:` 用例断言重绘保留 `3;4;37;40mATTR`（对回退修复的二进制实测失败）。

## 证据

`tests/test_utf8.cpp`：SgrForegroundAndReset、SgrBoldAndBackground、SgrBrightPaletteAndReverse、SgrItalicAndUnderline、EraseKeepsItalicAndUnderlinePen、SgrExtended* 系列、Ed3LeavesTheVisibleScreenAlone。


## Timeline

- time: 2026-09-17T04:10:38
  kind: decision
  summary: "Created this page: SGR 16 色 + ED/EL 擦除：Pen 接口与渲染契约"
  source: "2026-09-16 M3 落地"
  affects: [sgr-color-support]

- time: 2026-12-11T20:27:24
  kind: decision
  summary: "补齐 SGR 模型说明：italic/underline、ED3、渲染映射与验证"
  source: "2026-12-11 未完成功能轮"
  affects: [sgr-color-support]
