#!/bin/sh
# 组装日月中文 rootfs（busybox 多合一 + musl 原生运行时，单一中文布局）。
#
# 输入：
#   --busybox   构建中文Busybox-wsl.sh 产出的 busybox 二进制（默认 /tmp/ry-linux/busybox-out/busybox）
#   --musl-dest 构建Linux原生栈-wsl.sh 的 DEST（默认 /tmp/ry-linux/musl-out/dest）
#   --out       输出工作目录（默认 /tmp/ry-linux/rootfs-out）
#   --tar       同时导出可 wsl --import 的 tar.gz 路径（默认 $OUT/日月中文根.tar.gz）
#
# 产物布局（与 工具/中文布局映射.sh 一致）：
#   /命令/多合一(busybox) + /命令/<412 中文命令> -> 多合一
#   /初始 -> 命令/多合一 的 init 入口；/init -> /初始（WSL 引导约定）
#   /库 放 ld-musl、libc.so、crt 与静态库；/资源 放 musl 头/开发链接
#   /章程 放 hosts/passwd/group/shells/profile/os-release/wsl.conf
#   其余中文空目录 + 标准伪文件系统挂载点
#
# 本脚本幂等：每次重建 ROOT 目录后重新生成；不修改输入。
set -eu

# ---------------------------------------------------------------------------
# applet 入口机制（WSL2 + 定制内核实测结论，2026-12-27，RyCN 实机验证）
#
# 实测环境：WSL2 发行版 RyCN（内核 6.18.33.2-microsoft-standard-WSL2，
# ext4 vhdx）。结论与普通 Linux 不同，务必先读：
#
# 1) 符号链接（相对/绝对、ASCII/中文目录）指向 busybox 实体 -> shell 报
#    “not found”，execve 未进入程序；硬链接到 busybox inode 同样失败。
# 2) busybox 实体副本可运行，但有两个坑：
#    a. /命令/多合一 路径被 WSL 引导 relay 绑定为 rootfs 魔术文件
#       （mountinfo: “rootfs /init /命令/多合一 ro”），对它带参 exec
#       返回 EINVAL（busybox 打印 “echo: Invalid argument”），因此
#       /命令 下不能放 busybox 实体作为分发目标；
#    b. 800+ 个 1.3MB 副本使 rootfs 膨胀到 3.1GB / tar.gz 740MB。
# 3) 最终方案（RyCN 实机验证通过）：
#    * busybox 实体只放 /bin/busybox（普通 ext4 文件，exec 正常）；
#    * 其余所有命令（中文 /命令/<名>、英文 /bin/<名> 与 FHS 三目录）都是
#      同一个 musl 静态“同名启动器”的副本：启动器自身文件名即 applet 名
#      （argv[0] basename），运行时 execv("/bin/busybox", argv)，busybox
#      按 argv[0] 分发（中文经 applet_cn_lookup）；
#    * 启动器全树一个二进制、不区分 cn/en、不做目录推断，仅按目标文件名
#      复制；约 14KB/个，全量约 11MB，tar.gz 增量约 2MB。
# 4) 根级 /init -> 初始 -> 命令/多合一 符号链接链保留：由 WSL 引导 relay
#    在内核引导阶段解析（非用户态 execve）；魔术绑定也要求该路径存在。
# ---------------------------------------------------------------------------

# 启动器 C 源码：固定 target=/bin/busybox，argv 原样传递；分发依据是
# argv[0] 的 basename（即安装后的文件名），故无需任何编译期名字参数。
LAUNCHER_C='
#include <unistd.h>
int main(int argc, char **argv)
{
    (void)argc;
    execv("/bin/busybox", argv);
    _exit(127);
}
'

