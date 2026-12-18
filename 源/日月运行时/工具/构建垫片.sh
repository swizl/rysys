#!/bin/bash
# 构建并运行最小运行时 NT 垫片探针（静态探针 + FFI 用 DLL）。
# 用法：bash 源/日月运行时/工具/构建垫片.sh
# 注意：bash 变量名用 ASCII（多字节变量名不保证可用）。
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)
LLVM=${RYWIN_LLVM_ROOT:-$ROOT/../rylang/llvm/llvm-build}
CC="$LLVM/bin/clang"

export PATH="$LLVM/bin:/d/msys2/mingw64/bin:/usr/bin:/bin:$PATH"
export MSYS2_ARG_CONV_EXCL='*'

cd "$ROOT"
mkdir -p 构建/垫片探针 build-shim

for name in 垫片 垫片32 垫片网络 垫片同步; do
    "$CC" -优化2 -用链接器=lld -输入编码=UTF-8 -执行编码=UTF-8 \
        -仅编译 "源/日月运行时/垫片/$name.c" -输出 "构建/$name.o"
done

"$CC" -优化2 -用链接器=lld -输入编码=UTF-8 -执行编码=UTF-8 \
    源/日月运行时/测试/垫片探针.c 构建/垫片.o 构建/垫片32.o 构建/垫片网络.o 构建/垫片同步.o \
    -输出 构建/垫片探针.exe -库bcrypt -库ws2_32

./构建/垫片探针.exe
RC=$?

# FFI 用 DLL：ASCII 名字，导出全部 C 符号，供日月侧 `外部 函数` 绑定。
"$CC" -优化2 -共享 -用链接器=lld -输入编码=UTF-8 -执行编码=UTF-8 \
    源/日月运行时/垫片/垫片.c 源/日月运行时/垫片/垫片32.c 源/日月运行时/垫片/垫片网络.c \
    源/日月运行时/垫片/垫片同步.c \
    -输出 build-shim/ryrt_shim.dll -库bcrypt -库ws2_32 -链接器,--导出全部符号

ls -l build-shim/ryrt_shim.dll
echo "RC=$RC"
exit "$RC"
