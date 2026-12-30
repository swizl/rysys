#!/bin/sh
# 构建日月编译器依赖的 LLVM 23 开发树（头文件 + 组件静态库 + llvm-config + 工具）
#
# 背景：riyue 编译器 Makefile 需要 `llvm-config --libs core orcjit native
# nativecodegen mcparser option target analysis ...` 与完整 llvm/IR 头文件。
# AlpineCN 现存的 /src/llvm23 是 Windows 运行时构建用的精简安装（缺头文件、
# 缺 OrcJIT/MCJIT 等组件、targets 仅 X86），不能直接用于编译 riyue；本脚本以
# 独立前缀重建一棵 dev 树，不覆盖 /src/llvm23。
#
# 实机踩坑（均已固化进本脚本）：
#   1) 源码树被中文化（模块文件为 .配置脚本），系统 CMake 4.3 会以
#      export(FILE) 扩展名规则拒绝；优先用 /构建/rymb/构建器/bin/构建器；
#   2) 用 clang（默认 /src/llvm23/bin/clang++）而非 gcc 作宿主编译器；
#   3) 宿主 gcc 私有库被迁到 /构建/vmroot，需 LIBRARY_PATH/COMPILER_PATH 指向
#      其 15.2.0 目录，并用 CPLUS_INCLUDE_PATH 补标准 C++ 头目录；
#   4) third-party/benchmark 的 export(FILE ... .cmake) 需改成 .配置脚本
#      （幂等修补，已改过则跳过）；
#   5) /src/llvm23/bin/clang 默认三元组是 x86_64-unknown-linux-gnu，链接产物
#      解释器写成 /lib64/ld-linux-x86-64.so.2（AlpineCN 无此文件，运行报
#      "not found"）；必须加 --target=x86_64-alpine-linux-musl 让 clang 选
#      /lib/ld-musl-x86_64.so.1 与 /usr/lib 的 musl crt/libc。
#
# 用法：
#   sh 工具/构建LLVM开发树-wsl.sh [--out DIR] [--build DIR] [--jobs N]
#                                 [--targets "X86"] [--llvm-src DIR]
#                                 [--clang-bin DIR] [--toolroot DIR]
set -eu

SCRIPT_DIR=`dirname -- "$0"`
if [ ! -f "$SCRIPT_DIR/中文布局映射.sh" ] && [ -n "${BASH_SOURCE:-}" ]; then
    SCRIPT_DIR=`dirname -- "$BASH_SOURCE"`
fi
if [ ! -f "$SCRIPT_DIR/中文布局映射.sh" ]; then
    for cand in /mnt/c/src/wsl/rysys/工具 "$(pwd)/工具" "$(pwd)/rysys/工具"; do
        [ -f "$cand/中文布局映射.sh" ] && SCRIPT_DIR="$cand" && break
    done
fi
SCRIPT_DIR=`cd "$SCRIPT_DIR" && pwd`
REPO_ROOT=`cd "$SCRIPT_DIR/.." && pwd`

LLVM_SRC=/构建/llvm-project/llvm
OUT=/src/llvm23-dev
BUILD=/src/llvm23-cn-build
JOBS=$(nproc 2>/dev/null || echo 4)
TARGETS="X86"
CLANG_BIN=/src/llvm23/bin
TOOLROOT="${RY_TOOLROOT:-}"

while [ $# -gt 0 ]; do
    case "$1" in
        --out) OUT="$2"; shift 2 ;;
        --build) BUILD="$2"; shift 2 ;;
        --jobs) JOBS="$2"; shift 2 ;;
        --targets) TARGETS="$2"; shift 2 ;;
        --llvm-src) LLVM_SRC="$2"; shift 2 ;;
        --clang-bin) CLANG_BIN="$2"; shift 2 ;;
        --toolroot) TOOLROOT="$2"; shift 2 ;;
        -h|--help) sed -n '2,28p' "$0"; exit 0 ;;
        *) echo "未知参数: $1" >&2; exit 2 ;;
    esac
done

[ -f "$LLVM_SRC/CMakeLists.txt" ] || { echo "缺少 LLVM 源码: $LLVM_SRC" >&2; exit 1; }
[ -x "$CLANG_BIN/clang++" ] || { echo "缺少 clang++: $CLANG_BIN/clang++" >&2; exit 1; }

# 中文化 CMake 优先（源码树模块为 .配置脚本）
if [ -x /构建/rymb/构建器/bin/构建器 ]; then
    CMAKE=/构建/rymb/构建器/bin/构建器
elif command -v cmake >/dev/null 2>&1; then
    CMAKE=`command -v cmake`
else
    echo "找不到 cmake（需要 /构建/rymb/构建器/bin/构建器 或系统 cmake）" >&2
    exit 1
fi

# 探测 gcc 私有库目录（crtbeginS.o / libgcc.a）
GCC_L=""
if [ -z "$TOOLROOT" ]; then
    for cand in /构建/vmroot /本干/vmroot /vmroot; do
        if [ -f "$cand/资源/库房/gcc/x86_64-alpine-linux-musl/15.2.0/libgcc.a" ]; then
            TOOLROOT="$cand"; break
        fi
    done
