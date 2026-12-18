---
id: project-status-2026-12-18
title: "项目状态总结（2026-12-18）"
category: project
status: active
tags: [status, summary, backlog]
created: "2026-12-18T18:04:24"
updated: "2026-12-18T18:05:15"
---

<!-- compiled_truth -->
## 结论

2026-12-18 巡检：master 可发布。CTest 169 项全过：Release 169/169（83.69 s）、ASan+UBSan 169/169（530.83 s，无泄漏/UB 报告）；14 套 python e2e 0 failed；website 构建通过。

## 2026-12-16 之后的变化

- CI：build job 改为 x86_64 + aarch64 矩阵，两个架构都跑 ctest；release.yml 的 tests job aarch64 也跑 ctest，e2e 仍限 x86_64。
- 输入路径：模式切换统一结束组合态（ac57607）；组合态结束作废 preedit 分隔符缓存（1b68352）；末页数字键取候选栏所示候选（4ff8221）。
- Parser：接受 8 位 C1 CSI（0x9B）并识别全部 C1 控制，C1 DCS/OSC 正文不再泄漏到网格（f90a4e4、0514ae4）。
- 安装树：`cmake --install` 不再带 ftxui/gtest 的头文件与静态库（78833fe）。
- 国产系统：openEuler 24.03 LTS SP4 容器源码构建 + ctest 169/169；麒麟 V10 SP3、UOS Server 20 容器里完全静态二进制可运行；两者默认 GCC 7.3 缺 `<filesystem>`，源码构建需 GCC 8+。记录见 website/docs/domestic-os.mdx。
- 文档防漂移：TESTING.md 的 166 gtest / 169 CTest / 14 套 e2e 由 tools/check-test-counts.sh 在 CI 校验（6b4b042、9fe16bf）。
- fuzz：新增组合态下 Home 整条转发的断言用例（1f05c59）；「非方向键 escape 会被丢掉」的旧结论已作废（fcb90fa）。

## 仍需外部环境验证

| 项 | 需要 | 现状 |
|---|---|---|
| aarch64 e2e | ARM runner 上验证 PTY 套件 | ctest 已在 ARM 跑，e2e 仍只 x86_64 |
| 真实终端 CPR/定位像素级效果 | 真实终端会话 | tools/verify-bar-top-real-terminal.md 第 11/12 项未做 |
| 麒麟/UOS 正式适配 | 真机或厂商镜像 + GCC 8+ | 只有容器验证，见 website/docs/domestic-os.mdx |
| 站点字体子集 | 与现有 woff2 同版本的上游 TTF | 缺字会落到 fallback；laishulu v2.3.1 是更旧的 Sarasa 1.0.27，版本对不上 |

## 建议后续优先级

1. 准备下一版：v1.2.1 之后已有 97 个提交，changelog 需新增一节。
2. 有真实终端时执行 tools/verify-bar-top-real-terminal.md 全清单。
3. 国产系统若要写「已适配」，按 domestic-os 页的升级条件补真机/GCC 8+ 证据。
4. 找到同版本上游字体后再重做站点字体子集。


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
