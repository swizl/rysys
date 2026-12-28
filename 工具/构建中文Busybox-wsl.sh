#!/bin/sh
# 构建中文 busybox（多合一）——源码与中文别名/CJK 增强全部在 rysys/src/busybox。
#
# 与 AlpineCN 实机 /本干/busybox-cn 同一棵已验证源码（busybox 1.38.0 + 本地汉化）：
#   * include/applet_cn.h：412 条「中文命令名 -> 英文 applet」映射；
#   * libbb/appletlib.c：find_applet_by_name() 前加 applet_cn_lookup()，
#     并把中文主名「多合一」识别为 busybox 自身；
#   * coreutils/wc.c 等：UTF-8/CJK 宽字符统计等增强。
#
# 默认静态链接（CONFIG_STATIC=y），产物可直接放进中文 rootfs，不依赖目标根内的库。
# 若提供 --musl-dest（即 构建Linux原生栈-wsl.sh 的 DEST），则改用该 musl 做静态链接，
# 实现「musl + busybox 同一套中文源码/布局」的完全自举；否则用本机 gcc+glibc 静态。
#
# 用法：
#   sh 工具/构建中文Busybox-wsl.sh [--musl-dest DIR] [--out DIR] [--jobs N] [--keep-tree]
set -eu

SCRIPT_DIR=`dirname -- "$0"`
# 经 `sh -c "<脚本>"` 之类调用时 $0 可能不是脚本路径；用 BASH_SOURCE 兜底，
# 最后回退到 WSL 工作区的标准位置，保证仍能 source 到中文布局映射。
if [ ! -f "$SCRIPT_DIR/中文布局映射.sh" ]; then
    if [ -n "${BASH_SOURCE:-}" ]; then
        SCRIPT_DIR=`dirname -- "$BASH_SOURCE"`
    fi
fi
if [ ! -f "$SCRIPT_DIR/中文布局映射.sh" ]; then
    for cand in /mnt/c/src/wsl/rysys/工具 "$(pwd)/工具" "$(pwd)/rysys/工具"; do
        if [ -f "$cand/中文布局映射.sh" ]; then SCRIPT_DIR="$cand"; break; fi
    done
fi
SCRIPT_DIR=`cd "$SCRIPT_DIR" && pwd`
REPO_ROOT=`cd "$SCRIPT_DIR/.." && pwd`
# shellcheck disable=SC1091
. "$SCRIPT_DIR/中文布局映射.sh"

BUSY_SRC="$REPO_ROOT/src/busybox"
CONFIG_SRC="$BUSY_SRC/configs/cn-static.config"
OUT=/tmp/ry-linux/busybox-out
MUSL_DEST=""
JOBS=$(nproc 2>/dev/null || echo 2)
KEEP_TREE=0

while [ $# -gt 0 ]; do
    case "$1" in
        --musl-dest) MUSL_DEST="$2"; shift 2 ;;
        --out) OUT="$2"; shift 2 ;;
        --jobs) JOBS="$2"; shift 2 ;;
        --toolroot) TOOLROOT="$2"; shift 2 ;;
        --keep-tree) KEEP_TREE=1; shift ;;
        *) echo "未知参数: $1" >&2; exit 2 ;;
    esac
done

[ -f "$BUSY_SRC/Makefile" ] || { echo "缺少 busybox 源码: $BUSY_SRC" >&2; exit 1; }
[ -f "$CONFIG_SRC" ] || { echo "缺少中文静态配置: $CONFIG_SRC" >&2; exit 1; }
command -v gcc >/dev/null 2>&1 || { echo "需要 gcc" >&2; exit 1; }

# 自动探测可重定位 gcc 私有库（同 musl 脚本）
TOOLROOT="${TOOLROOT:-${RY_TOOLROOT:-}}"
GCC_L=""
GCC_B=""
if [ -z "$TOOLROOT" ]; then
    for cand in /构建/vmroot /本干/vmroot /vmroot; do
        [ -f "$cand/资源/库房/gcc/x86_64-alpine-linux-musl/15.2.0/libgcc.a" ] && TOOLROOT="$cand" && break
    done
