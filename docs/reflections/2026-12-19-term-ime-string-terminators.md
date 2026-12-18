# 2026-12-19 term-ime 字符串终止语义

来源：term-ime `e6194a9`、`e0c1bc4`、`8364c56`；brain `child-output-filter`、`parser-stream-state-contract`

## 交付与依据

Parser 与输出过滤器按 UTF-8 解码 OSC/DCS 等字符串体：续字节不算 ST，`C2 9C` 是 ST，BEL 只终止 OSC，ESC 结束字符串并重开序列；过滤器同时识别 C1 形式的字符串引导与 CSI。证据：4 个 Parser 单测（3 个在旧码上失败）、2 条 e2e（旧二进制 32/34、新 34/34）、CTest 178/178、全量 e2e 0 failed。

## 苏格拉底

真正要解决的问题是「子进程输出不能破坏外层终端状态」。我做的是终止语义对齐，对得上。该问没问的是：外层终端到底是哪几种？我只用 tmux 一个解释器推断 xterm 语义，没有在 xterm/foot/kitty 上实测。

## 第一性原理

观察到的：tmux 在 ESC 处结束 OSC、单独 0x9C 作 ST、C2 9C 也作 ST、`东` 的 9C 不作 ST、DCS 中 BEL 不终止。继承的：「0x9C 就该无条件当 ST」。最便宜的假设是按 UTF-8 解码字符串体，代价是一点跨 chunk 状态。

## 奥卡姆

最简机制：字符串体就是 UTF-8 加三类终止符。能删掉的：单独的 `string_esc_` 标志，改成 pending ESC 就够了。多余机制：Parser 与 Renderer 各有一套扫描逻辑，属于分层重复，短期可接受。

## 下次改什么

把字符串扫描的 UTF-8/终止逻辑抽成一个共享小状态机，Parser 与 Renderer 共用，避免两处漂移。
