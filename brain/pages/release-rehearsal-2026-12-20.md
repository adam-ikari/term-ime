---
id: release-rehearsal-2026-12-20
title: "本地 Release 演练（v1.3.1，2026-12-20）"
category: reference
status: active
tags: [release, rehearsal, hash]
created: "2026-12-20T20:51:35"
updated: "2026-12-21T00:42:03"
---

<!-- compiled_truth -->
## 结论

v1.3.1（`425e044`）在本机（Ubuntu 22.04、GCC 11.4.0，与 CI runner 同基座）按 `release.yml` 参数做了一次完全静态的 Release 构建、全量 ctest、打包与安装器冒烟，全部通过。**这是本地演练产物，不是 GitHub Release 实际发布的文件**；正式产物的 hash 以 `release.yml` 的 sidecar 为准。

## 产物 hash

| 产物 | sha256 | 大小 |
|---|---|---|
| `build/term-ime`（静态、strip） | `55e5524c116a89ca3268a346f5f11f420339e502fa0a8f85595b80f1f55f9df4` | — |
| `term-ime-linux-x86_64.tar.xz` | `489aadf74e3e40326a24f83785b33a59e47de42f8e810209959391f8dd407d11` | 4779396 B |

## 做法

- 干净树：`git archive v1.3.1` + 8 个 submodule 按 pin 挂入。
- `cmake -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DCMAKE_EXE_LINKER_FLAGS="-static -static-libgcc -static-libstdc++"`，`cmake --build build -j12`。
- `file` = statically linked；`ldd` = not a dynamic executable。
- `ctest`：229/229（84.3s）。
- 打包按 `release.yml`：`bin/ti` + `term-ime` 别名、rime-data、translations、LICENSE、LICENSES、README，`tar -cJf`。
- 安装器冒烟：`install.sh --version v1.3.1 --prefix <tmp>`（`TERM_IME_DOWNLOAD_BASE=file://…`），checksum 校验通过，装出的 `ti` 与 `term-ime` 别名 `--help` 均返回 0，二进制静态。

## 注意

- 同一份源码在不同构建目录下的二进制 hash 不同（本次 `55e5524c`，工作树增量构建是 `54ddb388`），所以本地 hash 不能当发布坐标。
- 二进制 hash 在同一构建路径下可复现：2026-12-21 从 tag 重建，得到同一个 `55e5524c…`。
- tarball hash 曾不可复现：tar 记录拷贝/构建后的 mtime，同环境重建得到 `ba184622…` 而不是 `489aadf7…`。**2026-12-21 已修（0617742）**：release.yml 与 ci.yml 的打包加 `--sort=name --mtime=@<commit time> --owner=0 --group=0 --numeric-owner`，同一内容重建两次都是 `64c6909a…`（未加参数时是 `da54e761…` / `0020d649…`）。
- 用演练 tarball 做 install→uninstall 往返：checksum 校验通过，装出的 `ti` 仍是 `55e5524c…`，`ti --help` 正常；卸载后 bin/share 清空、rc 行删除、用户数据保留。



## 安装到临时前缀 + 配置加载复核（同日，HEAD c0baf9f）

- `cmake --install build --prefix /tmp/opencode/ti-prefix`：装出 `bin/ti` 与 `bin/term-ime` 别名，以及 rime-data、translations、LICENSES。
- 安装树自足性（`tools/verify-install-tree.py build`）：14/14，翻译与 rime 数据都从前缀解析、不回落到 build 树，拼音出候选，quit chord 退出 0。
- 显式配置路径：`ti /tmp/opencode/ti-custom.json`，内容 `{"max_candidates": 3, "ui_language": "en", "candidate_bar_position": "top"}`。日志出现 `Loaded config from: /tmp/opencode/ti-custom.json`；候选只剩 3 个；UI 为英文。
- 安装出的 `ti` sha256：`663f09bb47833aba10126d8078e88885aab79c6599f6bf065213ee9cace83aec`（与工作树 `build/term-ime` 相同）。
- 目标里提到「hwkbd 配置加载」：hwkbd 是另一个项目（`~/project/hwkbd_ime`），term-ime 仓库里没有任何 hwkbd 相关内容，这里按「安装后配置加载」验证。


## Timeline

- time: 2026-12-20T20:51:35
  kind: decision
  summary: "Created this page: 本地 Release 演练（v1.3.1，2026-12-20）"
  source: "2026-12-20 本地演练"
  affects: [release-rehearsal-2026-12-20]

- time: 2026-12-20T20:51:35
  kind: decision
  summary: "v1.3.1 本地静态 Release 构建、ctest、打包与安装冒烟全部通过，记录产物 hash"
  source: "2026-12-20 本地演练"
  affects: [release-rehearsal-2026-12-20]

- time: 2026-12-20T21:55:27
  kind: decision
  summary: "补安装到临时前缀与显式配置路径加载的复核（14/14、max_candidates/ui_language 生效、ti sha256）"
  source: "2026-12-20 本地复核"
  affects: [release-rehearsal-2026-12-20]

- time: 2026-12-20T22:26:56
  kind: evidence
  summary: "install.sh 新增 --uninstall（76cef17）并本地验证：伪 release 装到临时前缀后卸载，bin（ti 与 term-ime 别名）与 share/term-ime 清空、.bashrc 里对应的 PATH 块删除、~/.config/term-ime 与 ~/.local/share/term-ime 保留、二次卸载 rc=0、卸载后重装正常。演练产物 hash 见正文（二进制 55e5524c…、tarball 489aadf7…）。"
  source: "2026-12-20 本地复核"
  affects: [release-rehearsal-2026-12-20]

- time: 2026-12-21T00:12:14
  kind: decision
  summary: "12-21 复核：二进制 hash 可复现（55e5524c），tarball hash 不可复现（mtime）；install→uninstall 往返干净"
  source: "2026-12-21 复核"
  affects: [release-rehearsal-2026-12-20]

- time: 2026-12-21T00:42:03
  kind: decision
  summary: "tarball 改为可复现打包（固定 mtime/owner/排序），两次打包 hash 一致 64c6909a"
  source: "2026-12-21 复核"
  affects: [release-rehearsal-2026-12-20]
