# 第三方许可清单

term-ime 的发行产物包含下列第三方组件与数据。每一项的许可全文在 `LICENSES/` 里（由 `tools/collect-licenses.sh` 从依赖树生成，不手抄）。本清单与目录内容由 CTest `licenses-manifest` 互相校验：`LICENSES/` 里多一个文件而这里没写，测试就红。

## 链接进二进制的库

| 组件 | 许可证 | 全文 |
|---|---|---|
| librime（fork `librime-stl`） | BSD-3-Clause | `LICENSES/librime-BSD-3-Clause.txt` |
| leveldb | BSD-3-Clause | `LICENSES/leveldb-BSD-3-Clause.txt` |
| yaml-cpp | MIT | `LICENSES/yaml-cpp-MIT.txt` |
| marisa-trie | BSD-2-Clause | `LICENSES/marisa-BSD-2-Clause.txt` |
| OpenCC | Apache-2.0 | `LICENSES/opencc-Apache-2.0.txt` |
| darts-clone | BSD-2-Clause | `LICENSES/darts-clone-BSD-2-Clause.txt` |
| utf8proc | MIT | `LICENSES/utf8proc-MIT.txt` |
| Boost.SML | BSL-1.0 | `LICENSES/boost-sml-BSL-1.0.txt` |
| libuv | MIT | `LICENSES/libuv-MIT.txt` |
| libuv（附加声明） | MIT | `LICENSES/libuv-extra.txt` |
| FTXUI | MIT | `LICENSES/ftxui-MIT.txt` |
| spdlog | MIT | `LICENSES/spdlog-MIT.txt` |
| nlohmann/json | MIT | `LICENSES/nlohmann-json-MIT.txt` |
| rapidjson（经 librime 链接） | MIT | `LICENSES/rapidjson-MIT.txt` |
| utf8-cpp（header-only，经 librime） | BSL-1.0 | `LICENSES/utf8-cpp-BSL-1.0.txt` |
| X11 keysymdef（header-only） | MIT | `LICENSES/X11-keysymdef.txt` |

## 随包数据

| 数据 | 许可证 | 全文 |
|---|---|---|
| `luna_pinyin.dict.yaml`、`essay.txt`、`pinyin.yaml`、`luna_pinyin*.schema.yaml`、`opencc/emoji*` | LGPL-3.0 | `LICENSES/LGPL-3.0.txt`（引用基础文本 `LICENSES/GPL-3.0.txt`） |
| `thuocl.dict.yaml`（THUOCL 词表） | MIT | `LICENSES/thuocl-MIT.txt` |
| rime-data 目录的逐文件授权声明 | 混合 | `LICENSES/rime-dict-data.txt` |

## 说明

- 可商用判定与分区清单见 [`docs/licensing/INVENTORY.md`](docs/licensing/INVENTORY.md)，copyleft 数据的替换建议见 [`docs/licensing/copyleft-data/README.md`](docs/licensing/copyleft-data/README.md)。
- 项目自身代码为 MIT，见 `LICENSE`；整体声明见 `NOTICE`。
