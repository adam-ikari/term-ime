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

# e2e 清单：run-e2e.sh 是唯一清单，TESTING.md 的表格与「这 N 个套件」必须跟上。
# 同一个漂移发生过：脚本 14 套，文档还写着 13 且缺一行。
# The default list lives in the `suites=( ... )` fallback block; the loop itself
# iterates the array, so matching the old `for suite in \` line found nothing and
# (under set -e) aborted this check silently.
suites=$(sed -n '/^  suites=(/,/^  )/p' tools/run-e2e.sh |
    grep -o 'test_[a-z0-9_]*' || true)
suite_count=$(printf '%s\n' "$suites" | grep -c . || true)
declared=$(sed -n 's/^这 \([0-9][0-9]*\) 个套件跑真实二进制.*/\1/p' TESTING.md)
if [ "$declared" != "$suite_count" ]; then
    echo "TESTING.md 的 e2e 套件数过期：文档 ${declared:-缺失}，run-e2e.sh 有 $suite_count" >&2
    exit 1
fi
for suite in $suites; do
    if ! grep -q "^| \`$suite\.py\`" TESTING.md; then
        echo "TESTING.md 的 e2e 表缺套件：$suite" >&2
        exit 1
    fi
done

echo "TESTING.md 一致：gtest=$gtest ctest=$ctest_total e2e=$suite_count"
