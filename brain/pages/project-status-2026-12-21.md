---
id: project-status-2026-12-21
title: "项目状态总结（2026-12-21）"
category: project
status: active
tags: [status, summary, backlog]
created: "2026-12-21T03:47:57"
updated: "2026-12-21T03:48:58"
---

<!-- compiled_truth -->
## 结论

**v1.3.1 已发布**（2026-12-21，手动构建发布）：GitHub Release 上有 x86_64 原生构建包（sha256 `21e88818…`）与 aarch64 clang 交叉构建包（sha256 `85dfefc1…`），release notes 写明了两者的构建方式、命令与校验和。`v1.3.0` 从未发布，tag 已删除，更新日志合并到 v1.3.1。

GitHub Actions 对账号仍不可用（workflow 创建后 `startup_failure`，原因「Please verify your email address to run GitHub Actions workflows」）。恢复后要补一次原生构建的重发布。

## 12-20 之后新增

- **手动发布 v1.3.1**（quadra 批准兜底）：x86_64 本机原生构建、aarch64 clang 交叉构建（qemu 验证），`gh release create` + 逐个上传资产。
- **sidecar 修复**：`pack-release.sh` 的 sidecar 带 `out/` 前缀，`install.sh` 校验失败（`a1f2a97`）；重传后站点安装器实装成功。
- **可复现打包**：`tools/pack-release.sh` 统一三处 workflow 的打包，CTest `pack-release` 回归测试（两次打包同 hash）。
- **短终端面板**：不足 19 行可滚动、1–2 行不画边框、尺寸扫描测试。
- **`ti --help`**：打印用法并退出，不再当配置路径进 TUI。
- **install.sh**：sudo 判定顺序、重复 PATH、HOME 缺失/未设置、空参数、新增 `--uninstall`。
- **日志**：遵循 `XDG_CACHE_HOME`；多实例共用日志改为追加。
- **磁盘将满**：拒绝 rime 部署，不再 SIGBUS 崩溃。
- **e2e**：`input_language` 负载下偶发修复、FLAKY 汇总附首次失败尾部、选词学习套件、`test_e2e` 失败真的非零退出。
- **aarch64（qemu）**：ctest 229/229；外层与面板 e2e 子集在 aarch64 下也验证过。

## 验证（12-21，当前树）

| 项 | 结果 |
|---|---|
| x86 Release ctest | 230/230（最近 102.1s；低负载约 82s） |
| ASan+UBSan ctest | 229/229（12-20，711s；之后仅新增 1 个 shell 测试） |
| aarch64（qemu）ctest | 229/229（12-20，110s） |
| python e2e | 15 套 0 failed |
| tmux 外层终端 | 53/53（4 路并发全过） |
| 安装树自足性 | 14/14 |
| ASan e2e | 14 套全过；ASan monkey 60 轮 clean |

## 待办

- **Actions 恢复后的原生重发布**：`gh release` 现有手动资产；恢复后重跑 release.yml 或覆盖资产。
- **网站还是旧的**：master 未 push，Pages 上的 install.sh 是 11 月的版本（对 v1.3.1 安装实测可用）。
- 真机 aarch64 e2e、不同真实终端的差异、麒麟/UOS 正式适配仍需要外部环境。


## Timeline

- time: 2026-12-21T03:47:57
  kind: decision
  summary: "Created this page: 项目状态总结（2026-12-21）"
  source: "2026-12-21 巡检"
  affects: [project-status-2026-12-21]

- time: 2026-12-21T03:48:58
  kind: decision
  summary: "12-21：v1.3.1 已手动发布（Actions 因账号邮箱未验证不可用），三闸门与 e2e 全绿"
  source: "2026-12-21 巡检"
  affects: [project-status-2026-12-21]
