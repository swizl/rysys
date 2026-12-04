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
