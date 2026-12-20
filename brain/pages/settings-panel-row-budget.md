---
id: settings-panel-row-budget
title: "设置面板高度预算：一行描述 + 分组标题，面板 19 行钉死 20 行终端"
category: decision
status: active
tags: [ui, settings, i18n, ftxui]
created: "2026-09-29T03:20:44"
updated: "2026-12-20T10:09:10"
---

<!-- compiled_truth -->
**结论**：设置面板的内容高度是 **19 行**（7 项 + 1 分组标题 + 1 描述行 + 标题/分隔/提示/关闭），FTXUI 超预算只裁不折，先被裁的是最底下的「关闭」，面板打不开设置。所以任何往面板加行的动作都要同时把这 19 行守住，或者把 `tests/test_settings.cpp` 的 Test 7 预算断言一起改。

**19 行是 20 行终端下的设计目标，不再是硬上限（2026-12-20）。** 终端不足 19 行时内容套 `yframe` + `flex`，焦点行带 `focus` 装饰器，视口跟随焦点、边框保持完整；不足 3 行时不画边框（边框两行会占满整屏，什么都看不见）。`render_settings` 把 `ws_row` 传给 `SettingsPanel`。验证：`tests/test_settings_render.cpp`（CTest `settings-render`）在 60 列 × 1/2/3/4/5/6/8/12/15/20 行、每个焦点位置断言焦点行可见、底边框在（低于 3 行按契约不断言边框）；变异关掉 `yframe` 分支时失败。

**描述的显示规则（固定槽位）**：`SettingsItem.description`（`src/ui/settings.hpp`）画在**所有项之后、分隔线之前**的单一固定行，永远占一行，内容是焦点项的 desc（焦点在「关闭」时是 `settings.close.desc`）。v1.1.6 之前是「焦点项正下方一行随焦点走」；改成固定槽是因为模糊音加了 `window` 框 —— 描述若画在框内，框高会随焦点 5↔6 行，撑爆预算。Test 7 只断描述文本可见、不断位置。

**分组是 ftxui `window` 框，不是裸标题行**：`SettingsItem.group_header` 非空标记分组**起点**（目前只有第一项模糊音带「模糊音」），从该 item 起到 items 尾部收进一个带标题的 `window`（`╭模糊音──╮…╰──╯`）。分组不新增可选项：`focus_index` 与 `settings_handle_key` 的语义不变，e2e「按 5 次 ↓ 走到关闭」照旧成立。模糊音必须是 items 尾部 —— 渲染循环遇 `group_header` 起框、遇到尾收框，中间不允许混进非组成员。

**宽度上限 52 显示列**：描述是一条不折行的 `Text`，超宽会吃掉右边框。`tests/test_i18n.cpp` 的 `SettingsDescriptionsResolveAndFit` 对 zh/en、对内置表与 `data/translations` 两种来源都断言 `utf8::string_width <= 52`，并把 60×20 的渲染留白守住。

**文案约定**：模糊音五项的 label 是音标对（zh⇄z / n⇄l / r⇄l / hu⇄fu / an⇄ang），组名由 `window` 框标题承担，不要在 label 里重复「模糊音 」。r 组标 `r⇄l` 只是主对（引擎实际 r→l 和 r→y 两段单向推导，见 schema 的 `fuzzy:r_l`/`fuzzy:r_y`）；hu_f 标 `hu⇄fu` 点名真实范围。描述统一写「不区分 X 与 Y」（en：`Treats X and Y alike`），只说覆盖范围，不带例子、不讲代价 —— 例子和两处边界（r 系只认单方向；h/f 实际只做 hu↔fu、hong↔feng、hun↔fen、hua/fa 几对，`han`/`fan` 不互认）写在 `website/docs/fuzzy.md`。

