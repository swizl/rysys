#!/bin/sh
# 构建 Linux 原生 musl（日月中文布局）——Linux 原生后端专用源码 src/musl-linux(1.2.6)。
#
# 为什么与 Windows PE 后端是两棵 musl 源码：
#   * src/musl（上游 1.2.5，未改动）被 src/musl-rywin 交叉编译为 Windows PE 运行时，
#     已通过 P1-2 双独立干净构建逐字节复现验收，不能贸然升级/改动；
#   * src/musl-linux（上游 1.2.6，由 AlpineCN 实机验证的 muslcn 清洗还原）用于
#     Linux 原生静态/动态栈。1.2.5 与 Alpine gcc15 存在 syscall_arg_t 头兼容问题，
#     1.2.6 已修复且为实机 /本干 使用版本。两者同源上游、各自稳定，共享同一套
#     中文布局映射 工具/中文布局映射.sh。
#
# 中文路径不固化在源码里：本脚本在“可写副本”施加 sed 覆盖，绝不修改源树。
#
# 产物：$RY_OUT（默认 /tmp/ry-linux/musl-out）下
#   库房/libc.a、crt*.o、ld-musl-x86_64.so.1、libc.so 链接；
#   资源/include、资源/lib 开发文件。
#
# 用法：
#   sh 工具/构建Linux原生栈-wsl.sh [--out DIR] [--jobs N] [--keep-tree]
set -eu

# ---- 定位仓库根与映射（BusyBox ash 兼容）----
SCRIPT_DIR=`dirname -- "$0"`
SCRIPT_DIR=`cd "$SCRIPT_DIR" && pwd`
REPO_ROOT=`cd "$SCRIPT_DIR/.." && pwd`
# shellcheck disable=SC1091
. "$SCRIPT_DIR/中文布局映射.sh"

OUT=/tmp/ry-linux/musl-out
JOBS=$(nproc 2>/dev/null || echo 2)
KEEP_TREE=0
# 可重定位工具链根：AlpineCN 实机把 gcc 私有库(crtbegin/libgcc)与 binutils 放在
# 中文 VM 根内（/构建/vmroot/资源/...），宿主 /usr/bin/gcc 缺这些文件。
# 留空则自动探测常见位置；标准 Alpine 环境（apk add build-base）无需设置。
TOOLROOT="${RY_TOOLROOT:-}"
while [ $# -gt 0 ]; do
    case "$1" in
        --out) OUT="$2"; shift 2 ;;
        --jobs) JOBS="$2"; shift 2 ;;
        --toolroot) TOOLROOT="$2"; shift 2 ;;
        --keep-tree) KEEP_TREE=1; shift ;;
        *) echo "未知参数: $1" >&2; exit 2 ;;
    esac
done

# 自动探测可用的 gcc 私有库目录（含 crtbeginS.o 与 libgcc.a）
GCC_B=""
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
    [ -d "$TOOLROOT/资源/x86_64-alpine-linux-musl/bin" ] && GCC_B="$TOOLROOT/资源/x86_64-alpine-linux-musl/bin"
    echo "==> 使用可重定位工具链: TOOLROOT=$TOOLROOT GCC_L=$GCC_L"
fi
# 组装给 musl configure 的编译/链接标志
TC_CFLAGS=""
TC_LDFLAGS=""
if [ -n "$GCC_L" ]; then
    TC_CFLAGS="-B$GCC_L"
    TC_LDFLAGS="-B$GCC_L -L$GCC_L"
    [ -n "$GCC_B" ] && TC_LDFLAGS="$TC_LDFLAGS -B$GCC_B"
    # crt 对象与目标 libc 同在 库房
    TC_LDFLAGS="$TC_LDFLAGS -L$TOOLROOT/$RY_MUSL_SYSLIBDIR"
fi

MUSL_SRC="$REPO_ROOT/src/musl-linux"
BUILD="$OUT/build-musl"
DEST="$OUT/dest"

