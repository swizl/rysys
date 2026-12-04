# CMake toolchain: clang cross-ish build targeting x86_64-pc-riyue,
# using the MSYS2 installation as sysroot.
#
# Usage:
#   cmake -G Ninja -S winsup/rywin -B 构建/cmake-clang \
#         -DCMAKE_TOOLCHAIN_FILE=winsup/rywin/cmake/toolchain-clang-rywin.cmake

if(NOT DEFINED RYWIN_ROOT)
  message(FATAL_ERROR "缺少必需参数 RYWIN_ROOT（应由顶层 CMake 传入工具链文件）")
endif()

set(CMAKE_SYSTEM_NAME CYGWIN)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

# 必须用打了「中文内建宏」补丁的 clang：它给 x86_64-pc-riyue 定义
# __日月__ / __日月64__，而不再定义 __CYGWIN__ / __CYGWIN64__。
if(NOT DEFINED RYWIN_CLANG_ROOT)
  message(FATAL_ERROR "缺少必需参数 RYWIN_CLANG_ROOT（应由顶层 CMake 传入工具链文件）")
endif()
# 编译器探测的 try_compile 子工程不会继承父工程的 -D 缓存变量，
# 必须显式声明要透传的变量，否则子工程里 RYWIN_ROOT 未定义。
set(CMAKE_TRY_COMPILE_PLATFORM_VARIABLES RYWIN_ROOT RYWIN_CLANG_ROOT)
set(CMAKE_C_COMPILER   "${RYWIN_CLANG_ROOT}/bin/clang.exe")
set(CMAKE_CXX_COMPILER "${RYWIN_CLANG_ROOT}/bin/clang++.exe")
set(CMAKE_ASM_COMPILER "${RYWIN_CLANG_ROOT}/bin/clang.exe")

set(CMAKE_ASM_SOURCE_FILE_EXTENSIONS s;S;asm)

set(_rywin_target "--target=x86_64-pc-riyue")
set(_rywin_sysroot "--sysroot=${RYWIN_ROOT}")

set(CMAKE_C_FLAGS_INIT   "${_rywin_target} ${_rywin_sysroot}")
set(CMAKE_CXX_FLAGS_INIT "${_rywin_target} ${_rywin_sysroot}")
set(CMAKE_ASM_FLAGS_INIT "${_rywin_target} ${_rywin_sysroot}")

# We only need the compiler to be able to compile probes, not link them.
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE NEVER)
