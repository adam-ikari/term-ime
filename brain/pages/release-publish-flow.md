---
id: release-publish-flow
title: "发布流程：tag → release.yml 出包 → tarball + install.sh（v1.1.6 起停 Homebrew）"
category: concept
status: active
tags: [release, ci]
created: "2026-09-29T00:41:51"
updated: "2026-12-21T03:30:57"
---

<!-- compiled_truth -->
发布 = 打 tag 触发 CI 出包，GitHub Release 就是全部发布产物。版本号只在 tag 里，`CMakeLists.txt` 的 `project(... VERSION 1.0.0)` 只用于 SOVERSION，不随发布变化（别去改它，也别指望 `ti` 有 `--version` —— 没有）。

**v1.1.6 起不再做 Homebrew 渠道**（mac 环境不需要）：`packaging/homebrew/term-ime.rb` 已删，`adam-ikari/homebrew-tap` 不再推新版本。tarball + install.sh 是唯一安装渠道。

## 顺序

1. 改动经 **PR 合并**进 `master`（2026-10-13 起 master/release/pre-release 锁直推，见 [[branch-release-governance]]）。发布收尾项可先落在 `release` 分支再 PR 回 master；RC 走 `pre-release` 分支打 `vX.Y.Z-rc.N`。
2. `git tag -a vX.Y.Z` 并推 tag → `release.yml` 在 x86_64 + aarch64 两个 runner 上构建全静态二进制，产出 `term-ime-linux-<arch>.tar.xz` 与 `.sha256` sidecar，连同 `website/static/install.sh` 一起发成 GitHub Release（`generate_release_notes: true`）。**tag 含 `-` 自动标 prerelease**（不顶掉 releases/latest，install.sh 取的正是 latest）。到此发布完成，无后续步骤。

## 摘要从哪来

`gh release view vX.Y.Z --json assets` 的 `digest` 与 release.yml 自己 `sha256sum` 出来的 `.tar.xz.sha256` sidecar 应当逐字相同；两个来源对上一次，再独立 `curl` 下载 tar 复算一次 sha256（v1.1.3 三步全对上）。只信 sidecar 或只信 API 都不够：前者证明构建自洽，后者证明 URL 真的在发那个字节。

## 网站

`website/**` 有改动时推 `master` 自动触发 `Deploy Website`（GitHub Pages，concurrency 只留最新一次）。没碰 `website/**` 的提交不会重新部署站点；要重发只能 `workflow_dispatch`。install.sh 走 Pages 固定 URL 且默认取 `releases/latest`，所以发新版**不需要**改 install.sh。

## 发布前该跑而 CI 不跑的

**CI 自 2026-10-13 起仅 PR 触发**（push master 不再跑测试）：合并前的 PR run 是那次改动的 CI 证据。发布门另有两道 —— `release.yml` 的 tests 闸门（2026-10-12 起，`611f486`）在干净环境跑 `ctest` + 全部 e2e，绿了 `release` job 才发包；本地预跑仍保留（双保险）：`ctest` + `./tools/run-e2e.sh`（见 `e2e-harness-contract`；本机 load 高的时候启动就绪门会超时，那是测量假象，不是缺陷）。

**e2e 套件失败会自动重试一次**（2026-10-13 起，`run-e2e.sh`）：重试才过打印 `FLAKY` 不静默、退出 0；连挂两次非零退出 —— 下面这条判据的自动化形态。

**闸门拦下东西时，先重跑 failed job 再判真伪**：v1.1.8 首跑被
`test_settings_panel_e2e`（检测不到设置面板）挡下，同 job 的 Unit tests 绿、本地同
环境 20/20 复现不出 → `gh run rerun --failed` 全绿，判 runner 负载偶发而非产品缺陷。
偶发时重跑 failed job 即可，不动 tag、不改代码；连挂两次才当真缺陷查。
（事后补算：那次偶发的真实形状是子进程死在打开面板的瞬间 —— 套件 6.4s 跑完三次
各 10s 超时的 attempt 不可能，是 pty 读端 EIO 提前返回；诊断已补进该套件，复发会
自己报死因。详见 `e2e-harness-contract`。）


## Timeline

