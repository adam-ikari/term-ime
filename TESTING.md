# term-ime 测试规范与发布清单

> 只有在通过**所有测试用例**后才能发布新版本（创建 Release tag）。

## 测试套件

### 1. 单元测试（gtest）— `term-ime-tests`

| 测试文件 | 测试内容 | 用例数 |
|---------|---------|--------|
| `test_utf8.cpp` | UTF-8 编解码、CJK 宽度、RoundTrip、字符串终止语义、StringBody、边界与非法输入 | 91 |
| `test_input_processor.cpp` | 输入处理器状态机、Ctrl+A 组合、ESC 序列、非 ASCII 边界 | 26 |
| `test_config.cpp` | 配置加载/保存（失败不抛）、语言配置序列化、默认值、日志目录解析 | 18 |
| `test_i18n.cpp` | 翻译加载、默认翻译、语言切换、key 完整性、坏文件回退 | 15 |
| `test_ime_contract.cpp` | `ImeEngine` 公开契约：状态推进、`input()` 拒绝、`select()`/`cancel()`、`take_commit()` 排空、`paging()` 报页可达性 | 13 |
| `test_pty.cpp` | `TxByteQueue` 出站队列单元行为、`Pty::spawn` 成功/exec 失败 | 8 |
| `test_rime_data.cpp` | 词典数据目录解析 + 随包出货的 OpenCC/词库数据与许可 | 9 |
| `test_rime_engine.cpp` | RimeIme 模糊音 schema 映射（纯逻辑） | 1 |
| `test_renderer_filter.cpp` | 输出过滤：备用屏、OSC、C1、跨 chunk 的 pending | 8 |
| `test_key_classification.cpp` | 按键分类：标点过滤、翻页方向（ANSI/应用模式/PageUp/Down/修饰键） | 4 |
| `test_event_loop.cpp` | libuv 事件循环：watcher 注册/拒绝、信号回调、IO 数据与 EOF、定时器生命周期（自清、析构） | 10 |
| `test_language.cpp` | LanguageManager：回退、启用过滤、next/prev 环绕、回调 | 8 |
| `test_child_output_filter.cpp` | 子进程输出过滤：私有模式列表、CSI 默认参数、丢弃判定 | 4 |
| `test_pty_stall.cpp` | 出站队列溢出：连续前缀不变量（PTY 集成） | 3 |
| **合计** | | **219**（另有 12 个手工测试（二进制与脚本）注册在 CTest：`ctest -N` 共 232 项） |

**运行**: `./build/term-ime-tests`（或 `ctest --test-dir build`）

> `fuzz-parser` 是 Parser+Screen 的确定性字节流 fuzzer（语法感知 token、随机切分、
> 随机 resize，检查几何/光标/网格边界/宽字符配对），`fuzz-input` 是键盘
> InputProcessor 状态机的同类 fuzzer（检查 lone⇒in_escape、forward 必带数据、
> 转义缓冲有界、`~` 可清空任何状态、Ctrl+A Space 必切换），`fuzz-config` 打
> AppConfig::load/save（单个键的坏值不得丢其他键、sanitized 字段在合法范围、
> save→load 往返一致、垃圾字节不抛异常），`fuzz-screen` 直接打 Screen 的公开
> API（越界坐标、随机模式、resize、alt screen 往返；每步检查几何/光标/滚动区/
> 宽字符配对）。ctest 里跑固定种子；
> 加长跑 `./build/fuzz-parser [cases] [seed] [bytes]` 或
> `./build/fuzz-input [cases] [seed] [bytes]`。真正有价值的是 sanitizer 构建下的
> 那一跑，Release 只证明没崩。

> 用例数由 `./build/term-ime-tests --gtest_list_tests` 得出，不要手工维护 —— 
> 之前这张表写的是 6/6/4/8/13，与实际的 48/12/8/11/23 几乎全错，且列了一个
> 已删除的文件。CI 的 `Check TESTING.md test counts` 步骤跑
> `tools/check-test-counts.sh`，表与产物不一致会直接红。
>
> **同义反复的断言会被删掉，不补测试。** 曾经的 `test_ime_state.cpp` 整个文件都是
> `EXPECT_NE(ImeState::Inactive, ImeState::Composing)` 和「赋值后断言自己等于自己」——
> 测的是 C++ 语言不是 term-ime，永远不会失败。它撑起「114 个测试」这个数字，让人
> 以为 IME 状态被覆盖了。新增断言前先问：**观测量在有 bug 和无 bug 时是否不同？**

