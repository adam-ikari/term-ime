---
id: project-status-2026-12-20
title: "项目状态总结（2026-12-20）"
category: project
status: archived
tags: [status, summary, backlog]
created: "2026-12-20T03:14:44"
updated: "2026-12-21T03:48:58"
---

<!-- compiled_truth -->
## 结论

2026-12-20 巡检：**v1.3.0 已定版并打 annotated tag `v1.3.0`（commit `a8eca43`），未 push**，等 dev-ghost 确认。tag 之后仍在继续提交（短终端面板、`ti --help`、install.sh 三处、e2e 偶发修复、aarch64 复验等），HEAD 随巡检推进。

## 12-19 18:06 之后新增

- dev-ghost 认可 v1.3.0（距 v1.2.1 共 209 个提交，属 minor）。
- **tag 干净树演练**：`git archive v1.3.0` 到空目录（不含任何未跟踪文件），submodule 按 pin 挂入，从零 configure + build + ctest **226/226**（160.6s）→ tag 内容自足。
- **外层 tmux 验证扩到 41 项**：CPR 回复与 tmux 实际光标位置对照（真终端清单 11/12）、面板运行时切换候选栏位置（清单 8）、顶栏下 vim/less 全屏往返（清单 5/6）。每条都做了变异验证。
- settings panel e2e 失败时自动 dump 日志尾部、config 与 rime 用户目录。
- fuzz 动作模型修正：Ctrl+A 字面量要发完整两字节，否则退出 chord 被拆开、seed 17484 报假 hang；`fuzz_drive` 关停超时附屏幕尾部。
- brain `release-publish-flow` 的产物扩展名对齐 `.tar.xz`。

## 验证（12-20 复跑，除注明外都在当前树）

| 项 | 结果 |
|---|---|
| Release ctest | 229/229（多次；最近 84.2s） |
| ASan+UBSan ctest | 229/229（711.2s） |
| python e2e | 0 failed |
| tmux 外层终端 | 53/53（并发 4 路亦全过） |
| 安装树自足性 | 14/14 |
| website build | 通过 |
| fuzzer | Release 5×20000 例、ASan 5×3000 例 clean |
| 设置面板 e2e | 串行 10 + 8 路并发 24 全过，flake 不复现 |
| aarch64（qemu）ctest | 229/229（12-20 从零交叉构建，-j8，109.9s） |

## 待决定

- **tag v1.3.0 是否 push**。origin 可达；`origin/master` = `origin/develop` = `f75472e` 是 HEAD 的祖先，可快进。push 后 release.yml 出包。
- **`deps/librime/dict/pinyin.yaml` 未跟踪重写版**保留还是删。实测裁剪版行为等价（ctest 226/226 + 三套 e2e），但它删掉了用户自定义 schema 仍可引用的 `pinyin:/<name>` 段，且 LGPL 义务本来就被词库与 schema 撑着，收益很小。
- 仍需外部环境：aarch64 真机 e2e、不同真实终端的像素级差异、麒麟/UOS 正式适配。

## 建议后续优先级

1. push tag → 跑 release.yml → 核对双 arch 产物与 sha256。
2. 决定 pinyin.yaml。
3. 有真机时补国产系统与 ARM 证据。


## Timeline

- time: 2026-12-20T03:14:44
  kind: decision
  summary: "Created this page: 项目状态总结（2026-12-20）"
  source: "2026-12-20 巡检"
  affects: [project-status-2026-12-20]

- time: 2026-12-20T03:15:01
  kind: decision
  summary: "12-20 巡检：v1.3.0 已打 tag 待 push，外层终端验证扩到 41 项，各闸门复跑全绿"
  source: "2026-12-20 巡检"
  affects: [project-status-2026-12-20]

- time: 2026-12-20T03:15:57
  kind: decision
  summary: "修正 tag 后的提交数：6 个（a8eca43..9a8be97），不是 7"
  source: "2026-12-20 巡检"
  affects: [project-status-2026-12-20]

- time: 2026-12-20T13:35:42
  kind: decision
  summary: "12-20 晚复核：三份 CTest 均 229/229，外层 53/53，tag 后仍有提交"
  source: "2026-12-20 巡检"
  affects: [project-status-2026-12-20]

- time: 2026-12-21T03:48:58
  kind: reversal
  summary: "被 project-status-2026-12-21 取代：v1.3.0 未发布、tag 已删，v1.3.1 已手动发布"
  source: brain archive-page
  affects: [project-status-2026-12-20]