# 定位 musl 工具链（与 构建中文Busybox-wsl.sh 同一套私有目录）。
# 允许调用方通过环境变量覆盖；默认按 /构建/vmroot 布局自动探测。
setup_launcher_toolchain() {
    TC_ROOT="${RY_TOOLCHAIN_ROOT:-/构建/vmroot}"
    # MUSL_DEST 由主流程参数解析后已设置；仅在未设置时给默认值。
    [ -n "${MUSL_DEST:-}" ] || MUSL_DEST=/tmp/ry-linux/musl-out/dest
    LAUNCH_CC="${RY_LAUNCH_CC:-gcc}"
    GCC_L="$(find "$TC_ROOT/资源/库房/gcc" -maxdepth 3 -type d -name '*.*.*' 2>/dev/null | head -1)"
    GCC_B="$(find "$TC_ROOT/资源" -maxdepth 4 -type d -name bin -path '*x86_64*' 2>/dev/null | head -1)"
    MUSL_LIB="$MUSL_DEST/库房"
    MUSL_INC="$MUSL_DEST/资源/include"
    [ -d "$GCC_L" ] || { echo "找不到 gcc 私有库目录: $TC_ROOT（可用 RY_TOOLCHAIN_ROOT 覆盖）" >&2; return 1; }
    [ -d "$MUSL_LIB" ] || { echo "找不到 musl 库目录: $MUSL_LIB（先构建 musl，或用 --musl-dest 指定）" >&2; return 1; }
    export LIBRARY_PATH="$MUSL_LIB:$GCC_L${LIBRARY_PATH:+:$LIBRARY_PATH}"
    export COMPILER_PATH="$GCC_L${COMPILER_PATH:+:$COMPILER_PATH}"
    export C_INCLUDE_PATH="$MUSL_INC${C_INCLUDE_PATH:+:$C_INCLUDE_PATH}"
    [ -n "$GCC_B" ] && export PATH="$GCC_B:$PATH"
    command -v "$LAUNCH_CC" >/dev/null 2>&1 || { echo "找不到启动器编译器: $LAUNCH_CC" >&2; return 1; }
    return 0
}

# 编译唯一的“同名启动器”到 $OUT/launchers/launcher。
build_launchers() {
    LD="$OUT/launchers"
    mkdir -p "$LD"
    printf '%s\n' "$LAUNCHER_C" > "$LD/launcher.c"
    echo "==> 编译 applet 同名启动器（musl 静态，strip，target=/bin/busybox）"
    "$LAUNCH_CC" -static -Os -s -B"$GCC_L" -B"$GCC_B" \
        "$LD/launcher.c" -o "$LD/launcher"
    chmod 0755 "$LD/launcher"
}

# 安装一个 applet 入口：$1=目标完整路径（其 basename 必须等于 applet 名：
# 中文名为 applet_cn.h 中的中文命令，英文名为 busybox --list 中的 applet）。
# 先删旧条目（幂等重建时目标可能是符号链接/只读文件），再复制启动器。
install_entry() {
    rm -f "$1"
    cp "$OUT/launchers/launcher" "$1"
    chmod 0755 "$1"
}

SCRIPT_DIR=`dirname -- "$0"`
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

BUSY=/tmp/ry-linux/busybox-out/busybox
MUSL_DEST=/tmp/ry-linux/musl-out/dest
OUT=/tmp/ry-linux/rootfs-out
TAR=""
while [ $# -gt 0 ]; do
    case "$1" in
        --busybox) BUSY="$2"; shift 2 ;;
        --musl-dest) MUSL_DEST="$2"; shift 2 ;;
        --out) OUT="$2"; shift 2 ;;
        --tar) TAR="$2"; shift 2 ;;
        *) echo "未知参数: $1" >&2; exit 2 ;;
    esac
done

ROOT="$OUT/root"
CN_TABLE="$REPO_ROOT/src/busybox/include/applet_cn.h"
[ -x "$BUSY" ] || { echo "缺少 busybox: $BUSY（先跑 构建中文Busybox-wsl.sh）" >&2; exit 1; }
[ -f "$CN_TABLE" ] || { echo "缺少中文别名表: $CN_TABLE" >&2; exit 1; }
[ -d "$MUSL_DEST" ] || echo "警告: 未找到 musl DEST=$MUSL_DEST，动态 musl 程序与静态启动器均不可用" >&2

