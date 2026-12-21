# term-ime — 终端输入法

> **term-ime 是一个 Linux TTY 终端输入法（TTY IME / terminal input method）**：一个完全静态的单文件二进制，零图形依赖，直接读写终端字符流，把 librime 拼音带进 SSH、Docker、WSL 和信创机器（麒麟 / UOS）的纯终端。
>
> 名字读作 "term" + "IME"（输入法），**不是 "term-time"**。主命令是短命令 `ti`。

```bash
# 一键安装，免 sudo；网站：https://adam-ikari.github.io/term-ime/
curl -fsSL https://adam-ikari.github.io/term-ime/install.sh | bash
# 装好后运行（短命令 `ti`；`term-ime` 为兼容别名，二者等价）
ti
```

在 Linux TTY 环境中运行的虚拟终端，内置多语言输入法支持。

## 演示

SSH 进服务器，敲 `ti`，`Ctrl+A Space` 切中文，输 `nihao`：

```text
| [拼]  ni hao  1.你好  2.逆号  3.你  4.拟  5.尼  6.泥  7.呢  8.妮  9.腻        ^A Space 切换 |
```

空格或 `1` 上屏 `你好`；候选栏按终端宽度自适应，窄终端不露半截词。

→ 网站首页有 live 动画演示：https://adam-ikari.github.io/term-ime/；仓库内静态演示页（真实终端截图 + 5 分钟上手）：[`docs/demo/index.html`](docs/demo/index.html)

## 特性

- **PTY 虚拟终端**: 完整的终端模拟，支持 VT100 转义序列
- **多语言输入法**: 基于 librime，支持简体中文
- **可扩展架构**: 语言配置化，避免硬编码
- **异步事件驱动**: 基于 libuv 的高性能事件循环
- **UTF-8 支持**: 完整的 UTF-8 编解码，支持 CJK 宽字符
- **FTXUI 渲染**: 函数式终端 UI 组件

## 依赖

### 运行时依赖

**零运行时依赖** —— term-ime 生成完全静态链接的单文件二进制（`ldd` 显示 "not a dynamic executable"），不需要系统安装任何 `.so` 库。预编译版下载即用，源码构建也产出静态二进制。

### 构建依赖

仅构建工具链，无任何第三方系统库：

- `build-essential` / `cmake` / `pkg-config` - 构建工具

yaml-cpp / leveldb / marisa / opencc 都从 `deps/librime/deps/` 内置源码静态编译，**无需安装**它们的 `-dev` 包。Boost 已彻底剥离（librime 的 boost::algorithm/signals2/interprocess/crc/uuid 改用 `<rime/*.hpp>` 极简实现，regex 改用 `std::regex`；唯一保留的 `boost/sml.hpp` 来自内置 `deps/sml` 子模块，不依赖系统 Boost）。

### Git 子模块（均从源码编译为静态库）
- FTXUI - 终端 UI 组件
- spdlog - 日志库
- nlohmann_json - JSON 解析
- googletest - 单元测试框架
- librime-stl - 输入法引擎 fork（上游 librime 去 Boost/std::regex 化；其嵌套依赖 yaml-cpp/leveldb/marisa/opencc 亦从源码静态编译），并内置简体词库 `dict/`（明月拼音 + 词频表 + opencc 数据）
- libuv - 异步事件循环
- sml / utf8proc - 状态机 / UTF-8 处理

## 构建

```bash
# 安装构建依赖（仅需工具链，无第三方库）
sudo apt-get install -y build-essential cmake pkg-config

# 克隆仓库（包含子模块）
git clone --recursive https://github.com/adam-ikari/term-ime.git
cd term-ime

# 构建（产出完全静态链接的二进制）
mkdir -p build && cd build
cmake ..
make -j$(nproc)
```

或使用 Makefile:

```bash
make build
```

## 运行

```bash
ti
```

**注意**: 需要在真实 TTY 或支持 alternate screen 的终端中运行。

> 命令名：主命令是短命令 `ti`（terminal input）。从源码构建时产物是 `./build/term-ime`，安装脚本会把它装成 `ti` 并建一个 `term-ime` 软链接，两个名字都能用。

## 使用方法

### 快捷键

