---
id: delivery-summary-2026-12-21
title: "本周 term-ime 交付总结（2026-12-21）"
category: project
status: active
tags: [summary, delivery, metrics]
created: "2026-12-21T12:39:03"
updated: "2026-12-21T12:41:04"
---

<!-- compiled_truth -->
## 结论

12-19 至 12-21 这一轮把 term-ime 从「测试很多」推进到「可发布、已发布、门禁全绿」：**v1.3.1 已发布**（手动，双 arch 资产），三份 CTest 在同一棵树上都是 **232/232**，e2e 16 套全绿。自 v1.2.1 以来共 **294 个提交**，162 个文件，+10345/−1028 行。

## 数字

| 项 | 数值 |
|---|---|
| 自 v1.2.1 提交 | 294（全部作者 adam） |
| 自 v1.3.1 tag 之后提交 | 35 |
| 自 12-19 以来提交 | 157 |
| 改动文件 / 行 | 162 files, +10345/−1028 |
| x86 Release CTest | 232/232（约 85s 串行，20s `-j12`） |
| ASan+UBSan CTest | 232/232（585.7s） |
| aarch64（qemu）CTest | 232/232（123.2s，`-j8`） |
| python e2e | 16 套，0 failed（全量约 580-690s） |
| 外层 tmux 终端 | 53 项检查 |
| 安装树自足性 | 14/14 |
| brain 页 | 52 |

## 做了什么

- **终端模拟**：滚动区（DECSTBM + 插入/删除行）、光标/设备状态查询由影子屏幕自答、备用屏所有权、8 位 C1 控制、字符串终止语义（8-bit ST / UTF-8 续字节 / ESC / BEL 只限 OSC）。
- **输入路径**：一批吞键与错路由（模式切换结束组合态、末页数字键、裸 ESC 与未完成 CSI、chord 前缀、组合态转义转发、面板 chord 关闭）。
- **设置面板**：三行真正接线（输入语言/模式指示/候选栏位置）；短终端可滚动、1–2 行不再只剩边框、1×1–120×24 尺寸扫描。
- **CLI 与安装**：`ti --help`；`install.sh` 的 sudo 判定顺序、重复 PATH、`HOME` 缺失/未设置、空参数、新增 `--uninstall`；发行包带 `NOTICE` 与 `THIRD-PARTY-LICENSES.md`。
- **日志与健壮性**：日志目录遵循 `XDG_CACHE_HOME`；多实例共用日志改为追加；磁盘将满时拒绝 rime 部署（原来 SIGBUS 崩溃）。
- **测试**：新增选词学习、真实 shell（sh/bash/zsh）等 e2e；外层 tmux 扩到 53 项；`test_e2e` 失败真的非零退出；FLAKY 汇总带首次失败尾部；可复现打包与 sidecar 兼容回归。
- **许可**：模糊音 schema 由「MIT 原创」纠正为 LGPL-3.0 派生；`docs/licensing/INVENTORY.md` 分区清单。
- **发布**：`v1.3.0` 未发布即作废，重定为 `v1.3.1` 并手动发布。

## hash

| 对象 | hash |
|---|---|
| 当前 HEAD | `77e09fc` |
| 已发布的 tag `v1.3.1` | commit `425e044` |
| Release x86_64 资产 | sha256 `21e88818f4be76307f653cef26280ad0c86bb7e5beab5795585e75cb238f5cb2` |
| Release aarch64 资产 | sha256 `85dfefc191bb7a9ee0f032cf4f825e31325207f8fa306cb35514d744c7e35cbd` |
| 含 NOTICE 的本地演练包 | sha256 `d61a5fc96b4a49d729b11eafc3aa60cdbaca9667ac070432993290b9bb80a390`（两次打包一致） |

## 待办

- Actions 账号邮箱验证恢复后，补一次原生构建的重发布。
- 合并 PR #23（develop → master），站点随之更新。
- 真机 aarch64、不同真实终端、麒麟/UOS 正式适配。


## Timeline

- time: 2026-12-21T12:39:03
  kind: decision
  summary: "Created this page: 本周 term-ime 交付总结（2026-12-21）"
  source: "2026-12-21 巡检"
  affects: [delivery-summary-2026-12-21]

- time: 2026-12-21T12:41:04
  kind: decision
  summary: "12-19 至 12-21 的 term-ime 交付：v1.3.1 发布，三闸门 232/232，16 套 e2e，约 35 个 post-tag 提交"
  source: "2026-12-21 巡检"
  affects: [delivery-summary-2026-12-21]