- time: 2026-09-29T00:41:51
  kind: decision
  summary: "Created this page: 发布流程：tag → release.yml 出包 → formula 双写（仓库副本 + homebrew-tap）"
  source: "2026-09-29 v1.1.3 发布"
  affects: [release-publish-flow]

- time: 2026-09-29T00:42:13
  kind: decision
  summary: Rewrote compiled_truth to the new best understanding
  source: "2026-09-29 v1.1.3 发布"
  affects: [release-publish-flow]

- time: 2026-09-29T02:26:01
  kind: evidence
  summary: "v1.1.4 发布完成（tag v1.1.4 @ b2b71a9+docs，Release run 成功）。sha256 三方一致：x86_64 5ebc864ffbebb2e857b8850c3038a414d27039a6cdf5ea06c0e92e9aee048f43、aarch64 5830bb2d457c461a5b75aded55b73bff2522bd6a3939dbd36afca8126a529770（GH 资产 digest == CI sidecar == 独立 curl 重算）。formula 双写完成，仓库副本与 homebrew-tap 副本 diff 为空。新增一步验证：把**已下载的发布 tarball** 直接放进 unshare 诱饵场景跑候选，而不是只验本地 build 产物 —— 发布出去的二进制才是用户手里的那个。"
  source: "v1.1.4 发布会话"
  affects: [release-publish-flow]

- time: 2026-09-29T03:50:20
  kind: evidence
  summary: "v1.1.5 发布完成：ctest 111/111 + 六套 e2e 全绿 → tag v1.1.5 → release.yml 3m51s 出双 arch 包 → sha256 三来源（API digest / sidecar / curl 复算）全部一致 → formula 双写。x86_64 012c0694…，aarch64 a38050d6…"
  source: "2026-09-29 v1.1.5 发布"
  affects: [release-publish-flow]

- time: 2026-09-29T03:50:53
  kind: decision
  summary: "补 tap 默认分支是 master 的坑（v1.1.5 踩到）"
  source: "2026-09-29 v1.1.5 发布"
  affects: [release-publish-flow]

- time: 2026-09-29T05:31:04
  kind: evidence
  summary: "v1.1.6 发布完成：ctest 111/111 + 七套 e2e 全绿 → tag v1.1.6 → release.yml 成功 → sha256 三来源（API/sidecar/curl 复算）一致 → formula 双写逐字节一致，tap 这次直接推 master（无误建分支）。x86_64 5c929208…，aarch64 08dc8451…。内容：模糊音 window 框分组 + label 改音标对 + 描述固定槽。"
  source: "2026-09-29 v1.1.6 发布"
  affects: [release-publish-flow]

- time: 2026-09-29T05:36:28
  kind: decision
  summary: "v1.1.6 起不做 Homebrew 渠道，发布流程去掉 formula 双写"
  source: "2026-09-29 用户决定不做 brew 渠道"
  affects: [release-publish-flow]

- time: 2026-10-06T15:56:45
  kind: note
  summary: "title 修正：去掉陈旧的 'formula 双写（仓库副本 + homebrew-tap）'，与 compiled_truth 正文（v1.1.6 起停 Homebrew）一致"
  source: "2026-10-06 现状清理"
  affects: [release-publish-flow]

- time: 2026-10-12T08:59:04
  kind: decision
  summary: "release.yml 已有 tests 闸门（611f486 推翻「不做任何测试」）；补闸门拦截后的重跑判据与全套件数"
  source: "2026-10-12 v1.1.8 发布"
  affects: [release-publish-flow]

- time: 2026-10-12T08:59:23
  kind: evidence
  summary: "v1.1.8 发布完成（tag @4796131，先推 changelog 提交再打 tag）。门：本机 ctest 136/136 + 11 套 e2e 130 条 0 FAIL。首跑被 tests 闸门拦下——test_settings_panel_e2e 三次检测不到设置面板（Unit tests 绿），gh run rerun --failed 全绿，本地同环境 20/20 复现不出 → 判 runner 负载偶发；闸门首战就拦了一次未测发布。sha256 三来源一致：x86_64 2fd28040de0fe686f622f6c594a51cace2b96f895edd6b354048b6d4e36ef2a4、aarch64 63cddc793d6949b50be5ca04caaa521e6d527fcf2e88e1ded11efda32d691924（API digest == sidecar == 独立 curl 复算）。拆发布 tarball 验内容：dict VERSION 2026.10.12 随包、LICENSES/ 19 份、ti 为静态 stripped ELF、bin/term-ime 符号链接在。本轮内容：候选两侧 ‹ › 槽位常驻提示器、拼音区按首候选分隔、许可随包三路径、词库并入 fork dict/ + 两轮读音校准、librime 同步上游到 1.17.0。"
  source: "2026-10-12 v1.1.8 发布"
  affects: [release-publish-flow]

