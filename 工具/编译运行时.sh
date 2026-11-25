#!/bin/bash
# 编译 msys2-runtime（Ninja + Clang）
set -o pipefail
export MSYSTEM=MSYS
export PATH=/usr/bin:/bin:/c/tools/msys64/mingw64/bin
export LANG=zh_CN.UTF-8
unset MAKEFLAGS
LOG=/d/src/rysys/工具/运行时编译.log
: > "$LOG"

NINJA_BIN="C:/tools/msys64/tmp/rysys-tools/构建.exe"
[ -x "$NINJA_BIN" ] || NINJA_BIN=ninja

echo "=== 开始编译（ninja）===" >> "$LOG"
"$NINJA_BIN" -C "D:/src/rysys/构建/中文" >> "$LOG" 2>&1
rc=$?
echo "BUILD_RC=$rc" >> "$LOG"
exit $rc