fi
if [ -n "$TOOLROOT" ]; then
    for v in "$TOOLROOT"/资源/库房/gcc/x86_64-*/*; do
        [ -f "$v/libgcc.a" ] && GCC_L="$v" && break
    done
fi
if [ -n "$GCC_L" ]; then
    export LIBRARY_PATH="$GCC_L${LIBRARY_PATH:+:$LIBRARY_PATH}"
    export COMPILER_PATH="$GCC_L${COMPILER_PATH:+:$COMPILER_PATH}"
fi
# clang 探测 GCC 安装时找不到被迁走的 libstdc++ 头：显式补标准 C++ 头目录
if [ -d /usr/include/c++/15.2.0 ]; then
    CXX_INC=/usr/include/c++/15.2.0
    if [ -d /usr/include/c++/15.2.0/x86_64-alpine-linux-musl ]; then
        CXX_INC="$CXX_INC:/usr/include/c++/15.2.0/x86_64-alpine-linux-musl"
    fi
    export CPLUS_INCLUDE_PATH="$CXX_INC${CPLUS_INCLUDE_PATH:+:$CPLUS_INCLUDE_PATH}"
fi

echo "==> LLVM 开发树构建"
echo "    源码: $LLVM_SRC"
echo "    构建: $BUILD"
echo "    产物: $OUT"
echo "    CMake: $CMAKE"
echo "    目标: $TARGETS  clang: $CLANG_BIN/clang++"

# 幂等修补 third-party/benchmark 的导出扩展名（.cmake -> .配置脚本）
BENCH_CML="$LLVM_SRC/../third-party/benchmark/src/构建清单.txt"
if [ -f "$BENCH_CML" ] && grep -q 'targets_export_name}\.cmake' "$BENCH_CML"; then
    echo "==> 修补 benchmark 导出扩展名: $BENCH_CML"
    sed -i 's|FILE ${generated_dir}/${targets_export_name}\.cmake|FILE ${generated_dir}/${targets_export_name}.配置脚本|' "$BENCH_CML"
fi

echo "==> [1/3] 配置（Unix Makefiles）"
rm -rf "$BUILD"
mkdir -p "$BUILD"
# clang 默认三元组 x86_64-unknown-linux-gnu 会链接 glibc 解释器，AlpineCN 无法执行；
# 显式指定 alpine musl 三元组（对应 /lib/ld-musl-x86_64.so.1）。
MUSL_TARGET=x86_64-alpine-linux-musl
"$CMAKE" -G "Unix Makefiles" -S "$LLVM_SRC" -B "$BUILD" \
    -DCMAKE_C_COMPILER="$CLANG_BIN/clang" \
    -DCMAKE_CXX_COMPILER="$CLANG_BIN/clang++" \
    -DCMAKE_C_FLAGS="--target=$MUSL_TARGET" \
    -DCMAKE_CXX_FLAGS="--target=$MUSL_TARGET" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$OUT" \
    -DLLVM_TARGETS_TO_BUILD="$TARGETS" \
    -DLLVM_ENABLE_RTTI=ON \
    -DLLVM_ENABLE_EH=ON \
    -DLLVM_BUILD_LLVM_DYLIB=OFF \
    -DLLVM_INCLUDE_TESTS=OFF \
    -DLLVM_INCLUDE_EXAMPLES=OFF \
    -DLLVM_INCLUDE_DOCS=OFF \
    -DLLVM_ENABLE_ZLIB=OFF \
    -DLLVM_ENABLE_ZSTD=OFF \
    -DLLVM_ENABLE_LIBXML2=OFF \
    -DLLVM_ENABLE_LIBEDIT=OFF \
    > "$BUILD.configure.log" 2>&1 || {
        echo "配置失败，见 $BUILD.configure.log" >&2
        tail -20 "$BUILD.configure.log" >&2
        exit 1; }
echo "    配置完成"

echo "==> [2/3] 构建并安装（make -j$JOBS install）"
make -C "$BUILD" -j"$JOBS" install > "$BUILD.build.log" 2>&1 || {
    echo "构建失败，见 $BUILD.build.log" >&2
    tail -30 "$BUILD.build.log" >&2
    exit 1; }
echo "    构建安装完成"

echo "==> [3/3] 补齐工具链入口并校验"
# riyue 运行期从工具链前缀调用 clang / ld.lld / wasm-ld；llvm 子项目安装不含它们，
# 从既有 LLVM 安装（默认 /src/llvm23/bin）建同名符号链接补齐（同版本 23）。
for tool in clang clang++ ld.lld wasm-ld; do
    if [ ! -e "$OUT/bin/$tool" ] && [ -e "$CLANG_BIN/$tool" ]; then
        ln -sf "$CLANG_BIN/$tool" "$OUT/bin/$tool"
        echo "    符号链接: $OUT/bin/$tool -> $CLANG_BIN/$tool"
    fi
done

"$OUT/bin/llvm-config" --version
"$OUT/bin/llvm-config" --targets-built
"$OUT/bin/llvm-config" --libs core orcjit native nativecodegen > /dev/null || {
    echo "错误: llvm-config 组件库不完整" >&2; exit 1; }
[ -f "$OUT/include/llvm/IR/Module.h" ] || { echo "错误: 缺 llvm/IR 头文件" >&2; exit 1; }
echo "==> LLVM 开发树就绪: $OUT"