- time: 2026-10-13T02:36:39
  kind: decision
  summary: "顺序改为 PR 合并；CI 仅 PR 触发；tag 含 - 标 prerelease；e2e 重试语义"
  source: "2026-10-13 分支发布治理"
  affects: [release-publish-flow]

- time: 2026-10-13T02:36:39
  kind: decision
  summary: "CI 改为仅 PR 触发（push 不再跑测试）；release.yml tag 含 - 自动标 prerelease；run-e2e.sh 失败套件重试一次（FLAKY 不静默）；master/release/pre-release 锁直推必须 PR。发布顺序第 1 步从「先推 master」改为「PR 合并进 master」。"
  source: "2026-10-13 分支发布治理"
  affects: [release-publish-flow]

- time: 2026-10-13T03:00:01
  kind: evidence
  summary: "PR #1（ci 触发器改造 + 分支治理落地）在新触发器下全绿：build 4m29s / e2e 9m35s / install-test / lint / website，rebase 合并进 master（5d2edfb、9e75a80、8e30e0c）。实测：ruleset 的 pull_request 规则对 release 连快进推送也拒（GH013），对齐必须走 PR；develop 无保护 FF 推送成功，构成保护范围的对照组。"
  source: "2026-10-13 分支治理落地"
  affects: [release-publish-flow]

- time: 2026-11-10T01:36:49
  kind: decision
  summary: "v1.2.1 起 release tarball 从 gzip(.tar.gz) 换成 xz(.tar.xz)，下载体积 6.3→4.7MB(−24%)；零功能改动。release.yml/ci.yml 打包步骤 tar -cJf、install.sh 资产名与解包 tar -xJf 同改；install.sh 在缺 xz-utils 时报安装提示而非裸报错。正文里残留的 .tar.gz 字样指 v1.2.1 前的历史形态。"
  source: "2026-11-10 下载包瘦身"
  affects: [release-publish-flow]

- time: 2026-11-10T08:08:30
  kind: evidence
  summary: "v1.2.1 发布：tarball 换 xz 上线（latest=v1.2.1，非 prerelease）。下载 6.3→4.8MB(−23%，实测 x86_64 4778584B)。注意：tag 推送触发的 release.yml run 三个依赖 job（build-linux x2 + tests）全绿，但 GitHub 未调度 release job，run 判 failure 且无法 rerun（fix 应为一次性调度故障，workflow 结构与两次成功的 v1.2.0/v1.1.9 逐字节一致，仅 files: glob 从 .tar.gz 改 .tar.xz）。手动兜底：gh run download 取双 arch 产物→sha256 自洽→解包跑通（非公经济等候选完好）→gh release create + upload 分步建 release（一次性 create 带全资产会撞 uploads.github.com 408 超时，应按资产逐个 upload）。"
  source: "2026-11-10 v1.2.1 发布"
  affects: [release-publish-flow]

- time: 2026-12-18T23:25:13
  kind: decision
  summary: Rewrote compiled_truth to the new best understanding
  source: brain update-truth
  affects: [release-publish-flow]

- time: 2026-12-19T18:24:44
  kind: evidence
  summary: "2026-12-19：本机复现 tarball 用户路径。按 release.yml 打包（bin/ti + term-ime 别名 + rime-data + translations + LICENSE/LICENSES），起本地 HTTP，install.sh 校验 sha256 后装到临时前缀；装好的 bin/ti 在 PTY 里启动、部署词库、nihao 出「你好」、quit chord 退出 0。CI 的 install-test 只做静态断言，这次运行了二进制。"
  source: "本次巡检：/tmp/opencode/verify_tarball.sh"
  affects: [release-publish-flow]

