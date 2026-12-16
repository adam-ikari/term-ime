#!/bin/bash
# term-ime 基础冒烟测试（手工基线，不是 CI 闸门；CI 跑的是 TESTING.md 里的 e2e 套件）
#
# 每一项失败都会累计，脚本最后以非零退出码结束。只打印 ❌ 而不影响退出码
# 的检查等于没检查。

set -e

TERM_IME="./build/term-ime"
LOG_FILE="$HOME/.cache/term-ime/term-ime.log"
FAILED=0

check_fail() {
    echo "❌ $1"
    FAILED=$((FAILED + 1))
}

echo "=========================================="
echo "term-ime 基础测试"
echo "=========================================="

# 检查程序存在
if [ ! -f "$TERM_IME" ]; then
    echo "❌ 错误: $TERM_IME 不存在"
    exit 1
fi

echo ""
echo "测试 1: 程序启动（T1）"
echo "--------------------"
rm -f "$LOG_FILE"
set +e
timeout 5 "$TERM_IME" < /dev/null > /dev/null 2>&1
startup_status=$?
set -e
sleep 1
if [ -f "$LOG_FILE" ] && grep -q "term-ime starting" "$LOG_FILE"; then
    echo "✅ 程序可以启动"
else
    check_fail "程序启动失败（没有生成含 'term-ime starting' 的日志）"
fi

echo ""
echo "测试 2: 非 TTY 环境（T2）"
echo "--------------------"
# 判据是观测量：超时（124）说明卡住，>=128 说明被信号杀死（崩溃）。
# 受控的错误退出（如创建 PTY 失败后打印错误并退出 1）算优雅退出。
if [ "$startup_status" -eq 124 ]; then
    check_fail "非 TTY 下超时未退出"
elif [ "$startup_status" -ge 128 ]; then
    check_fail "非 TTY 下被信号杀死 (status $startup_status)"
else
    echo "✅ 非 TTY 下正常退出 (status $startup_status)"
fi

echo ""
echo "测试 3: 日志输出到文件（T3）"
echo "--------------------"
if [ -f "$LOG_FILE" ]; then
    echo "✅ 日志文件存在: $LOG_FILE"
    head -5 "$LOG_FILE" | sed 's/^/   /'
else
    check_fail "日志文件不存在"
fi

echo ""
echo "测试 4: Rime IME 初始化（附加，失败只警告）"
echo "--------------------"
if grep -q "Rime IME initialized" "$LOG_FILE" 2>/dev/null; then
    echo "✅ Rime IME 初始化成功"
elif grep -q "Failed to initialize Rime IME" "$LOG_FILE" 2>/dev/null; then
    echo "⚠️  Rime IME 初始化失败"
else
    echo "⚠️  未找到 Rime IME 初始化日志"
fi

echo ""
echo "=========================================="
if [ "$FAILED" -gt 0 ]; then
    echo "基础测试失败: $FAILED 项"
    exit 1
fi
echo "基础测试完成"
echo "=========================================="