### 2. 端到端测试（python + PTY）— **CI 实际跑的就是这一批**

这 16 个套件跑真实二进制：独立 HOME + 一次性 rime 用户目录 + PTY。它们是本项目
最有价值的测试 —— 三个吞键 bug（Enter 不提交、`[7` 丢 7、转义序列被拆散）全是在这里
被 e2e 断言逮住的，不是靠单元测试。

**触发与运行**（2026-10-13 起，分支与发布规范见 [BRANCHING.md](BRANCHING.md)）：

- CI 只在 **PR** 上跑这批（`ci.yml` 不再被 push master 触发）；`release.yml` 的
  tests 闸门在打 tag 后跑同一批；发布前本地必跑 —— 三处跑的是同一个
  `tools/run-e2e.sh` 清单。
- 套件失败会**自动重试一次**（`TERM_IME_E2E_RETRY=0` 关闭）。重试才过的套件
  在汇总里打印为 `FLAKY`，不静默；连挂两次整个 run 才以非零退出。
  `FLAKY` 后面附首次失败的输出尾部（第一次尝试 tee 到临时日志），下次偶发
  自带原因，不用再靠并发压力复现。
  这是「连挂两次才当真缺陷查」的自动化，不是把偶发藏起来。

| 套件 | 覆盖 |
|------|------|
| `test_fuzzy_pinyin.py` | 模糊音 5 组独立开关契约；提交、多段提交、**转义序列整体性**、**按键耗尽**、**未吞数字**、**resize** |
| `test_e2e.py` | 基本流程：模式切换、组词、选中 |
| `test_settings_e2e.py` | 设置面板读写与持久化 |
| `test_settings_panel_e2e.py` | 设置面板键盘导航与关闭路径（ESC / Ctrl+A S 之后 shell 行不多字节；指纹字串 `Esc/Tab`，改提示文案要同步） |
| `test_settings_keys_e2e.py` | 设置面板按键真的移动焦点：走真实按键路径（j/k 与上下方向键），断言下一帧焦点标记变化，而不只是「按键没崩」 |
| `test_input_language.py` | 输入语言行真的切换语言并持久化：回调日志里的 rime schema 选择 + 保存后的 config |
| `test_simplified_candidates.py` | 候选栏必须给简体形式 |
| `test_candidate_paging.py` | 窄终端翻页不变量：`candidate_window_` 任何时刻都是合法下标（Enter 不丢组合、窗口不塌成 1 项、跨页不跳过） |
| `test_candidate_paging_hint.py` | 翻页提示器 `‹ ›`（候选两侧的**常驻槽位**）：有可翻的才画箭头、槽位不显示也占列（候选词不平移）、拼音区跨窗口同一拼法、整行不越界、数字键仍选中所显示 |
| `test_wide_pair.py` | 宽字符右半格契约（CJK 半格不残影） |
| `test_display_config.py` | 显示设置必须到达消费者：`show_mode_indicator` / `candidate_bar_position` 对保留滚动区、origin mode、状态栏段的可见效果 |
| `test_config_types_e2e.py` | 配置加载侧消毒：越界钳制、坏类型按缺省 |
| `test_punctuation.py` | 中文模式标点交给 librime punctuator，提交全角 |
| `test_paste_delivery.py` | 大段粘贴到达率与**字节序**；`--stall` 让读者先睡，覆盖出站队列溢出 |
| `test_learning_e2e.py` | 选词学习跨重启生效；模糊音 schema 开关前后共用一个 userdb（不同 schema 文件、同一词典） |
| `test_shells_e2e.py` | 真实 shell 下的 IME 往返：sh/bash/zsh（缺 zsh 则跳过）输入 nihao → 选 1 → 提交 → Enter，shell 必须真正去执行「你好」 |

**运行**: `./tools/run-e2e.sh`（全套，含重试与 FLAKY 汇总）；单套 `python3 tests/<name>.py`

> ASan 巡检用 `./tools/run-e2e-asan.sh`（换入 build-asan 的二进制，退出还原）。
> **不是闸门**：ASan 下启动更慢，部分套件的就绪门会超时，`test_fuzzy_pinyin`
> 也可能超出合理的运行上限。sanitizer 的正式闸门是 `build-asan` 上的 ctest。

