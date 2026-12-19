# 真实终端验证：候选栏在顶部（origin mode / DECOM）

仓库的 e2e 用一条裸 pty，不做 VT 解释，所以能验证的只是**发出的序列**与
shadow 模型的重绘（`tests/test_display_config.py` 的 `top:` 用例断言
`ESC[2;24r`、`ESC[?6h`、`ESC[?6l ESC[1;1H`），不是真实终端上的像素结果。
本清单补上后者，需要一台真终端（xterm / Kitty / WezTerm / GNOME Terminal /
Alacritty 任一，ssh 进去也可以）。

**2026-12-20 起，下面 12 项都已被 `tests/test_outer_terminal_tmux.py` 在 tmux 下
自动覆盖**（tmux 是真正的 VT 解释器，CI 也跑）：底栏/顶栏启动、顶部滚动、
vim/less 全屏往返（顶栏与底栏）、面板切回底栏、resize、CPR 回复与实际光标位置
（底栏与顶栏 origin mode）。本清单剩下的价值是在**不同终端实现**上复核一遍：
tmux 只能代表一种解释器，像素级差异与各家 origin mode/滚动区的组合仍要真终端。

## 准备

1. 构建：`cmake -B build && cmake --build build -j$(nproc)`
2. 终端尺寸至少 80x24（`stty size` 确认）。
3. 清空用户配置，保证从默认开始：
   `mv ~/.config/term-ime/config.json /tmp/ti-config.bak 2>/dev/null || true`
4. 运行：`./build/term-ime`

## 检查项（逐项记录 通过/失败）

| # | 操作 | 期望 |
|---|------|------|
| 1 | 启动 | 候选/提示栏在**最后一行**（默认 bottom）；shell 提示符在其上方 |
| 2 | 编辑 `~/.config/term-ime/config.json`，设 `"candidate_bar_position": "top"`，重启 | 栏在**第一行**；shell 区从第 2 行开始 |
| 3 | 顶部模式下在 shell 里 `seq 1 100` | 输出从第 2 行开始滚动，第 1 行的栏不被覆盖 |
| 4 | 顶部模式下 `printf 'A\n'` 多次，直到光标到底 | 滚动发生在第 2..N 行之间，第 1 行不动 |
| 5 | 顶部模式下运行 `vim`，`:q` 退出 | vim 占满第 2..N 行；退出后主屏内容恢复，栏仍在第 1 行 |
| 6 | 顶部模式下运行 `less README.md`，按 `q` | 同上；less 的底部状态行在第 N 行，不被栏遮挡 |
| 7 | 顶部模式下 `tput cup 0 0; echo X` | X 出现在第 2 行（origin mode 的 1-based 映射） |
| 8 | 顶部模式下打开设置面板（`Ctrl+A S`），用 `候选栏位置` 行切回底部并关闭 | 栏立刻移到最后一行，shell 视图重绘正确 |
| 9 | 底部模式重复 5、6 | vim/less 占第 1..N-1 行，栏在最后一行 |
| 10 | 任意模式下窗口 resize（拖拽终端边框） | 栏跟随位置移动，内容不丢、不错位 |
| 11 | 底部模式下 `stty -icanon -echo; printf '\033[3;5H\033[6n'; dd bs=6 count=1 2>/dev/null | cat -v; stty icanon echo` | 输出 `^[[3;5R`，且光标实际停在**第 3 行第 5 列**（`ESC[3;5H` 真的定位了，不只是回复数字对） |
| 12 | 顶部模式（origin mode 开）下重复 11 | 回复与光标位置一致：`ESC[3;5H` 的 3 是相对 shell 区（第 2 行起），实际屏幕行 = 3+1；如果回复与屏幕位置不符，说明 origin mode 的外层映射有偏差，记录两者 |

## 已知偏差记录

- 若某项失败，记下终端名与版本（`echo $TERM`）、`stty size` 与截图。
- 第 11/12 项是 CPR 的像素级验证：裸 pty 的 e2e（`tests/test_display_config.py`
  的 `cpr:` 用例）只断言 term-ime 发出的完整回复 `^[[3;5R`，不能证明外层终端
  把光标真的放在那里。tmux 外层验证（`tests/test_outer_terminal_tmux.py`）现在
  自动断言这一层：底栏模式下 tmux 实际光标在 3;5，顶栏模式下在屏幕 4;5 而回复
  仍是子进程坐标 3;5。仍需真终端确认的是不同终端实现之间的差异（例如 origin
  mode 与滚动区的组合），不是 term-ime 自身的映射。
- 全屏程序自身会改滚动区/origin mode；规则 6 的修复路径（`forward_output`
  置标记后重新断言布局并从 `Screen` 重绘）应在该项失败时被观察到，而不是
  静默错位。
