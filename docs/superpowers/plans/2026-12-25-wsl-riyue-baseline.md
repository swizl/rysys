# 日月运行时（rysys）实施计划：当前基线与后续

> 本文件于 2026-12-25 重基线。早期《可复现干净构建与安装打包实施计划》（MSYS2/newlib/cygserver/CPack 路线）的原文保留在文末「附录 A」作为历史记录，**其 Task 勾选状态不再代表当前 WSL 路线的完成度**。

## 1. 当前事实基线（已交付）

### 1.1 产品与目标

- 产物：**新日月运行时 0 号**，目标三元组 `x86_64-pc-riyue`，PE/COFF、LP64，`__WCHAR_TYPE__ = unsigned short`。
- 系统层：msys2-runtime（Cygwin 血统）的 `winsup/rywin` 子目录，输出 `新日月.dll` 与 26 个系统工具 exe。
- 客户端层：musl 头文件 + `libc.a`，经 `ry_syscall.o`、`rywin_shim.o`、`setjmp_win64.o`、`emutls.o` 桥接到 `新日月.dll`。
- 运行时库决策（已锁定）：**全部 GCC 运行时（libgcc/libgcc_eh/libstdc++/crtbegin.o/crtend.o）替换为 LLVM compiler-rt builtins**；本阶段不引入 libc++/libunwind，C++ 全局符号由自研垫片提供。
- 备选 `x86_64-pc-cygwin` 系统根方案：**已取消**（2026-12-25 用户确认 riyue 路线已足够）。

### 1.2 构建环境（实际跑通的链路）

- WSL2 发行版 **AlpineCN**（BusyBox 1.38 中文版；无 tail、无进程替换；iconv 不支持 GBK）。
- 自定义中文内核 `C:/src/wsl/research/bzImage-cn`（注：该文件曾丢失，见 §4 风险 R1）。
- 仓库内构建器：补丁版 CMake 分支 **rymb**，位于 `/构建/rymb/构建器`，其中文命令映射层在 `cmMakefile::ExecuteCommand`/`IsFunctionBlocked` 之前，方言表含 `绝对→ABSOLUTE`、`设置源文件属性→set_source_files_properties` 等。
- LLVM 树：`/src/llvm23`（clang/lld/llvm-ar/llvm-nm/llvm-objdump）。
- WSL 构建树（**在仓库外**）：`/src/rysys-build`，下分 `runtime/`、`musl/`、`startup/`；系统根 `/src/sysroot`。
- Windows 侧 7-Zip 负责生成自解压安装器（SFX 模块 `7z.sfx`）。

### 1.3 已入库成果（main 分支）

| 提交 | 内容 |
| --- | --- |
| `6adf20d` | `release(ryrel)`：`ryrel/新日月-0-x86_64-安装器.exe`（4,810,950 字节，SHA-256 `51F1BA44DA8CF068221A2D349633362A747FF2A586C8B9762EBB925C18AB62A1`）+ `ryrel/说明.md` + `ryrel/.gitignore` 放行 exe |
| `8ea6ae8` | `build(rywin)`：compiler-rt 替换 GCC 运行时并打通整链的 20 个文件（+779/−110），含全部垫片、兼容头、脚本与构建清单修复 |

关键源码入口（仓库内）：

- 运行时构建清单：`src/msys2-runtime/winsup/rywin/构建清单.txt`
- 配置入口：`配置/配置头.配置脚本`（导出 `C编译器`/`C++编译器`/版本）、`配置/源码依赖.配置脚本`、`配置/启动库/构建清单.txt`、`配置/后台服务/构建清单.txt`
- 垫片与兼容层：
  - `src/msys2-runtime/winsup/rywin/lib/ry_builtins_shim.c`（`__acrt_iob_func`/`__mingw_fprintf`/`__compilerrt_abort_impl`/`__alloca`，底层 musl）
  - `src/msys2-runtime/winsup/rywin/lib/ry_cxx_shim.cc`（全局 new/delete、sized/nothrow、最小 `__cxa_*`）
  - `src/msys2-runtime/winsup/rywin/include/override/new`
  - `src/msys2-runtime/winsup/rywin/include/sys/_tz_structs.h`、`include/sys/queue.h`
  - `src/msys2-runtime/winsup/rywin/scripts/mk_lld_def.sh`（八进制字节直写 GBK 导出名 `LIBRARY "新日月.dll"`，绕开不支持 GBK 的 iconv）
  - `scripts/gentls_offsets`（POSIX awk 重写，去 gawk）、`scripts/mkvers.sh`（`--目标/--系统根/-定/-fdeclspec` 转交）