断言用 `check(name, ok, detail)`，不是裸 `assert` —— 因为要打印失败细节并累计
通过数，裸 `assert` 在 `-O` 下还会被优化掉。

> `tests/test_outer_terminal_tmux.py`（需要 tmux；CI 的外层终端步骤会跑）把 tmux 当外层 VT 解释器：
> 与裸 PTY 不同，它真的执行 term-ime 发出的滚动区/origin mode 序列，再用
> `capture-pane` 断言渲染结果。覆盖底栏滚动不越界、顶栏 CUP 1;1 落在第 2 行、
> 子进程备用屏开关不影响外层且主屏恢复，以及 CPR 回复与 tmux 实际光标位置一致
> （底栏与顶栏 origin mode 两种，对应 `tools/verify-bar-top-real-terminal.md`
> 第 11/12 项）。变异验证：关掉顶栏 origin mode 时
> 顶栏用例与顶栏 CPR 光标位置检查失败。
>
> `tests/fuzz_drive.py`（手动，不在 CI）驱动 `tests/monkey_sequences.py` 的动作模型
> 与五个定向探针：每步之后交替 resize 做存活探针（无响应记 `hung`），序列结束后
> 发 Ctrl+A Ctrl+C 并检查退出码（关停崩溃/卡死可见）。`EXPECT_CASES` 另有一组带
> 期望输出的断言序列（Enter 提交、`[7`、转义不拆散、面板期间 CPR、粘贴字节序、
> 越过候选页的数字键、resize 保留组合、组合态下 Home 整条转发、面板 chord 关闭），输出对不上同样记
> finding 并让驱动非零退出。随机轮次仍只证明「没崩、没卡、能干净退出」，不能读成
> 「没有问题」。

### 3. 端到端测试（plain assert）— `test-input-e2e`

| 测试 | 内容 |
|------|------|
| `test_ctrl_a_space` | Ctrl+A + Space 切换模式 |
| `test_ctrl_a_a` | Ctrl+A + A 转发 |
| `test_ctrl_a_s` | Ctrl+A + S 设置面板 |
| `test_ctrl_a_ctrl_a` | Ctrl+A + Ctrl+A 字面量 |
| `test_normal_key` | 普通键转发 |
| `test_escape_sequence` | ESC 序列重组 |
| `test_sequence` | 混合输入序列 |
| `test_compose_select_cycle` | 组词→选中→继续输入 |
| `test_multiple_select_cycles` | 多次组词→选中循环 |

**运行**: `./build/test-input-e2e`

### 4. UI 渲染测试（plain assert）— `test-ui-jsx` / `test-settings`

| 测试 | 内容 |
|------|------|
| `test-ui-jsx` | UI 组件渲染（CandidateItem, MainBar, EmptyBar 等）+ 候选栏几何断言（`ui::page_hint_text/width` 与右端箭头落位），失败退出非零 |
| `test-settings` | 设置面板、键盘导航、焦点切换、属性修改 |

**运行**: `./build/test-ui-jsx` 和 `./build/test-settings`

### 5. TUI 自动化验收测试（agent-browser / tui-debug 驱动，手动）

每次发布前用 agent 驱动 TUI 测试，记录每个步骤的截图和结果。

#### 测试序列

```
# ===== 测试1: 启动与基本功能 =====
# 1.1 启动程序
启动 term-ime
→ 验证: 状态栏显示 [EN]，无崩溃

# 1.2 切换到中文模式
Ctrl+A → Space
→ 验证: 状态栏显示 [拼]

# 1.3 基本输入 + 候选词
输入 "ni"
→ 验证: 候选栏显示 [拼] 与拼音串 ni，候选词列表存在
→ 验证: 候选词以简体为主（已知残留 妳/楽/薬，见 brain candidate-bar-contract）

# 1.4 选中候选词
按 1
→ 验证: 输出 "你"，状态栏回到 [拼]

# 1.5 空格选词
输入 "ni" → 按 Space
→ 验证: 输出 "你"

# 1.6 数字键选词
输入 "ni" → 按 2
→ 验证: 输出第2个候选词

# 1.7 退格键
输入 "niha" → 按 Backspace
→ 验证: 拼音串变为 nih

# 1.8 设置面板
Ctrl+A → S
→ 验证: 显示设置面板，标题"设置"
按 Esc
→ 验证: 面板关闭，恢复正常

# 1.9 退出
Ctrl+A → Ctrl+C 或发信号
→ 验证: 程序正常退出
```

