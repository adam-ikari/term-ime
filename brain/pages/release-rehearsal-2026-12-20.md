---
id: release-rehearsal-2026-12-20
title: "本地 Release 演练（v1.3.1，2026-12-20）"
category: reference
status: active
tags: [release, rehearsal, hash]
created: "2026-12-20T20:51:35"
updated: "2026-12-20T20:51:35"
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
- tar 的 mtime 来自 `git archive`（提交时间），xz 版本也会影响压缩字节，因此 tarball hash 只在本机同一工具链下可复现。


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
