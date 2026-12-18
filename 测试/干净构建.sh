#!/bin/bash
# 隔离干净构建与同环境可复现验收。
# 在 构建/验收一 与 构建/验收二 两个独立目录依次执行
# configure/build/test/install/package，比较 DLL 与 ZIP 的 SHA256；
# 另外验证 DESTDIR 安装，并确认没有旧 msys-2.0 产物混入。
set -euo pipefail
export MSYSTEM=MSYS
export PATH=/mingw64/bin:/usr/bin:/bin:$PATH
unset MAKEFLAGS

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
CMAKE_DEFAULT="C:/tools/msys64/tmp/rysys-tools/cmake/bin/配置.exe"
NINJA_DEFAULT="C:/tools/msys64/tmp/rysys-tools/构建.exe"
[ -x "$CMAKE_DEFAULT" ] || CMAKE_DEFAULT=配置
[ -x "$NINJA_DEFAULT" ] || NINJA_DEFAULT=构建
CMAKE_BIN=${CMAKE:-$(command -v "$CMAKE_DEFAULT" || true)}
NINJA_BIN=${NINJA:-$(command -v "$NINJA_DEFAULT" || true)}
CTEST_BIN=${CTEST:-$(command -v ctest || true)}
CPACK_BIN=${CPACK:-$(command -v cpack || true)}
TAR_BIN=${TAR:-$(command -v tar || true)}
BASH_BIN=${BASH:-/bin/bash}

if [ -z "$CMAKE_BIN" ] || [ -z "$NINJA_BIN" ] || [ -z "$CTEST_BIN" ] || [ -z "$CPACK_BIN" ]; then
  echo "找不到 配置（CMake）/构建（Ninja）/测试（CTest）/打包（CPack），请设置 CMAKE/NINJA/CTEST/CPACK 或加入 PATH" >&2
  exit 127
fi
if [ -z "$TAR_BIN" ]; then
  TAR_BIN=/c/Windows/System32/tar.exe
fi
for name in RYWIN_LLVM_ROOT RYWIN_SYSROOT RYWIN_GCC_VERSION; do
  if [ -z "${!name:-}" ]; then
    echo "必须设置 $name（固定宿主工具位置，本脚本不内置机器相关默认值）" >&2
    exit 2
  fi
done

# 两个构建与打包阶段共用同一个时间戳。
if [ -z "${SOURCE_DATE_EPOCH:-}" ]; then
  SOURCE_DATE_EPOCH=$(git -C "$ROOT" log -1 --format=%ct 2>/dev/null || true)
  case "$SOURCE_DATE_EPOCH" in
    ''|*[!0-9]*) SOURCE_DATE_EPOCH=0 ;;
  esac
fi
export SOURCE_DATE_EPOCH
echo "SOURCE_DATE_EPOCH=$SOURCE_DATE_EPOCH"

# 验收期间隔离旧 autotools 构建树，结束后（含失败）恢复。
OLD_TREE="$ROOT/src/msys2-runtime/x86_64-pc-riyue"
BACKUP_TREE="$ROOT/src/msys2-runtime/.验收备份-x86_64-pc-riyue"
restore_old_tree() {
  if [ -d "$BACKUP_TREE" ] && [ ! -e "$OLD_TREE" ]; then
    mv "$BACKUP_TREE" "$OLD_TREE"
  fi
}
trap restore_old_tree EXIT
if [ -d "$OLD_TREE" ]; then
  if [ -e "$BACKUP_TREE" ]; then
    echo "备份目录已存在，请先处理后重试：$BACKUP_TREE" >&2
    exit 1
  fi
  mv "$OLD_TREE" "$BACKUP_TREE"
  echo "已隔离旧构建树：$OLD_TREE"
fi

运行() {
  local log=$1
  shift
  if ! "$@" >"$log" 2>&1; then
    echo "步骤失败：$*" >&2
    echo "日志尾部（$log）：" >&2
    tail -n 40 "$log" >&2 || true
    exit 1
  fi
}

HASH_DLL_ONE=
HASH_DLL_TWO=
HASH_ZIP_ONE=
HASH_ZIP_TWO=
ZIP_ONE=

