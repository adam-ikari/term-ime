---
id: sanitizer-build
title: "Sanitizer 构建：ASan+UBSan job 的配置与两个链接坑"
category: decision
status: active
tags: [ci, testing, asan, ubsan, cmake]
created: "2026-12-11T14:23:24"
updated: "2026-12-19T06:25:07"
---

<!-- compiled_truth -->
## 结论

CI 的 `sanitizers` job 用 Debug + `ENABLE_ASAN` + `ENABLE_UBSAN` 构建，跑同一个 `ctest`。环境变量：

```
ASAN_OPTIONS=detect_leaks=1:abort_on_error=1
UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
```

## 三个非显然的配置

- **UBSan 必须 `-fno-sanitize=vptr`**：vendored leveldb 没有该检查所需的 RTTI，librime 的 `level_db.cc.o` 会引用 `typeinfo for leveldb::DB`，测试二进制链接失败。`CMakeLists.txt` 的 UBSAN 分支已带上。
- **开了 sanitizer 就不能 `-static`**：链接器报 `cannot specify -static with -fsanitize=address`。`CMakeLists.txt` 在 `ENABLE_ASAN`/`ENABLE_UBSAN` 时只保留 `--gc-sections`；发布构建仍是全静态单文件。
- **Debug 而非 Release**：Release 的自定义 `-Os … -flto` 与 sanitizer 叠加只会让链接更慢、栈信息更差。Debug 下本地 ctest 约 2–5 分钟（12 核）。

## 证据

- 2026-12-11：本地 Debug + ASan + UBSan（含泄漏检测）142/142 通过，无泄漏报告；同一套测试在 Release 下也 142/142。`vptr` 关闭前链接失败的确切符号是 `undefined reference to typeinfo for leveldb::DB`。
- 2026-12-16：同一 `build-asan` 重建后 158/158 通过（含新增的 InputProcessor / fuzz 回归用例），无泄漏、无 UB 报告；`ImeEngineContract.*` 单条约 2 分钟是 ASan 下的正常开销。


## Timeline

- time: 2026-12-11T14:23:24
  kind: decision
  summary: "Created this page: Sanitizer 构建：ASan+UBSan job 的配置与两个链接坑"
  source: "2026-12-11 未完成功能轮"
  affects: [sanitizer-build]

- time: 2026-12-11T14:23:40
  kind: decision
  summary: Rewrote compiled_truth to the new best understanding
  source: "2026-12-11 未完成功能轮"
  affects: [sanitizer-build]

- time: 2026-12-11T14:23:58
  kind: decision
  summary: "修正 Release 说明里的乱码"
  source: "2026-12-11 未完成功能轮（修正一个乱码字符）"
  affects: [sanitizer-build]

- time: 2026-12-16T18:00:06
  kind: decision
  summary: "ASan+UBSan 复跑 158/158 通过（2026-12-16），无泄漏/UB 报告"
  source: "2026-12-16 build-asan 全量 ctest"
  affects: [sanitizer-build]

- time: 2026-12-18T15:54:22
  kind: evidence
  summary: "2026-12-18 巡检：build-asan 按当前 HEAD 重建后 ctest 169/169 通过（530.83 s），无泄漏、无 UB 报告；Release 同日也是 169/169（89.37 s）。"
  source: "本次巡检实录（build-asan + ctest）"
  affects: [sanitizer-build]

- time: 2026-12-18T17:51:07
  kind: evidence
  summary: "2026-12-18 巡检：e2e 也放到 ASan+UBSan 二进制下跑（tools/run-e2e-asan.sh，原子换入、退出还原）。30 分钟上限内 12/14 套件通过、无 sanitizer 报告；test_punctuation / test_paste_delivery 卡在启动就绪门（ASan 启动更慢，不是内存错误），test_fuzzy_pinyin 被上限截断。ASan 下 fuzz_drive 的存活探针会误报 no repaint（首键落在慢启动窗口），不能当缺陷。结论：sanitizer 闸门仍是 build-asan 的 ctest；e2e+ASan 只作人工巡检。"
  source: "本次巡检实录（/tmp/e2e-asan.log）"
  affects: [sanitizer-build]

- time: 2026-12-18T23:15:45
  kind: evidence
  summary: "2026-12-18 晚间：字符串/C1 过滤修复后重建 build-asan 并跑全量 ctest，178/178 通过（166.71 s，-j4），无 ASan/UBSan/泄漏报告。"
  source: "本次巡检：build-asan ctest"
  affects: [sanitizer-build]

- time: 2026-12-19T06:25:07
  kind: evidence
  summary: "2026-12-19：StringBody 重构后重建 build-asan，全量 ctest 182/182 通过（195.14 s，-j4），无 ASan/UBSan/泄漏报告。"
  source: "本次巡检：build-asan ctest"
  affects: [sanitizer-build]
