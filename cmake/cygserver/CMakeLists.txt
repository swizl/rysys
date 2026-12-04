# cygserver 静态库子工程，由顶层 ExternalProject 调用。
# 源清单与编译定义取自 winsup/cygserver/Makefile.am：libcygserver 不定义 __OUTSIDE_CYGWIN__。
cmake_minimum_required(VERSION 3.20)
project(rywin_cygserver LANGUAGES CXX)

set(CGS "${RUNTIME_SRC}/winsup/cygserver")
set(CS "${RYWIN_SRC}")
set(GEN "${CMAKE_CURRENT_BINARY_DIR}")
if(NOT RYWIN_BUILD_ROOT)
    message(FATAL_ERROR "缺少必需参数 RYWIN_BUILD_ROOT（应由顶层 CMake 传入）")
endif()

include("${RYWIN_CMAKE_DIR}/配置头.cmake")
rywin_generate_config_h("${GEN}")

find_program(PERL_EXECUTABLE perl REQUIRED)
execute_process(
    COMMAND "${PERL_EXECUTABLE}" "${CS}/scripts/mkglobals_h" "${CS}/globals.cc"
    OUTPUT_FILE "${GEN}/globals.h"
    RESULT_VARIABLE _mkglobals_rc)
if(NOT _mkglobals_rc EQUAL 0)
    message(FATAL_ERROR "mkglobals_h 失败：${_mkglobals_rc}")
endif()

set(TARGET_FLAGS_STR "--target=x86_64-pc-riyue --sysroot=${RYWIN_SYSROOT}")
set(COMMON_DEFS
    -DHAVE_CONFIG_H -D__日月系统__ -D__日月__ -U_FORTIFY_SOURCE
    -mcmodel=small -fno-common -fmessage-length=0
    -Wno-unknown-warning-option -Wno-unused-command-line-argument
    -mllvm -x86-chinese-asm=false -fdebug-compilation-dir=.
    -mno-incremental-linker-compatible
    "-fdebug-prefix-map=${RYWIN_BUILD_ROOT}=/build" -O2 -g -gdwarf-4)
string(JOIN " " COMMON_DEFS_STR ${COMMON_DEFS})

set(CMAKE_CXX_FLAGS
    "${TARGET_FLAGS_STR} ${COMMON_DEFS_STR} -fno-rtti -fno-exceptions -fno-use-cxa-atexit -fno-threadsafe-statics -Wwrite-strings -Wimplicit-fallthrough=5")

include_directories("${GEN}" "${CGS}" "${CS}/local_includes" "${CS}")
include_directories(SYSTEM
    "${CS}/include"
    "${NEWLIB_BUILD}/targ-include"
    "${NEWLIB_SRC}/libc/include"
    "${RYWIN_SYSROOT}/usr/include/w32api")

set(CYGSERVER_SOURCES
    "${CGS}/bsd_helper.cc"
    "${CGS}/bsd_log.cc"
    "${CGS}/bsd_mutex.cc"
    "${CGS}/client.cc"
    "${CGS}/cygserver.cc"
    "${CGS}/msg.cc"
    "${CGS}/process.cc"
    "${CGS}/pwdgrp.cc"
    "${CGS}/sem.cc"
    "${CGS}/setpwd.cc"
    "${CGS}/shm.cc"
    "${CGS}/sysv_msg.cc"
    "${CGS}/sysv_sem.cc"
    "${CGS}/sysv_shm.cc"
    "${CGS}/threaded_queue.cc"
    "${CGS}/transport.cc"
    "${CGS}/transport_pipes.cc")

add_library(cygserver STATIC ${CYGSERVER_SOURCES})
target_compile_definitions(cygserver PRIVATE "SYSCONFDIR=\"/etc\"")

install(TARGETS cygserver ARCHIVE DESTINATION .)
