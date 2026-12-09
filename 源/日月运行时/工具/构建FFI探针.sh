#!/bin/bash
# 构建垫片 DLL，并用日月编译器编译/运行 FFI 桥接探针。
# 用法：bash 源/日月运行时/工具/构建FFI探针.sh
# 可用 RIYUE_COMPILER 覆盖日月编译器路径。
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)
WINROOT=$(cd "$ROOT" && pwd -W)
LLVM=${RYWIN_LLVM_ROOT:-/d/src/riyue/llvm/llvm-build}
RIYUE=${RIYUE_COMPILER:-/d/src/riyue/riyue/日月.exe}

export PATH="$LLVM/bin:/c/tools/msys64/mingw64/bin:/usr/bin:/bin:$PATH"
export MSYS2_ARG_CONV_EXCL='*'

cd "$ROOT"
mkdir -p build-shim

bash 源/日月运行时/工具/构建垫片.sh > 构建/垫片构建.log 2>&1

# 日月编译器要回自己的目录找 源/运行时/运行时辅助.o；把源码复制到 ASCII 路径再编译。
cp 测试/ryrt_ffi_probe.心 build-shim/ffi_probe.心
(
    cd "$(dirname "$RIYUE")"
    "$RIYUE" "$WINROOT/build-shim/ffi_probe.心" "$WINROOT/build-shim/shim_probe.exe"
) > build-shim/ffi_compile.log 2>&1

./build-shim/shim_probe.exe > build-shim/ffi_run.log 2>&1

cat build-shim/ffi_run.log

grep -q '^hello$' build-shim/ffi_run.log
grep -q '^2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824$' build-shim/ffi_run.log
grep -q '^7$' build-shim/ffi_run.log
grep -q '^0$' build-shim/ffi_run.log
echo "FFI 探针通过"
