---
id: aarch64-cross-build-qemu
title: "aarch64 交叉构建与 qemu 测试：本机可跑全量 ctest"
category: reference
status: active
tags: [aarch64, cross-compile, qemu, testing]
created: "2026-12-19T02:49:53"
updated: "2026-12-20T13:24:04"
---

<!-- compiled_truth -->
## 结论

不借助 ARM 机器也能在本机跑 aarch64 的全量 ctest：用 clang 交叉编译到 `aarch64-linux-gnu`（sysroot `/usr/aarch64-linux-gnu`，含 libc/libstdc++ 头与 crt），再用 `qemu-aarch64-static` 执行。2026-12-19 实测 `ctest` **178/178 通过**（277.75 s，-j8），与 x86 的 178/178 同一套用例。

## 工具链要点

- 编译：`clang++ --target=aarch64-linux-gnu --sysroot=/usr/aarch64-linux-gnu`
- 链接：`-fuse-ld=lld` 且 **`-Wl,--sysroot=/`**。lld 会把 `libc.so` 链接脚本里的绝对路径再拼一次 sysroot，不覆盖就报 `cannot find /usr/aarch64-linux-gnu/lib/libc.so.6 inside /usr/aarch64-linux-gnu`；同时用 `-L/usr/aarch64-linux-gnu/lib -L/usr/lib/gcc-cross/aarch64-linux-gnu/11`。
- `CMAKE_FIND_ROOT_PATH` 必须包含 `<build>/_deps_stage`：vendored 依赖在配置期就装到那里，`MODE_LIBRARY/INCLUDE ONLY` 会把它们排除，报 `Could not find yaml-cpp library`。
- `CMAKE_CROSSCOMPILING_EMULATOR=qemu-aarch64-static;-L;/usr/aarch64-linux-gnu`：ctest 会自动用 qemu 跑测试（非静态的测试二进制需要 `-L`）。
- **`-DSTRIP_RELEASE=OFF`**：`term-ime` 是 `-static` 的 aarch64 ELF，POST_BUILD 的 `llvm-strip` 报 `Link field value 25 in section .rela.plt is not a symbol table`。关掉 strip 即可，产物仍是 static ELF。
- term-ime 本体是静态的，qemu 直接跑；PTY 里它能 fork 并 exec 宿主的 `/bin/sh`（qemu-user 的 execve），实测能起 shell、出候选、quit chord 退出。

## e2e 的边界

- 2026-12-19 全套 14 个套件在 qemu 下跑过：**13 套全过**，只有 `test_e2e.py` 3/5 —— 它的 20 s 就绪门在模拟速度下超时（首帧只到「初始化中...」），而按键到达后输入本身正常。这是速度问题，不是产品缺陷。
- `tests/test_e2e.py` 的轮询超时现在乘 `TERM_IME_E2E_TIMEOUT_SCALE`（默认 1，原生时序不变）：`=4` 下 test_e2e 5/5。
- 带 `TERM_IME_E2E_TIMEOUT_SCALE=4` 再跑全套曾是 **12/14**：`test_settings_panel_e2e` 与 `test_settings_e2e` 的 30 s 就绪门不读倍率而超时。现在两套的 poll_until 也读倍率（85dd5b7），在 qemu 下实测 9/9 + 9/9，全套 14/14。
- 通过的包括设置面板 e2e、设置、输入语言、简体候选、候选翻页、提示器、宽字符、显示配置（37/37）、配置消毒、模糊音（43/43）、标点与 1 MiB 粘贴投递。
- 仍不作闸门：qemu 下的时序不代表真机，ctest 是当前可复现的 aarch64 闸门。但交叉 e2e 现在是可复现的巡检手段：
  `TERM_IME_E2E_TIMEOUT_SCALE=4 tools/run-e2e-cross.sh <aarch64 term-ime> qemu-aarch64-static -L /usr/aarch64-linux-gnu`。
- 运行器：`tools/run-e2e-cross.sh <binary> <emulator> [args...] [-- suite...]` 把外部架构二进制原子换入 `build/term-ime`，退出还原；`tools/run-e2e.sh` 也接受套件名子集。

## 证据

- 2026-12-19：交叉构建成功，`file` 显示 `ELF 64-bit LSB executable, ARM aarch64, statically linked`；`ctest -j8` 178/178（`/tmp/opencode/aarch64-ctest.log`）。
- 同日 PTY 冒烟：aarch64 二进制起 shell、输入 nihao 出「你好」、Ctrl+A Ctrl+C 退出。
- 旧记录「本机只有 binutils、aarch64 验证不可行」作废：本机另有 clang 14、aarch64 sysroot 与 qemu-aarch64-static。


## Timeline

- time: 2026-12-19T02:49:53
  kind: decision
  summary: "Created this page: aarch64 交叉构建与 qemu 测试：本机可跑全量 ctest"
  source: "2026-12-19 巡检"
  affects: [aarch64-cross-build-qemu]

- time: 2026-12-19T02:50:41
  kind: decision
  summary: Rewrote compiled_truth to the new best understanding
  source: brain update-truth
  affects: [aarch64-cross-build-qemu]

- time: 2026-12-19T03:26:58
  kind: decision
  summary: Rewrote compiled_truth to the new best understanding
  source: brain update-truth
  affects: [aarch64-cross-build-qemu]

- time: 2026-12-19T03:34:17
  kind: decision
  summary: Rewrote compiled_truth to the new best understanding
  source: brain update-truth
  affects: [aarch64-cross-build-qemu]

- time: 2026-12-19T06:25:07
  kind: evidence
  summary: "2026-12-19：StringBody 重构后 aarch64（qemu）全量 ctest 182/182 通过（258.57 s，-j4）。"
  source: "本次巡检：aarch64 ctest"
  affects: [aarch64-cross-build-qemu]

- time: 2026-12-19T17:09:45
  kind: decision
  summary: Rewrote compiled_truth to the new best understanding
  source: brain update-truth
  affects: [aarch64-cross-build-qemu]

- time: 2026-12-19T17:27:06
  kind: decision
  summary: Rewrote compiled_truth to the new best understanding
  source: brain update-truth
  affects: [aarch64-cross-build-qemu]

- time: 2026-12-20T13:24:04
  kind: evidence
  summary: "2026-12-20：从零按本页配方交叉构建（clang + sysroot + lld、STRIP_RELEASE=OFF），file 显示 aarch64 静态 ELF；qemu-aarch64-static 下 ctest -j8 229/229 通过（109.9s），覆盖新增的 settings-render、cli-help 与 CacheDir 用例。构建目录已删。"
  source: "2026-12-20 巡检"
  affects: [aarch64-cross-build-qemu]
