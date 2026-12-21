---
slug: stack
title: Tech stack
role: tech-stack choices
updated: "2026-12-21T07:36:02"
---

# Tech stack

## Technology choices

| domain | candidates | decision | rationale |
|---|---|---|---|
| language | C++17 / Rust / Go | **C++17** | 依赖的 librime 与 ftxui 都是 C++；单二进制静态链接在这个生态最成熟。`cpp-standard-floor` 记着不能降到 C++11（librime 要 `<filesystem>`）。 |
| build | CMake / Make / Meson | **CMake（最低 3.14）** | librime、ftxui、spdlog 等都自带 CMake 工程，直接 `add_subdirectory` 复用，不另维护一套构建。 |
| UI | 自绘 ANSI / ftxui / ncurses | **自绘 ANSI 渲染 + ftxui 的 dom/screen 做组件与面板** | 终端布局要精确到格，Renderer 自己写 ANSI；ftxui 只负责 JSX-like 组件层与设置面板的屏幕缓冲。 |
| event loop | libuv / 自写 poll / asio | **libuv** | pty、signal、timer 一套够用；句柄所有权有明确约定（[[event-loop-libuv-handle-ownership]]）。 |
| IME engine | librime / libpinyin / 自写 | **librime（fork `librime-stl`）** | 成熟的全拼、模糊音与词库生态；fork 的改动只为去掉 Boost 并把词库收进 `dict/`（[[dictionary-repo-split]]）。 |
| config | nlohmann/json / YAML | **JSON（nlohmann）** | 配置文件单文件、可手改；rime 自己的 schema 仍是 YAML。 |
| logging | spdlog / 自写 | **spdlog** | 文件 sink + 分级；本项目构建关掉 librime 的 `LOG`，应用日志是唯一证据源。 |
| state machine | boost.sml / 手写 switch | **boost.sml（header-only）** | 输入状态机的转换表可读，不需要 Boost 其余部分。 |
| UTF-8 | utf8proc / 自写 | **utf8proc** | 宽度与解码边界；字符串体扫描仍在项目内（`StringBody`）。 |
| tests | gtest / Catch2 / 自写 | **gtest + 手写检查程序 + Python e2e + 确定性 fuzzer** | 单元、真实二进制 PTY、字节流不变量分层；判据见 [[e2e-harness-contract]]。 |
| CI | GitHub Actions / 其他 | **GitHub Actions** | 双 arch 矩阵（x86_64 + aarch64）。 |

## Decision mindmap

```mermaid
graph LR
  LANG[C++17] --> BUILD[CMake]
  BUILD --> UI[ftxui dom/screen]
  BUILD --> UV[libuv]
  BUILD --> RIME[librime fork]
  RIME --> SML[boost.sml]
  RIME --> UTF8[utf8proc]
  BUILD --> JSON[nlohmann json]
  BUILD --> SPD[spdlog]
  BUILD --> GT[googletest]
```

## Open items

- 没有 GUI/输入框架：终端模拟、候选栏、设置面板全在项目内。
- librime 的插件不加载（term-ime 不需要），见 [[librime-standalone-portability]]。
- 词库与引擎配套发布，坐标在 submodule tag 里（[[dict-artifact-publication]]）。