| 快捷键 | 功能 |
|--------|------|
| `Ctrl+A` `Space` | 切换中英文模式 |
| `Ctrl+A` `S` | 打开/关闭设置面板 |
| `Ctrl+A` `Ctrl+C` | 退出 term-ime |
| `Ctrl+A` `Ctrl+A` | 输入字面的 `Ctrl+A`（其余 `Ctrl+A` 组合原样交给 shell） |
| `1-9` | 选择候选词 |
| `Space` | 选择第一个候选词（候选状态时） |
| `Enter` | 提交当前候选（组合中）；无组合时照常发给 shell |
| `Esc` | 取消输入 |
| `,` `.` | 候选词上一组 / 下一组（屏幕外的候选按可见数量成组翻页） |
| `←` `↑` `PgUp` | 候选词上一组（同 `,`） |
| `→` `↓` `PgDn` | 候选词下一组（同 `.`） |
| `exit` | 退出 shell |

### 操作流程

1. 启动后进入英文模式，状态栏显示 `[EN]`
2. 按 `Ctrl+A` 然后按 `Space` 切换到中文模式
3. 输入拼音（如 `nihao`），显示候选词
4. 按 `1-9` 选择候选词，或按 `Space` 选择第一个
5. 输入 `exit` 退出程序

## 配置

配置文件位于 `~/.config/term-ime/config.json`:

```json
{
  "languages": [
    {"id": "zh-Hans", "name": "简体中文", "schema": "luna_pinyin_simp", "enabled": true}
  ],
  "active_language": "zh-Hans",
  "log_level": "info"
}
```

### 候选词显示

候选栏按终端宽度自适应：只显示能**完整放下**的候选词（窄终端会自动少显示几个），
不会出现被截断的半个候选。按 `,` / `.`（或 `<` / `>`）成组翻页，
因此窄终端下屏幕外的候选不会被跳过。

候选词两侧有**翻页提示器**：`‹` 画在第一个候选前面，`›` 画在最后一个候选后面，
分别表示前面还有、后面还有候选（含跨 rime 页）。箭头贴着候选走，不甩到行尾——
宽终端上一个孤零零顶在最右边的箭头隔着上百列 filler，看不出来是候选栏的一部分。
两侧都是**常驻槽位**：没有可翻的方向时那一列留白，所以候选词不会因为箭头出现/消失而左右平移，
`1.` 永远指着它刚才指着的那个词。槽位占的列从候选词的宽度里出——不够时少显示一个候选，
而不是让这一行越出终端宽度；提示器显示什么，按键就真能翻到什么。

**拼音区的分隔符以第一个候选词为准**：rime 每翻一页都会按那一页高亮的候选重算 preedit，
单字那页没有读音可显示，就把裸输入原样拼回去（`ni hao` 变成 `nihao`），拼音区跟着翻页变形。
term-ime 在换输入时取一次分隔符（那一刻高亮的正是首候选），之后翻页复用，
所以拼音区始终是同一行字，不会随窗口跳动。

`max_candidates`（1-9，默认 `9`）是每页候选词的数量上限；调大它可以让宽终端一次显示更多。
旧配置里的 `page_size` 仍然兼容读取。
设置面板里也有「候选词数量」（1-9）一项，按 `↑`/`↓` 移动、`←`/`→` 或 `Enter` 改值。

### 模糊音

设置面板里模糊音按组独立开关，共 5 组：

| 开关 | 覆盖 |
| --- | --- |
| 平翘舌（zh/z） | zh/ch/sh ↔ z/c/s |
| n/l | n ↔ l |
| r 系 | r → l、r → y |
| h/f | hu ↔ f |
| 前后鼻音 | en/eng、in/ing、an/ang（含 ian/iang、uan/uang、üan/üang） |

默认全部**开启**（与历史行为一致）。全部关闭 = 精确拼音。
例：n/l 开时输入 `la` 会出现「那/拿」；前后鼻音开时 `fan` 会出现「方」、`qian` 会出现「枪」；
对应组关闭后只剩精确读音（`啦/拉`、`饭/反`、`前/钱`）。

配置文件键为 `fuzzy_groups`（数组，如 `["zh_z","n_l","r","hu_f","nose"]`；空数组 = 精确）。
旧配置 `fuzzy_pinyin`（`true`/`false`）仍兼容读取。全开或全关用现成 schema，
部分开启时按选中组合成一份 schema（首次切换时部署约 1 秒），之后即时生效。

## 架构

