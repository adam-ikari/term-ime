---
id: x86-ctest-timing-baseline
title: "x86 全量 CTest 耗时基线"
category: reference
status: active
tags: [testing, ctest, baseline]
created: "2026-12-20T22:59:41"
updated: "2026-12-20T23:46:59"
---

<!-- compiled_truth -->
## 结论

x86 Release 全量 CTest（229 项）在 12 核、load average < 3 时约 **82 秒**：2026-12-20 两次连跑 81.72s / 82.37s，均 229/229 通过。同日高负载下实测过 124.8s、130.3s、157.2s、182.2s、197.2s，所以耗时只有落在同一负载区间时才有比较意义。

## 口径

- 命令：`ctest --test-dir build`（默认串行）。
- 环境：Linux x86_64，12 核，GCC 11.4，Release 构建，load average 1.6–2.9。
- 数字取自 ctest 自己打印的 `Total Test time (real)`。
- 用例数变化（新增测试）会让基线整体上移，比对时先看 `ctest -N`。

## 用途

判断「这次是不是变慢了」时先记录当时的 load average；超过 2 倍基线先怀疑机器负载，再怀疑代码。



## 并行

`ctest -j12`：**20.1s**，229/229（2026-12-20，同一负载区间）。串行仍是默认（顺序依赖问题只在串行下暴露），赶时间时可以用并行。



## 其他门的耗时（同日实测，12 核，load 约 2.5）

| 门 | 耗时 |
|---|---|
| `tools/run-e2e.sh`（15 套 python e2e） | 580s，0 failed |
| ASan+UBSan `ctest`（229 项） | 711s |
| aarch64（qemu）`ctest -j8`（229 项） | 110s |
| `ctest -j12`（229 项） | 20s |


## Timeline

- time: 2026-12-20T22:59:41
  kind: decision
  summary: "Created this page: x86 全量 CTest 耗时基线"
  source: "2026-12-20 巡检"
  affects: [x86-ctest-timing-baseline]

- time: 2026-12-20T22:59:41
  kind: decision
  summary: "229 项约 82s（12 核，load<3）；高负载时可到 200s"
  source: "2026-12-20 巡检"
  affects: [x86-ctest-timing-baseline]

- time: 2026-12-20T23:23:10
  kind: decision
  summary: "补并行数字：ctest -j12 20.1s，229/229"
  source: "2026-12-20 巡检"
  affects: [x86-ctest-timing-baseline]

- time: 2026-12-20T23:46:59
  kind: decision
  summary: "补其他门的耗时：e2e 580s、ASan ctest 711s、aarch64 ctest 110s、并行 ctest 20s"
  source: "2026-12-20 巡检"
  affects: [x86-ctest-timing-baseline]
