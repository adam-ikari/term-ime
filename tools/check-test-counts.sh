#!/bin/sh
# TESTING.md 的用例数必须与 build/ 里的产物一致。
#
# 这张表手工维护过两次，两次都过期了（最近一次：实际 166/169，文档还写着
# 159/162）。数字能由命令得出，就不该靠人记得改。
#
# 用法：先构建 build/，再跑本脚本。CI 在 ctest 之后调用。
set -eu
cd "$(dirname "$0")/.."

bin=build/term-ime-tests
if [ ! -x "$bin" ]; then
    echo "缺少 $bin：先构建再检查" >&2
    exit 1
fi

gtest=$("$bin" --gtest_list_tests |
    awk '/^[^ ]/ { next } /^  [^ ]/ { n++ } END { print n + 0 }')
ctest_total=$(ctest --test-dir build -N | sed -n 's/^Total Tests: //p')

doc_line=$(grep '^| \*\*合计\*\*' TESTING.md || true)
doc_gtest=$(printf '%s\n' "$doc_line" | grep -o '\*\*[0-9][0-9]*\*\*' |
    head -n 1 | tr -d '*')
doc_ctest=$(printf '%s\n' "$doc_line" |
    sed -n 's/.*ctest -N` 共 \([0-9][0-9]*\) 项.*/\1/p')

if [ -z "$doc_gtest" ] || [ -z "$doc_ctest" ]; then
    echo "TESTING.md 里找不到「合计」行的用例数，检查表格格式" >&2
    exit 1
fi

if [ "$doc_gtest" != "$gtest" ] || [ "$doc_ctest" != "$ctest_total" ]; then
    echo "TESTING.md 的用例数过期：文档 gtest=$doc_gtest ctest=$doc_ctest，" >&2
    echo "实际 gtest=$gtest ctest=$ctest_total" >&2
    exit 1
fi

echo "TESTING.md 用例数一致：gtest=$gtest ctest=$ctest_total"