```
src/
├── core/
│   ├── app.hpp/cpp        # 应用主逻辑
│   ├── config.hpp/cpp     # 配置管理
│   └── event_loop.hpp/cpp # libuv 事件循环
├── ime/
│   ├── engine.hpp         # IME 抽象接口
│   ├── rime_engine.hpp/cpp # librime 封装
│   └── language.hpp/cpp   # 语言管理器
├── terminal/
│   ├── pty.hpp/cpp        # PTY 管理
│   ├── screen.hpp/cpp     # 屏幕缓冲
│   └── parser.hpp/cpp     # 转义序列解析(CSI 光标/SGR 颜色/ED/EL 擦除)
├── ui/
│   └── renderer.hpp/cpp   # FTXUI 终端渲染
└── util/
    └── utf8.hpp/cpp       # UTF-8 工具

tests/
├── test_main.cpp          # 测试入口
├── test_utf8.cpp          # UTF-8 编解码测试
├── test_config.cpp        # 配置测试
└── test_ime_contract.cpp  # ImeEngine 公开契约测试
```

端到端测试是一批 python 套件（清单在 `tools/run-e2e.sh`，含 `tests/test_*_e2e.py`、
`test_fuzzy_pinyin.py` 等），跑真实二进制 + PTY + 一次性 HOME —— CI 跑的是这批，
不是上面的 gtest。详见 [TESTING.md](TESTING.md)。分支与发布怎么走见
[BRANCHING.md](BRANCHING.md)。

## 开发

### 代码格式化

```bash
make format
```

需要安装 `clang-format`。

### 运行测试

```bash
make build
./build/term-ime-tests
```

或使用 CTest:

```bash
cd build && ctest --output-on-failure
```

端到端（真实 PTY，发布前必跑）:

```bash
./tools/run-e2e.sh          # 全部套件；可给套件名跑子集
```

### 测试覆盖

- **UTF-8 测试**: ASCII/中文/Emoji 编解码、宽字符与字符串终止语义
- **配置测试**: 默认配置、JSON 序列化、加载侧消毒
- **IME 契约测试**: `ImeEngine` 公开接口（input/select/cancel/paging 等）
- **确定性 fuzz**: Parser+Screen、InputProcessor、配置、Screen API、设置面板、候选栏布局

## CI/CD

项目使用 GitHub Actions 自动构建和测试：

- PR 触发（2026-10-13 起 push 不再重复跑）；打 tag 走 release.yml，发布前有 tests 闸门
- 构建并运行单元测试（x86_64 + aarch64 矩阵）与 e2e
- 代码格式检查（clang-format，非阻塞）

## 功能列表

- [x] PTY 创建与子进程管理
- [x] 屏幕缓冲
- [x] VT100 转义序列解析
- [x] UTF-8 输入输出
- [x] librime 多语言输入法
- [x] 终端大小变化处理
- [x] libuv 异步事件循环
- [x] 可配置多语言支持
- [x] FTXUI 候选词渲染
- [x] Ctrl+A+Space 模式切换
- [x] 空格选择第一个候选词
- [x] 进入/退出时清屏
- [x] 单元测试框架
- [x] CI/CD 自动构建
- [x] SGR 颜色(16/256/24bit 真彩，前景/背景/加亮/反显/斜体/下划线)
- [x] ED/EL 擦除(清屏/清行)
- [x] OSC/DA 查询透传给真实终端，CPR/DSR 由影子屏幕自答
- [x] 滚动区(DECSTBM)、插入/删除行、备用屏往返
- 主题切换：2026-09 放弃，不再排期（见 roadmap）

## 许可证

本项目源码 MIT。发行版二进制静态链接多个第三方库，且随包拼音数据含 LGPL-3.0（`luna_pinyin.dict.yaml`、`essay.txt`、`opencc/emoji*`、`pinyin.yaml`、`luna_pinyin*.schema.yaml`）、Apache-2.0（`opencc/` 的 json 与 ocd2，OpenCC 派生）与 MIT（`thuocl.dict.yaml`，THUOCL 词表 + 本项目生成注音）文件 —— 许可全文与逐文件授权见随包 `LICENSES/`、`share/term-ime/rime-data/LICENSE` 与 `share/term-ime/rime-data/LICENSE-schemas.txt`，详见[许可与分发页](https://adam-ikari.github.io/term-ime/docs/license)。 商业化就绪的分区清单（核心引擎 / TUI 组件 / 词库三类，逐项可商用判定，copyleft 数据的隔离与替换建议）见 [`docs/licensing/INVENTORY.md`](docs/licensing/INVENTORY.md)。
