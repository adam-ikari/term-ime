---
id: native-rerelease-checklist
title: "原生重发布准备清单（Actions 恢复后）"
category: reference
status: active
tags: [release, actions, checklist]
created: "2026-12-21T14:33:46"
updated: "2026-12-21T14:34:52"
---

<!-- compiled_truth -->
## 结论

**推荐**：合并 PR #23 之后，从 master 打 **v1.3.2**，让 `release.yml` 原生构建发布；不要用原生产物覆盖 v1.3.1 的手动资产。

理由：`v1.3.1` tag 指向 `425e044`，不含 tag 之后的 35+ 个修复；覆盖同名资产会让「同一版本的字节来自哪里」说不清，已下载者的 sha256 也会对不上 sidecar。新版本号最干净。

## 前置条件

- [ ] 账号邮箱已验证（github.com/settings/emails），任意 workflow 能启动。试探方法：看新的 Release/Dispatch run 是否还 `startup_failure`。
- [ ] PR #23 已合并（2026-12-21 检查：`mergeable=MERGEABLE`、`mergeStateStatus=CLEAN`）。
- [ ] `origin/master` 已是合并后的提交。

## 步骤（推荐：v1.3.2）

1. `git fetch origin && git switch master && git pull --ff-only`（本地 master 已含全部提交）。
2. 本地全绿：`ctest --test-dir build`（232/232）、`./tools/run-e2e.sh`、外层 tmux、安装树；基线见 [[x86-ctest-timing-baseline]]。
3. 更新日志：把「下一版（未发布）」改成「v1.3.2」并去掉未发布标记，提交。
4. `git tag -a v1.3.2 -m "..."` 并 push（或按 [[branch-release-governance]] 的 master→release→master 流程）。
5. 观察 `release.yml`：build-linux 双 arch、tests 双 arch ctest + x86 e2e、release job 出包。
6. 校验：`gh release view v1.3.2 --json assets` 的 digest 与 sidecar、独立 `curl` 复算三方一致；从 release 实装一次；aarch64 资产用 qemu 跑一次 `test_display_config`。
7. 记录：[[release-publish-flow]]、report-mcp 里程碑页、项目索引。

## 备选（覆盖 v1.3.1）

- 若必须让 v1.3.1 变成原生产物：重新 dispatch release.yml（`--ref v1.3.1`），它构建的是 tag 的旧代码，不含之后的修复；同名资产会被替换，需要重新公告。
- 风险：同一 tag 的资产字节被替换，已下载者的校验和对不上。

## 已知坑

- `softprops/action-gh-release` 对已存在的同名资产是更新还是报错要现场确认；报错就先删资产再跑。
- ARM runner 可用（v1.2.1 的 build-linux 在 `ubuntu-22.04-arm` 上成功过）。
- 手动发布的 sidecar 曾带 `out/` 前缀导致安装失败（已修 `a1f2a97`）；原生发布也要用真实安装器装一次再宣布完成。


## Timeline

- time: 2026-12-21T14:33:46
  kind: decision
  summary: "Created this page: 原生重发布准备清单（Actions 恢复后）"
  source: "2026-12-21 巡检"
  affects: [native-rerelease-checklist]

- time: 2026-12-21T14:34:52
  kind: decision
  summary: "推荐合并 PR #23 后从 master 打 v1.3.2 原生发布，不覆盖 v1.3.1 的手动资产"
  source: "2026-12-21 巡检"
  affects: [native-rerelease-checklist]
