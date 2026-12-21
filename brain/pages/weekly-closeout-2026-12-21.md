---
id: weekly-closeout-2026-12-21
title: "本周收工声明（2026-12-21）"
category: project
status: active
tags: [closeout, release, summary]
created: "2026-12-21T13:11:43"
updated: "2026-12-21T13:14:01"
---

<!-- compiled_truth -->
## 收工声明（2026-12-21）

- **已发布 `v1.3.1`**：GitHub Release 带 x86_64（原生构建，sha256 `21e88818…`）与 aarch64（clang 交叉构建，sha256 `85dfefc1…`）两个包及 sidecar；站点安装器实测可装。
- **三闸门全绿**（同一棵树）：x86 Release **232/232**、ASan+UBSan **232/232**（585.7s）、aarch64 qemu **232/232**（123.2s）；16 套 python e2e 全过，外层 tmux 53 项全过。
- **本周内容**：终端模拟补齐、吞键修复、设置面板短终端自适应、`ti --help`、install.sh 一连串修复与 `--uninstall`、日志 XDG/多实例、磁盘将满防 SIGBUS、大量新增测试与文档。数字见 [[delivery-summary-2026-12-21]]。
- **下周第一件**：合并 PR #23（`develop → master`，https://github.com/adam-ikari/term-ime/pull/23），让默认分支与站点跟上；随后在 Actions 恢复时补一次原生构建的重发布。

## hash

| 对象 | hash |
|---|---|
| HEAD | `c36436a` |
| tag `v1.3.1` | commit `425e044` |
| x86_64 资产 | `21e88818f4be76307f653cef26280ad0c86bb7e5beab5795585e75cb238f5cb2` |
| aarch64 资产 | `85dfefc191bb7a9ee0f032cf4f825e31325207f8fa306cb35514d744c7e35cbd` |


## Timeline

- time: 2026-12-21T13:11:43
  kind: decision
  summary: "Created this page: 本周收工声明（2026-12-21）"
  source: "2026-12-21 收工"
  affects: [weekly-closeout-2026-12-21]

- time: 2026-12-21T13:14:01
  kind: decision
  summary: "v1.3.1 已发布，三闸门 232/232，下周第一件是合并 PR #23"
  source: "2026-12-21 收工"
  affects: [weekly-closeout-2026-12-21]