fi
if [ -n "$TOOLROOT" ]; then
    for v in "$TOOLROOT"/资源/库房/gcc/x86_64-*/*; do
        [ -f "$v/libgcc.a" ] && GCC_L="$v" && break
    done
    [ -d "$TOOLROOT/资源/x86_64-alpine-linux-musl/bin" ] && GCC_B="$TOOLROOT/资源/x86_64-alpine-linux-musl/bin"
    echo "==> 可重定位工具链: $TOOLROOT (GCC_L=$GCC_L)"
fi

BUILD="$OUT/build"
SRCTREE="$OUT/src"
mkdir -p "$OUT"
echo "==> [1/4] 准备 busybox 可写源码副本（Linux 原生路径，源树保持不动）"
rm -rf "$BUILD" "$SRCTREE"
# 复制到 Linux 盘构建：① /mnt/c DrvFs 上 busybox 的洁净度/符号链接/权限检查会失败；
# ② 编译 IO 也更快。只复制源码，排除任何残留产物。
mkdir -p "$SRCTREE"
tar cf - -C "$BUSY_SRC" \
    --exclude='./.git' --exclude='*.o' --exclude='*.a' --exclude='*.so' \
    --exclude='busybox' --exclude='busybox_unstripped' --exclude='busybox.links' \
    --exclude='.config' --exclude='.config.old' --exclude='include/config' \
    --exclude='include/autoconf.h' --exclude='include/applet_tables.h' \
    --exclude='include/NUM_APPLETS.h' --exclude='include/usage_compressed.h' \
    --exclude='include/bbconfigopts.h' --exclude='include/common_bufsiz.h' \
    --exclude='include/embedded_scripts.h' --exclude='.tmp_*' --exclude='.depend' \
    . | tar xf - -C "$SRCTREE"
cp "$CONFIG_SRC" "$SRCTREE/.config"
cd "$SRCTREE"

echo "==> [1b/4] 映射驱动的中文系统路径重写（构建副本内，源树不动）"
# 历史汉化把系统路径硬编码为第一代布局（/配置 /数据 /管理 /资源 ...），
# 现行单一映射以 工具/中文布局映射.sh 为准（/章程 /数据 ...）。这里在构建副本
# 内做全量字节替换，使 busybox 内硬编码路径与最终 rootfs 完全一致。
# 顺序很重要：长前缀（/资源/sbin、/资源/bin）先于 /资源 兜底。
CN_PATH_SED="$OUT/.cn-path.sed"
cat > "$CN_PATH_SED" <<EOF
s|/资源/sbin|/$RY_D_ADMIN|g
s|/资源/bin|/$RY_D_BIN|g
s|/配置|/$RY_D_ETC|g
s|/数据|/$RY_D_VAR|g
s|/管理|/$RY_D_ADMIN|g
s|/库房|/$RY_D_LIB|g
s|/主|/$RY_D_ROOT|g
EOF
# 仅处理文本源码（*.c/*.h/*.sh/*.in/*.cfg），避免触及二进制与生成产物。
find . -type f \( -name '*.c' -o -name '*.h' -o -name '*.sh' -o -name '*.in' -o -name '*.cfg' \) \
    -print0 | xargs -0 sed -i -f "$CN_PATH_SED"

# 编译进 busybox 的默认 PATH（ash 变量表的初始值 bb_PATH_root_path）与
# login/工具链回退路径，统一为映射中的 RY_PATH_DEFPATH。
sed -i "s|#define BB_PATH_ROOT_PATH \"PATH=[^\"]*\" BB_ADDITIONAL_PATH|#define BB_PATH_ROOT_PATH \"PATH=$RY_PATH_DEFPATH\" BB_ADDITIONAL_PATH|" \
    include/libbb.h

# 关键命中校验（防止上游改版或 sed 静默失效）
grep -q "/$RY_D_ETC/profile" shell/ash.c || { echo "ash 登录 profile 路径未指向 /$RY_D_ETC/profile" >&2; exit 1; }
grep -qF "PATH=$RY_PATH_DEFPATH" include/libbb.h || { echo "BB_PATH_ROOT_PATH 重写失败" >&2; exit 1; }
# 旧一代配置目录不应再残留在 C 源码的字符串字面量中（注释除外，故只查引号路径）。
# BusyBox grep 不支持 --include，用 find -print0 + xargs -0 过滤文件。
CN_RESIDUAL=$(find . -type f \( -name '*.c' -o -name '*.h' \) -print0 \
    | xargs -0 grep -HoE '"/配置[^"]*"' 2>/dev/null || true)
if [ -n "$CN_RESIDUAL" ]; then
    echo "警告: 仍有 \"/配置...\" 字符串残留（最多 10 条）：" >&2
    printf '%s\n' "$CN_RESIDUAL" | head -10 >&2
fi
echo "    路径重写完成：/配置->/$RY_D_ETC /数据->/$RY_D_VAR /管理->/$RY_D_ADMIN /库房->/$RY_D_LIB；DEFPATH=$RY_PATH_DEFPATH"

# 组装 make 参数。busybox 的编译/链接标志通过 EXTRA_CFLAGS / EXTRA_LDFLAGS 传入，
# 这样不改动已验证的 cn-static.config。
TC_CFLAGS=""
TC_LDFLAGS=""
[ -n "$GCC_L" ] && TC_CFLAGS="-B$GCC_L" && TC_LDFLAGS="-B$GCC_L -L$GCC_L"
[ -n "$GCC_B" ] && TC_LDFLAGS="$TC_LDFLAGS -B$GCC_B"

# 让 gcc 在“所有阶段”（含 oldconfig 的 host 工具 fixdep）都能找到被迁移到
# vmroot 的 crtbegin/libgcc：COMPILER_PATH 找子程序(as/ld/cc1)，LIBRARY_PATH
# 找 crt*.o 与 libgcc。EXTRA_* 只作用于 target，故必须用环境变量覆盖 host 编译。
if [ -n "$GCC_L" ]; then
    export LIBRARY_PATH="$GCC_L${LIBRARY_PATH:+:$LIBRARY_PATH}"
    export COMPILER_PATH="$GCC_L${COMPILER_PATH:+:$COMPILER_PATH}"
    [ -n "$GCC_B" ] && export PATH="$GCC_B:$PATH"
fi

MAKE_EXTRA="CC=gcc"
if [ -n "$MUSL_DEST" ]; then
    # musl make install 后：$MUSL_DEST/库房 放 libc.a/crt，$MUSL_DEST/资源/include 放头。
    MUSL_LIB="$MUSL_DEST/$RY_MUSL_LIBDIR"
    MUSL_INC="$MUSL_DEST/$RY_MUSL_PREFIX/include"
    [ -f "$MUSL_LIB/libc.a" ] || { echo "musl 静态库不存在: $MUSL_LIB/libc.a（先跑 构建Linux原生栈-wsl.sh）" >&2; exit 1; }
    echo "==> 使用统一 musl 静态链接: $MUSL_LIB"
    # 注意：不要把含 -B 的标志塞进 MAKE_EXTRA 命令行——make 会把变量值里的
    # -B/中文路径 误当自己的选项。库/头搜索已由上面导出的 LIBRARY_PATH /
    # COMPILER_PATH / C_INCLUDE_PATH 环境变量覆盖 host 与 target 全部阶段。
    export C_INCLUDE_PATH="$MUSL_INC${C_INCLUDE_PATH:+:$C_INCLUDE_PATH}"
    export LIBRARY_PATH="$MUSL_LIB:$GCC_L${LIBRARY_PATH:+:$LIBRARY_PATH}"
    MAKE_EXTRA="$MAKE_EXTRA EXTRA_LDFLAGS=-static"
else
    echo "==> 未指定 --musl-dest，使用工具链默认 libc 静态链接（busybox 自包含）"
    MAKE_EXTRA="$MAKE_EXTRA EXTRA_LDFLAGS=-static"
fi

echo "==> [2/4] oldconfig（落定 .config）"
# busybox 通过 kconfig 的 AUTOCONF_TIMESTAMP 把编译时刻编进 bb_banner
# （"BusyBox v1.38.0 (YYYY-MM-DD HH:MM:SS UTC)"），会导致每次重建二进制都变。
# kconfig 支持 SOURCE_DATE_EPOCH（scripts/kconfig/confdata.c），固定后与 rootfs
# 打包共用同一时间基准，二进制可复现。
SOURCE_DATE_EPOCH="${SOURCE_DATE_EPOCH:-1766620800}"
export SOURCE_DATE_EPOCH
# 已 cd 到 $SRCTREE（in-tree 构建，busybox 最稳）。yes "" 供新增符号取默认。
yes "" 2>/dev/null | make oldconfig >"$OUT-config.log" 2>&1 || {
    echo "oldconfig 失败，见 $OUT-config.log" >&2; tail -30 "$OUT-config.log" >&2; exit 1; }

echo "==> [3/4] make -j$JOBS"
# shellcheck disable=SC2086
make -j"$JOBS" $MAKE_EXTRA >"$OUT-build.log" 2>&1 || {
    echo "busybox 构建失败，见 $OUT-build.log" >&2; tail -50 "$OUT-build.log" >&2; exit 1; }

echo "==> [4/4] 校验与收集产物"
BB="$SRCTREE/busybox"
[ -x "$BB" ] || { echo "未生成 busybox: $BB（见 $OUT-build.log）" >&2; exit 1; }
cp "$BB" "$OUT/busybox"
# 收集 applet 列表（英文），供 rootfs 生成中文符号链接时核对覆盖度
if [ -f "$SRCTREE/busybox.links" ]; then
    cp "$SRCTREE/busybox.links" "$OUT/busybox.links" 2>/dev/null || true
fi
"$BB" 2>&1 | head -3 || true

# ---- 中文别名覆盖度硬校验 ----
# 产品不变量：每个已编译 applet 必须有且仅有一个中文命令名。此前统计只用
# [a-z0-9_]+ 匹配英文名，把 "["、"add-shell" 这类含括号/连字符的 applet 排除在
# 外，误报为「未覆盖」；这里改为按引号切列，并直接与 busybox --list 做双向比对。
CN_TABLE="$BUSY_SRC/include/applet_cn.h"
"$BB" --list 2>/dev/null | tr -d '\r' | sed '/^$/d' | sort > "$OUT/.applet-names"
grep '", "' "$CN_TABLE" | cut -d'"' -f2 | sort > "$OUT/.cn-names"
grep '", "' "$CN_TABLE" | cut -d'"' -f4 | sort > "$OUT/.cn-targets"
CN_N=$(wc -l < "$OUT/.cn-names")
APPLET_N=$(wc -l < "$OUT/.applet-names")
[ "$CN_N" -eq "$APPLET_N" ] || {
    echo "错误: 中文别名 $CN_N 条，已编译 applet $APPLET_N 个（必须 1:1）" >&2
    exit 1; }
MISSING=$(comm -23 "$OUT/.applet-names" "$OUT/.cn-targets" | tr '\n' ' ')
[ -z "$MISSING" ] || { echo "错误: 以下 applet 缺中文别名: $MISSING" >&2; exit 1; }
ORPHAN=$(comm -13 "$OUT/.applet-names" "$OUT/.cn-targets" | tr '\n' ' ')
[ -z "$ORPHAN" ] || { echo "错误: 中文别名指向未编译 applet: $ORPHAN" >&2; exit 1; }
DUP_CN=$(uniq -d "$OUT/.cn-names" | tr '\n' ' ')
[ -z "$DUP_CN" ] || { echo "错误: 中文命令名重复（后者会覆盖前者）: $DUP_CN" >&2; exit 1; }
DUP_EN=$(uniq -d "$OUT/.cn-targets" | tr '\n' ' ')
[ -z "$DUP_EN" ] || { echo "错误: 同一 applet 配了多个中文名: $DUP_EN" >&2; exit 1; }
echo "    中文别名覆盖: $CN_N/$APPLET_N applet（1:1，无重复/无悬空）"

{
    echo "source=$BUSY_SRC"
    echo "version=$(grep -m1 '^VERSION =' "$BUSY_SRC/Makefile" | awk '{print $3}').$(grep -m1 '^PATCHLEVEL =' "$BUSY_SRC/Makefile" | awk '{print $3}').$(grep -m1 '^SUBLEVEL =' "$BUSY_SRC/Makefile" | awk '{print $3}')"
    echo "musl_dest=${MUSL_DEST:-<system-glibc-static>}"
    echo "cn_aliases=$CN_N"
    echo "built_at_utc=$(date -u +%Y-%m-%dT%H:%M:%SZ)"
} > "$OUT/构建信息.txt"

[ "$KEEP_TREE" -eq 1 ] || rm -rf "$SRCTREE"
echo
echo "==> 中文 busybox 完成: $OUT/busybox"
file "$OUT/busybox" 2>/dev/null || true