- time: 2026-12-20T03:05:20
  kind: decision
  summary: "正文的发布产物扩展名对齐现状：v1.2.1 起 tarball 是 .tar.xz，正文仍写 .tar.gz"
  source: "2026-12-20 巡检：release.yml 实际产出 .tar.xz"
  affects: [release-publish-flow]

- time: 2026-12-20T05:25:11
  kind: evidence
  summary: "v1.3.0 的静态 release 演练：干净树（git archive v1.3.0 + submodule pin）+ release.yml 同款参数（Release、BUILD_SHARED_LIBS=OFF、-static -static-libgcc -static-libstdc++）构建成功，file/ldd 均为完全静态（not a dynamic executable），ctest 226/226（79.8s）。本机是 Ubuntu 22.04 + GCC 11.4，与 CI runner 同基座，所以这个演练对 tag 出包有代表性。构建目录已删。"
  source: "2026-12-20 巡检"
  affects: [release-publish-flow]

- time: 2026-12-20T05:44:06
  kind: evidence
  summary: "v1.3.0 静态产物的完整 e2e 演练：同一干净树 + release 参数（完全静态）下 ctest 226/226（81.2s）与 run-e2e.sh 全部套件 0 failed。此前静态演练只跑过 ctest；这次把 release.yml tests 闸门的 e2e 部分也在本地预演了。构建目录已删。"
  source: "2026-12-20 巡检"
  affects: [release-publish-flow]

- time: 2026-12-20T20:40:21
  kind: note
  summary: "2026-12-20：v1.3.1 tag 已 push，但 GitHub Actions 对整个仓库 startup_failure（tag push、workflow_dispatch、最小探针 workflow、master 上的 Deploy Website 全部如此）。原因从 run 网页的 annotation 才看到：「Please verify your email address to run GitHub Actions workflows. https://github.com/settings/emails」——账号邮箱未验证，不是 workflow 文件或仓库设置问题（API 只给 startup_failure，不给这条消息）。处理：账号所有者在 settings/emails 验证邮箱后，重新 dispatch Release 或重跑该 run。"
  source: "2026-12-20 发布"
  affects: [release-publish-flow]

- time: 2026-12-21T01:27:00
  kind: evidence
  summary: "二进制跨目录可复现性实验（12-21，未落地）：同一 v1.3.1 源在两个目录构建的 term-ime 不同，因为 154 条 __FILE__ 绝对路径被嵌入。给主工程与四个单独配置的 vendored deps 加 -ffile-prefix-map 后，残留只剩 3 条：RIME_BUNDLED_DATA_DIR、opencc 的 data 路径、一个带路径片段的 opencc 符号——它们来自 -D 宏值而不是源路径，prefix-map 管不到。要做到完全可复现需要把这些数据路径改成运行时相对解析，代价大，故未提交任何改动。"
  source: "2026-12-21 巡检"
  affects: [release-publish-flow]

- time: 2026-12-21T02:32:00
  kind: note
  summary: "12-21：重新 dispatch 的 Release run（50658048760）先 queued 约 10 分钟，最终仍以 startup_failure 结束（jobs=0）——账号 Actions 未恢复。可选兜底：本地构建双 arch 静态包后 gh release create 手动发布（v1.2.1 时 brain 记过类似兜底流程）；但 aarch64 包会是 clang 交叉构建产物，不是 ARM runner 原生构建，且 release notes 要手写，需 quadra 决定是否接受。"
  source: "2026-12-21 发布"
  affects: [release-publish-flow]

- time: 2026-12-21T03:30:57
  kind: evidence
  summary: "12-21 v1.3.1 手动发布完成（quadra 批准兜底）：x86_64 原生构建 + aarch64 clang 交叉构建，assets 已上传。x86_64 sha256 21e88818…（4,780,128B）、aarch64 sha256 85dfefc1…（4,551,140B），GitHub 资产 digest 与本地 sidecar 一致。发布后发现 sidecar 带 out/ 前缀导致 install.sh 校验失败，已修（a1f2a97）并重传 sidecar，用站点安装器实装成功。Actions 恢复后补原生构建的重发布。"
  source: "2026-12-21 发布"
  affects: [release-publish-flow]
