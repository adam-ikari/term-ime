---
id: config-runtime-binding
title: "配置字段必须真正接线：shell 优先级、日志、rime 数据目录"
category: decision
status: active
tags: [config, shell, logging, rime]
created: "2026-09-28T14:20:29"
updated: "2026-12-11T11:59:46"
---

<!-- compiled_truth -->
配置字段只有被运行时读到才算接线。本页面记录哪些字段真的生效、日志接线的三条规则，以及仍未接线的已知缺口。

## 已接线的字段

- `shell`：`load()` 里未设置时取 `default_shell()`（$SHELL，否则 /bin/bash），`App::init` 用它 spawn PTY（`src/core/app.cpp` 的 `pty_.spawn(config.shell)`）。
- `log_level` / `log_file`：main() 先建 boot logger（`~/.cache/term-ime/term-ime.log`）只为让“读配置”这件事本身有地方记；读完配置后由配置接管 level 与文件。
- `rime_shared_data_dir` / `rime_user_data_dir`：空串表示“未设置”，回退逻辑在 `RimeIme` 里，配置层不猜路径。
- `active_language` / `ui_language`：分别决定输入法语种与 i18n 文案。
- `show_mode_indicator`（2026-12-11）：App 传给 `ui::FitCandidateBar` 和 `Renderer::render_candidates`。false 时 `MainBar`/`EmptyBar` 不画 `[拼]`/`[EN]`，宽度也不再预留；去重签名带上该标志，隐藏后立即重绘。
- `candidate_bar_position`（2026-12-11）：`Renderer::init(bool bar_on_top)` 决定布局，见 [[status-bar-owns-last-row]]。bottom = 滚动区 `ESC[1;rows-1r`、origin mode 关；top = `ESC[2;rowsr`、origin mode 开。两项都在设置面板里可改，改完立即生效并随关闭保存。

## 日志接线规则（2026-09-28 修正后）

1. **换目的地不许顺手关日志。** 切换 `log_file` 失败时，boot logger 仍被 spdlog 的默认指针持有、文件仍开着，报错有地方落。这里原先调 `set_level(off)`，效果是“报告失败的那条日志，把失败之后所有日志都吞掉了”。
2. **落盘时机独立于退出路径。** 文件 logger 一律 `flush_on(warn)`，再加 `spdlog::flush_every(1s)`（registry 周期刷新，对之后注册的 logger 同样生效，所以切文件后自动继承）。只依赖干净退出时的 flush，丢掉的正好是“为什么没干净退出”那几行——实测：多路复用器杀掉 pane 后日志停在启动中段。
3. **加载期的诊断随结果走。** `AppConfig::load()` 不自己调 spdlog（那一刻目的地还没定），而是把问题写进 `load_notes`，main() 在日志切换完成后以 warn 重放。`take_load_notes()` 是运行时字段，永不序列化。

## 已知未接线（2026-12-11）

（无。）`show_mode_indicator`、`candidate_bar_position` 已接线。

（`dict_path` / `extra_dicts` 已于 2026-10-09 删除：词库不再在 term-ime 维护，输入词库完全由 librime-stl 的 `dict/` 提供，这两个字段既无消费者也无数据源。）


## Timeline

- time: 2026-09-28T14:20:29
  kind: decision
  summary: "Created this page: 配置字段必须真正接线：shell 优先级、日志、rime 数据目录"
  source: "2026-09-28 代码评审修复轮"
  affects: [config-runtime-binding]

- time: 2026-09-28T19:35:44
  kind: decision
  summary: Rewrote compiled_truth to the new best understanding
  source: "2026-09-28 代码评审修复轮（第 4 提交：日志与尺寸 clamp）"
  affects: [config-runtime-binding]

- time: 2026-09-29T02:07:04
  kind: note
  summary: "rime_shared_data_dir 定为显式覆盖：非空即胜出，不看是否含 luna_pinyin_simp_fuzzy.schema.yaml 标记（但缺标记仍 warn，因为症状是零候选）。自动搜索才讲标记优先。"
  source: "v1.1.4 修复会话"
  affects: [config-runtime-binding]

- time: 2026-10-09T08:01:37
  kind: decision
  summary: Rewrote compiled_truth to the new best understanding
  source: brain update-truth
  affects: [config-runtime-binding]

- time: 2026-12-11T11:59:46
  kind: decision
  summary: "show_mode_indicator 与 candidate_bar_position 已接线，未接线清单清空"
  source: "2026-12-11 显示配置接线"
  affects: [config-runtime-binding]
