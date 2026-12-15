---
id: librime-pin-rime-ice-merge
title: "升 librime pin 到 69af6ae7（rime-ice 词库并入）：GPL 授权 + kokuji 回归待修"
category: decision
status: archived
tags: [librime, upstream, dict, licensing, regression]
created: "2026-11-20T23:27:50"
updated: "2026-12-15T23:22:21"
---

<!-- compiled_truth -->
## 结论：pin 从 `76e17aee` 升到 fork `69af6ae7`（2026-11-19 `feat(dict): 全量并入 rime-ice`），升级完成；kokuji 回归被用户明确忽略，测试已删

fork 这一提交把 rime-ice `927e1cf1` 的读音/词频/英文词表并入 `dict/`：luna 67k→约 94 万条、essay →约 196 万行、thuocl 74938→3239 条（大半已被新主词库覆盖）、新增 `dict/en/`（无 term-ime schema 引用，CMake 不复制、不随包）。按 [[librime-stl-contribution-policy]]，term-ime 只消费 pin，不改 fork。

## 授权变化：数据从 LGPL 升为 GPL-3.0 主导（已同步收尾）

`luna_pinyin.dict.yaml` / `essay.txt` 并入 rime-ice `cn_dicts/`（多来源汇编、整体 GPL-3.0）的读音与词频，**合并产物按 GPL-3.0 分发**，原 LGPL 来源声明保留。升 pin 收尾三项（见 [[distribution-licensing]]）已做：

1. `website/docs/license.md` 版本列 `92c5ec05`→`69af6ae7`；逐文件表把 luna/essay 改标 GPL-3.0 + LGPL-3.0，补 en/ 不随包说明；再分发须知加 GPL-3.0 义务；首段与 LICENSES 文件数（20）同步。
2. `./tools/collect-licenses.sh` 重跑，`LICENSES/rime-dict-data.txt` 重新生成（含 GPL-3.0 段）；`LICENSES/GPL-3.0.txt` 早已随 json 的 `GPL-3.0-only.txt` 签入，无需改。
3. `tests/test_rime_data.cpp` 的 `PerFileGrantShipsWithTheData` 补一条断言：`dict/LICENSE` 必须含 `rime-ice` 字样（钉住 GPL 派生声明随包）。注意不能用 `find("GPL-3.0")`——它是 `LGPL-3.0` 的子串会假绿。

## kokuji 回归：曾阻塞，用户决定忽略并删除哨兵测试

升 pin 后 `tests/test_simplified_candidates.py` 连挂两次（38/40）：`bian` 泄漏 `峅`、`xue` 泄漏 `膤/艝/轌`。根因：rime-ice 并入把 **129 种**日文新字体/kokuji 带回主词库（旧 pin 只 3 种：畑/辻/麿），这些字不在 `t2s_full.json` 链的任何 opencc 变体表里，simplifier 转不掉，原样进候选栏。fork 自己的 `make check/smoke` 测读音不测候选栏简体化，所以那边全绿。

已提 **adam-ikari/librime-stl#4**（含复现、新旧对比、根因、建议）。**2026-11-21 用户明确决定：不考虑日文字体与简化字问题，删掉整套 `test_simplified_candidates.py`**（连同 `run-e2e.sh` 清单、TESTING.md、BRANCHING.md 与 brain 里的套件数 11→10）。后果记在 [[opencc-chain-for-simplified]]：候选栏简体化从此无回归哨兵。按用户决定，此回归**不再阻塞发布**。

## 验证状态（本次）

- 构建绿；`ctest` **136/136** 全绿（含新增 GPL 断言）。
- 删测试前的 e2e：11 套中仅 `test_simplified_candidates` 连挂两次，其余 10 套全绿。删测试后需重跑确认 10/10 全绿（见本页 timeline 的验证记录）。
- GPL 声明确已进入 `build/share/rime-data/LICENSE`（11 处 rime-ice 字样）。


## Timeline

- time: 2026-11-20T23:27:50
  kind: decision
  summary: "Created this page: 升 librime pin 到 69af6ae7（rime-ice 词库并入）：GPL 授权 + kokuji 回归待修"
  source: "2026-11-20 更新上游 librime"
  affects: [librime-pin-rime-ice-merge]

- time: 2026-11-20T23:28:12
  kind: decision
  summary: "升 pin 到 69af6ae7：授权收尾完成、ctest 136/136、e2e kokuji 回归提 issue #4 待修"
  source: "2026-11-20 更新上游 librime"
  affects: [librime-pin-rime-ice-merge]

- time: 2026-11-21T00:03:19
  kind: decision
  summary: "用户决定忽略 kokuji/简化字回归：删掉 test_simplified_candidates.py 及配套引用，套件数 11→10；本页结论从「不可发布」翻转为「升级完成」"
  source: "2026-11-21 用户决定"
  affects: [librime-pin-rime-ice-merge]

- time: 2026-11-21T08:46:56
  kind: reversal
  summary: "2026-11-21 用户最终选择回退：pin 退回 76e17aee，放弃 rime-ice 词库更新。原因：新词库使 table.bin 22M→97M、冷启动 6s→45-50s（超 30s 就绪门），且引入 129 种 kokuji。本轮所有配套改动（授权/license/测试/套件数）已 git restore 回 HEAD，被删的 test_simplified_candidates.py 已恢复。剩一个未决 fork issue adam-ikari/librime-stl#4（词库带回 kokuji）。"
  source: brain archive-page
  affects: [librime-pin-rime-ice-merge]

- time: 2026-12-15T23:22:21
  kind: reversal
  summary: "旧 pin 页的结论已过时：2026-11-21 回退之后的后续提交把 pin 又升上去了（2026-12-11 起 HEAD 是 fea527b9，见 .gitmodules 与 chore(deps) 提交），本页归档状态与「升级完成」表述不代表当前 pin；当前 pin 以 .gitmodules 为准"
  source: "2026-12-15 积压清理（Quadra 指派）"
  affects: [librime-pin-rime-ice-merge]