# 编译 applet 启动器（工具链缺失时直接失败：符号链接/硬链接在目标内核上
# 已被实测证明无法 exec，没有可静默降级的方案）。
setup_launcher_toolchain
build_launchers

echo "==> [1/6] 重建 ROOT 骨架: $ROOT"
rm -rf "$ROOT"
mkdir -p "$ROOT"

# 中文目录（映射表中的全部目录）
for d in "$RY_D_ETC" "$RY_D_BIN" "$RY_D_LIB" "$RY_D_DEV" "$RY_D_PROC" \
         "$RY_D_SYS" "$RY_D_VAR" "$RY_D_TMP" "$RY_D_MNT" "$RY_D_MEDIA" \
         "$RY_D_HOME" "$RY_D_ROOT" "$RY_D_RUN" "$RY_D_SRV" "$RY_D_BOOT" \
         "$RY_D_ADMIN" "$RY_D_OPT"; do
    mkdir -p "$ROOT/$d"
done
# 数据下的常规子目录
mkdir -p "$ROOT/$RY_D_VAR/log" "$ROOT/$RY_D_VAR/tmp" "$ROOT/$RY_D_VAR/run" \
         "$ROOT/$RY_D_VAR/mail" "$ROOT/$RY_D_VAR/lib/misc"
chmod 1777 "$ROOT/$RY_D_TMP" 2>/dev/null || true
chmod 1777 "$ROOT/$RY_D_VAR/tmp" 2>/dev/null || true
chmod 700 "$ROOT/$RY_D_ROOT" 2>/dev/null || true

echo "==> [2/6] 安装 busybox 多合一与启动器入口"
# 真正的 busybox 实体只放 /bin/busybox（WSL 早期引导/relay 硬编码 /bin
# 路径；/bin 位于普通 ext4 层，exec 正常）。/命令/多合一 仍按布局映射
# 安装为实体，但它被 WSL 引导 relay 绑定为魔术文件，仅用于满足
# /init -> 初始 -> 命令/多合一 引导链，不作为命令分发目标。
mkdir -p "$ROOT/bin"
install -m 0755 "$BUSY" "$ROOT/bin/busybox"
# 根级 /bb 为历史兼容占位（bb 非已注册 applet，仅保留路径习惯）。
install_entry "$ROOT/bb"

# 从 applet_cn.h 解析 {"中文", "english"}, 逐行在 /命令 下安装中文启动器
# （argv[0] basename 即中文命令名，启动器 exec 多合一后由 applet_cn_lookup
# 映射到英文 applet）。仅取首个字段（中文命令名）；英文 applet 名用于校验
# 该 applet 确实已编译。
# 英文 applet 权威名单：busybox --list（每行一个名字，共 412 个）。
# 注意：不能用 --list-full——它按编译期安装目录打印中文前缀（如“命令/[”），
# 在 C locale 下字节混杂；--list 只给裸 applet 名，最稳定。
CN_COUNT=0
APPLIST="$OUT/.applets"
"$BUSY" --list 2>/dev/null > "$APPLIST" || true
if [ ! -s "$APPLIST" ] && [ -f /tmp/ry-linux/busybox-out/busybox.links ]; then
    sed 's#.*/##' /tmp/ry-linux/busybox-out/busybox.links | sort -u > "$APPLIST"
fi
APPLET_N=$(wc -l < "$APPLIST" 2>/dev/null || echo 0)
[ "$APPLET_N" -gt 0 ] || { echo "无法取得 busybox applet 名单（--list 与 busybox.links 均不可用）" >&2; exit 1; }
echo "    busybox 已编译 applet: $APPLET_N 个（$APPLIST）"

