#!/bin/bash
# 构建 msys2-runtime（MSYS 子系统）：CMake 配置 + Ninja 编译，编译器 clang
set -o pipefail
export MSYSTEM=MSYS
export PATH=/usr/bin:/bin:/c/tools/msys64/mingw64/bin
export LANG=zh_CN.UTF-8
unset MAKEFLAGS
SRC=D:/src/rysys/src/msys2-runtime
BUILD=D:/src/rysys/构建/中文
LOG=/d/src/rysys/工具/运行时构建.log
: > "$LOG"

CMAKE_BIN="C:/tools/msys64/tmp/rysys-tools/cmake/bin/配置.exe"
NINJA_BIN="C:/tools/msys64/tmp/rysys-tools/构建.exe"
[ -x "$CMAKE_BIN" ] || CMAKE_BIN=cmake
[ -x "$NINJA_BIN" ] || NINJA_BIN=ninja

echo "=== 配置（cmake）===" >> "$LOG"
"$CMAKE_BIN" -G Ninja \
  -S "$SRC/winsup/cygwin" \
  -B "$BUILD" \
  -DCMAKE_MAKE_PROGRAM="$NINJA_BIN" \
  -DCMAKE_TOOLCHAIN_FILE="$SRC/winsup/cygwin/配置/工具链-clang-cygwin.cmake" \
  >> "$LOG" 2>&1 || { echo "CONFIGURE_FAIL" >> "$LOG"; exit 2; }
echo "=== CONFIGURE_OK ===" >> "$LOG"

echo "=== 编译（ninja）===" >> "$LOG"
"$NINJA_BIN" -C "$BUILD" >> "$LOG" 2>&1 || { echo "BUILD_FAIL" >> "$LOG"; exit 3; }
echo "=== BUILD_OK ===" >> "$LOG"