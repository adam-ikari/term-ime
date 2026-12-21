# copyleft 词库与数据的隔离清单

这里的「隔离」是**清单与打包指引**，不是把文件搬出运行时目录：term-ime 没有词库和 schema 就跑不起来，直接把文件移走等于把产品弄坏。本目录记录哪些文件带 copyleft、它们实际在哪、以及要把它们换成宽松许可资产需要做什么。

## 带 copyleft 的资产

| 文件 | 许可证 | 物理位置 | 是否随包 |
|---|---|---|---|
| `luna_pinyin.dict.yaml` | LGPL-3.0 | `deps/librime/dict/`（submodule） | 是 |
| `essay.txt` | LGPL-3.0 | `deps/librime/dict/` | 是 |
| `pinyin.yaml` | LGPL-3.0 | `data/rime-data/` | 是 |
| `luna_pinyin.schema.yaml` | LGPL-3.0 | `data/rime-data/` | 是 |
| `luna_pinyin_simp.schema.yaml` | LGPL-3.0 | `data/rime-data/` | 是 |
| `luna_pinyin_simp_fuzzy.schema.yaml` | LGPL-3.0 | `data/rime-data/` | 是 |
| `opencc/emoji.json`、`emoji_word.txt`、`emoji_category.txt` | LGPL-3.0 | `deps/librime/dict/opencc/` | 是（默认关） |

构建时这些文件合并到 `build/share/rime-data/`，再由安装路径分发。LGPL-3.0 允许商业分发，条件是随附许可全文与对应源码、不得改挂许可——`LICENSES/LGPL-3.0.txt` 与 `GPL-3.0.txt` 已随包，数据文件本身即源码。

## 替换建议

| 资产 | 替换方案 | 代价 |
|---|---|---|
| `opencc/emoji*` | 直接从包里去掉（默认未接线，删了没有功能损失） | 低：改 submodule 词库或打包时排除 |
| `pinyin.yaml` | 本项目自写：模糊音规则已搬进 `luna_pinyin_simp_fuzzy` 的 algebra，剩下 `abbreviation` / `spelling_correction` / `key_correction` 三组可自写 | 低：三段配置，e2e 覆盖简拼与容错 |
| `luna_pinyin*.schema.yaml` | 自写 schema（rime schema 是配置，不是代码） | 中：要复刻引擎/词典/过滤器接线 |
| `essay.txt` | 自建词频表（公开语料统计或原创词频） | 中高：影响候选排序 |
| `luna_pinyin.dict.yaml` | 自建（词, 拼音）词库，或换用宽松许可的拼音词表 | 高：这是主词库 |

## 判定

- **当前整包**：可商业分发（LGPL-3.0 数据带 copyleft 义务），但对外不能说「整包 MIT」。
- **纯宽松许可发行**：需要至少替换 luna 词库、essay、pinyin.yaml 与三个 schema；emoji 表可以直接去掉。
- 逐文件授权见 [INVENTORY.md](../INVENTORY.md) 与随包的 `rime-data/LICENSE`、`rime-data/LICENSE-schemas.txt`。
