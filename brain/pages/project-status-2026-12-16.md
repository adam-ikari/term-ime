---
id: project-status-2026-12-16
title: "项目状态总结（2026-12-16）"
category: project
status: archived
tags: [status, summary, backlog]
created: "2026-12-16T08:15:49"
updated: "2026-12-18T18:05:53"
---

<!-- compiled_truth -->
## 结论

term-ime 当前 master 处于「可发布」状态：单元测试 154 项、CTest 157 项全过，全量 e2e 0 failed。

## 本轮已完成的关键项

- 输入路径的真缺陷：
  - 组合态下未认领的转义序列整条转发（`6534dfa`）
  - 孤立 ESC 定时器唯一：旧定时器不再把陈旧 ESC 注入 shell 行（`be2c186`）
  - 面板关闭时消费的 ESC 不再与下一字节粘连（`cadded4`）
- fuzz 驱动从「没崩」升级为「没丢字节」：
  - 存活探针（交替 resize）与关停检查（`2cc9285`）
  - 7 条带期望输出的断言探针（Enter 提交、`[7`、转义不拆散、面板期间 CPR、粘贴字节序、越过候选页的数字键、resize 保留组合），每条都做过变异验证
- e2e 基建：面板套件改一次写入 + 匹配 shell 答复行 + `poll_until` 防半帧（`914ecc9`）
- 文档：`TESTING.md` 用例数校正为 154（`15b2764`）；`LICENSES/` 重跑与提交产物逐字节一致；发布清单可执行项已核对

## 仍需外部环境验证

| 项 | 需要 | 现状 |
|---|---|---|
| aarch64 产物测试覆盖 | ARM runner（或 aarch64 交叉工具链；本机只有 binutils） | release.yml 只做编译 + 零动态依赖检查 |
| 真实终端 CPR/定位像素级效果 | 真实终端会话 | 已列入 `tools/verify-bar-top-real-terminal.md` 第 11/12 项；裸 pty e2e 只能验证发出的字节 |

## 建议后续优先级

1. 先在 ARM runner 上补 aarch64 测试（同一套 `tools/run-e2e.sh`），让 release 的两个架构都有测试闸门。
2. 有真实终端时执行 `verify-bar-top-real-terminal.md` 全清单，重点 CPR 与顶部模式 origin 偏移。
3. 继续扩充 fuzz 的 `EXPECT_CASES`：每修一个输入路径缺陷就固化一条。
4. 注意 `test_settings_panel_e2e` 在极高负载下仍有偶发（已记录在 [[input-processor-lone-esc]] 的已知残留）。


## Timeline

- time: 2026-12-16T08:15:49
  kind: decision
  summary: "Created this page: 项目状态总结（2026-12-16）"
  source: "2026-12-16 会话收尾"
  affects: [project-status-2026-12-16]

- time: 2026-12-16T08:16:11
  kind: decision
  summary: Rewrote compiled_truth to the new best understanding
  source: "2026-12-16 会话收尾"
  affects: [project-status-2026-12-16]

- time: 2026-12-18T18:05:53
  kind: reversal
  summary: "被 project-status-2026-12-18 取代"
  source: brain archive-page
  affects: [project-status-2026-12-16]
