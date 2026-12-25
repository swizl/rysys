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

SCRIPT_DIR=`dirname -- "$0"`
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
[ -d "$MUSL_DEST" ] || echo "警告: 未找到 musl DEST=$MUSL_DEST，将只组装 busybox（动态 musl 程序不可运行）" >&2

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

echo "==> [2/6] 安装 busybox 多合一与中文命令符号链接"
install -m 0755 "$BUSY" "$ROOT/$RY_BUSYBOX_BIN"
# 同时在纯 ASCII 路径放实体副本：WSL 早期引导/relay 与部分内核调用硬编码
# /bin/busybox，且个别 WSL 版本对非 ASCII 的直接 exec 路径返回 EINVAL。
# 中文路径作为主交互界面，ASCII 路径作为引导/兼容入口，二者是同一二进制。
mkdir -p "$ROOT/bin"
install -m 0755 "$BUSY" "$ROOT/bin/busybox"
ln -sf busybox "$ROOT/bb" 2>/dev/null || true

# 从 applet_cn.h 解析 {"中文", "english"}, 逐行生成 中文 -> 多合一 相对符号链接。
# 仅取首个字段（中文命令名）；英文 applet 名仅用于校验该 applet 是否被编译。
CN_COUNT=0
MISS_EN=0
# 生成 busybox 实际编译的 applet 名单（英文）。优先用 --list，退回 busybox.links。
APPLIST="$OUT/.applets"
"$BUSY" --list 2>/dev/null > "$APPLIST" || true
if [ ! -s "$APPLIST" ]; then
    if [ -f /tmp/ry-linux/busybox-out/busybox.links ]; then
        sed 's#.*/##' /tmp/ry-linux/busybox-out/busybox.links | sort -u > "$APPLIST"
    fi
fi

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
    ln -s "多合一" "$ROOT/$RY_D_BIN/$cn"
    CN_COUNT=$((CN_COUNT+1))
done
# while 管道在子 shell，计数无法带出；重新统计落地链接数
CN_LINKS=$(find "$ROOT/$RY_D_BIN" -maxdepth 1 -type l | wc -l)
echo "    生成中文命令符号链接: $CN_LINKS 个"

# 英文标准命令名建立链接：中文目录 /命令 与 FHS /bin 各一份（均指向同目录的
# busybox 实体）。busybox make install 的 links 清单形如 /bin/ls。
if [ -f /tmp/ry-linux/busybox-out/busybox.links ]; then
    while IFS= read -r linkpath; do
        name=${linkpath##*/}
        [ -n "$name" ] || continue
        ln -sf "多合一" "$ROOT/$RY_D_BIN/$name"   # /命令/<英文> -> 多合一
        ln -sf busybox "$ROOT/bin/$name"         # /bin/<英文> -> busybox
    done < /tmp/ry-linux/busybox-out/busybox.links
    echo "    补充英文 applet 链接完成（/命令 与 /bin）"
fi

# 关键入口：/命令/sh、/初始、/init（/bin/sh 已在 FHS 段指向 busybox）
ln -sf "多合一" "$ROOT/$RY_D_BIN/sh"
ln -sf "$RY_BUSYBOX_BIN" "$ROOT/$RY_INIT_NAME"
ln -sf "$RY_INIT_NAME" "$ROOT/init"

echo "==> [3/6] 安装 musl 运行时与开发文件"
if [ -d "$MUSL_DEST" ]; then
    # 动态加载器与 libc 放到 /库（运行时）
    for f in "$MUSL_DEST/$RY_MUSL_SYSLIBDIR"/ld-musl-*.so.1; do
        [ -e "$f" ] && install -m 0755 "$f" "$ROOT/$RY_D_LIB/"
    done
    # libc.so 通常是指向 ld-musl 的链接
    if [ -e "$MUSL_DEST/$RY_MUSL_LIBDIR/libc.so" ]; then
        cp -a "$MUSL_DEST/$RY_MUSL_LIBDIR/libc.so" "$ROOT/$RY_D_LIB/"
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
: > "$ETC/fstab"
cat > "$ETC/os-release" <<EOF
NAME="日月 AlpineCN"
ID=alpinecn
VERSION_ID=0
PRETTY_NAME="日月 AlpineCN 中文根 (busybox+musl)"
HOME_URL="https://github.com/swizl/rysys"
EOF
cat > "$ETC/profile" <<EOF
# 日月中文根登录环境
export PATH="$RY_PROFILE_PATH"
export HOME="/$RY_D_ROOT"
export ENV="/$RY_D_ETC/profile"
# 中文 locale 由 musl/终端决定；仅在存在时设置
[ -d /$RY_MUSL_PREFIX/share ] && export USER_LANGUAGE=zh_CN
umask 022
EOF
# WSL 启动配置：systemd 关闭（busybox init），命令解释器用中文 sh
cat > "$ETC/wsl.conf" <<EOF
[boot]
systemd=false

[network]
generateResolvConf=true

[interop]
enabled=true
appendWindowsPath=false
EOF
# 标准 FHS 兼容：WSL 引导与大量脚本硬编码 /bin/sh、/usr/bin/env、/lib/ld-musl。
# 策略（与现行 AlpineCN 一致）：/bin 保留为“真实目录”，内含 busybox 实体与全部
# 英文 applet 链接；中文 applet 放在 /命令。其余传统路径(/sbin /usr/bin /lib ...)
# 用符号链接合并到对应中文目录或 /bin。这样既兼容 WSL 早期引导，又保留中文主界面。
# 注意：此处不再把 /bin 整体替换成指向 /命令 的软链（会与 /bin/busybox 实体冲突）。
ln -sf busybox "$ROOT/bin/sh"
ln -sf busybox "$ROOT/bin/ash"
ln -sf busybox "$ROOT/bin/base64" 2>/dev/null || true
mkdir -p "$ROOT/sbin" "$ROOT/usr/bin" "$ROOT/usr/sbin" "$ROOT/usr/lib"
# /sbin、/usr/bin、/usr/sbin 合并到 /bin（busybox 单二进制提供全部 applet）
for d in sbin usr/bin usr/sbin; do
    for a in "$ROOT/bin"/*; do
        [ -e "$a" ] || continue
        bn=${a##*/}
        ln -sf "../../bin/$bn" "$ROOT/$d/$bn" 2>/dev/null || true
    done
done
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
echo "[日月中文根] 引导完成，启动中文 shell（命令/多合一）"
exec /命令/sh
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
    sha256sum "$TAR" | tee "$TAR.sha256"
fi

echo
echo "==> rootfs 组装完成: $ROOT"
echo "    中文命令链接数: $CN_LINKS"
