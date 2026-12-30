#!/bin/sh
# 构建日月编译器（Linux x86_64）——用 LLVM 开发树编译 riyue 的 C++ 引导种子
#
# 上游：swizl/riyue（默认 ../riyue，可用 --riyue 指定；不修改上游源码树）
# 依赖：LLVM 开发树（默认 /src/llvm23-dev，由 工具/构建LLVM开发树-wsl.sh 产出）
#
# 已知约束（P0 基线 + 源码实测）：
#   * riyue 的 Linux 分支硬编码工具链前缀 /mnt/d/src/riyue/rylang/llvm/llvm-build-linux
#     （Makefile、源/后端/代码生成器_内部.h 工具链目录()、自举/主入口.心）。
#     本脚本建立兼容符号链接指向 LLVM 开发树，不改上游源码；后续应向上游提
#     RY_LLVM_BIN 环境变量补丁。
#   * Makefile 的 LLVM_LIBS 默认包含 aarch64 webassembly；当 LLVM 只建了 X86 时
#     命令行覆盖 LLVM_LIBS（第一里程碑只验 x86_64 宿主）。
#   * 运行时对象 源/运行时/运行时辅助.o 必须随编译器分发（代码生成器按
#     <exe目录>/源/运行时/运行时辅助.o 查找），故安装到 <bin>/源/运行时/。
#
# 用法：
#   sh 工具/构建日月编译器-linux.sh [--riyue DIR] [--llvm DIR] [--out DIR]
#                                   [--jobs N] [--selfhost] [--keep-tree]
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

RIYUE_SRC=`cd "$REPO_ROOT/.." 2>/dev/null && pwd`/riyue
LLVM=/src/llvm23-dev
OUT=/tmp/ry-linux/riyue-out
WORK=/tmp/ry-riyue
JOBS=$(nproc 2>/dev/null || echo 4)
SELFHOST=0
KEEP_TREE=0

while [ $# -gt 0 ]; do
    case "$1" in
        --riyue) RIYUE_SRC="$2"; shift 2 ;;
        --llvm) LLVM="$2"; shift 2 ;;
        --out) OUT="$2"; shift 2 ;;
        --work) WORK="$2"; shift 2 ;;
        --jobs) JOBS="$2"; shift 2 ;;
        --selfhost) SELFHOST=1; shift ;;
        --keep-tree) KEEP_TREE=1; shift ;;
        -h|--help) sed -n '2,27p' "$0"; exit 0 ;;
        *) echo "未知参数: $1" >&2; exit 2 ;;
    esac
done

[ -f "$RIYUE_SRC/Makefile" ] || { echo "缺少 riyue 源码: $RIYUE_SRC" >&2; exit 1; }
[ -x "$LLVM/bin/llvm-config" ] || {
    echo "缺少 LLVM 开发树: $LLVM/bin/llvm-config（先跑 工具/构建LLVM开发树-wsl.sh）" >&2
    exit 1; }

echo "==> 日月编译器（Linux）构建"
echo "    riyue: $RIYUE_SRC"
echo "    LLVM : $LLVM"
echo "    工作 : $WORK"
echo "    产物 : $OUT"

BUILD="$WORK/build"
echo "==> [1/4] 准备可写源码副本（源树保持只读）: $BUILD"
rm -rf "$WORK"
mkdir -p "$BUILD"
tar cf - -C "$RIYUE_SRC" --exclude='./.git' . | tar xf - -C "$BUILD"

echo "==> [2/4] 建立工具链兼容链接（riyue 硬编码路径）"
# 上游代码生成器在 Linux 上固定调用 /mnt/d/src/riyue/rylang/llvm/llvm-build-linux/bin/
TC_LINK=/mnt/d/src/riyue/rylang/llvm/llvm-build-linux
if [ ! -e "$TC_LINK" ]; then
    mkdir -p "`dirname "$TC_LINK"`"
    ln -s "$LLVM" "$TC_LINK"
    echo "    $TC_LINK -> $LLVM"
else
    echo "    已存在: $TC_LINK"
fi

echo "==> [3/4] 编译引导种子（make 引导）"
# 按 LLVM 实际构建的目标裁剪组件（默认 Makefile 写死要 aarch64 webassembly）
LLVM_TARGETS=`"$LLVM/bin/llvm-config" --targets-built 2>/dev/null || echo X86`
LIBS_ARGS="core orcjit native nativecodegen mcparser option target analysis"
case "$LLVM_TARGETS" in *AArch64*) LIBS_ARGS="$LIBS_ARGS aarch64" ;; esac
case "$LLVM_TARGETS" in *WebAssembly*) LIBS_ARGS="$LIBS_ARGS webassembly" ;; esac
LLVM_LIBS=`"$LLVM/bin/llvm-config" --libs $LIBS_ARGS`
echo "    LLVM 目标: $LLVM_TARGETS"

make -C "$BUILD" -j"$JOBS" \
    LLVM_CONFIG="$LLVM/bin/llvm-config" \
    CXX="$LLVM/bin/clang++" \
    CC="$LLVM/bin/clang" \
    LLVM_LIBS="$LLVM_LIBS" \
    引导 > "$WORK.build.log" 2>&1 || {
        echo "构建失败，见 $WORK.build.log" >&2
        tail -30 "$WORK.build.log" >&2
        exit 1; }
[ -x "$BUILD/引导.exe" ] || { echo "未生成引导种子: $BUILD/引导.exe" >&2; exit 1; }
echo "    引导种子: $BUILD/引导.exe"

if [ "$SELFHOST" = "1" ]; then
    echo "==> [3b/4] 自举（make 日月.exe）"
    make -C "$BUILD" -j"$JOBS" \
        LLVM_CONFIG="$LLVM/bin/llvm-config" \
        CXX="$LLVM/bin/clang++" \
        CC="$LLVM/bin/clang" \
        LLVM_LIBS="$LLVM_LIBS" \
        日月.exe > "$WORK.selfhost.log" 2>&1 || {
            echo "自举失败，见 $WORK.selfhost.log" >&2
            tail -30 "$WORK.selfhost.log" >&2
            exit 1; }
    echo "    自举编译器: $BUILD/日月.exe"
fi

echo "==> [4/4] 安装产物"
mkdir -p "$OUT/bin/源/运行时"
cp "$BUILD/引导.exe" "$OUT/bin/引导"
if [ -f "$BUILD/日月.exe" ]; then
    cp "$BUILD/日月.exe" "$OUT/bin/日月"
fi
cp "$BUILD/源/运行时/运行时辅助.o" "$OUT/bin/源/运行时/"
if [ -f "$BUILD/源/运行时/运行时辅助.c" ]; then
    cp "$BUILD/源/运行时/运行时辅助.c" "$OUT/bin/源/运行时/"
fi
if [ -f "$BUILD/源/运行时/运行时辅助.h" ]; then
    cp "$BUILD/源/运行时/运行时辅助.h" "$OUT/bin/源/运行时/"
fi

file "$OUT/bin/引导" 2>/dev/null || true
[ "$KEEP_TREE" -eq 1 ] || rm -rf "$WORK/build"
echo "==> 日月编译器（Linux）完成: $OUT"