# 用 awk 抽取 "cn" 与 "en" 两列（文件为制表+{"..", ".."},）
awk '
/^\s*\{/ {
    line=$0
    # 取第一个引号串
    sub(/^[^{]*\{\s*"/, "", line)
    cn=line; sub(/".*$/, "", cn)
    rest=$0
    sub(/^[^,]*,[[:space:]]*"/, "", rest)
    en=rest; sub(/".*$/, "", en)
    if (cn != "") print cn "\t" en
}' "$CN_TABLE" |
while IFS="$(printf '\t')" read -r cn en; do
    [ -n "$cn" ] || continue
    # 仅为“确实编进本二进制”的 applet 生成中文入口（与 --list 对齐，
    # 避免别名表领先配置时产生运行时 applet not found 的死入口）。
    if ! grep -qxF "$en" "$APPLIST"; then
        continue
    fi
    # 中文同名启动器（文件名=中文命令；启动器固定 exec /bin/busybox，
    # busybox 按 argv[0] 经 applet_cn_lookup 映射；不能用符号/硬链接）
    install_entry "$ROOT/$RY_D_BIN/$cn"
    CN_COUNT=$((CN_COUNT+1))
done
# while 管道在子 shell，计数无法带出；重新统计落地入口数（排除多合一实体）
CN_FILES=$(find "$ROOT/$RY_D_BIN" -maxdepth 1 -type f | wc -l)
echo "    /命令 入口文件总数: $CN_FILES 个（中文启动器 + 英文启动器 + 多合一实体）"
# 此处 /命令 里只有中文启动器，必须与已编译 applet 一一对应；少一个就说明
# applet_cn.h 覆盖不全（"全部 applet 都有中文命令"是产品不变量）。
[ "$CN_FILES" -eq "$APPLET_N" ] || {
    echo "错误: 中文入口 $CN_FILES 个，已编译 applet $APPLET_N 个（applet_cn.h 覆盖不全）" >&2
    exit 1; }

# 英文标准命令名：每个已编译 applet 在 /命令 与 /bin 各放一个 ASCII 启动器
# （argv[0]=applet 名，busybox 直接分发）。/bin 是 WSL 引导（硬编码
# /bin/mount 等）与脚本 FHS 路径的关键；/命令 下保留英文名为中文环境兜底。
while IFS= read -r name; do
    [ -n "$name" ] || continue
    install_entry "$ROOT/$RY_D_BIN/$name"  # /命令/<英文>
    install_entry "$ROOT/bin/$name"        # /bin/<英文>
done < "$APPLIST"
echo "    英文 applet 启动器完成：/命令 与 /bin 各 $APPLET_N 个"

# 关键入口（WSL 定制内核实测结论）：
#  1) /命令/多合一 是 busybox 实体，但仅用于满足 WSL 引导 relay 的
#     /init -> 初始 -> 命令/多合一 链接链；它被运行时绑定为魔术文件，
#     不能作为命令分发目标，所有启动器统一 exec /bin/busybox。
#  2) 根级 /初始、/init 必须用相对符号链接：绝对链接在引导 relay 上会让
#     发行版启动 HANG（HCS 超时）。布局与官方 busybox rootfs 一致：
#       /init -> 初始 -> 命令/多合一
#     这两个链接由 WSL 引导 relay 在内核引导阶段解析（非用户态 exec），
#     实测旧版相对链接链可正常启动，故保留符号链接形态。
# /命令/sh 由 applet 循环安装为同名启动器（exec /bin/busybox，
# argv[0]=/命令/sh，busybox 按 sh 分发）。
[ -e "$ROOT/$RY_D_BIN/sh" ] || install_entry "$ROOT/$RY_D_BIN/sh"
# /命令/多合一 必须是 busybox 实体以满足 WSL 引导链
# /init -> 初始 -> 命令/多合一（该路径运行时被 WSL 绑定为魔术文件，
# 不能作为普通 applet 分发入口，故命令启动器统一指向 /bin/busybox）。
install -m 0755 "$BUSY" "$ROOT/$RY_D_BIN/$RY_BUSYBOX_CN_NAME"
ln -sf "命令/$RY_BUSYBOX_CN_NAME" "$ROOT/$RY_INIT_NAME"
ln -sf "$RY_INIT_NAME" "$ROOT/init"

echo "==> [3/6] 安装 musl 运行时与开发文件"
if [ -d "$MUSL_DEST" ]; then
    # 动态加载器与 libc 放到 /库（运行时）
    for f in "$MUSL_DEST/$RY_MUSL_SYSLIBDIR"/ld-musl-*.so.1; do
        [ -e "$f" ] && install -m 0755 "$f" "$ROOT/$RY_D_LIB/"
    done
    # libc.so 通常是指向 ld-musl 的链接。解引用复制为独立实体文件：
    # 定制内核对符号链接到动态加载器的 exec/映射同样不稳定，且 rootfs 内
    # /库 与构建目录层级不同，保留相对链接容易断链。
    if [ -e "$MUSL_DEST/$RY_MUSL_LIBDIR/libc.so" ]; then
        cp -L "$MUSL_DEST/$RY_MUSL_LIBDIR/libc.so" "$ROOT/$RY_D_LIB/libc.so"
        chmod 0755 "$ROOT/$RY_D_LIB/libc.so"
    fi
    # 静态库与 crt 对象（自举编译用）
    for f in libc.a crt1.o rcrt1.o Scrt1.o crti.o crtn.o; do
        [ -e "$MUSL_DEST/$RY_MUSL_LIBDIR/$f" ] && install -m 0644 "$MUSL_DEST/$RY_MUSL_LIBDIR/$f" "$ROOT/$RY_D_LIB/"
    done
    # 空归档占位（musl 对 libpthread/libdl/librt 等提供空 .a，兼容 -lpthread）
    for f in libpthread.a libdl.a librt.a libm.a libutil.a libxnet.a libresolv.a libcrypt.a; do
        [ -e "$MUSL_DEST/$RY_MUSL_LIBDIR/$f" ] && cp -a "$MUSL_DEST/$RY_MUSL_LIBDIR/$f" "$ROOT/$RY_D_LIB/"
    done
    # 头文件与开发侧放到 /资源（prefix），保留 musl 安装的 include
    if [ -d "$MUSL_DEST/$RY_MUSL_PREFIX/include" ]; then
        mkdir -p "$ROOT/$RY_MUSL_PREFIX"
        cp -a "$MUSL_DEST/$RY_MUSL_PREFIX/include" "$ROOT/$RY_MUSL_PREFIX/"
    fi
    # /资源 下的 lib 开发链接指向 /库（如 /资源/lib/libc.so）
    mkdir -p "$ROOT/$RY_MUSL_PREFIX/lib"
    for a in "$ROOT/$RY_D_LIB"/lib*.a; do
        [ -e "$a" ] && ln -sf "../../$RY_D_LIB/$(basename "$a")" "$ROOT/$RY_MUSL_PREFIX/lib/$(basename "$a")"
    done
    echo "    musl 运行时已安装到 /$RY_D_LIB 与 /$RY_MUSL_PREFIX"
fi

echo "==> [4/6] 写入中文 /章程 配置"
ETC="$ROOT/$RY_D_ETC"
cat > "$ETC/passwd" <<EOF
root:x:0:0:root:/$RY_D_ROOT:$RY_PATH_SHELL
EOF
cat > "$ETC/group" <<EOF
root:x:0:
bin:x:1:
daemon:x:2:
wheel:x:10:root
EOF
cat > "$ETC/shells" <<EOF
$RY_PATH_SHELL
/$RY_BUSYBOX_BIN
EOF
cat > "$ETC/hosts" <<EOF
127.0.0.1 localhost
::1 localhost ip6-localhost ip6-loopback
EOF
# 不能用零字节 fstab：WSL 引导会执行 mount -a，空表在部分版本上报
# “mount -a failed”。写入一行注释头表示“无静态条目”即可。
cat > "$ETC/fstab" <<'EOF'
# 日月中文根：静态文件系统表（无条目；WSL 自动挂载 / 与伪文件系统）
EOF
cat > "$ETC/os-release" <<EOF
NAME="日月 AlpineCN"
ID=alpinecn
VERSION_ID=0
PRETTY_NAME="日月 AlpineCN 中文根 (busybox+musl)"
HOME_URL="https://github.com/swizl/rysys"
EOF
cat > "$ETC/profile" <<EOF
# 日月中文根登录环境（busybox ash 登录 shell 读取 /etc/profile -> /章程/profile）
export PATH="$RY_PATH_DEFPATH"
export HOME="/$RY_D_ROOT"
# ENV 让交互非登录 ash 也加载本文件（busybox ash 支持 ENV）
export ENV="/$RY_D_ETC/profile"
# 中文 locale 由 musl/终端决定；仅在存在时设置
[ -d /$RY_MUSL_PREFIX/share ] && export USER_LANGUAGE=zh_CN
# 默认中国时区：musl 直接识别 POSIX TZ（CST-8，UTC+8），无需 zoneinfo 数据；
# 若后续放入完整 tzdata（/$RY_MUSL_PREFIX/share/zoneinfo），可改为
# export TZ=Asia/Shanghai。
export TZ="CST-8"
umask 022
EOF
# 注：ash 登录时读 /etc/profile；下方会把 /etc 整体符号链接到 /章程，
# 因此 /etc/profile 即本文件。不要在此提前 mkdir /etc，否则会挡住符号链接。
# WSL 启动配置：不启用 systemd。
# 不要设置 [boot] command：实测 `command = /bin/sh -l`（交互登录 shell 常驻）
# 会让 WSL 引导等待该进程并 HCS_E_CONNECTION_TIMEOUT。默认入口由 passwd 的
# root shell（/bin/sh）决定；PATH 由 ash 编译期 DEFPATH + /etc/profile 保证。
cat > "$ETC/wsl.conf" <<EOF
[boot]
systemd=false

[automount]
enabled=true
mountFsTab=true
root=/mnt/
options="metadata,umask=22,fmask=11"

[network]
generateResolvConf=true

[interop]
enabled=true
appendWindowsPath=false
EOF
# 标准 FHS 兼容：WSL 引导与大量脚本硬编码 /bin/sh、/usr/bin/env、/lib/ld-musl。
# 策略：/bin 保留为真实目录，内含 busybox 实体与全部英文 applet 同名启动器
# （上面已生成）；/sbin、/usr/bin、/usr/sbin 为各自真实目录，放入相同的
# 启动器（固定 exec /bin/busybox，与启动器自身所在目录无关，可任意复制）。
# /lib、/etc、/dev 等纯数据/目录路径仍用符号链接合并（不经过 busybox
# argv[0] 分发，WSL 引导可正常解析）。
# 注意：不把 /bin 整体替换成指向 /命令 的软链（会与 /bin/busybox 冲突，且
# 符号链接 exec 在定制内核上失败）。
mkdir -p "$ROOT/sbin" "$ROOT/usr/bin" "$ROOT/usr/sbin" "$ROOT/usr/lib"
# 遍历 applet 名单（比遍历 /bin 更明确），在三个 FHS 目录各放同名启动器。
while IFS= read -r name; do
    [ -n "$name" ] || continue
    for d in sbin usr/bin usr/sbin; do
        install_entry "$ROOT/$d/$name" 2>/dev/null || true
    done
done < "$APPLIST"
# busybox 本体名在 FHS 目录无需启动器（/bin/busybox 是唯一实体；
# /usr/sbin/busybox 等路径通过下方 /usr 合并符号链接或 PATH 访问）。
ln -sf "$RY_D_LIB" "$ROOT/lib"
# /usr/lib 整体指向 /库
rmdir "$ROOT/usr/lib" 2>/dev/null || true
ln -sf "../$RY_D_LIB" "$ROOT/usr/lib"
# /etc -> /章程，/dev /proc /sys /tmp 等根级兼容链接
ln -sf "$RY_D_ETC" "$ROOT/etc"
ln -sf "$RY_D_DEV" "$ROOT/dev" 2>/dev/null || true
ln -sf "$RY_D_PROC" "$ROOT/proc" 2>/dev/null || true
ln -sf "$RY_D_SYS" "$ROOT/sys" 2>/dev/null || true
ln -sf "$RY_D_TMP" "$ROOT/tmp" 2>/dev/null || true

echo "==> [5/6] 写入最小 init 引导脚本（busybox rcS）"
mkdir -p "$ETC/init.d"
cat > "$ETC/init.d/rcS" <<'EOF'
#!/bin/sh
# 日月中文根最小引导：挂载伪文件系统、准备设备、进入救援/交互 shell。
/bin/mount -t proc proc /proc 2>/dev/null
/bin/mount -t sysfs sysfs /sys 2>/dev/null
/bin/mount -t devtmpfs devtmpfs /dev 2>/dev/null || true
/bin/mount -t tmpfs tmpfs /tmp 2>/dev/null || true
# 若作为 WSL 根，WSL 已挂载 /dev、/proc；上述失败可忽略。
hostname 日月 2>/dev/null || true
echo "[日月中文根] 引导完成，启动 shell（/bin/sh；登录后提供中文 PATH）"
exec /bin/sh
EOF
chmod +x "$ETC/init.d/rcS"
# busybox init 读取 /etc/inittab；/etc 已链接到 /章程
cat > "$ETC/inittab" <<EOF
::sysinit:/$RY_D_ETC/init.d/rcS
::askconsole:$RY_PATH_SHELL
::ctrlaltdel:/sbin/reboot
::shutdown:/bin/umount -a -r
EOF

echo "==> [6/6] 生成文件系统清单与 tar.gz"
( cd "$ROOT" && find . -printf '%y %p -> %l\n' | sort ) > "$OUT/rootfs-manifest.txt"
echo "    清单条目: $(wc -l < "$OUT/rootfs-manifest.txt")"

if [ -n "$TAR" ]; then
    mkdir -p "$(dirname "$TAR")"
    # --numeric-owner：rootfs 内统一 uid/gid 0；保留符号链接与权限。
    # 固定 mtime 以支持可复现（P1-2 同源思路）。
    EPOCH="${SOURCE_DATE_EPOCH:-1766620800}"
    find "$ROOT" -exec touch -h -d "@$EPOCH" {} + 2>/dev/null || true
    tar --numeric-owner --owner=0 --group=0 -czf "$TAR" -C "$ROOT" .
    echo "    tar: $TAR ($(du -h "$TAR" | cut -f1))"
    # sidecar 内只写 basename，并以 tar 所在目录为校验工作目录，保证文件被
    # 复制/汇集到其它位置（如 /mnt/c 产物目录）后 `sha256sum -c` 仍可用，
    # 不把构建机的绝对路径（/tmp/... 或 /mnt/c/...）固化进交付物。
    TAR_DIR="$(dirname "$TAR")"
    TAR_BASE="$(basename "$TAR")"
    ( cd "$TAR_DIR" && sha256sum "$TAR_BASE" > "$TAR_BASE.sha256" )
    cat "$TAR.sha256"
    # 同步清单到 tar 同目录（rywsl/产物/RyCN-manifest.txt），使一次构建
    # 产出 tar.gz + .sha256 + manifest 三件交付物。仅当 tar 文件名符合
    # RyCN-rootfs.tar.gz 约定时使用固定清单名，否则用 tar 同名 .manifest。
    case "$TAR_BASE" in
        RyCN-rootfs.tar.gz) MANIFEST_OUT="$TAR_DIR/RyCN-manifest.txt" ;;
        *) MANIFEST_OUT="$TAR.manifest.txt" ;;
    esac
    cp "$OUT/rootfs-manifest.txt" "$MANIFEST_OUT"
    echo "    manifest: $MANIFEST_OUT"
fi

echo
echo "==> rootfs 组装完成: $ROOT"
echo "    /命令 入口文件数: $CN_FILES"
echo "    英文 applet 启动器: /命令 与 /bin 各 $APPLET_N 个；FHS 三目录各 $APPLET_N 个"
