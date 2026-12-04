# 可复现干净构建与安装打包设计

日期：2026-12-04

## 目标

从干净检出出发，仅使用仓库源码和明确版本的宿主工具，重建运行时、工具、安装目录和 ZIP；同一环境下多次干净构建产物哈希一致。不承诺旧 MSYS2/Cygwin 二进制 ABI 兼容，所有程序重新编译。

## 范围

### 仓库内重建

- newlib `libc.a`、`libm.a` 和生成的 `targ-include`。
- `crt0.o` 与客户端启动库。
- cygserver 静态库。
- `新日月.dll`、导入库、版本信息和工具。
- 安装目录、ZIP 和构建清单。

### 宿主输入

- 明确版本的补丁 Clang/Clang++/lld。
- CMake、Ninja、Bash、Perl、patch、sed、iconv、windres、llvm-ar、llvm-ranlib。
- 明确版本的 MSYS2 sysroot：GCC 运行库、crtbegin/crtend、Windows 导入库。
- `SOURCE_DATE_EPOCH` 与版本覆盖参数。

### 明确排除

- 旧 `msys-2.0.dll`、旧 `libmsys-2.0.a`、旧 `x86_64-pc-riyue` 构建树。
- `cygwin_internal` 旧二进制兼容别名及旧程序加载测试。
- pacman 包、完整文档镜像、上游测试矩阵、dumper 的 BFD 可选依赖。

## 架构

顶层 CMake 项目负责参数校验、依赖顺序和安装打包；runtime 子项目继续负责 DLL 与工具编译。

1. 顶层配置检查工具、sysroot 和版本参数，禁止自动选择“最新”GCC 目录。
2. newlib ExternalProject 使用本仓库源码和指定 Clang 配置、编译，产出静态库和生成头。
3. 启动目标使用本仓库 `crt0.c` 与 `lib/` 源文件生成 `crt0.o`、`lib启动.a`。
4. cygserver ExternalProject 从 17 个仓库源文件生成 `libcygserver.a`，不再复制预编译库。
5. runtime 子项目接收上述产物路径，构建 DLL、导入库和工具。
6. CTest 调用带超时的运行时冒烟测试。
7. `cmake --install` 安装运行文件、开发文件和许可证；CPack 生成 ZIP。

各阶段构建目录彼此分离；顶层提供 `clean` 目标，只删除本项目管理的新构建目录，不触碰源码或其他仓库。

## 文件职责

- 顶层 `CMakeLists.txt`：唯一构建入口，参数、ExternalProject 编排、CTest、CPack。
- `cmake/宿主工具.cmake`：查找并校验工具与 sysroot，生成工具路径清单。
- `cmake/源码依赖.cmake`：newlib、启动库、cygserver 的源码构建规则。
- `工具/构建运行时.sh`：薄封装，从自身位置推导仓库根目录，支持 `configure/build/test/package/clean`。
- runtime `构建清单.txt`：移除旧静态库复制，接收新依赖路径，增加 install 规则。
- runtime 工具链文件：移除 LLVM 和 sysroot 的机器相关默认值。
- `测试/runtime_smoke.sh`：只测试新构建产物，可指定安装前缀，不使用旧二进制。
- `测试/干净构建.sh`：在独立目录执行完整构建、安装、ZIP 解压验证和两次哈希比较。

## 安装布局

```text
<prefix>/
  新日月.dll
  bin/工具.exe
  lib/lib新日月.dll.a
  include/{rywin,sys,...}/
  share/licenses/日月/{COPYING,COPYING.LIB,COPYING.NEWLIB}
  构建信息.txt
```

不安装 `.map`、`.pdb`、`.o`、CMake 缓存、构建日志或 sysroot 二进制。`DESTDIR` 仅用于安装演练，不得进入包内容。

## 可复现性

- 顶层默认读取 `SOURCE_DATE_EPOCH`；未设置时使用最后提交时间，并写入 `构建信息.txt`。
- 版本信息允许 `RYWIN_VERSION` 和 `RYWIN_RUNTIME_COMMIT` 覆盖，供无 Git 元数据归档使用。
- 归档顺序固定，ZIP 时间戳来自 `SOURCE_DATE_EPOCH`。
- 不在源码树内配置或生成产物；构建日志写入指定构建目录。
- 同环境验收比较 DLL 与 ZIP 的 SHA256，不要求跨路径字节一致。

## 错误处理

- 配置阶段缺少工具、sysroot 库或源文件时立即失败，并列出缺失项。
- 子阶段失败保留完整日志，顶层以非零状态退出，不继续安装或打包。
- 安装使用 CMake 原生规则；清理仅作用于顶层配置记录的子构建目录。
- 冒烟测试使用 10 秒超时，挂死判失败并终止子进程。

## 验收

1. 移走或隔离旧 newlib 构建树和旧运行时库后，完整构建成功。
2. `cmake --install --prefix <目录>` 与 `DESTDIR` 安装均成功。
3. ZIP 只含一个版本化顶层目录，解压后工具可运行。
4. 同环境连续两次干净构建的 DLL、ZIP 哈希一致。
5. 运行时冒烟测试通过，不调用旧 ABI 测试。
6. 安装包不含构建产物、日志、缓存或 sysroot 二进制。