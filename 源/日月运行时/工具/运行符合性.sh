#!/bin/bash -l
# 运行日月标准符合性用例集（L1–L4、L6）；每条断言以 `符合性:通过 <条目>` 计数。
# 用法：bash 源/日月运行时/工具/运行符合性.sh
# 约束：与 run_tests.sh 一样必须串行运行，不与其他编译并发。
set -uo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)
WINROOT=$(cd "$ROOT" && pwd -W)
LLVM=${RYWIN_LLVM_ROOT:-/d/src/riyue/llvm/llvm-build}
RIYUE=${RIYUE_COMPILER:-/d/src/riyue/riyue/日月.exe}

export PATH="$LLVM/bin:/c/tools/msys64/mingw64/bin:/usr/bin:/bin:$PATH"
export MSYS2_ARG_CONV_EXCL='*'

cd "$ROOT" || exit 1
mkdir -p build-shim/符合性

FAIL=0
CASES=0
TOTAL=0
for f in 源/日月运行时/测试/符合性/*/*.心; do
    [ -f "$f" ] || continue
    name=$(basename "$f" .心)
    exe="build-shim/符合性/$name.exe"
    log="build-shim/符合性/$name.log"
    (
        cd "$(dirname "$RIYUE")" || exit 1
        "$RIYUE" "$WINROOT/$f" "$WINROOT/$exe"
    ) > "$log" 2>&1
    if [ ! -f "$exe" ]; then
        echo "FAIL: $name (编译)"
        FAIL=$((FAIL + 1))
        continue
    fi
    "$exe" > "$log.run" 2>&1
    rc=$?
    n=$(grep -c '^符合性:通过 ' "$log.run" || true)
    if [ "$rc" -ne 0 ] || [ "$n" -eq 0 ]; then
        echo "FAIL: $name (运行 rc=$rc 条目=$n)"
        FAIL=$((FAIL + 1))
    else
        echo "OK: $name ($n 条)"
        CASES=$((CASES + 1))
        TOTAL=$((TOTAL + n))
    fi
done

echo "=== 符合性结果 ==="
echo "用例: $CASES  条目: $TOTAL  失败: $FAIL"
[ "$FAIL" -eq 0 ]
