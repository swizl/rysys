# 可复现干净构建与安装打包实施计划

> **2026-12-25 重基线说明：** 本计划描述的 MSYS2/newlib/cygserver/CPack 路线已被 **WSL AlpineCN + musl + compiler-rt + 自研垫片 + 7z 自解压安装器** 路线替代。当前真实基线、偏差对照与后续任务见 [2026-12-25-wsl-riyue-baseline.md](./2026-12-25-wsl-riyue-baseline.md)；本文件仅作历史设计与验收思想存档，下方 Task 勾选不代表当前 WSL 路线完成度。

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [x]`) syntax for tracking.

**Goal:** 从干净检出仅用仓库源码和固定宿主工具重建运行时，并生成可安装目录与可复现 ZIP。

**Architecture:** 顶层 CMake 通过 ExternalProject 依次构建 newlib、启动对象、cygserver，再调用 runtime CMake 子项目；安装和 CPack 由顶层统一管理。所有机器相关路径由缓存参数提供。

**Tech Stack:** CMake、Ninja、补丁 Clang/LLVM、Bash、Perl、newlib、CPack ZIP。

## 文件结构

- `构建清单.txt`：顶层参数、工具校验、ExternalProject 编排、CTest、install/CPack。
- `cmake/宿主工具.cmake`：固定 LLVM、GCC 运行库和构建工具位置。
- `cmake/源码依赖.cmake`：newlib、启动库、cygserver 的构建函数。
- `工具/构建运行时.sh`：从脚本位置推导根目录的命令行封装。
- `src/msys2-runtime/winsup/rywin/构建清单.txt`：接收源码构建产物，删除预编译库复制，提供安装目标。
- `src/msys2-runtime/winsup/rywin/配置/工具链-clang-rywin.cmake`：只接受显式工具链参数。
- `测试/运行时冒烟.sh`：新程序超时冒烟，不运行旧 ABI 测试。
- `测试/干净构建.sh`：隔离构建、安装、ZIP 解压和哈希比较。

## 固定配方

### newlib

配置源：`src/msys2-runtime/newlib/configure`。目标别名 `x86_64-pc-riyue`，host 必须为 `x86_64-pc-cygwin` 才能启用 POSIX 特性。

```bash
"$NEWLIB_SRC/configure" \
  --srcdir="$NEWLIB_SRC" --with-newlib --enable-multilib \
  --cache-file=/dev/null --disable-dependency-tracking \
  --program-transform-name=s,y,y, --disable-option-checking \
  --with-target-subdir=x86_64-pc-riyue \
  --build=x86_64-pc-msys --host=x86_64-pc-cygwin --target=x86_64-pc-riyue \
  CC="$CLANG -D__日月__ -B$NEWLIB_BUILD/ -isystem $NEWLIB_BUILD/targ-include -isystem $NEWLIB_SRC/libc/include -I$RYWIN_SRC/include" \
  AR="$LLVM_AR" RANLIB="$LLVM_RANLIB" CFLAGS="-g -O2"
