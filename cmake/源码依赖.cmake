set(NEWLIB_SRC "${CMAKE_SOURCE_DIR}/src/msys2-runtime/newlib")
set(NEWLIB_BUILD "${BUILD_ROOT}/newlib")
set(RYWIN_SRC "${CMAKE_SOURCE_DIR}/src/msys2-runtime/winsup/rywin")
set(MSYS_ENV "${CMAKE_SOURCE_DIR}/cmake/msys-env.sh")

find_program(make NAMES make REQUIRED)
message(STATUS "宿主工具 make：${make}")

# clang 自带的内建头（stdarg.h 等）；-nostdinc 后需显式加入，避免误用宿主 mingw 头。
file(GLOB CLANG_RESOURCE_INCLUDES "${RYWIN_LLVM_ROOT}/lib/clang/*/include")
list(SORT CLANG_RESOURCE_INCLUDES)
if(NOT CLANG_RESOURCE_INCLUDES)
    message(FATAL_ERROR "找不到 clang 内建头目录：${RYWIN_LLVM_ROOT}/lib/clang/*/include")
endif()
list(GET CLANG_RESOURCE_INCLUDES -1 CLANG_RESOURCE_INCLUDE)
message(STATUS "clang 内建头：${CLANG_RESOURCE_INCLUDE}")

set(NEWLIB_CONFIGURE_COMMAND
    "${NEWLIB_SRC}/configure"
    "--srcdir=${NEWLIB_SRC}"
    --with-newlib
    --enable-multilib
    --cache-file=/dev/null
    --disable-dependency-tracking
    --program-transform-name=s,y,y,
    --disable-option-checking
    --with-target-subdir=x86_64-pc-riyue
    --build=x86_64-pc-msys
    --host=x86_64-pc-cygwin
    --target=x86_64-pc-riyue
    "CC=${clang} --target=x86_64-pc-riyue -nostdinc -D__日月__ -B${NEWLIB_BUILD}/ -isystem ${NEWLIB_BUILD}/targ-include -isystem ${NEWLIB_SRC}/libc/include -isystem ${CLANG_RESOURCE_INCLUDE} -I${RYWIN_SRC}/include"
    "AR=${llvm_ar}"
    "RANLIB=${llvm_ranlib}"
    "CFLAGS=-g -O2"
)

ExternalProject_Add(rywin_newlib
    SOURCE_DIR "${NEWLIB_SRC}"
    BINARY_DIR "${NEWLIB_BUILD}"
    CONFIGURE_COMMAND
        "${CMAKE_COMMAND}" -E env "SOURCE_DATE_EPOCH=${SOURCE_DATE_EPOCH}"
        "${bash}" "${MSYS_ENV}" ${NEWLIB_CONFIGURE_COMMAND}
    BUILD_COMMAND
        "${CMAKE_COMMAND}" -E env "SOURCE_DATE_EPOCH=${SOURCE_DATE_EPOCH}"
        "${bash}" "${MSYS_ENV}" "${make}" -C "${NEWLIB_BUILD}" -j2 all
    INSTALL_COMMAND ""
    BUILD_BYPRODUCTS
        "${NEWLIB_BUILD}/libc.a"
        "${NEWLIB_BUILD}/libm.a"
        "${NEWLIB_BUILD}/targ-include"
)

message(STATUS "newlib configure 命令：${CMAKE_COMMAND} -E env SOURCE_DATE_EPOCH=${SOURCE_DATE_EPOCH} ${bash} ${MSYS_ENV} ${NEWLIB_CONFIGURE_COMMAND}")
message(STATUS "newlib 产物：${NEWLIB_BUILD}/libc.a")
message(STATUS "newlib 产物：${NEWLIB_BUILD}/libm.a")
message(STATUS "newlib 产物：${NEWLIB_BUILD}/targ-include")

# ---------------------------------------------------------------------------
# 客户端启动库：crt0.o 与 lib启动.a
# ---------------------------------------------------------------------------
get_filename_component(_clang_bin "${clang}" DIRECTORY)
set(CLANGXX "${_clang_bin}/clang++.exe")

set(STARTUP_DIR "${BUILD_ROOT}/startup")
set(STARTUP_BUILD "${STARTUP_DIR}/构建")

ExternalProject_Add(rywin_startup
    SOURCE_DIR "${CMAKE_SOURCE_DIR}/cmake/startup"
    BINARY_DIR "${STARTUP_BUILD}"
    CONFIGURE_COMMAND
        "${bash}" "${MSYS_ENV}" "${CMAKE_COMMAND}"
        -G Ninja "-DCMAKE_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}"
        "-DCMAKE_C_COMPILER=${clang}"
        "-DCMAKE_CXX_COMPILER=${CLANGXX}"
        "-DCMAKE_ASM_COMPILER=${clang}"
        "-DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY"
        "-DRYWIN_SRC=${RYWIN_SRC}"
        "-DNEWLIB_SRC=${NEWLIB_SRC}"
        "-DNEWLIB_BUILD=${NEWLIB_BUILD}"
        "-DRYWIN_SYSROOT=${RYWIN_SYSROOT}"
        -S "${CMAKE_SOURCE_DIR}/cmake/startup"
        -B "${STARTUP_BUILD}"
    BUILD_COMMAND
        "${bash}" "${MSYS_ENV}" "${CMAKE_COMMAND}" --build "${STARTUP_BUILD}" --parallel 2
    INSTALL_COMMAND
        "${CMAKE_COMMAND}" --install "${STARTUP_BUILD}" --prefix "${STARTUP_DIR}"
    DEPENDS rywin_newlib
    BUILD_BYPRODUCTS "${STARTUP_DIR}/lib启动.a" "${STARTUP_DIR}/crt0.o"
)
message(STATUS "启动库产物：${STARTUP_DIR}/lib启动.a、${STARTUP_DIR}/crt0.o")