构建变体() {
  local name=$1
  case "$name" in
    验收一|验收二) ;;
    *) echo "内部错误：未知构建变体 $name" >&2; exit 1 ;;
  esac
  local build="$ROOT/构建/$name"
  if [ -e "$build" ]; then
    rm -rf -- "$build"
  fi
  mkdir -p "$build/日志"
  local build_win
  build_win=$(cygpath -m "$build")
  echo "==== 构建 $name：$build ===="

  # CMake/CPack 是原生 Windows 程序，统一传 Windows 风格路径。
  local args=(
    -S "$(cygpath -m "$ROOT")"
    -B "$build_win"
    -G Ninja
    -DCMAKE_MAKE_PROGRAM="$NINJA_BIN"
    -D构建根目录="$build_win"
    -DCMAKE_INSTALL_PREFIX="$build_win/安装"
    -DLLVM根目录="$RYWIN_LLVM_ROOT"
    -D系统根目录="$RYWIN_SYSROOT"
    -DGCC版本="$RYWIN_GCC_VERSION"
    -D构建时间戳="$SOURCE_DATE_EPOCH"
  )
  运行 "$build/日志/configure.log" "$CMAKE_BIN" "${args[@]}"
  运行 "$build/日志/build.log" "$CMAKE_BIN" --build "$build_win"
  运行 "$build/日志/test.log" "$CTEST_BIN" --test-dir "$build_win" --output-on-failure
  运行 "$build/日志/install.log" "$CMAKE_BIN" --install "$build_win"
  运行 "$build/日志/package.log" "$CPACK_BIN" --config "$build_win/CPackConfig.cmake" -B "$build_win/发行"

  local zip
  zip=$(ls -1 "$build/发行"/*.zip | head -n 1)
  if [ -z "$zip" ]; then
    echo "没有生成 ZIP：$build/发行" >&2
    exit 1
  fi

  # 解压到隔离目录，确认单一顶层目录并运行冒烟。
  local unpack="$build/解压"
  mkdir -p "$unpack"
  运行 "$build/日志/unzip.log" "$TAR_BIN" -xf "$zip" -C "$unpack"
  local top
  top=$(ls -1 "$unpack")
  if [ "$(printf '%s\n' "$top" | wc -l)" -ne 1 ] || [ ! -d "$unpack/$top/bin" ]; then
    echo "ZIP 结构不符合单顶层目录：$top" >&2
    exit 1
  fi
  运行 "$build/日志/smoke.log" "$BASH_BIN" "$ROOT/测试/运行时冒烟.sh" "$unpack/$top/bin"

  # 不允许旧 msys-2.0 产物出现在构建树或安装目录，也不允许 DLL 引用它。
  if find "$build" "$build/安装" \( -name 'msys-2.0.dll' -o -name 'libmsys-2.0.a' \) -print -quit | grep -q .; then
    echo "发现旧 msys-2.0 产物：$name" >&2
    exit 1
  fi
  if grep -a -q 'msys-2\.0' "$build/runtime/新日月.dll"; then
    echo "新日月.dll 仍引用 msys-2.0：$name" >&2
    exit 1
  fi

  local dll_hash zip_hash
  dll_hash=$(sha256sum "$build/runtime/新日月.dll" | cut -d' ' -f1)
  zip_hash=$(sha256sum "$zip" | cut -d' ' -f1)
  {
    echo "新日月.dll $dll_hash"
    echo "$(basename "$zip") $zip_hash"
  } > "$build/日志/hash.txt"
  echo "DLL SHA256: $dll_hash"
  echo "ZIP SHA256: $zip_hash"

  if [ "$name" = "验收一" ]; then
    HASH_DLL_ONE=$dll_hash
    HASH_ZIP_ONE=$zip_hash
    ZIP_ONE=$zip
  else
    HASH_DLL_TWO=$dll_hash
    HASH_ZIP_TWO=$zip_hash
  fi
}

构建变体 验收一
构建变体 验收二

STAGE="$ROOT/构建/暂存"
if [ -e "$STAGE" ]; then
  rm -rf -- "$STAGE"
fi
STAGE_WIN=$(cygpath -m "$STAGE")
运行 "$ROOT/构建/验收一/日志/destdir.log" \
  env DESTDIR="$STAGE_WIN" "$CMAKE_BIN" --install "$(cygpath -m "$ROOT/构建/验收一")"
if find "$STAGE" -name '新日月.dll' -type f -print -quit | grep -q .; then
  echo "DESTDIR 安装已验证：$STAGE"
else
  echo "DESTDIR 暂存目录缺少新日月.dll：$STAGE" >&2
  exit 1
fi
if grep -a -q '暂存' "$ZIP_ONE"; then
  echo "ZIP 包内包含 DESTDIR 暂存路径" >&2
  exit 1
fi

FAIL=0
if [ "$HASH_DLL_ONE" != "$HASH_DLL_TWO" ]; then
  echo "不可复现：两次构建的 新日月.dll 不同" >&2
  echo "  验收一：$HASH_DLL_ONE" >&2
  echo "  验收二：$HASH_DLL_TWO" >&2
  FAIL=1
else
  echo "一致：新日月.dll $HASH_DLL_ONE"
fi
if [ "$HASH_ZIP_ONE" != "$HASH_ZIP_TWO" ]; then
  echo "不可复现：两次构建的 ZIP 不同" >&2
  echo "  验收一：$HASH_ZIP_ONE" >&2
  echo "  验收二：$HASH_ZIP_TWO" >&2
  FAIL=1
else
  echo "一致：ZIP $HASH_ZIP_ONE"
fi
exit "$FAIL"