[ -f "$MUSL_SRC/configure" ] || { echo "缺少 musl 源码: $MUSL_SRC" >&2; exit 1; }
command -v gcc >/dev/null 2>&1 || { echo "需要 gcc（AlpineCN: setup 本干 或 apk add build-base）" >&2; exit 1; }

echo "==> [1/5] 准备可写 musl 副本（源树保持只读）: $BUILD"
rm -rf "$BUILD" "$DEST"
mkdir -p "$BUILD" "$DEST"
# musl 支持 out-of-tree configure：直接在 BUILD 内调用源 configure，对象落在 BUILD。
# 但 paths.h 等是“源文件”，out-of-tree 编译仍引用 $MUSL_SRC 下的，无法注入中文路径。
# 因此复制一份源码到 BUILD/src（体积小），在副本内改。
cp -a "$MUSL_SRC/." "$BUILD/"

echo "==> [2/5] 施加中文路径覆盖（映射驱动）"
cd "$BUILD"

# include/paths.h：默认 PATH / shell / 各类状态目录
# 用 | 作 sed 分隔符（路径含 /），中文为 UTF-8 字面量，BusyBox/GNU sed 均按字节处理。
sed -i \
    -e "s|#define[[:space:]]*_PATH_DEFPATH[[:space:]]*\"/usr/local/bin:/bin:/usr/bin\"|#define\t_PATH_DEFPATH \"$RY_PATH_DEFPATH\"|" \
    -e "s|#define[[:space:]]*_PATH_STDPATH[[:space:]]*\"/bin:/usr/bin:/sbin:/usr/sbin\"|#define\t_PATH_STDPATH \"$RY_PATH_DEFPATH\"|" \
    -e "s|#define[[:space:]]*_PATH_BSHELL[[:space:]]*\"/bin/sh\"|#define\t_PATH_BSHELL\t\"$RY_PATH_SHELL\"|" \
    -e "s|#define[[:space:]]*_PATH_LASTLOG[[:space:]]*\"/var/log/lastlog\"|#define\t_PATH_LASTLOG\t\"/$RY_D_VAR/log/lastlog\"|" \
    -e "s|#define[[:space:]]*_PATH_MAILDIR[[:space:]]*\"/var/mail\"|#define\t_PATH_MAILDIR\t\"/$RY_D_VAR/mail\"|" \
    -e "s|#define[[:space:]]*_PATH_MAN[[:space:]]*\"/usr/share/man\"|#define\t_PATH_MAN\t\"/$RY_MUSL_PREFIX/share/man\"|" \
    -e "s|#define[[:space:]]*_PATH_SENDMAIL[[:space:]]*\"/usr/sbin/sendmail\"|#define\t_PATH_SENDMAIL\t\"/$RY_MUSL_PREFIX/sbin/sendmail\"|" \
    -e "s|#define[[:space:]]*_PATH_VI[[:space:]]*\"/usr/bin/vi\"|#define\t_PATH_VI\t\"/$RY_MUSL_PREFIX/bin/vi\"|" \
    -e "s|#define[[:space:]]*_PATH_VARDB[[:space:]]*\"/var/lib/misc/\"|#define\t_PATH_VARDB\t\"/$RY_D_VAR/lib/misc/\"|" \
    -e "s|#define[[:space:]]*_PATH_VARRUN[[:space:]]*\"/var/run/\"|#define\t_PATH_VARRUN\t\"/$RY_D_VAR/run/\"|" \
    -e "s|#define[[:space:]]*_PATH_VARTMP[[:space:]]*\"/var/tmp/\"|#define\t_PATH_VARTMP\t\"/$RY_D_VAR/tmp/\"|" \
    include/paths.h

# src/process/execvp.c：execvp 找不到 PATH 时的兜底路径（musl 1.2.5 为 /usr/local/bin:/bin:/usr/bin）
sed -i \
    -e "s|\"/usr/local/bin:/bin:/usr/bin\"|\"$RY_PATH_DEFPATH\"|" \
    -e "s|\"/bin:/usr/bin\"|\"$RY_PATH_DEFPATH\"|" \
    -e "s|\"/bin:/usr/bin:/sbin:/usr/sbin\"|\"$RY_PATH_DEFPATH\"|" \
    src/process/execvp.c