**提示区**：底部三行按键提示并成一行 `选择 ↑↓   切换 ←→/Enter   取消 Esc/Tab`。合并是为了换出描述行的预算。面板是否打开/关闭的指纹因此从 `Up/Down` 改成 `Esc/Tab`（`tests/test_settings_e2e.py`、`tests/test_settings_panel_e2e.py` 的 `panel_gone`），这个字面量别再动。

**验证位置**：`tests/test_settings.cpp` Test 7 逐焦点渲染 60×20，断言底部边框在、「关闭」在、当前项描述在、盒子行数不随焦点变化；CI 用 `./test-settings` 跑（非 0 退出即失败）。


## Timeline

- time: 2026-09-29T03:20:44
  kind: decision
  summary: "Created this page: 设置面板高度预算：一行描述 + 分组标题，面板 19 行钉死 20 行终端"
  source: created via brain create-page
  affects: [settings-panel-row-budget]

- time: 2026-09-29T03:21:00
  kind: decision
  summary: Rewrote compiled_truth to the new best understanding
  source: "2026-09-29 设置面板描述改造会话"
  affects: [settings-panel-row-budget]

- time: 2026-09-29T05:17:20
  kind: decision
  summary: "v1.1.6：模糊音改成 window 框 + label 改音标对 + 描述改固定槽"
  source: "2026-09-29 模糊音分组/label 改造会话"
  affects: [settings-panel-row-budget]

- time: 2026-12-11T11:59:55
  kind: evidence
  summary: "新增 2 个显示设置行（模式指示、候选栏位置），同时删掉标题下与分隔线前的两个空行，内容高度不变。tests/test_settings.cpp Test 7 在 60x20/80x20/80x24、10 个焦点（9 项 + 关闭）下仍是 20 行盒子、底部边框与描述齐全；test_settings_panel_e2e.py 的导航计数同步更新后通过。"
  source: "2026-12-11 显示配置接线"
  affects: [settings-panel-row-budget]

- time: 2026-12-15T22:44:33
  kind: evidence
  summary: "输入语言行加入（语言枚举），同时删掉装饰分隔线：内容高度仍 18。Test 7 现在走 11 个焦点（10 项 + 关闭），60x20/80x20/80x24 下盒子仍 20 行。"
  source: "2026-12-11 未完成功能轮"
  affects: [settings-panel-row-budget]

- time: 2026-12-18T20:28:06
  kind: evidence
  summary: "2026-12-18：新增 settings 状态机 fuzzer（tests/fuzz_settings.cpp，ctest 名 fuzz-settings）：随机配置 + 任意键值流，检查 focus_index∈[0,items.size()]、有 options 的项 selected_index 在界内、settings_apply 后 max_candidates∈[1,9] 且位置合法。变异验证：去掉 Down 的回绕后 seed=1 立即报 focus_index 越界；Release 2000 cases、ASan+UBSan 300 cases clean。"
  source: "本次巡检：fuzz-settings"
  affects: [settings-panel-row-budget]

- time: 2026-12-19T00:28:15
  kind: evidence
  summary: "2026-12-18：tmux 外层验证发现面板绘制被 shell 滚动区裁剪。面板按 ws_row 整屏画，外层却留着滚动区：24 行时最后一次换行滚动让面板整体上移一行（底栏配置首行 1、顶栏 2），20 行满高时顶部边框被滚出屏幕。修法：render_settings 先 CSI r 重置边距再画，redraw_shell 用 apply_layout 重新断言区域（87bed80）。tmux 检查底/顶栏面板首行一致（1 vs 2 → 2 vs 2），20 行两面边框完整。"
  source: "本次巡检：test_outer_terminal_tmux.py"
  affects: [settings-panel-row-budget]

- time: 2026-12-20T10:09:10
  kind: decision
  summary: "短终端自适应：19 行是设计目标不是硬上限，yframe 跟随焦点，低于 3 行不画边框"
  source: "2026-12-20 巡检"
  affects: [settings-panel-row-budget]
