---
sidebar_position: 1
---

# 快速开始

## 用户安装（推荐，无需 sudo）

```bash
# 一键安装到 ~/.local/bin，完全静态，零依赖
curl -fsSL https://adam-ikari.github.io/term-ime/install.sh | bash
```

## 系统安装（需要 sudo）

```bash
# 安装到 /usr/local/bin，所有用户可用
curl -fsSL https://adam-ikari.github.io/term-ime/install.sh | bash -s -- --prefix /usr/local
```

## 安装选项

`install.sh` 支持：

| 选项 | 作用 |
|---|---|
| `--prefix <dir>` | 安装前缀，默认 `~/.local`：命令写入 `<dir>/bin`，数据写入 `<dir>/share/term-ime` |
| `--version <tag>` | 指定 release tag（如 `v1.3.1`），默认取 GitHub 的 latest |
| `--uninstall` | 卸载：删掉 `ti`、`term-ime`、共享数据与它写进 shell rc 的 PATH 行；配置（`~/.config/term-ime`）与词库学习数据（`~/.local/share/term-ime`）保留 |
| `-h`, `--help` | 显示帮助 |

管道调用时参数放在 `-s --` 之后，例如卸载：

```bash
curl -fsSL https://adam-ikari.github.io/term-ime/install.sh | bash -s -- --uninstall
```

## 从源码构建

```bash
git clone --recursive https://github.com/adam-ikari/term-ime.git
cd term-ime
make build
./build/term-ime
```

> 命令名：安装脚本会把程序装成短命令 `ti`（terminal input），并保留 `term-ime` 软链接别名。从源码构建时直接运行 `./build/term-ime`，或把它放到 PATH 后用 `ti` 调用。

:::tip 字体推荐
终端用等宽字体（[Maple Mono](https://github.com/subframe7536/maple-font)、Sarasa Mono、JetBrains Mono 都行），中文和候选词对齐最好。
:::

## 日常使用

:::caution
需在真实 TTY 或支持 alternate screen 的终端中运行。
:::

```bash
ti
```

1. `Ctrl+A` 再按 `Space`：切中英文，状态栏左侧显示 `[拼]` / `[EN]`
2. 输拼音（如 `nihao`）：候选出现在状态栏，按 `1`–`9` 或空格上屏，`Esc` 取消整段输入
3. `,` / `.`（或方向键、`PgUp` / `PgDn`）翻页，`Backspace` 删一个字母，`'` 分隔音节（`ni'hao`）
4. `Ctrl+A` `S` 打开设置面板，`Ctrl+A` `Ctrl+C` 退出，或直接敲 `exit` 退出 shell

从终端粘贴大段文本会被整段交给 shell，不会再出现粘到一半丢字或前后接不上的情况。

状态栏默认占终端最后一行（`candidate_bar_position: top` 时是第一行），显示模式、拼音串和候选词；窄终端只显示放得下的候选，不会露半截词。

程序出问题先看 `~/.cache/term-ime/term-ime.log`，把配置里的 `log_level` 调成 `debug` 记录更细，详见[配置](/docs/config)。

完整按键见[快捷键](/docs/shortcuts)，口音相关的打法见[模糊音](/docs/fuzzy)。

## 配置（可选）

配置文件在 `~/.config/term-ime/config.json`，在这里开关语言、切界面语言。

```json
{
  "languages": [
    {"id": "zh-Hans", "name": "简体中文", "schema": "luna_pinyin_simp", "enabled": true}
  ],
  "active_language": "zh-Hans",
  "ui_language": "zh-CN",
  "max_candidates": 9,
  "fuzzy_groups": ["zh_z", "n_l", "r", "hu_f", "nose"],
  "log_level": "info"
}
```

字段含义见[配置](/docs/config)。