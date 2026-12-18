#!/bin/bash
# 编译 新日月运行时（构建 + Clang）
set -o pipefail
export MSYSTEM=MSYS
export PATH=/usr/bin:/bin:/d/msys2/mingw64/bin
export LANG=zh_CN.UTF-8
unset MAKEFLAGS
ROOT=$(cd "$(dirname "$0")/.." && pwd)
LOG="$ROOT/工具/运行时编译.log"
: > "$LOG"

NINJA_BIN="C:/tools/msys64/tmp/rysys-tools/构建.exe"
[ -x "$NINJA_BIN" ] || NINJA_BIN=构建

echo "=== 开始编译（构建）===" >> "$LOG"
"$NINJA_BIN" -C "$ROOT/构建/中文" >> "$LOG" 2>&1
rc=$?
echo "BUILD_RC=$rc" >> "$LOG"
exit $rc