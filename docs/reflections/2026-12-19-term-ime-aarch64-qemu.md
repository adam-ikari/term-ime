# 2026-12-19 term-ime aarch64 交叉构建与 qemu

来源：term-ime `cae602e`、`3f272e1`、`3a3a81c`；brain `aarch64-cross-build-qemu`

## 交付与依据

clang 交叉编译 aarch64（sysroot `/usr/aarch64-linux-gnu`）+ qemu-aarch64-static：全量 ctest 178/178，14 套 e2e 在超时倍率下 14/14；新增 `tools/run-e2e-cross.sh`，`run-e2e.sh` 支持套件子集。

## 苏格拉底

真正的问题是「架构相关缺陷没有本机验证手段」。这次对上了：不只编译，还跑了 ctest 与 e2e。该问没问的是：qemu 对时序类测试意味着什么？我用 `TERM_IME_E2E_TIMEOUT_SCALE` 绕开，但没回答「模拟下的通过能代表多少」。

## 第一性原理

观察到的：clang 14、aarch64 sysroot、qemu-aarch64-static 都在本机；ldd 的 sysroot 脚本问题可用 `-Wl,--sysroot=/` 绕开。继承的：「本机只有 binutils、aarch64 验证不可行」是旧结论，直接从措辞里信了。最便宜的证伪是先编一个 hello world，代价一分钟。

## 奥卡姆

最简机制：交叉工具链 + 用户态模拟就够，不需要 ARM 机器。能删掉的：仓库里的 toolchain 文件（brain 记录足够，且路径是本机特定）。多余机制：无。

## 下次改什么

遇到「需要另一台机器/环境」的结论，先用一分钟做最小证伪（编译一个 hello world），再决定是否记录为阻塞。
