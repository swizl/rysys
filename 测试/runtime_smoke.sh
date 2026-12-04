#!/bin/bash
# 运行时冒烟测试：每个程序都有超时，挂死必须失败而不是无限等待。
set -u
export PATH=/c/tools/msys64/mingw64/bin:/usr/bin:/bin
export MSYS2_ARG_CONV_EXCL='*'
BUILD=D:/src/rysys/构建/中文
DLL="$BUILD/工具/新日月.dll"
TEST_INPUT=D:/src/riyue
export PATH="$BUILD/工具:$PATH"

if [ ! -f "$DLL" ]; then
  echo "缺少运行时：$DLL" >&2
  exit 1
fi
if [ ! -f "$BUILD/工具/路径转换.exe" ]; then
  echo "缺少路径转换工具" >&2
  exit 1
fi

failed=0
output=$(timeout 10 "$BUILD/工具/路径转换.exe" -u "$TEST_INPUT" 2>&1)
status=$?
if [ "$status" -ne 0 ] || [ "$output" != "/d/src/riyue" -a "$output" != "/cygdrive/d/src/riyue" ]; then
  echo "失败：new cygpath（status $status，output $output）" >&2
  failed=1
else
  echo "通过：new cygpath"
fi

old_program=${1:-}
if [ -n "$old_program" ]; then
  if [ ! -f "$old_program" ]; then
    echo "失败：旧程序不存在：$old_program" >&2
    failed=1
  else
    output=$(timeout 10 "$old_program" 日月冒烟测试 2>&1)
    status=$?
    if [ "$status" -ne 0 ] || [ "$output" != "日月冒烟测试" ]; then
      echo "失败：old binary（status $status，output $output）" >&2
      failed=1
    else
      echo "通过：old binary"
    fi
  fi
fi

exit "$failed"