```
# ===== 测试2: 连续输入（5次以上）=====
# 2.1 你好世界科技进步
输入 "ni" → 1 → "hao" → 1 → "shi" → 1 → "jie" → 1 → "keji" → 1
→ 验证: 输出 "你好世界科技"

# 2.2 天气真好开心
输入 "tianqi" → 1 → "zhen" → 1 → "hao" → 1 → "kaixin" → 1
→ 验证: 输出 "天气真好开心"

# 2.3 电脑学习
输入 "diannao" → 1 → "xuexi" → 1
→ 验证: 输出 "电脑学习"
```

```
# ===== 测试3: 部分消费拼音 =====
# 3.1 双词组分段
输入 "nihaoma" → 候选词有"你好吗"、"你好"
按 3 → 选中"你好"
→ 验证: 剩余拼音 "ma" 仍然显示
→ 验证: 候选词为"吗"、"嘛"、"马"、"妈"、"骂"（简体）
按 1 → 选中"吗"
→ 验证: 输出 "你好吗"

# 3.2 三词组分段
输入 "shijie" → 按 1 → 选中"世界"
→ 验证: 输出"世界"

# 3.3 长输入分段
输入 "xuexijinbu" → 按 1 → 选中"学习"
→ 验证: 剩余拼音 "jinbu" 仍然显示
→ 继续选择完成
```

```
# ===== 测试4: 边界条件 =====
# 4.1 无效拼音
输入 "sm" 
→ 验证: 拼音 "s m" 或类似显示，无崩溃

# 4.2 退格到空
输入 "n" → 按 Backspace
→ 验证: 回到 [拼] 无拼音状态

# 4.3 输入大量字母（性能测试）
输入 "asdfghjklzxcvbnm" 
→ 验证: 无卡顿，拼音显示正常

# 4.4 快速输入
输入 "nihaoma" 一次性
→ 验证: 无卡顿，显示正常

# 4.5 长拼音
输入 "zhonghuarenmingongheguo"
→ 验证: 无崩溃，拼音显示正常
```

```
# ===== 测试5: 模式切换 =====
# 5.1 中文→英文→中文
切换到 [拼] → 输入 "ni" → 验证组词正常
切换到 [EN] → 输入 "hello" → 验证直接输出，不组词
切换到 [拼] → 输入 "ni" → 验证组词正常

# 5.2 英文模式下数字
[EN] 模式 → 输入 "123"
→ 验证: 直接输出 "123"

# 5.3 中文模式下数字
[拼] 模式 → 输入 "ni" → 1 → 输出 "你"
→ 输入 "666" → 在组词状态下按数字键 → 验证选中候选词
```

```
# ===== 测试6: 设置面板交互 =====
# 6.1 打开设置
Ctrl+A → S
→ 验证: 面板显示，标题"设置"

# 6.2 键盘导航
按 j → 焦点下移
按 k → 焦点上移

# 6.3 修改设置
选中"界面语言" → 按 l → 切换到 English
→ 验证: value 变化

# 6.4 关闭设置
按 Esc
→ 验证: 面板关闭，主界面恢复正常

# 6.5 设置面板中按 Tab 关闭
打开设置 → 按 Tab
→ 验证: 面板关闭

# 6.6 设置面板时输入
打开设置 → 输入 "ni"
→ 验证: 设置面板不响应 IME 输入
```

```
# ===== 测试7: 多音字 =====
# 7.1 行（xing/hang）
输入 "xing" → 验证候选词有"行"
输入 "hang" → 验证候选词有"行"

# 7.2 长（chang/zhang）
输入 "chang" → 验证候选词有"长"
输入 "zhang" → 验证候选词有"长"

# 7.3 乐（le/yue）
输入 "le" → 验证候选词有"乐"
输入 "yue" → 验证候选词有"乐"
```

