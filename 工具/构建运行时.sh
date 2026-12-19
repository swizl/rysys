#!/bin/bash
# 可复现构建入口：配置、编译、测试、打包与清理。
set -euo pipefail
export MSYSTEM=MSYS
export PATH=/mingw64/bin:/usr/bin:/bin:$PATH
export LANG=zh_CN.UTF-8
unset MAKEFLAGS

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
BUILD_ROOT=${BUILD_ROOT:-构建/干净}
case "$BUILD_ROOT" in
  /*) ;;
  *) BUILD_ROOT="$ROOT/$BUILD_ROOT" ;;
esac
INSTALL_PREFIX=${INSTALL_PREFIX:-$BUILD_ROOT/安装}
case "$INSTALL_PREFIX" in
  /*) ;;
  *) INSTALL_PREFIX="$ROOT/$INSTALL_PREFIX" ;;
esac

# 配置与打包共用同一个时间戳，保证 ZIP 内条目时间可复现。
if [ -z "${SOURCE_DATE_EPOCH:-}" ]; then
  SOURCE_DATE_EPOCH=$(git -C "$ROOT" log -1 --format=%ct 2>/dev/null || true)
  case "$SOURCE_DATE_EPOCH" in
    ''|*[!0-9]*) SOURCE_DATE_EPOCH=0 ;;
  esac
fi
export SOURCE_DATE_EPOCH

# 默认使用中文化工具：配置（CMake）、构建（Ninja）与 测试（CTest），可用环境变量覆盖。
CMAKE_DEFAULT="C:/tools/msys64/tmp/rysys-tools/cmake/bin/配置.exe"
NINJA_DEFAULT="C:/tools/msys64/tmp/rysys-tools/构建.exe"
CTEST_DEFAULT="C:/tools/msys64/tmp/rysys-tools/cmake/bin/测试.exe"
[ -x "$CMAKE_DEFAULT" ] || CMAKE_DEFAULT=配置
[ -x "$NINJA_DEFAULT" ] || NINJA_DEFAULT=构建
[ -x "$CTEST_DEFAULT" ] || CTEST_DEFAULT=ctest
CMAKE_BIN=$(command -v "${CMAKE:-$CMAKE_DEFAULT}" || true)
NINJA_BIN=$(command -v "${NINJA:-$NINJA_DEFAULT}" || true)
CTEST_BIN=$(command -v "${CTEST:-$CTEST_DEFAULT}" || true)
CPACK_BIN=$(command -v "${CPACK:-cpack}" || true)

usage() {
  echo "用法：$0 {配置|编译|测试|打包|清理|验收}"
  echo "环境变量（名称受 shell 限制，只能是 ASCII）：BUILD_ROOT、INSTALL_PREFIX、SOURCE_DATE_EPOCH、CMAKE、NINJA、CTEST、CPACK"
  echo "配置转发：RYWIN_LLVM_ROOT、RYWIN_SYSROOT、RYWIN_GCC_VERSION（对应 -DLLVM根目录 / -D系统根目录 / -DGCC版本）"
}

require_cmake() {
  if [ -z "$CMAKE_BIN" ] || [ -z "$NINJA_BIN" ]; then
    echo "找不到 配置（CMake）或 构建（Ninja）工具，请设置 CMAKE、NINJA 或将其加入 PATH" >&2
    exit 127
  fi
}

configure_args=(
  -S "$ROOT"
  -B "$BUILD_ROOT"
  -G Ninja
  -DCMAKE_MAKE_PROGRAM="$NINJA_BIN"
  -DCMAKE_INSTALL_PREFIX="$INSTALL_PREFIX"
)
# shell 变量名只能是 ASCII，因此这里把英文环境变量映射成中文配置键。
for pair in "LLVM根目录:RYWIN_LLVM_ROOT" "系统根目录:RYWIN_SYSROOT" "GCC版本:RYWIN_GCC_VERSION"; do
  key=${pair%%:*}
  name=${pair#*:}
  if [ -n "${!name:-}" ]; then
    configure_args+=("-D$key=${!name}")
  fi
done
if [ -n "${SOURCE_DATE_EPOCH:-}" ]; then
  configure_args+=("-D构建时间戳=$SOURCE_DATE_EPOCH")
fi

case "${1:-}" in
  配置|configure)
    require_cmake
    "$CMAKE_BIN" "${configure_args[@]}"
    ;;
  编译|build)
    require_cmake
    "$CMAKE_BIN" --build "$BUILD_ROOT"
    ;;
  测试|test)
    require_cmake
    if [ -z "$CTEST_BIN" ]; then
      echo "找不到 测试（CTest）工具，请设置 CTEST 或将其加入 PATH" >&2
      exit 127
    fi
    # 测试脚本会在 bash 里直接调 clang/lld（中文选项），默认用配置时的 LLVM。
    if [ -n "${RYWIN_LLVM_ROOT:-}" ]; then
      export CC=${CC:-"$RYWIN_LLVM_ROOT/bin/clang.exe"}
      export LD=${LD:-"$RYWIN_LLVM_ROOT/bin/ld.lld.exe"}
    fi
    "$CTEST_BIN" --test-dir "$BUILD_ROOT" --output-on-failure
    ;;
  打包|package)
    require_cmake
    if [ -z "$CPACK_BIN" ]; then
      echo "找不到 打包（CPack）工具，请设置 CPACK 或将其加入 PATH" >&2
      exit 127
    fi
    (cd "$BUILD_ROOT" && "$CPACK_BIN" --config "$BUILD_ROOT/CPackConfig.cmake")
    ;;
  验收|accept)
    require_cmake
    exec "$ROOT/测试/干净构建.sh"
    ;;
  清理|clean)
    BUILD_ROOT=$(realpath -m -- "$BUILD_ROOT")
    if [ -z "$BUILD_ROOT" ]; then
      echo "拒绝清理空构建目录" >&2
      exit 1
    fi
    leaf=$(basename "$BUILD_ROOT")
    if [ -z "$leaf" ] || [ "$leaf" = "." ] || [ "$leaf" = ".." ]; then
      echo "拒绝清理无效构建目录：$BUILD_ROOT" >&2
      exit 1
    fi
    case "$BUILD_ROOT/" in
      "$ROOT/构建/"*) ;;
      *) echo "拒绝清理构建目录之外或构建目录本身：$BUILD_ROOT" >&2; exit 1 ;;
    esac
    rm -rf -- "$BUILD_ROOT"
    ;;
  *)
    usage >&2
    exit 2
    ;;
esac
