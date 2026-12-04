#!/bin/bash
# 运行时冒烟测试：每个程序都有超时，挂死必须失败而不是无限等待。
set -euo pipefail
export MSYSTEM=MSYS
export PATH=/mingw64/bin:/usr/bin:/bin:$PATH
export MSYS2_ARG_CONV_EXCL='*'
ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
TOOL_DIR=${1:-$ROOT/构建/中文/工具}
# 构建目录把 DLL 放在工具目录；安装/ZIP 布局把 DLL 放在工具目录（bin）的上一级。
DLL="$TOOL_DIR/新日月.dll"
if [ ! -f "$DLL" ] && [ -f "$TOOL_DIR/../新日月.dll" ]; then
  PARENT=$(cd "$TOOL_DIR/.." && pwd)
  DLL="$PARENT/新日月.dll"
  export PATH="$PARENT:$PATH"
fi
TEST_INPUT=D:/src/riyue
export PATH="$TOOL_DIR:$PATH"

if [ ! -f "$DLL" ]; then
  echo "缺少运行时：$DLL" >&2
  exit 1
fi
if [ ! -f "$TOOL_DIR/路径转换.exe" ]; then
  echo "缺少路径转换工具：$TOOL_DIR/路径转换.exe" >&2
  exit 1
fi

failed=0
set +e
output=$(timeout 10 "$TOOL_DIR/路径转换.exe" -u "$TEST_INPUT" 2>&1)
status=$?
set -e
if [ "$status" -ne 0 ] || { [ "$output" != "/d/src/riyue" ] && [ "$output" != "/cygdrive/d/src/riyue" ]; }; then
  echo "失败：new cygpath（status $status，output $output）" >&2
  failed=1
else
  echo "通过：new cygpath"
fi

exit "$failed"
