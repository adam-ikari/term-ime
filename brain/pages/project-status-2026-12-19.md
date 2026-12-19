---
id: project-status-2026-12-19
title: "项目状态总结（2026-12-19）"
category: project
status: archived
tags: [status, summary, backlog]
created: "2026-12-19T04:18:14"
updated: "2026-12-20T03:15:08"
---

<!-- compiled_truth -->
## 结论

2026-12-19 巡检：master 可发布。三份 CTest 全绿：Release **226/226**、ASan+UBSan **226/226**、aarch64（qemu）**226/226**；14 套 python e2e 在 x86 上 0 failed，在 aarch64+qemu 上带 `TERM_IME_E2E_TIMEOUT_SCALE=4` 也 **14/14**；website 构建通过；`cmake --install` 树检查 14/14；tmux 外层终端验证 20/20；单测行覆盖率 63%。

## 12-18 之后新增的能力与修复

- **字符串/C1 终止语义**（e6194a9、e0c1bc4、8364c56）：UTF-8 续字节不算 ST、`C2 9C` 是 ST、BEL 只终止 OSC、ESC 结束字符串并重开序列；过滤器识别 C1 字符串引导与 C1 CSI。Parser 与输出过滤器同步。
- **设置面板整屏绘制前重置滚动区**（87bed80）：此前 24 行时面板整体上移一行，20 行满高时顶部边框被滚掉。
- **`cmake --install` 补装 `ti`**（87f64b1）：与 tarball、install.sh 对齐。
- **安装树检查工具**（a9dee61、df8cb9c）：`tools/verify-install-tree.py`，验数据从安装前缀解析（不回落 build 树）、拼音出候选、退出 0、许可文本随包。
- **tmux 外层终端验证**（c526b07、e3d5d9f、765b4aa）：真实 VT 解释器下验滚动区/origin mode/备用屏/面板/resize，以及子进程越权序列。
- **aarch64 交叉构建 + qemu**（cae602e、3f272e1、3a3a81c）：clang 交叉 + qemu-aarch64-static，CTest 178/178，e2e 全套可跑（超时倍率下 14/14）。
- **MainBar 布局 fuzz**（df752e1）：任意宽度/文本下不越界、所画=所定、宽度单调。
- **更多直接单测**：`forward_output`（973dbdb）、按键分类（fffc865）、`AppConfig::save` 失败契约（b6e0052）、LanguageManager（ef5913e）、EventLoop 定时器/信号/IO（b0e39db、18c391a、3943bca）、i18n 坏文件回退（6e12164）、utf8 边界（a46638f）。
- **覆盖率工具**（d14c451）：`tools/coverage.sh`，TOTAL 63%（e2e 不计入，Renderer/App 低是预期）。
- **arm64 CI 运行时冒烟**：ci.yml 的 aarch64 矩阵项（a031b52）与 release.yml 的 aarch64 tests（36ee33b）都会启动 ARM 二进制、部署词库、做一次输入转换；本地 qemu 验证 5/5。
- **文档与 changelog**：下一版 changelog 草稿（e060a8c）；e2e 套件数、log_level 默认值、librime pin、词库数字、ImeEngine 接口、README 开发/CI 等对齐现状（bf67a46、d85c041、0388f53、f64a891、f261040 等）。

## 仍需外部环境验证

| 项 | 需要 | 现状 |
|---|---|---|
| 真实终端 CPR/定位像素级效果 | 真实终端会话 | tools/verify-bar-top-real-terminal.md 第 11/12 项未做；tmux 外层已验证解释结果，但不是像素级 |
| ARM 真机上的 e2e | ARM runner / 真机 | qemu 下 14/14；CI 已接运行时冒烟（ci + release），真机时序仍待验证 |
| 麒麟/UOS 正式适配 | 真机或厂商镜像 + GCC 8+ | 只有容器验证，见 website/docs/domestic-os.mdx |

## 建议后续优先级

1. 发布下一版：changelog 草稿已就绪，确定版本号后走 BRANCHING.md 的 release 流程打 tag。
2. 有真实终端时执行 tools/verify-bar-top-real-terminal.md 全清单。
3. 国产系统若要写「已适配」，按 domestic-os 页的升级条件补真机/GCC 8+ 证据。
4. 把本地未推送的提交按 BRANCHING.md 流程 push/PR：arm64 CI 的实际运行链接与 ARM runner 上的 e2e 都需要它。


## Timeline

- time: 2026-12-19T04:18:14
  kind: decision
  summary: "Created this page: 项目状态总结（2026-12-19）"
  source: "2026-12-19 巡检"
  affects: [project-status-2026-12-19]

- time: 2026-12-19T04:19:43
  kind: decision
  summary: Rewrote compiled_truth to the new best understanding
  source: brain update-truth
  affects: [project-status-2026-12-19]

- time: 2026-12-19T18:06:50
  kind: decision
  summary: Rewrote compiled_truth to the new best understanding
  source: brain update-truth
  affects: [project-status-2026-12-19]

- time: 2026-12-20T03:15:08
  kind: reversal
  summary: "被 project-status-2026-12-20 取代（v1.3.0 已定版并打 tag）"
  source: brain archive-page
  affects: [project-status-2026-12-19]
