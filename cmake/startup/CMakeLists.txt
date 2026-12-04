# 客户端启动库（crt0 与 premain 桩）子工程，由顶层 ExternalProject 调用。
cmake_minimum_required(VERSION 3.20)
project(rywin_startup LANGUAGES C CXX ASM)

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

set(TARGET_FLAGS "--target=x86_64-pc-riyue" "--sysroot=${RYWIN_SYSROOT}")
set(TARGET_FLAGS_STR "--target=x86_64-pc-riyue --sysroot=${RYWIN_SYSROOT}")
set(COMMON_DEFS
    -DHAVE_CONFIG_H -D__日月系统__ -D__日月__ -U_FORTIFY_SOURCE
    -mcmodel=small -fno-common -fmessage-length=0
    -Wno-unknown-warning-option -Wno-unused-command-line-argument
    -mllvm -x86-chinese-asm=false -fdebug-compilation-dir=.
    -mno-incremental-linker-compatible
    "-fdebug-prefix-map=${RYWIN_BUILD_ROOT}=/build" -O2 -g -gdwarf-4)
# 传入 CMAKE_*_FLAGS 时必须是空格分隔的字符串，否则列表会带分号被当成单个参数。
string(JOIN " " COMMON_DEFS_STR ${COMMON_DEFS})

set(CMAKE_C_FLAGS "${TARGET_FLAGS_STR} ${COMMON_DEFS_STR} -Wwrite-strings")
set(CMAKE_CXX_FLAGS "${TARGET_FLAGS_STR} ${COMMON_DEFS_STR} -fno-rtti -fno-exceptions -fno-use-cxa-atexit -fno-threadsafe-statics -Wwrite-strings")
set(CMAKE_ASM_FLAGS "${TARGET_FLAGS_STR} ${COMMON_DEFS_STR} -D_WIN64")

include_directories("${GEN}" "${CS}/local_includes" "${CS}")
include_directories(SYSTEM "${CS}/include" "${NEWLIB_BUILD}/targ-include" "${NEWLIB_SRC}/libc/include")

set(LIB_SOURCES
    "${CS}/lib/_rywin_crt0_common.cc"
    "${CS}/lib/atexit.c"
    "${CS}/lib/rywin_attach_dll.c"
    "${CS}/lib/rywin_crt0.c"
    "${CS}/lib/dll_entry.c"
    "${CS}/lib/dll_main.cc"
    "${CS}/lib/dso_handle.c"
    "${CS}/lib/libcmain.c"
    "${CS}/lib/premain0.c"
    "${CS}/lib/premain1.c"
    "${CS}/lib/premain2.c"
    "${CS}/lib/premain3.c"
    "${CS}/lib/pseudo-reloc-dummy.c"
    "${CS}/lib/pthreadconst.S")

add_library(rywin_startup STATIC ${LIB_SOURCES})
set_target_properties(rywin_startup PROPERTIES OUTPUT_NAME "启动")

set(CRT0 "${GEN}/crt0.o")
add_custom_command(OUTPUT "${CRT0}"
    COMMAND "${CMAKE_C_COMPILER}" ${TARGET_FLAGS} ${COMMON_DEFS} -Wwrite-strings
            "-I${GEN}" "-I${CS}/local_includes" "-I${CS}"
            -isystem "${CS}/include" -isystem "${NEWLIB_BUILD}/targ-include"
            -isystem "${NEWLIB_SRC}/libc/include"
            -c "${CS}/crt0.c" -o "${CRT0}"
    DEPENDS "${CS}/crt0.c" "${GEN}/config.h" "${GEN}/globals.h"
    COMMENT "编译 crt0.o" VERBATIM)
add_custom_target(rywin_crt0 ALL DEPENDS "${CRT0}")

install(TARGETS rywin_startup ARCHIVE DESTINATION .)
install(FILES "${CRT0}" DESTINATION .)
