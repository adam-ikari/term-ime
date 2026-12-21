---
id: pinyin-preedit-delimiters
title: "拼音区分隔符以第一个候选词为准：换输入取一次，翻页复用"
category: decision
status: active
tags: [ime, rime, preedit, ui]
created: "2026-10-12T05:02:19"
updated: "2026-12-17T16:59:44"
---

<!-- compiled_truth -->
## 结论

拼音区的分隔符以**第一个候选词**为准：rime 每翻一页都会按该页高亮的候选重算 preedit，单字页没有读音可显示，就把裸输入原样拼回去（`ni hao` 变成 `nihao`），拼音区会随翻页变形。term-ime 在换输入时取一次分隔符（那一刻高亮的正是首候选），之后翻页复用，所以同一组合输入下拼音区始终是同一行字、不会随窗口跳动。

## 缓存生命周期

缓存的键是 rime 的原始输入（`get_input`）。同一组合内翻页必须复用；组合结束（取消、模式切换、选择提交）必须作废，否则下一次以相同字母开头的组合会命中旧 preedit。2026-12-17 实测：从候选页部分提交后取消，再输入 `nihao`，拼音区显示 `𩱄hao` 而不是 `ni hao`。实现在 `RimeIme::forget_preedit()`（`src/ime/rime_engine.cpp`），回归用例 `ImeEngineContract.PreeditCacheDoesNotLeakAcrossCompositions`。

模式切换只有一条路径：`toggle_mode()` 就是 `set_mode()` 取反。`set_mode()` 在模式真正变化时清 rime 组合并作废缓存，重复设成当前模式是空操作（`ac57607`；用例 `ModeChangeEndsTheComposition`、`PreeditCacheDoesNotLeakAcrossSetMode`）。


## Timeline

- time: 2026-10-12T05:02:19
  kind: decision
  summary: "Created this page: 拼音区分隔符以第一个候选词为准：换输入取一次，翻页复用"
  source: "2026-10-12 用户反馈"
  affects: [pinyin-preedit-delimiters]

- time: 2026-12-17T15:59:52
  kind: decision
  summary: "补缓存生命周期：组合结束必须作废 preedit 缓存"
  source: "1b68352 修复轮"
  affects: [pinyin-preedit-delimiters]

- time: 2026-12-17T15:59:52
  kind: decision
  summary: "组合结束（取消/模式切换/选择提交）时作废 preedit 缓存；缓存键只有原始输入，跨组合会泄漏旧 preedit"
  source: commit 1b68352
  affects: [pinyin-preedit-delimiters]

- time: 2026-12-17T16:59:44
  kind: decision
  summary: "模式切换统一走 set_mode：模式变化即结束组合并作废 preedit 缓存"
  source: ac57607
  affects: [pinyin-preedit-delimiters]

- time: 2026-12-17T16:59:44
  kind: decision
  summary: "set_mode 与 toggle_mode 统一：模式变化即结束组合并作废 preedit 缓存；重复设置当前模式为空操作"
  source: ac57607
  affects: [pinyin-preedit-delimiters]
