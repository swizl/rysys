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

CMAKE_BIN=$(command -v "${CMAKE:-cmake}" || true)
NINJA_BIN=$(command -v "${NINJA:-ninja}" || true)
CTEST_BIN=$(command -v "${CTEST:-ctest}" || true)
CPACK_BIN=$(command -v "${CPACK:-cpack}" || true)

usage() {
  echo "用法：$0 {configure|build|test|package|clean|accept}"
  echo "环境变量：BUILD_ROOT、INSTALL_PREFIX、SOURCE_DATE_EPOCH、CMAKE、NINJA、CTEST、CPACK"
  echo "配置转发：RYWIN_LLVM_ROOT、RYWIN_SYSROOT、RYWIN_GCC_VERSION"
}

require_cmake() {
  if [ -z "$CMAKE_BIN" ] || [ -z "$NINJA_BIN" ]; then
    echo "找不到 cmake 或 ninja，请设置 CMAKE、NINJA 或将其加入 PATH" >&2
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
for name in RYWIN_LLVM_ROOT RYWIN_SYSROOT RYWIN_GCC_VERSION; do
  if [ -n "${!name:-}" ]; then
    configure_args+=("-D$name=${!name}")
  fi
done
if [ -n "${SOURCE_DATE_EPOCH:-}" ]; then
  configure_args+=("-DSOURCE_DATE_EPOCH=$SOURCE_DATE_EPOCH")
fi

case "${1:-}" in
  configure)
    require_cmake
    "$CMAKE_BIN" "${configure_args[@]}"
    ;;
  build)
    require_cmake
    "$CMAKE_BIN" --build "$BUILD_ROOT"
    ;;
  test)
    require_cmake
    if [ -z "$CTEST_BIN" ]; then
      echo "找不到 ctest，请设置 CTEST 或将其加入 PATH" >&2
      exit 127
    fi
    "$CTEST_BIN" --test-dir "$BUILD_ROOT" --output-on-failure
    ;;
  package)
    require_cmake
    if [ -z "$CPACK_BIN" ]; then
      echo "找不到 cpack，请设置 CPACK 或将其加入 PATH" >&2
      exit 127
    fi
    (cd "$BUILD_ROOT" && "$CPACK_BIN" --config "$BUILD_ROOT/CPackConfig.cmake")
    ;;
  accept)
    require_cmake
    exec "$ROOT/测试/干净构建.sh"
    ;;
  clean)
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
