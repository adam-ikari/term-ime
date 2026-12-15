---
id: input-language-switch
title: "输入语言切换：设置面板是 LanguageManager 的 UI 入口"
category: decision
status: active
tags: [i18n, language, settings, rime]
created: "2026-12-15T22:43:57"
updated: "2026-12-15T23:35:29"
---

<!-- compiled_truth -->
## 结论

设置面板的「输入语言」行是 `LanguageManager` 的唯一 UI 入口。行的 value 是语言 id，显示名取自 `LanguageConfig::name`，选项只含 `enabled` 的条目。

- `App::on_settings_change("language", id)` → `LanguageManager::switch_language(id)`；成功才把 `config_.active_language` 改成 id。
- `switch_language` 触发 `on_language_change` → `select_schema(fuzzy_variant(schema))`，与启动和模糊音开关走同一条 schema 选择路径。
- 关闭面板时 `on_settings_close` 保存 config，所以选择持久化在 `active_language`。

## 为什么不是 next/prev

`LanguageManager::next_language` / `prev_language` 仍没有调用方：面板里一行枚举全部语言，比「下一个」按钮可发现。`switch_language` 自带存在性与 enabled 校验，App 不再重复。

## 面板预算

新增一行，同时删掉装饰性分隔线，内容高度不变。`tests/test_settings.cpp` Test 7：11 个焦点、60x20 / 80x20 / 80x24 下仍是 20 行盒子。

## 验证

`tests/test_input_language.py`：两份语言配置，打开面板 → `j` → `l` → ESC；日志出现 `Language changed to: 繁體中文 (luna_pinyin)`，保存的 config 里 `active_language` 为 `zh-Hant`。回退 App 的 language 分支后这两项断言失败。


## Timeline

- time: 2026-12-15T22:43:57
  kind: decision
  summary: "Created this page: 输入语言切换：设置面板是 LanguageManager 的 UI 入口"
  source: "2026-12-11 未完成功能轮（Quadra 指派）"
  affects: [input-language-switch]

- time: 2026-12-15T22:44:33
  kind: decision
  summary: Rewrote compiled_truth to the new best understanding
  source: "2026-12-11 未完成功能轮（Quadra 指派）"
  affects: [input-language-switch]

- time: 2026-12-15T23:35:29
  kind: evidence
  summary: "Ctrl+A S 在设置面板打开时不生效：面板分支把和弦逐字节喂给 settings_handle_key，Ctrl+A 无效、's' 只是下移焦点。修复：App::handle_app_chord 统一分发和弦，面板分支也走它；e2e tests/test_display_config.py 的 chord 用例对未修复二进制实测 FAIL、修复后 PASS"
  source: "2026-12-15 积压清理（Quadra 指派）"
  affects: [input-language-switch]