```
# ===== 测试8: 词组输入 =====
# 8.1 二字词
输入 "xuexi" → 验证候选词有"学习"
输入 "gongzuo" → 验证候选词有"工作"

# 8.2 三字词
输入 "diannao" → 验证候选词有"电脑"

# 8.3 四字词
输入 "yijian" → 验证候选词有"意见"
输入 "gongsi" → 验证候选词有"公司"

# 8.4 常见短语
输入 "ni hao" → 验证候选词有"你好"
输入 "xie xie" → 验证候选词有"谢谢"
```

```
# ===== 测试9: 特殊按键 =====
# 9.1 Ctrl+A + Ctrl+C 退出
→ 验证: 程序退出

# 9.2 Ctrl+A + 其他键
Ctrl+A → 按 'x'
→ 验证: Ctrl+A + x 被转发到 shell

# 9.3 终端 resize
调整终端大小
→ 验证: 状态栏自适应无错位
```

```
# ===== 测试10: 稳定性测试 =====
# 10.1 连续输入 50 个字符
输入一串随机字母（如 "asdfghjklqwertyuiopzxcvbnm" 重复2次）
→ 验证: 无卡顿，无崩溃

# 10.2 快速切换模式
快速重复 Ctrl+A → Space → 中文 → 英文 → 中文
→ 验证: 切换正常，无状态卡死

# 10.3 输入后立即退出
输入 "ni" → 立即 Ctrl+A → Ctrl+C
→ 验证: 程序正常退出，无崩溃

# 10.4 空输入
输入 ""（直接按 Enter 或其他键）
→ 验证: 无崩溃
```

### 覆盖率（可选，开发用）

`./tools/coverage.sh` 建一棵带 `--coverage` 的树跑完整 CTest，再用 `gcovr` 输出 `src/` 的行覆盖率。e2e 不在这个数字里：它驱动的是真实二进制而不是 gtest 进程，所以 Renderer/App 在这里显示低覆盖率是预期的；要看的是逐个文件的数字，可单测的模块偏低才是补测试的信号。

2026-12-19 基线（单测，223 项全过）：TOTAL 63%；parser 99、screen 97、settings 98、language 98、components 94、event_loop 88、i18n 96、utf8 96、pty 74、rime_engine 62、jsx 29、renderer 28、main/app 0（后者靠 e2e）。

## 发布清单

发布前必须验证以下所有项：

### 构建检查
- [ ] `make build` 或 `cmake --build build -j$(nproc)` 编译成功，无 warning
- [ ] `file build/term-ime` 显示 "statically linked"
- [ ] `ldd build/term-ime` 显示 "not a dynamic executable"

### 自动化测试
- [ ] `ctest --test-dir build --output-on-failure` — 全部通过（用例数以输出为准，表里不写死）
- [ ] `./build/test-input-e2e` — 全部通过
- [ ] `./build/test-ui-jsx` — 全部通过
- [ ] `./build/test-settings` — 全部通过
- [ ] `./tools/run-e2e.sh` — 全部套件通过且汇总无 FLAKY（见第 2 节，与 CI 跑的是同一批；套件数不写死）
- [ ] `python3 tools/verify-install-tree.py` — `cmake --install` 树自足：翻译与 rime 数据从安装前缀解析（不回落 build 树）、拼音出候选、退出码 0

### 手动 TUI 验收
- [ ] 启动正常
- [ ] 中文模式切换正常
- [ ] 基本输入 + 候选词显示
- [ ] 连续输入 5 次以上无卡死
- [ ] 部分消费拼音后剩余拼音仍显示
- [ ] 无效拼音后拼音仍显示
- [ ] 所有候选词为简体中文
- [ ] 模式切换正常
- [ ] 设置面板正常
- [ ] 输入大量字母无卡顿
- [ ] 特殊按键（Ctrl+A 组合）正常
- [ ] 终端 resize 正常
- [ ] 退出正常（无崩溃）

### 发布流程
- [ ] 所有测试通过（本地 `ctest` + `./tools/run-e2e.sh`）
- [ ] 所有改动经 **PR 合并**进 master（master/release/pre-release 已锁直推，见 [BRANCHING.md](BRANCHING.md)）
- [ ] 创建 Release tag（`git tag -a vX.Y.Z && git push origin vX.Y.Z`，打在 master 上）
- [ ] 等待 GitHub Actions 构建完成
- [ ] 验证构建产物（下载 release 二进制，检查静态链接）