---
id: project-status-2026-12-18
title: "项目状态总结（2026-12-18）"
category: project
status: archived
tags: [status, summary, backlog]
created: "2026-12-18T18:04:24"
updated: "2026-12-19T04:18:14"
---

<!-- compiled_truth -->
## 结论

2026-12-18 巡检：master 可发布。CTest 178 项全过（Release 178/178，约 40 s；ASan+UBSan 同日全量通过），14 套 python e2e 0 failed，website 构建通过。

## 2026-12-16 之后的变化

- CI：build job 改为 x86_64 + aarch64 矩阵，两个架构都跑 ctest；release.yml 的 tests job aarch64 也跑 ctest，e2e 仍限 x86_64。
- 输入路径：模式切换统一结束组合态（ac57607）；组合态结束作废 preedit 分隔符缓存（1b68352）；末页数字键取候选栏所示候选（4ff8221）。
- Parser：接受 8 位 C1 CSI（0x9B）并识别全部 C1 控制，C1 DCS/OSC 正文不再泄漏到网格（f90a4e4、0514ae4）。
- 安装树：`cmake --install` 不再带 ftxui/gtest 的头文件与静态库（78833fe）。
- 国产系统：openEuler 24.03 LTS SP4 容器源码构建 + ctest；麒麟 V10 SP3、UOS Server 20 容器里完全静态二进制可运行；两者默认 GCC 7.3 缺 `<filesystem>`，源码构建需 GCC 8+。记录见 website/docs/domestic-os.mdx。
- 文档防漂移：TESTING.md 的用例数由 tools/check-test-counts.sh 在 CI 校验（6b4b042、9fe16bf）。
- fuzz：新增 Parser+Screen（f17675d）、InputProcessor（1c29f48）、配置（37ab913）、Screen API（ea1b256）、设置面板（9488776）五个确定性 fuzzer，全部注册 ctest。fuzz-screen 首跑就找到同尺寸 resize 抹掉右边界孤立宽字符左半的缺陷（dd077a4）。ASan+UBSan 下 5 个 fuzzer × 4 seed × 5000 例无报告。
- 字符串控制终止语义对齐真实终端（e6194a9）：UTF-8 续字节不算 ST、`C2 9C` 是 ST、BEL 只终止 OSC、ESC 结束字符串并重开序列；Parser 与输出过滤器同步修改，见 [[child-output-filter]]、[[parser-stream-state-contract]]。
- 站点字体子集补齐到全站用字（同版本上游 Sarasa Term SC Nerd Font 1.0.40-0 重建，891→1192 字，check 无缺字；c94b34f）。
- 候选栏新增 MainBar 布局确定性 fuzz（df752e1）。
- 下一版 changelog 草稿已写入网站（e060a8c，「下一版（未发布）」一节）。

## 仍需外部环境验证

| 项 | 需要 | 现状 |
|---|---|---|
| aarch64 e2e | ARM runner 上验证 PTY 套件 | ctest 已在 ARM 跑，e2e 仍只 x86_64 |
| 真实终端 CPR/定位像素级效果 | 真实终端会话 | tools/verify-bar-top-real-terminal.md 第 11/12 项未做 |
| 麒麟/UOS 正式适配 | 真机或厂商镜像 + GCC 8+ | 只有容器验证，见 website/docs/domestic-os.mdx |

## 建议后续优先级

1. 发布下一版：changelog 草稿已就绪，确定版本号后打 tag（master/release 分支流程见 BRANCHING.md）。
2. 有真实终端时执行 tools/verify-bar-top-real-terminal.md 全清单。
3. 国产系统若要写「已适配」，按 domestic-os 页的升级条件补真机/GCC 8+ 证据。
4. aarch64 上的 e2e 需要 ARM runner。


## Timeline

- time: 2026-12-18T18:04:24
  kind: decision
  summary: "Created this page: 项目状态总结（2026-12-18）"
  source: "2026-12-18 巡检"
  affects: [project-status-2026-12-18]

- time: 2026-12-18T18:05:15
  kind: decision
  summary: "2026-12-18 巡检快照：Release/ASan ctest 169/169、e2e 14 套全过、website 构建通过；记录 12-16 之后的变化与仍需外部环境验证的项。"
  source: "2026-12-18 巡检"
  affects: [project-status-2026-12-18]

- time: 2026-12-18T21:45:04
  kind: decision
  summary: Rewrote compiled_truth to the new best understanding
  source: brain update-truth
  affects: [project-status-2026-12-18]

- time: 2026-12-19T04:18:14
  kind: reversal
  summary: "被 project-status-2026-12-19 取代"
  source: brain archive-page
  affects: [project-status-2026-12-18]
