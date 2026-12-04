set(NEWLIB_SRC "${CMAKE_SOURCE_DIR}/src/msys2-runtime/newlib")
set(NEWLIB_BUILD "${BUILD_ROOT}/newlib")
set(RYWIN_SRC "${CMAKE_SOURCE_DIR}/src/msys2-runtime/winsup/rywin")

find_program(make NAMES make REQUIRED)
message(STATUS "宿主工具 make：${make}")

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
    "CC=${clang} -D__日月__ -B${NEWLIB_BUILD}/ -isystem ${NEWLIB_BUILD}/targ-include -isystem ${NEWLIB_SRC}/libc/include -I${RYWIN_SRC}/include"
    "AR=${llvm_ar}"
    "RANLIB=${llvm_ranlib}"
    "CFLAGS=-g -O2"
)

ExternalProject_Add(rywin_newlib
    SOURCE_DIR "${NEWLIB_SRC}"
    BINARY_DIR "${NEWLIB_BUILD}"
    CONFIGURE_COMMAND
        "${CMAKE_COMMAND}" -E env "SOURCE_DATE_EPOCH=${SOURCE_DATE_EPOCH}"
        "${bash}" -c [=[exec "$@"]=] -- ${NEWLIB_CONFIGURE_COMMAND}
    BUILD_COMMAND "${make}" -C "${NEWLIB_BUILD}" -j2 all
    INSTALL_COMMAND ""
    BUILD_BYPRODUCTS
        "${NEWLIB_BUILD}/libc.a"
        "${NEWLIB_BUILD}/libm.a"
        "${NEWLIB_BUILD}/targ-include"
)

message(STATUS "newlib configure 命令：${CMAKE_COMMAND} -E env SOURCE_DATE_EPOCH=${SOURCE_DATE_EPOCH} ${NEWLIB_CONFIGURE_COMMAND}")
message(STATUS "newlib 产物：${NEWLIB_BUILD}/libc.a")
message(STATUS "newlib 产物：${NEWLIB_BUILD}/libm.a")
message(STATUS "newlib 产物：${NEWLIB_BUILD}/targ-include")