# src/time/__tz.c：时区文件搜索路径首项注入中文 prefix
sed -i \
    -e "s|\"/usr/share/zoneinfo/|\"$RY_PATH_ZONEINFO|g" \
    src/time/__tz.c

# 校验覆盖确实命中（防止上游版本变动导致静默失效）
grep -q "$RY_PATH_SHELL" include/paths.h || { echo "paths.h 覆盖失败：_PATH_BSHELL 未命中" >&2; exit 1; }
grep -q "$RY_PATH_DEFPATH" src/process/execvp.c || { echo "execvp.c 覆盖失败" >&2; exit 1; }
grep -q "$RY_MUSL_PREFIX/share/zoneinfo" src/time/__tz.c || { echo "__tz.c 覆盖失败" >&2; exit 1; }
echo "    中文路径覆盖已命中 paths.h / execvp.c / __tz.c"

echo "==> [3/5] configure（prefix=/$RY_MUSL_PREFIX libdir=/$RY_MUSL_LIBDIR syslibdir=/$RY_MUSL_SYSLIBDIR）"
# 注意：musl configure 会把 CFLAGS/LDFLAGS 写入 config.mak；`-B` 同时放 CFLAGS
# 与 LDFLAGS，保证编译期找 crt 头、链接期找 crtbegin/libgcc。
# LIBCC 给绝对路径：musl 链接 libc.so 用 -nodefaultlibs，仅靠 -L/-lgcc 在这个
# 工具链被拆分迁移的环境里可能解析不到含 __muldc3 的 libgcc.a。
LIBCC_ARG=""
if [ -n "$GCC_L" ] && [ -f "$GCC_L/libgcc.a" ]; then
    LIBCC_ARG="$GCC_L/libgcc.a"
    [ -f "$GCC_L/libgcc_eh.a" ] && LIBCC_ARG="$LIBCC_ARG $GCC_L/libgcc_eh.a"
fi
./configure \
    --prefix="/$RY_MUSL_PREFIX" \
    --libdir="/$RY_MUSL_LIBDIR" \
    --syslibdir="/$RY_MUSL_SYSLIBDIR" \
    CC=gcc \
    CFLAGS="-O2 -pipe $TC_CFLAGS" \
    LDFLAGS="$TC_LDFLAGS" \
    ${LIBCC_ARG:+LIBCC="$LIBCC_ARG"} >"$OUT-configure.log" 2>&1 || {
        echo "configure 失败，见 $OUT-configure.log" >&2; tail -30 "$OUT-configure.log" >&2; exit 1; }

echo "==> [4/5] make -j$JOBS"
make -j"$JOBS" >"$OUT-build.log" 2>&1 || {
    echo "musl 构建失败，见 $OUT-build.log" >&2; tail -40 "$OUT-build.log" >&2; exit 1; }

echo "==> [5/5] make install DESTDIR=$DEST"
make install DESTDIR="$DEST" >"$OUT-install.log" 2>&1 || {
    echo "install 失败，见 $OUT-install.log" >&2; tail -30 "$OUT-install.log" >&2; exit 1; }

# 记录本次构建的来源与布局，便于复现/审计
{
    echo "source=$MUSL_SRC"
    echo "musl_version=$(cat "$MUSL_SRC/VERSION" 2>/dev/null)"
    echo "prefix=/$RY_MUSL_PREFIX"
    echo "libdir=/$RY_MUSL_LIBDIR"
    echo "syslibdir=/$RY_MUSL_SYSLIBDIR"
    echo "built_at_utc=$(date -u +%Y-%m-%dT%H:%M:%SZ)"
    echo "jobs=$JOBS"
} > "$DEST/构建信息.txt"

[ "$KEEP_TREE" -eq 1 ] || rm -rf "$BUILD"

echo
echo "==> musl 原生栈完成：$DEST"
find "$DEST" -maxdepth 3 -name 'libc.a' -o -maxdepth 3 -name 'ld-musl-*.so.1' 2>/dev/null | sed 's/^/    /'