- 分配器探针：`测试/分配器探针.cc`

### 1.4 已验证结果（Windows 侧实测）

1. 安装器（7z SFX）解包 → `payload/setup.ps1` 静默安装到 `C:\Riyue` 或任意 `-安装目录`，退出码 0；安装脚本把 `<目录>\bin` 加入当前用户 PATH。
2. 安装目录约 36 MiB、641 个文件：`新日月.dll`（约 13 MB）、`bin\`（26 工具 + DLL 副本 + 探针）、`include\`（221 头）、`lib\lib新日月.dll.a` 等、`musl\lib\`（libc.a、crt0.o、lib启动.a、ry_syscall.o、rywin_shim.o、setjmp_win64.o、emutls.o 等 9 项）、`share\licenses\日月\`。
3. `bin\分配器探针.exe` 退出码 0，输出「分配器探针通过」。
4. `bin\路径转换.exe -u C:\` 输出 `/cygdrive/c/`，退出码 0；`进程列表.exe` 正常列出混合进程视图。
5. PE 字符串/导入扫描：`新日月.dll` 不含 `libgcc_s/libgcc/libstdc++/libwinpthread/libunwind/libssp`；导入仅系统 DLL（kernel32、ntdll、ws2_32、dnsapi、shell32 等）。

> 已知小瑕疵：部分控制台中文在 GBK/UTF-8 代码页错配时显示乱码，不影响退出码与字节正确性。

## 2. 与旧计划的偏差（为什么不能直接勾 Task 1–10）

| 维度 | 旧计划（2026-12-04） | 实际交付（2026-12-25） |
| --- | --- | --- |
| 宿主环境 | Windows 原生 MSYS2（`C:/tools/msys64`） | WSL2 AlpineCN + `/构建/rymb` 补丁 CMake |
| C 库/客户端 | newlib（libc.a/libm.a/targ-include） | musl（自有 `src/musl-rywin` 构建 + win32 兼容头） |
| 服务组件 | cygserver 17 源文件静态库 | 本阶段未构建 cygserver，工具直接走 DLL/系统调用 |
| GCC 运行时 | 仍引用 sysroot 的 GCC 运行库与 crtbegin/end | 全部移除，compiler-rt builtins + 自研 C/C++ 垫片 |
| 打包 | 顶层 CMake/CPack ZIP，单顶层目录 | 7-Zip SFX 单 exe + `setup.ps1`，目录布局手工/脚本暂存 |
| 可复现 | 两次干净构建 DLL/ZIP 哈希一致（`-mno-incremental-linker-compatible`、`--no-insert-timestamp`、`SOURCE_DATE_EPOCH`） | **尚未做双构建哈希验收**；时间戳归一未系统验证 |
| 构建入口 | `工具/构建运行时.sh` → 顶层 `构建清单.txt` → CMake/CTest/CPack | 实际经 `/src` 下手工/一次性脚本（`research/ry-stage.sh`、`ry-pack.sh`，**这些临时脚本已被清理，未入库**） |
| 产物入库 | 计划明确「不提交二进制产物」 | 已把安装器 exe 作为正式 release 提交到 `ryrel/`（用户明确要求） |

结论：旧计划的 Task 1–10 勾选项对应一条**已被放弃的 MSYS2/newlib 链路**；其中可复用的是验收思想（冒烟、分配器探针、安装布局、无旧 msys-2.0.dll），但脚本与编排需要按 WSL 路线重做并入库。

## 3. 后续任务（WSL 路线）

> 优先级：P0 = 让链路可由仓库复现；P1 = 可复现/质量；P2 = 产品化。每项均应独立提交，提交信息沿用 `build(rywin)/test/release/docs` 约定。

### P0-1：把 WSL 构建与打包脚本固化进仓库

**现状问题**：真正生成 `ryrel` 安装器的 `ry-stage.sh`/`ry-pack.sh` 是 `research/` 下一次性脚本，已随清理丢失；WSL 构建树在仓库外 `/src/rysys-build`。他人（或未来的自己）无法仅凭仓库重建发布物。

**任务**：

- [x] 在 `工具/` 下新增 WSL 路线入口（`工具/构建运行时-wsl.sh`，与旧 MSYS2 入口并存），子命令：`config/build/stage/pack/smoke/clean/all`，并提供中文别名 `配置/编译/暂存/打包/冒烟/干净/全部`（提交 `4488c3b`）。
- [x] 脚本用 `ROOT=$(cd "$(dirname "$0")/.." && pwd)` 推导仓库根；通过环境变量接收 `RY_BUILD_ROOT`（默认 `/src/rysys-build`）、`RY_SYSROOT`（默认 `/src/sysroot`）、`RY_LLVM_ROOT`（默认 `/src/llvm23`）、`RY_REL_DIR`（默认 `$ROOT/ryrel`），不写死个人路径之外的隐式状态。
- [x] 把暂存逻辑（cmake `--install` runtime 到 prefix、合并 `musl/{include,win32,lib}`、复制 `lib启动.a`/`crt0.o`、**把 `新日月.dll` 复制进 `bin/`**、复制分配器探针、按实际存在清单装许可证）固化为 `stage` 子命令。
- [x] 把 7z SFX 打包固化：payload 目录 + 带 UTF-8 BOM 的 `setup.ps1` + `安装/sfx配置.txt`（`RunProgram` 调 `setup.ps1 -静默`）+ `7z.sfx` 拼接；输出名 `新日月-<版本>-x86_64-安装器.exe`。
- [x] `安装/setup.ps1` 模板入库，含 `payload/` 与平铺两种布局兼容、用户 PATH 追加、幂等安装。
- [x] **WSL 端到端实跑通过（2026-12-25）**：`stage → pack → smoke` 全绿，重新生成 `ryrel/新日月-0-x86_64-安装器.exe`（4,810,977 字节，SHA-256 `f13a31a6ab3eba9c0b77b88f9592d85a7b29157e925c0b5b55b4d3ed8cb379ae`），Windows 侧 `测试/安装验收.ps1` 复验 **21/21 PASS**；WSL `smoke` 子命令下探针输出「分配器探针通过」、`路径转换.exe -u C:\` 输出 `/cygdrive/c/`。
  - 本轮同时修复三个真实问题：
    1. **AlpineCN 引导损坏（R1 根因）**：`/init -> /初始化` 悬空且系统全面中文化（`/配置`=`/etc`、`/命令`=`/bin`、`/管理`=`/sbin`、`/资源`=`/usr`、`/库房`=`/var/lib` 等），而微软 WSL init 硬编码 `/etc/wsl.conf`、`/bin/sh`、`/etc/passwd`、`/sbin/ldconfig`。通过在 ext4 上补齐英文标准路径→中文目录的相对符号链接、合并 `/bin`/`/usr`/`/mnt`（保留 WSL 自建的 wslinfo/wslg）、写 `/etc/wsl.conf`（automount 回 `/mnt`、关闭 ldconfig/fstab）、写 `/etc/ld-musl-x86_64.path`、实体化 `/初始化` 修复。**这些改动在 AlpineCN 的 vhdx 内，不在 git 仓库**；重建环境时需重做，故 P0-2 的环境恢复说明仍是必需项。
    2. **rymb 补丁 CMake 不替换中文变量占位**：`configure_file(... @ONLY)` 对 `@配置程序@`、`${配置程序}` 原样保留（最小复现确认仅英文变量可替换），导致生成的 `安装运行时.配置脚本` 残留占位、`cmake --install` 报 `no such file or directory`。修复：`配置/安装运行时.模板` 改用英文占位 `@RY_CMAKE_PROGRAM@/@RY_RUNTIME_BUILD_DIR@`，`构建清单.txt` 在 configure 前从中文变量镜像赋值；目录改用 `CMAKE_CURRENT_*` 内建变量。
    3. **部分工具缺可执行位**：`路径转换.exe` 经 install 后为 `0644`，WSL binfmt 无 `x` 位直接 `Permission denied`；`stage` 末尾对 `*.exe/*.dll` 统一 `chmod 0755`（Windows 资源管理器不依赖该位，故原 Windows 验收未暴露）。
  - 脚本默认值据此校正：`RY_BUILD_ROOT=/src/rysys-bld1`（顶层 Ninja 编排树，本地化生成文件名为 `构建.构建文件`），`CMAKE_MAKE_PROGRAM=/src/bin/ninja`（包装器，不能指向 cmake），实际产物在 `/src/rysys-build/{musl,startup,cygserver,runtime}`。

### P0-2：环境恢复说明与内核依赖解耦

- [x] 内核依赖解耦（2026-12-25 实测）：清空 `.wslconfig` 的 `kernel=` 后 `wsl --shutdown`，WSL 2.7.11 以**自带默认内核 6.18.33.2** 启动 AlpineCN 成功，`/bin/sh`、`/mnt/c`、WSLInterop binfmt 正常，`路径转换.exe -u C:\` 输出 `/cygdrive/c/`；反向对照：`kernel=` 指向缺失文件时 `WSL_E_CUSTOM_KERNEL_NOT_FOUND`。结论：用户态构建不再硬依赖 `research/bzImage-cn`（该文件 17,334,784 字节、无重建脚本入库，仅作定制留存）。
- [x] AlpineCN 引导恢复固化：新增 `工具/恢复AlpineCN引导.sh`（`--check/--apply/--root`，幂等、只补不删、带时间戳备份），覆盖顶层英文路径桥、`/usr` 子目录、`/bin/sh`、`/sbin/ldconfig`、`/etc/wsl.conf`、`/etc/ld-musl-x86_64.path`、`/init`↔`/初始化` 修复与 binfmt 冒烟；在线 `--check` 全绿、重复 `--apply` 无额外改动，并支持挂 vhdx 的离线 `--root` 救援。背景与离线步骤写入 `ryrel/说明.md`。
- [x] 记录构建链版本基线（`ryrel/说明.md`「构建环境与版本基线」表）：rymb 补丁 CMake `/构建/rymb/构建器`（自举、非 git 树，无远程提交可钉，已注明）；LLVM `clang 23.0.0git` `/src/llvm23`（源码 `/src/llvm-project`，同样非 git 工作树）；ninja=samu 1.9.0 + `/src/bin/ninja` 包装器；Binutils ld 2.45.1；Alpine 3.25.0。一键获取脚本暂缺（rymb/llvm 均为本地自举产物，体积大且无远端钉版），后续若建镜像/子模块再补。
- [x] 记录 Windows 侧 7-Zip 要求与 SFX 许可：7-Zip 22.01 x64 + `C:\Program Files\7-Zip\7z.sfx`（216,576 字节）；说明文档注明 7-Zip 许可以 LGPL-2.1-or-later 为主、再分发需随附其 `License.txt`（当前 `share/licenses/日月/` 未含 7-Zip 许可文本）。
- [x] 顺手修正 `ryrel/说明.md` 发布物表为当前安装器真实值（4,810,977 字节 / `F13A31A6…379AE`），并把“从源码重建”从已丢失的 `research/ry-stage.sh` 更新为入库的 `工具/构建运行时-wsl.sh` 子命令。

### P1-1：WSL 路线的冒烟与安装验收脚本

- [x] 新增 `测试/安装验收.ps1`（Windows 侧，UTF-8 BOM）：解包安装器 → 静默装到临时目录 → 断言 DLL/bin/include/lib/musl/share 计数 → 运行 `分配器探针.exe`（退出码 0）、`路径转换.exe -u C:\`（输出 `/c/` 或 `/cygdrive/c/`）、`进程列表.exe` → PE 扫描无 GCC 运行时名 → 清理临时目录。**已对 `ryrel/新日月-0-x86_64-安装器.exe` 实跑 21/21 PASS（提交 `4488c3b`）**；脚本按“严格 UTF-8 失败回退 GBK”解码子进程输出，兼容探针 UTF-8 与旧工具 GBK。
- [ ] 新增 `测试/运行时冒烟-wsl.sh`：在 WSL 内调用 Windows exe（`*.exe` 经 binfmt 或 `/mnt/c` 路径），复用上述断言；替代旧 `测试/运行时冒烟.sh` 的 MSYS2 假设（cygpath/timeout）。
- [x] 把验收脚本接入 P0-1 入口的 `冒烟` 子命令；以退出码表达成败（0 全过 / 非 0 有失败），日志直接输出到终端不入库。**2026-12-25 WSL 实跑：探针 + 路径转换均符合预期（退出码 0）**；WSL 内冒烟直接调用 stage 目录的 Windows PE（经 WSLInterop binfmt），无需额外 `测试/运行时冒烟-wsl.sh` 封装。

### P1-2：可复现构建（对齐旧计划目标，但落在 WSL 工具链）

- [x] 编译/链接选项确认补齐（2026-12-25）：runtime C/C++ 公共选项本就含 `-禁增量链接兼容`（`-mno-incremental-linker-compatible`）、`-调试编译目录=.`、`-调试路径映射 ...=/build`，DLL 链接含 `-无时间戳`（`--no-insert-timestamp`）。本轮新补两处：① **26 个工具/探针 exe 的链接选项加 `-无时间戳`**（`src/msys2-runtime/winsup/rywin/构建清单.txt` 主 `工具链接选项` 与 dumper 分支），此前 25 个 exe 的 PE TimeDateStamp 均为链接时刻、DLL 却为 0；② **musl 独立构建脚本 `src/musl-rywin/build_musl.sh` 的 CFLAGS（含 setjmp/emutls 两条独立命令）加 `-禁增量链接兼容`**——这是最后一个隐藏非确定源：musl 的 `.o` 由独立 bash+clang 编译，不走 CMake 公共选项，COFF 头偏移 4..7 写入编译时刻，导致 `libc.a/start.o/ry_syscall.o/...` 两次构建不同。实测修复后所有 PE/COFF 时间戳字段为 0。
- [x] 新增 `测试/干净构建-wsl.sh`（BusyBox sh 兼容）：用**彼此独立的顶层编排树 `RY_BUILD_ROOT` + CMake 缓存 `构建根目录`（ExternalProject 子构建根）+ `RY_STAGE_DIR` + `RY_REL_DIR`** 各跑一次完整 配置→编译→暂存→打包，比对 DLL、导入库、全部 exe 与最终安装器 SHA-256；另提供 `--pack-only` 快速验证打包层、`--keep` 保留证据。为此给 `工具/构建运行时-wsl.sh` 的 stage 探针/启动库回退路径增加 `RY_SUB_BUILD_ROOT` 覆盖，避免独立根错误回退到共享 `/src/rysys-build`。
- [x] 静态库/归档确定性：musl `libc.a` 归档由 `ar crs` 改 **`crsD`** 且成员清单 `find | sort`（确定性成员头 + 稳定顺序）；启动库与 cygserver 归档实测成员 `0/0 Jan 1 1970`（llvm-ar D / llvm-lib 默认 deterministic）。7z 打包：`工具/构建运行时-wsl.sh` 在**所有 payload 文件（含后注入 BOM 的 setup.ps1）落位之后**统一 `touch -d @$SOURCE_DATE_EPOCH`，7z 加 **`-mtc=off -mta=off`**（不记 NTFS 创建/访问时间），保留 `-mx=7 -ms=on`。踩坑：时间归一反模式——若放在复制 setup.ps1 之前，该文件带当前时间入档，两次安装器仍不同（偏移落在 7z 头/压缩流）。
- [x] **双哈希验收记录（2026-12-25，EPOCH=1766620800）**：两个独立干净构建根 A/B 全量构建后，脚本退出码 0，`新日月.dll`、`lib新日月.dll.a`、全部 26 个 `bin/*.exe` 与最终 `新日月-0-x86_64-安装器.exe` **逐字节 SHA-256 完全一致**；最终安装器哈希 `ce923f3c14f737a1470aa3028745fef88d7cbffaa5757edd62881b0f97a4b8e1`（4,798,311 字节）。该安装器已复制回 `ryrel/` 并通过 Windows `测试/安装验收.ps1` **21/21 PASS**。复现命令：`wsl -d AlpineCN -- sh 测试/干净构建-wsl.sh`（约 25 分钟，产物默认清理；`--keep` 保留 `/tmp/ry-repro`），快速打包层校验：`sh 测试/干净构建-wsl.sh --pack-only`。

### P1-3：工作区行尾噪音治理

- [x] 仓库原 `core.autocrlf=true` 且**无 `.gitattributes`**，工作区曾整体 LF 化，导致 `git status` 长期显示 7000+ 个纯行尾 M，极易误提交。
- [x] 增加 `.gitattributes`（提交 `e119dd1`）：默认 `* text=auto eol=lf`；`*.sh`、`*.c/*.cc/*.h`、`*.py`、`*.cmake`、`*.心`、中文 `*.模板`、`工具/**`/`配置/**` 等强制 `text eol=lf`；`*.ps1` 保持 **LF + UTF-8 BOM**（PS 5.1 凭 BOM 正确解析，已实跑验证）；`*.bat/*.cmd/*.sln` 用 `eol=crlf`；`*.exe/*.dll/*.a/*.o/*.7z/*.ico` 等标 `binary`。
- [x] 用独立 `chore: 归一换行并引入 .gitattributes` 提交（`e119dd1`）处理，配合 `git add --renormalize .`；该提交**不混入**任何逻辑改动——6 个被归一化的已跟踪文件去 CR 后 blob 字节逐一比对一致，提交后 `git status --porcelain` 为 0。

### P2-1：发布产品化

- [ ] 用 `gh release create v0-riyue ryrel/新日月-0-x86_64-安装器.exe` 发 GitHub Release（附 `说明.md` 摘要与 SHA-256），仓库内 `ryrel/` 保留或改为只存校验和（取决于是否接受仓库体积）。
- [ ] 安装器代码签名（当前 SmartScreen 未知发布者）；提供卸载器与「从 PATH 移除」逻辑。
- [ ] 控制台中文代码页统一：工具启动时 `SetConsoleOutputCP(CP_UTF8)` 或在输出层做 GBK/UTF-8 适配，消除乱码。

### P2-2：运行时功能推进（独立于打包）

- [ ] 心语言/日月语义层探针与 POSIX 回归（详见 `docs/日月标准.md` 与后续规格）。
- [ ] 评估 cygserver 是否为命名服务/IPC（shm/sem/msg）所必需；若需要，按 WSL 工具链补建 `libcygserver.a`，否则在文档明确裁剪范围。
- [ ] musl 客户端覆盖度：补齐未导出的 libc 函数与 `__cxa_*`/异常路径（当前为最小垫片，C++ 异常与静态构造支持有限）。

## 4. 风险与环境约束

- **R1（当前阻断）WSL 自定义内核丢失**：`C:\Users\jalenli\.wslconfig` 指向 `C:/src/wsl/research/bzImage-cn`，该文件曾缺失导致 AlpineCN 启动报 `E_UNEXPECTED`；复制 WSL 默认 `tools/kernel`（PE 格式）改名不被 `kernel=` 接受。沙箱禁止代理改写 `.wslconfig`，需用户手动注释 `kernel=` 行并 `wsl --shutdown`（原配置备份在 `C:\Users\jalenli\.wslconfig.bak-20261225`）。AlpineCN 磁盘 `C:\src\wsl\AlpineCN\ext4.vhdx`（约 29.9 GB）完好。
- **R2 构建树在仓库外**：`/src/rysys-build`、`/构建/rymb`、`/src/llvm23`、`/src/sysroot` 均不在 git 内，P0-1/P0-2 完成前发布物不可由干净检出复现。
- **R3 行尾/编码**：AlpineCN BusyBox 无 `tail`、无进程替换；iconv 不支持 GBK；PowerShell 5.1 对无 BOM 的 UTF-8 脚本按 GBK 解析。相关规避已固化在 `mk_lld_def.sh` 与「PS1 注入 BOM」步骤，后续脚本需延续。
- **R4 二进制入库体积**：安装器 4.6 MB、含 13 MB DLL 的压缩包已进入 git 历史；若后续频繁提交新版本，仓库会膨胀，建议 P2-1 后改为 Release 附件 + 仓库仅存校验和。

## 5. 完成判据（WSL 路线重定义）

- [ ] 干净环境按 `工具/构建运行时-wsl.sh`（或文档）能从仓库源码 + 固定版本宿主工具重建 `新日月.dll`、26 工具、musl 客户端库与安装器。
- [x] `测试/安装验收.ps1` 在全新 Windows 临时目录一键通过：26 工具、探针、路径转换、进程列表、PE 依赖扫描共 21 项断言全绿（2026-12-25 对已发布安装器实测，提交 `4488c3b`）。
- [ ] 两次独立干净构建的 DLL 与安装器 SHA-256 一致（或书面记录不可复现项及原因）。
- [x] 仓库 `git status` 不再因行尾出现海量噪音：`.gitattributes` 生效，归一化提交后 `git status --porcelain` 为 0（提交 `e119dd1`）。
- [ ] 每个阶段独立提交并推送，发布物与 `ryrel/说明.md`、GitHub Release（如启用）三者版本/校验和一致。

---

## 附录 A：历史计划（2026-12-04，MSYS2/newlib/CPack 路线，已被替代）

> 以下为 `docs/superpowers/plans/2026-12-04-reproducible-build.md` 原文要点存档。该路线的环境假设（Windows 原生 MSYS2、newlib、cygserver、CPack ZIP、`C:/tools/msys64`）与最终采用的 WSL/musl/compiler-rt/7z 路线不同；保留仅为追溯设计决策与可复用的验收思想。

**原 Goal**：从干净检出仅用仓库源码和固定宿主工具重建运行时，并生成可安装目录与可复现 ZIP。

**原 Architecture**：顶层 CMake 通过 ExternalProject 依次构建 newlib、启动对象、cygserver，再调用 runtime CMake 子项目；安装和 CPack 由顶层统一管理。

**原 Tech Stack**：CMake、Ninja、补丁 Clang/LLVM、Bash、Perl、newlib、CPack ZIP。

**原固定配方要点**：newlib 配置 `--build=x86_64-pc-msys --host=x86_64-pc-cygwin --target=x86_64-pc-riyue`；启动库 14 源文件（`_rywin_crt0_common.cc`、`atexit.c`、`rywin_attach_dll.c`、`rywin_crt0.c`、`dll_entry.c`、`dll_main.cc`、`dso_handle.c`、`libcmain.c`、`premain0..3.c`、`pseudo-reloc-dummy.c`、`pthreadconst.S`）；cygserver 17 源文件；可复现性要求 `-mno-incremental-linker-compatible`、`--no-insert-timestamp`、统一 `SOURCE_DATE_EPOCH` 与调试路径归一。

**原 Task 序列**（状态属旧路线，不再作为当前完成度依据）：

1. 固定构建与冒烟入口（`工具/构建运行时.sh`、`测试/运行时冒烟.sh`）。
2. 顶层参数与宿主工具校验（`构建清单.txt`、`cmake/宿主工具.cmake`）。
3. newlib 源码构建。
4. crt0 与启动库源码构建。
5. cygserver 源码构建。
6. runtime 切换到源码依赖；6b 合并启动库 DLL 导入符号。
7. 构建后冒烟与 DLL 部署（含 C++ 分配器探针）。
8. 安装规则与开发文件（DLL/bin/lib/include/许可证/构建信息）。
9. CPack ZIP（单顶层目录 `日月-<版本>-x86_64/`）。
10. 隔离验收与可复现性（`测试/干净构建.sh`，双构建哈希一致）。

**原完成判据**：隔离旧构建树后完整构建成功；安装目录与 ZIP 解压目录冒烟通过；两次干净构建 DLL/ZIP 哈希一致；不承诺旧二进制兼容，不提交构建日志或二进制产物。

> 注：原判据最后一条「不提交二进制产物」已被用户 2026-12-25 的明确指令覆盖——release 安装器已提交至 `ryrel/`（提交 `6adf20d`）。

---

## 2026-12-26 发布仓库迁移：`ryrel/` → 独立仓库 `swizl/ryrel`

发布产物不再随 rysys 仓库管理，迁移到独立仓库 <https://github.com/swizl/ryrel>：

- 新仓库首提交 `48a443d`（`main`），包含：
  - `新日月-0-x86_64-安装器.exe`：4,798,311 字节，SHA-256 `CE923F3C14F737A1470AA3028745FEF88D7CBFFAA5757EDD62881B0F97A4B8E1`（即 rysys `42d7eef` 的可复现版本）；
  - `新日月-0-x86_64-安装器.旧版51F1BA44.exe`：4,810,950 字节，SHA-256 `51F1BA44DA8CF068221A2D349633362A747FF2A586C8B9762EBB925C18AB62A1`（迁移时从 `C:\src\wsl\ryrel` 工作区归档的最早游离版本，仅留档）；
  - `说明.md`（rysys 版原文）、`README.md`（新仓库入口）、`.gitignore`（放行 exe）。
- rysys 侧变更：
  - `git rm -r ryrel/`：二进制与说明从 rysys 当前树移除（历史提交 `6adf20d`、`42d7eef` 中仍可追溯）；
  - `工具/构建运行时-wsl.sh` 的 `RY_REL_DIR` 默认由 `<仓库>/ryrel` 改为 `<仓库>/../ryrel`（即 `C:\src\wsl\ryrel`，可用环境变量覆盖）；
  - `测试/安装验收.ps1` 安装器搜索顺序改为 `..\ryrel`（排除“旧版”标记）→ 仓内 `ryrel\`（回退）→ `-安装器` 显式指定。
- 本文件上文出现的 `ryrel/...` 路径与哈希为 2026-12-25 当时的历史记录，不再代表当前布局；GitHub Release 条目（P2-1）仍未执行。
