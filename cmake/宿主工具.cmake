function(rywin_find_host_tool variable name)
    find_program(${variable} NAMES ${name})
    if(NOT ${variable})
        message(FATAL_ERROR "缺少宿主工具：${name}")
    endif()
endfunction()

foreach(tool IN ITEMS clang clang++ ld.lld llvm-ar llvm-ranlib llvm-nm llvm-objcopy cmake ninja bash perl patch sed iconv windres git)
    string(MAKE_C_IDENTIFIER "${tool}" tool_variable)
    if(tool MATCHES "^(clang|clang\\+\\+|ld\\.lld|llvm-ar|llvm-ranlib|llvm-nm|llvm-objcopy)$")
        find_program(${tool_variable}
            NAMES ${tool}
            PATHS "${RYWIN_LLVM_ROOT}/bin"
            NO_DEFAULT_PATH
        )
        if(NOT ${tool_variable})
            find_program(${tool_variable} NAMES ${tool})
        endif()
        if(NOT ${tool_variable})
            message(FATAL_ERROR "缺少 LLVM 工具：${tool}（RYWIN_LLVM_ROOT=${RYWIN_LLVM_ROOT}）")
        endif()
        message(STATUS "LLVM 工具 ${tool}：${${tool_variable}}")
    else()
        rywin_find_host_tool(${tool_variable} "${tool}")
        message(STATUS "宿主工具 ${tool}：${${tool_variable}}")
    endif()
endforeach()

foreach(tool IN ITEMS clang clang++ ld.lld)
    string(MAKE_C_IDENTIFIER "${tool}" tool_variable)
    set(tool_path "${${tool_variable}}")
    if(NOT EXISTS "${tool_path}")
        message(FATAL_ERROR "LLVM 工具不存在：${tool_path}")
    endif()
endforeach()

if(NOT RYWIN_LLVM_ROOT OR NOT EXISTS "${RYWIN_LLVM_ROOT}/bin/clang.exe"
   OR NOT EXISTS "${RYWIN_LLVM_ROOT}/bin/clang++.exe"
   OR NOT EXISTS "${RYWIN_LLVM_ROOT}/bin/ld.lld.exe")
    message(FATAL_ERROR "RYWIN_LLVM_ROOT 必须包含 bin/clang.exe、bin/clang++.exe 和 bin/ld.lld.exe")
endif()

if(NOT RYWIN_SYSROOT OR NOT RYWIN_GCC_VERSION)
    message(FATAL_ERROR "必须提供 RYWIN_SYSROOT 和 RYWIN_GCC_VERSION")
endif()

set(gcc_dir "${RYWIN_SYSROOT}/usr/lib/gcc/x86_64-pc-cygwin/${RYWIN_GCC_VERSION}")
foreach(file IN ITEMS libgcc.a libgcc_eh.a crtbegin.o crtend.o)
    if(NOT EXISTS "${gcc_dir}/${file}")
        message(FATAL_ERROR "sysroot 缺少 GCC 文件：${gcc_dir}/${file}")
    endif()
endforeach()

if(NOT IS_DIRECTORY "${RYWIN_SYSROOT}/usr/lib/w32api")
    message(FATAL_ERROR "sysroot 缺少目录：${RYWIN_SYSROOT}/usr/lib/w32api")
endif()

set(rywin_import_layouts)
foreach(library IN ITEMS kernel32 ntdll netapi32 advapi32 shell32 user32 userenv psapi dbghelp)
    set(candidates
        "${RYWIN_SYSROOT}/usr/lib/lib${library}.a"
        "${RYWIN_SYSROOT}/usr/lib/${library}.a"
        "${RYWIN_SYSROOT}/usr/lib/w32api/lib${library}.a"
        "${RYWIN_SYSROOT}/usr/lib/w32api/${library}.a"
    )
    set(resolved "")
    foreach(candidate IN LISTS candidates)
        if(EXISTS "${candidate}")
            set(resolved "${candidate}")
            break()
        endif()
    endforeach()
    if(NOT resolved)
        message(FATAL_ERROR "sysroot 缺少导入库 ${library}.a（usr/lib 或 usr/lib/w32api）")
    endif()
    list(APPEND rywin_import_layouts "${library}=${resolved}")
endforeach()
list(JOIN rywin_import_layouts "\n  " rywin_import_layouts)
message(STATUS "系统导入库解析结果：\n  ${rywin_import_layouts}")

if(NOT SOURCE_DATE_EPOCH)
    execute_process(
        COMMAND "${git}" log -1 --format=%ct
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        RESULT_VARIABLE rywin_git_result
        OUTPUT_VARIABLE SOURCE_DATE_EPOCH
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
    if(NOT rywin_git_result EQUAL 0 OR NOT SOURCE_DATE_EPOCH MATCHES "^[0-9]+$")
        set(SOURCE_DATE_EPOCH "0")
    endif()
    set(SOURCE_DATE_EPOCH "${SOURCE_DATE_EPOCH}" CACHE INTERNAL "固定构建时间戳" FORCE)
endif()
message(STATUS "SOURCE_DATE_EPOCH：${SOURCE_DATE_EPOCH}")