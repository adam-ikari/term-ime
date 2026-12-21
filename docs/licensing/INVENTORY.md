# 商业分发许可清单

本文件按 **核心引擎 / TUI 组件 / 词库与数据** 三类列出随发行产物分发的每一份第三方资产、它的许可证，以及能否用于商业分发。逐文件授权原文见随包的 `LICENSES/`、`share/term-ime/rime-data/LICENSE`（词库）与 `share/term-ime/rime-data/LICENSE-schemas.txt`（方案文件）。

**判定口径**

- **可商用**：MIT / BSD-2-Clause / BSD-3-Clause / Apache-2.0 / BSL-1.0 —— 保留版权与许可声明即可；Apache-2.0 另需保留其 NOTICE（如有）。
- **可商用，带 copyleft 义务**：LGPL-3.0 —— 可以商用，但必须随附许可全文与对应源码、不得改挂其他许可。数据文件本身即源码，随包已提供。
- **不建议随商业发行**：功能上可选、又带 copyleft 的数据。见 [copyleft-data/README.md](copyleft-data/README.md)。

## 一、核心引擎（链接进 `ti` 或运行时必需）

| 组件 | 许可证 | 商业分发 | 说明 |
|---|---|---|---|
| librime（fork `librime-stl`） | BSD-3-Clause | ✅ 可商用 | 保留声明；`LICENSES/librime-BSD-3-Clause.txt` |
| leveldb | BSD-3-Clause | ✅ 可商用 | `LICENSES/leveldb-BSD-3-Clause.txt` |
| yaml-cpp | MIT | ✅ 可商用 | `LICENSES/yaml-cpp-MIT.txt` |
| marisa-trie | BSD-2-Clause | ✅ 可商用 | `LICENSES/marisa-BSD-2-Clause.txt` |
| OpenCC | Apache-2.0 | ✅ 可商用 | 保留声明；`LICENSES/opencc-Apache-2.0.txt` |
| darts-clone | BSD-2-Clause | ✅ 可商用 | `LICENSES/darts-clone-BSD-2-Clause.txt` |
| utf8proc | MIT | ✅ 可商用 | `LICENSES/utf8proc-MIT.txt` |
| Boost.SML | BSL-1.0 | ✅ 可商用 | `LICENSES/boost-sml-BSL-1.0.txt` |
| libuv | MIT | ✅ 可商用 | `LICENSES/libuv-MIT.txt`、`libuv-extra.txt` |

## 二、TUI 组件

| 组件 | 许可证 | 商业分发 | 说明 |
|---|---|---|---|
| FTXUI | MIT | ✅ 可商用 | `LICENSES/ftxui-MIT.txt` |
| spdlog | MIT | ✅ 可商用 | `LICENSES/spdlog-MIT.txt` |
| nlohmann/json | MIT | ✅ 可商用 | `LICENSES/nlohmann-json-MIT.txt` |
| googletest | BSD-3-Clause | ➖ 不随发行 | 仅测试期使用，不进 tarball |

本项目自身代码（`src/`）为 MIT，见根目录 `LICENSE`。

## 三、词库与拼音数据（随 `share/term-ime/rime-data/` 分发）

| 文件 | 许可证 | 商业分发 | 说明 |
|---|---|---|---|
| `thuocl.dict.yaml` | MIT | ✅ 可商用 | THUOCL 词表 + 本项目生成的注音；`LICENSES/thuocl-MIT.txt` |
| `opencc/t2s.json`、`t2hk.json`、`t2tw.json`、`*.ocd2` | Apache-2.0 | ✅ 可商用 | OpenCC 派生 |
| `default.yaml` | BSD-3-Clause | ✅ 可商用 | librime 最小配置派生 |
| `luna_pinyin.dict.yaml` | LGPL-3.0 | ⚠️ 可商用，带 copyleft | 派生自 rime-luna-pinyin，不得改挂 |
| `essay.txt` | LGPL-3.0 | ⚠️ 可商用，带 copyleft | 派生自 rime-essay |
| `pinyin.yaml` | LGPL-3.0 | ⚠️ 可商用，带 copyleft | rime-luna-pinyin 逐字副本 |
| `luna_pinyin.schema.yaml` | LGPL-3.0 | ⚠️ 可商用，带 copyleft | rime-luna-pinyin 派生 |
| `luna_pinyin_simp.schema.yaml` | LGPL-3.0 | ⚠️ 可商用，带 copyleft | rime-luna-pinyin 派生 |
| `luna_pinyin_simp_fuzzy.schema.yaml` | LGPL-3.0 | ⚠️ 可商用，带 copyleft | `luna_pinyin_simp` 派生 |
| `opencc/emoji*.json`、`emoji_*.txt` | LGPL-3.0 | ❌ 不建议随商业发行 | 功能上未接线（默认关），可整份移出；见 [copyleft-data/README.md](copyleft-data/README.md) |

## 结论

- 引擎与 TUI 组件全部是可商用的宽松许可，唯一义务是随包保留声明（已由 `LICENSES/` 满足）。
- 词库里 `thuocl`、OpenCC 表可商用；luna 词库、essay、pinyin.yaml 与三个 schema 是 LGPL-3.0 派生，商业分发**可以**，但必须随附 LGPL-3.0 全文与源码（数据即源码，随包提供），且不得声称整包是 MIT。
- emoji 扩展词典带 copyleft 且默认不接线，商业发行时应移出。
- 若要把整包做成纯宽松许可的产品，需要替换 luna/essay/schema，替换建议见 [copyleft-data/README.md](copyleft-data/README.md)。