make -C "$NEWLIB_BUILD" -j2 all
```

产物：`$NEWLIB_BUILD/libc.a`、`$NEWLIB_BUILD/libm.a`、`$NEWLIB_BUILD/targ-include`。

### 启动库

编译 `rywin/crt0.c` 生成 `crt0.o`。启动库输入为 `Makefile.am:71-85` 的 14 个源文件：`_rywin_crt0_common.cc`、`atexit.c`、`rywin_attach_dll.c`、`rywin_crt0.c`、`dll_entry.c`、`dll_main.cc`、`dso_handle.c`、`libcmain.c`、`premain0.c` 至 `premain3.c`、`pseudo-reloc-dummy.c`、`pthreadconst.S`。全部使用 runtime 的 target/include/common flags，C++ 加 `-fno-threadsafe-statics`，汇编加 `-D_WIN64`。归档使用 `llvm-ar crsD`。

启动库先用普通 `llvm-ar` 归档；`mkimport` 的导入符号合并在 Task 7 验证工具运行时处理，不得复制 sysroot 的 `libmsys-2.0.a`。

### cygserver

源清单来自 `winsup/cygserver/Makefile.am:18-35`，共 17 个：`bsd_helper.cc bsd_log.cc bsd_mutex.cc client.cc cygserver.cc msg.cc process.cc pwdgrp.cc sem.cc setpwd.cc shm.cc sysv_msg.cc sysv_sem.cc sysv_shm.cc threaded_queue.cc transport.cc transport_pipes.cc`。

编译定义 `-D__日月系统__ -D__日月__ -DSYSCONFDIR="\"<sysconfdir>\""`，不得定义 `__OUTSIDE_CYGWIN__` 或 `__日月内部__`。include 顺序：cygserver、rywin/local_includes、生成的 config.h、rywin/include、newlib/targ-include、newlib/libc/include、w32api。归档为 `libcygserver.a`。

### 可复现性

所有与 target 相关的编译与链接都必须满足以下条件，否则两次干净构建的产物哈希会不同：

- 编译加 `-mno-incremental-linker-compatible`：clang 默认在 COFF 目标文件头写入编译时刻 `TimeDateStamp`。静态库成员（特别是启动库合并进 `lib新日月.dll.a` 的对象）会因此带上时刻，导致 ZIP 哈希不一致；该 flag 使时间戳恒为 0。需覆盖 newlib 的 CC、启动库、cygserver 与 runtime 四处。
- 链接加 `--no-insert-timestamp`：固定 PE 文件头时间戳。
- 全流程导出同一个 `SOURCE_DATE_EPOCH`，并配合 `-fdebug-compilation-dir=.`、`-fdebug-prefix-map=$BUILD_ROOT=/build` 归一调试路径。

### Task 1: 固定构建与冒烟入口

**Files:**
- Modify: `工具/构建运行时.sh`
- Modify: `测试/运行时冒烟.sh`

- [x] Step 1: 将 `构建运行时.sh` 改为 `set -euo pipefail`，用 `ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)` 推导根目录；读取 `BUILD_ROOT`、`INSTALL_PREFIX`、`SOURCE_DATE_EPOCH`，不再写死 `D:/src/rysys`。
- [x] Step 2: 增加 `configure/build/test/package/clean` 五个动作；configure 调用顶层 CMake，build 调用 `cmake --build`，test 调用 `ctest`，package 调用 `cpack`，clean 仅删除 `$BUILD_ROOT` 且断言其位于 `$ROOT/构建/` 下。
- [x] Step 3: 将 `运行时冒烟.sh` 改为接受第一个参数为产物目录，默认 `$ROOT/构建/中文/工具`；删除旧二进制参数分支，仅验证 `路径转换.exe -u D:/src/riyue` 在 10 秒内返回 `/d/src/riyue` 或 `/cygdrive/d/src/riyue`。
- [x] Step 4: 运行 `bash -n 工具/构建运行时.sh 测试/运行时冒烟.sh`，再运行 `bash 测试/运行时冒烟.sh`；预期通过。
- [x] Step 5: 提交 `build: 参数化构建入口并移除旧 ABI 冒烟`。

### Task 2: 顶层参数与宿主工具校验

**Files:**
- Create: `构建清单.txt`
- Create: `cmake/宿主工具.cmake`

- [x] Step 1: 顶层要求 CMake >= 3.20、Ninja；定义缓存参数 `RYWIN_LLVM_ROOT`、`RYWIN_SYSROOT`、`RYWIN_GCC_VERSION`、`BUILD_ROOT`、`INSTALL_PREFIX`、`SOURCE_DATE_EPOCH`、`RYWIN_VERSION`、`RYWIN_RUNTIME_COMMIT`。`BUILD_ROOT` 默认 `$CMAKE_SOURCE_DIR/构建/干净`，其余无机器相关默认值。
- [x] Step 2: 在 `宿主工具.cmake` 使用 `find_program` 查找 clang、clang++、ld.lld、llvm-ar、llvm-ranlib、llvm-nm、llvm-objcopy、cmake、ninja、bash、perl、patch、sed、iconv、windres、git；任一缺失立即 `message(FATAL_ERROR)`。
- [x] Step 3: 校验 `${RYWIN_LLVM_ROOT}/bin/{clang.exe,clang++.exe,ld.lld.exe}` 存在；校验 `${RYWIN_SYSROOT}/usr/lib/gcc/x86_64-pc-cygwin/${RYWIN_GCC_VERSION}/{libgcc.a,libgcc_eh.a,crtbegin.o,crtend.o}`、`usr/lib/{kernel32,ntdll,netapi32,advapi32,shell32,user32,userenv,psapi,dbghelp}.a`、`usr/lib/w32api` 存在。禁止 GLOB 后取最新目录。
- [x] Step 4: 未提供 `SOURCE_DATE_EPOCH` 时执行 `git log -1 --format=%ct`；失败则使用 0。写入配置缓存，保证同一次构建所有子项目读取相同值。
- [x] Step 5: 运行 `cmake -S . -B 构建/配置测试 -G Ninja -DRYWIN_LLVM_ROOT=D:/src/riyue/rylang/llvm/llvm-build -DRYWIN_SYSROOT=C:/tools/msys64 -DRYWIN_GCC_VERSION=16.2.0`；预期配置成功，缺少参数时预期明确失败。
- [x] Step 6: 提交 `build: 增加顶层构建参数与宿主工具校验`。

### Task 3: newlib 源码构建

**Files:**
- Create: `cmake/源码依赖.cmake`
- Modify: `构建清单.txt`

- [x] Step 1: 使用 `ExternalProject_Add(rywin_newlib)`，`SOURCE_DIR` 指向仓库 `src/msys2-runtime/newlib`，`BINARY_DIR` 为 `$BUILD_ROOT/newlib`，`CONFIGURE_COMMAND` 使用上文完整配方；`BUILD_COMMAND` 为 `make -C <BINARY_DIR> -j2 all`，`INSTALL_COMMAND` 为空。
- [x] Step 2: 将 newlib 的 `libc.a`、`libm.a`、`targ-include` 声明为顶层 `BYPRODUCTS`，使 runtime 配置可依赖它们。
- [x] Step 3: 在顶层打印实际 configure 命令和三个产物路径；运行仅 newlib 目标的构建，确认不读取旧 `x86_64-pc-riyue` 目录。
- [x] Step 4: 校验 `llvm-nm` 可打开新 `libc.a`，`targ-include/sys/config.h` 存在；提交 `build: 从源码重建 newlib`。

### Task 4: crt0 与启动库源码构建

**Files:**
- Modify: `cmake/源码依赖.cmake`
- Modify: `构建清单.txt`

- [x] Step 1: 增加 `rywin_startup` ExternalProject，编译 `rywin/crt0.c` 与上述 14 个启动源；C/C++ 分别使用 `clang.exe`/`clang++.exe`，所有命令带 `--target=x86_64-pc-riyue --sysroot=$RYWIN_SYSROOT`。
- [x] Step 2: 使用 `-I$RYWIN_SRC/local_includes -I$NEWLIB_BUILD/targ-include -isystem $RYWIN_SRC/include -isystem $NEWLIB_SRC/libc/include`，定义 `-DHAVE_CONFIG_H -D__日月系统__ -D__日月__`，生成独立 `config.h`。
- [x] Step 3: 以 `llvm-ar crsD` 生成 `$BUILD_ROOT/startup/lib启动.a`，BYPRODUCTS 包含该库和 `crt0.o`。
- [x] Step 4: 新增 C++ 启动探针，只调用 `_msys_crt0_common` 相关链接检查；先用 lld 与占位 DLL 导入库验证启动对象可解析，再在 Task 7 做真实运行验证。
- [x] Step 5: 构建 `rywin_startup`，确认归档中无来自 sysroot 的旧对象；提交 `build: 从源码构建 crt0 与客户端启动库`。

### Task 5: cygserver 源码构建

**Files:**
- Modify: `cmake/源码依赖.cmake`

- [x] Step 1: 增加 `rywin_cygserver` ExternalProject，逐个编译 17 个源文件到 `$BUILD_ROOT/cygserver/obj`，定义和 include 使用固定配方，不定义 `__OUTSIDE_CYGWIN__`。
- [x] Step 2: 使用 `llvm-ar crsD` 生成 `$BUILD_ROOT/cygserver/libcygserver.a`。
- [x] Step 3: 构建并用 `llvm-nm -u` 检查；未定义符号只能指向新 DLL 导出、Windows 系统库或 GCC 运行库，不得包含旧 `cygwin_internal`。
- [x] Step 4: 提交 `build: 从源码重建 cygserver 静态库`。

### Task 6: runtime 切换到源码依赖

**Files:**
- Modify: `src/msys2-runtime/winsup/rywin/构建清单.txt`
- Modify: `src/msys2-runtime/winsup/rywin/配置/工具链-clang-rywin.cmake`
- Modify: `src/msys2-runtime/winsup/rywin/rywin.din`
- Modify: `src/msys2-runtime/winsup/rywin/include/sys/cygwin.h`
- Modify: `src/msys2-runtime/winsup/rywin/cxx.cc`

- [x] Step 1: 工具链文件删除 LLVM/sysroot 默认值，要求 `RYWIN_LLVM_ROOT`、`RYWIN_SYSROOT` 已由顶层传入；保留 CYGWIN 系统和 target 设置。
- [x] Step 2: `构建清单.txt` 增加缓存参数 `NEWLIB_BUILD`、`STARTUP_BUILD`、`CYGSERVER_BUILD`，将 `NEWLIB_LIBC`、`NEWLIB_LIBM`、`TARGET_BUILD_DIR`、`RYWIN_CRT0`、`RYWIN_CRT_LIB`、`CYGSERVER_LIB` 改为这些目录下的源码产物。
- [x] Step 3: 删除复制 `_CRT_PREBUILT`、`_CYGSERVER_PREBUILT` 的 custom_command 和 objcopy 重定义步骤，改为依赖顶层 BYPRODUCTS。
- [x] Step 4: `GCC_LIB_DIR` 改为 `$RYWIN_SYSROOT/usr/lib/gcc/x86_64-pc-cygwin/$RYWIN_GCC_VERSION`，不做 GLOB 排序。
- [x] Step 5: `rywin.din` 恢复仅导出 `rywin_internal NOSIGFE`，删除 `include/sys/cygwin.h` 的 `cygwin_internal` 声明；`cxx.cc` 删除不再需要的 `__cygwin_size_t` 前置声明。
- [x] Step 6: DLL 链接增加 `--no-insert-timestamp`；顶层固定 `SOURCE_DATE_EPOCH` 后重新配置并构建，确认 `=== BUILD_OK ===`。
- [x] Step 7: 提交 `build: 运行时改用源码重建依赖并移除旧 ABI`。

### Task 6b: 合并启动库的 DLL 导入符号

**Files:**
- Modify: `cmake/源码依赖.cmake`
- Modify: `构建清单.txt`

- [x] Step 1: 在 runtime DLL 链接完成后调用仓库 `scripts/mkimport`，参数为 `--cpu=x86_64 --ar=$LLVM_AR --as=$CLANG --nm=$LLVM_NM --objcopy=$LLVM_OBJCOPY`，输入 DLL 导入库和 Task 4 的启动对象，输出安装用 `lib/lib新日月.dll.a`。
- [x] Step 2: `--replace` 清单取自 `rywin/Makefile.am:469-524`，通过顶层生成的 response 文件传入，避免 Windows 命令行长度限制。
- [x] Step 3: 工具链接改用合并后的导入库，不再单独链接 `lib启动.a`；验证 `路径转换.exe` 只依赖新 DLL，启动符号均来自新构建对象。
- [x] Step 4: 运行 CTest；失败时检查 `mkimport` 日志和导入库符号，不恢复旧 `libmsys-2.0.a`。
- [x] Step 5: 提交 `build: 从源码生成完整客户端导入库`。
### Task 7: 构建后冒烟与 DLL 部署

**Files:**
- Modify: `构建清单.txt`
- Modify: `src/msys2-runtime/winsup/rywin/构建清单.txt`
- Modify: `测试/运行时冒烟.sh`

- [x] Step 1: runtime 增加 post-build 步骤，将 DLL 复制到工具目录；该复制只发生在构建目录。
- [x] Step 2: 顶层 `enable_testing()`，新增 CTest 测试 `运行时冒烟`，`COMMAND bash $SOURCE_ROOT/测试/运行时冒烟.sh $RUNTIME_BUILD/工具`，设置 15 秒超时。
- [x] Step 3: 增加一个 C++ 分配器探针，创建 `std::vector<int>` 后析构，验证默认分配表不会递归；将探针链接到新 DLL 并纳入 CTest。
- [x] Step 4: 运行 `ctest --test-dir 构建/干净 --output-on-failure`；预期 `运行时冒烟` 和分配器探针均通过。
- [x] Step 5: 提交 `test: 增加新运行时构建冒烟与分配器回归`。

### Task 8: 安装规则与开发文件

**Files:**
- Modify: `构建清单.txt`
- Modify: `src/msys2-runtime/winsup/rywin/构建清单.txt`

- [x] Step 1: runtime 安装 `新日月.dll` 到 `.`，工具到 `bin`，导入库到 `lib`，`rywin/include` 头文件到 `include`，许可证到 `share/licenses/日月`。
- [x] Step 2: 顶层合并安装 newlib 的 `targ-include` 与 `newlib/libc/include` 公共头，保持相对目录；跳过内部生成缓存和私有头。
- [x] Step 3: 生成 `构建信息.txt`，包含版本、提交、`SOURCE_DATE_EPOCH`、Clang/GCC 版本和目标平台；安装到 `.`。
- [x] Step 4: 使用 `cmake --install 构建/干净 --prefix 构建/安装测试`，断言 DLL、bin 工具、lib 导入库、include 头文件和许可证存在，且无 `.o/.map/.pdb/.log/CMakeCache.txt`。
- [x] Step 5: 提交 `build: 增加运行时安装布局与开发文件`。

### Task 9: CPack ZIP

**Files:**
- Modify: `构建清单.txt`

- [x] Step 1: `include(CPack)`，设置 `CPACK_GENERATOR ZIP`、`CPACK_PACKAGE_FILE_NAME "日月-${RYWIN_VERSION}-x86_64"`、`CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON`；不设置绝对安装前缀。
- [x] Step 2: 设置 `CPACK_SOURCE_IGNORE_FILES` 排除 `构建/`、`.git/`、`*.log`、`*.o`、`*.tmp`，避免误打包源码树产物。
- [x] Step 3: 运行 `cpack --config 构建/干净/CPackConfig.cmake -B 构建/发行`；用 `unzip -l` 断言所有条目均在 `日月-<版本>-x86_64/` 下。
- [x] Step 4: 解压到隔离目录，将 `路径转换.exe` 所在目录加入 PATH，运行 `bash 测试/运行时冒烟.sh <解压目录>/bin`；预期通过。
- [x] Step 5: 提交 `build: 生成单顶层目录的运行时 ZIP`。

### Task 10: 隔离验收与可复现性

**Files:**
- Create: `测试/干净构建.sh`
- Modify: `工具/构建运行时.sh`

- [x] Step 1: 脚本创建两个独立构建根 `构建/验收一` 和 `构建/验收二`，依次执行完整 configure/build/test/install/package；每次使用同一 `SOURCE_DATE_EPOCH`。
- [x] Step 2: 验收前将旧 `src/msys2-runtime/x86_64-pc-riyue` 改名为临时备份名，构建结束后恢复；若任一阶段失败，用 trap 保证恢复。
- [x] Step 3: 比较两次 `新日月.dll` 和 ZIP 的 SHA256；不一致时输出差异并失败。
- [x] Step 4: 执行 `DESTDIR=构建/暂存 cmake --install 构建/验收一`，确认文件位于暂存前缀且包内不包含 `DESTDIR` 路径。
- [x] Step 5: 运行完整验收，保存日志到构建目录；确认无旧 `msys-2.0.dll`、`libmsys-2.0.a` 被复制或链接。
- [x] Step 6: 提交 `test: 增加隔离干净构建与同环境可复现验收`。

## 完成判据

- 每个任务提交均可从当前 HEAD 复现上一任务的产物。
- 隔离旧构建树后完整构建成功。
- 安装目录与 ZIP 解压目录冒烟通过。
- 两次干净构建 DLL/ZIP 哈希一致。
- 不承诺旧二进制兼容，不提交构建日志或二进制产物。