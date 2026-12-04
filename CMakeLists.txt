cmake_minimum_required(VERSION 3.20)

project(rywin NONE)

if(NOT CMAKE_GENERATOR STREQUAL "Ninja")
    message(FATAL_ERROR "本项目要求 Ninja 生成器")
endif()

set(BUILD_ROOT "${CMAKE_SOURCE_DIR}/构建/干净" CACHE PATH "ExternalProject 子构建目录")
set(RYWIN_LLVM_ROOT "" CACHE PATH "LLVM 安装目录")
set(RYWIN_SYSROOT "" CACHE PATH "MSYS2 sysroot")
set(RYWIN_GCC_VERSION "" CACHE STRING "sysroot 中的 GCC 版本")
if(NOT INSTALL_PREFIX)
    set(INSTALL_PREFIX "${BUILD_ROOT}/安装" CACHE PATH "安装前缀")
endif()
set(SOURCE_DATE_EPOCH "" CACHE STRING "可复现构建时间戳")
if(NOT RYWIN_VERSION)
    set(RYWIN_VERSION "0" CACHE STRING "项目版本")
endif()
if(NOT DEFINED RYWIN_RUNTIME_COMMIT)
    execute_process(
        COMMAND git rev-parse HEAD
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        OUTPUT_VARIABLE rywin_runtime_commit
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
        RESULT_VARIABLE rywin_rev_parse_result
    )
    if(NOT rywin_rev_parse_result EQUAL 0)
        set(rywin_runtime_commit "")
    endif()
    set(RYWIN_RUNTIME_COMMIT "${rywin_runtime_commit}" CACHE STRING "运行时源码提交")
endif()

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/宿主工具.cmake")

include(ExternalProject)
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/源码依赖.cmake")

# ---------------------------------------------------------------------------
# CTest 冒烟测试（先构建，再运行 ctest）
# ---------------------------------------------------------------------------
enable_testing()

add_test(NAME runtime_smoke
         COMMAND "${bash}" "${CMAKE_SOURCE_DIR}/测试/runtime_smoke.sh" "${RUNTIME_BUILD}/工具")
set_tests_properties(runtime_smoke PROPERTIES TIMEOUT 15)

add_test(NAME 分配器探针 COMMAND "${RUNTIME_BUILD}/分配器探针.exe")
set_tests_properties(分配器探针 PROPERTIES TIMEOUT 15)

# ---------------------------------------------------------------------------
# 安装：newlib 公共头 + 委托运行时子项目安装
# ---------------------------------------------------------------------------
install(DIRECTORY "${NEWLIB_BUILD}/targ-include/" DESTINATION include
        FILES_MATCHING PATTERN "*.h")
install(DIRECTORY "${NEWLIB_SRC}/libc/include/" DESTINATION include
        FILES_MATCHING PATTERN "*.h")

# 运行时（DLL/工具/导入库/头文件/构建信息/许可证）由运行时子项目安装。
# DESTDIR 环境变量会被子进程继承，DESTDIR 安装同样生效。
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/cmake/安装运行时.cmake.in"
               "${CMAKE_CURRENT_BINARY_DIR}/安装运行时.cmake" @ONLY)
install(SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/安装运行时.cmake")

# ---------------------------------------------------------------------------
# CPack：单顶层目录的 ZIP 发行包
# ---------------------------------------------------------------------------
set(CPACK_GENERATOR ZIP)
set(CPACK_PACKAGE_NAME "日月")
set(CPACK_PACKAGE_VERSION "${RYWIN_VERSION}")
set(CPACK_PACKAGE_FILE_NAME "日月-${RYWIN_VERSION}-x86_64")
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)
# 源码包忽略规则：排除构建树、版本库与编译产物。
set(CPACK_SOURCE_IGNORE_FILES
    "/构建/"
    "/build-check/"
    "/.git/"
    ".log$"
    ".o$"
    ".tmp$"
    ".exe$")
include(CPack)
