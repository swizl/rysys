#!/bin/bash
# POSIX 回归：以客户端身份（musl 头 + crt0 + 新日月.dll 导入库）编译探针并运行。
#
# 用法：posix回归.sh <运行时构建目录>
#   目录布局取自 rysys 的 ExternalProject 构建根：
#     <构建根>/runtime/新日月.dll、runtime/lib/lib新日月.dll.a
#     <构建根>/startup/crt0.o、<构建根>/musl/{include,win32}
# 覆盖 fork/exec/wait、pipe、stat、readdir、socketpair、termios、signalfd、locale。
set -u
export MSYS2_ARG_CONV_EXCL='*'

RT=${1:-}
if [ -z "$RT" ] || [ ! -f "$RT/新日月.dll" ]; then
    echo "用法：posix回归.sh <运行时构建目录>（需含 新日月.dll）" >&2
    exit 2
fi
RT=$(cd "$RT" && pwd -W) || exit 2

SRC=$(cd "$(dirname "$0")/.." && pwd -W)
CC=${CC:-clang}
LD=${LD:-ld.lld}
SYSROOT=${RYWIN_SYSROOT:-C:/tools/msys64}
GCCVER=${RYWIN_GCC_VERSION:-16.2.0}
GCC="$SYSROOT/usr/lib/gcc/x86_64-pc-cygwin/$GCCVER"
MUSL="$RT/../musl"
STARTUP="$RT/../startup"

IMPLIB="$RT/lib/lib新日月.dll.a"
for f in "$IMPLIB" "$STARTUP/crt0.o" "$MUSL/include/stdio.h"; do
    if [ ! -f "$f" ]; then
        echo "缺少构建输入：$f" >&2
        exit 3
    fi
done

OUT="$RT/posix_regress"
RTSRC="$SRC/src/msys2-runtime/winsup/rywin"
"$CC" "--目标=x86_64-pc-riyue" "--系统根=$SYSROOT" \
    -标准=gnu11 -优化1 -禁未知警告选项 -禁未用命令行参数 \
    -定HAVE_CONFIG_H -定__日月系统__ -定__日月_musl运行库__ \
    -定_GNU_SOURCE -定___int64_t_defined -定WIN32_WINNT=0x0a00 \
    -包"$RTSRC/local_includes" -包"$RT" -包"$RTSRC/include/override" \
    -包"$MUSL/include" -包"$RTSRC/libc/locale" \
    -系统包含 "$RTSRC/include" -系统包含 "$SYSROOT/usr/include/w32api" \
    -仅编译 "$SRC/测试/posix回归探针.c" -输出 "$OUT.o" || exit 4

"$LD" -机 i386pep -静态链接 -启用自动导入 \
    "$STARTUP/crt0.o" "$GCC/crtbegin.o" \
    "$OUT.o" "$IMPLIB" \
    -库netapi32 "-库路径$GCC" -库gcc -库gcc_eh "$GCC/crtend.o" \
    "-库路径$SYSROOT/usr/lib" "-库路径$SYSROOT/usr/lib/w32api" \
    -库advapi32 -库shell32 -库user32 -库kernel32 -库ntdll \
    -输出 "$OUT.exe" || exit 5

cd "$RT" || exit 6
# exec 单独验证：execv 覆盖自身后，子进程以 42 退出。
./posix_regress.exe --exec
rc_exec=$?
if [ "$rc_exec" -ne 42 ]; then
    echo "posix回归：exec 退出码 $rc_exec（期望 42）" >&2
    exit 7
fi
echo "通过：execv 覆盖自身"

# fork 后再 exec：子进程内 execv 覆盖自身，父进程 waitpid 应拿到 42。
rm -f exec-child.marker
./posix_regress.exe --fork-exec
rc_forkexec=$?
if [ "$rc_forkexec" -ne 0 ]; then
    echo "posix回归：fork+exec 退出码回传失败（退出码 $rc_forkexec）" >&2
    exit 10
fi
echo "通过：fork 后 execv"

timeout 60 ./posix_regress.exe > posix回归.log 2>&1
rc=$?
cat posix回归.log

if [ "$rc" -ne 0 ]; then
    echo "posix回归：探针退出码 $rc" >&2
    exit 8
fi
if ! grep -q "posix回归：全部通过" posix回归.log; then
    echo "posix回归：未看到“全部通过”" >&2
    exit 9
fi
echo "posix回归：通过"
