#!/bin/sh
# 日月 AlpineCN 统一中文布局映射（单一事实源）
#
# 被以下脚本以 `.` 方式 source（必须是 POSIX/BusyBox sh 兼容，LF 行尾）：
#   工具/构建Linux原生栈-wsl.sh    musl 原生 configure 目录 + 路径头覆盖
#   工具/构建中文Busybox-wsl.sh    busybox 中文多合一构建
#   工具/构建中文根文件系统-wsl.sh  rootfs 中文目录/符号链接
#   rywsl/工具/构建镜像配置-wsl.sh  WSL 镜像编译配置（读取同一份映射）
#
# 约定（重要）：shell 变量名一律 ASCII——AlpineCN 的 BusyBox ash 在 C/POSIX
# locale 下不能正确把中文字节识别为变量名字符；中文只出现在“变量值/路径”里。
#
# 设计：所有中文系统目录在此集中定义；musl 编译期默认路径、busybox 安装、
# rootfs 组装都引用这里的变量，避免再出现 /二进制 vs /命令、/配置 vs /章程
# 这类多代命名并存。任何重命名只改本文件，然后整体重建。
#
# 本文件只做变量赋值，不执行有副作用的命令，可被任意脚本安全 source。

# ---- 顶层中文目录（对齐现行 AlpineCN 根 /本干/mini-root）----
RY_D_ETC=章程    # 系统配置（FHS /etc）
RY_D_BIN=命令    # 用户/系统命令与 busybox 多合一（/bin + /usr/bin + /sbin 合并）
RY_D_LIB=库      # 原生动态/静态库与启动对象（/lib + /usr/lib 合并）
RY_D_DEV=设备    # 设备节点（/dev）
RY_D_PROC=进程   # proc 伪文件系统（/proc）
RY_D_SYS=系统    # sysfs（/sys）
RY_D_VAR=数据    # 可变数据（/var：log/mail/run/tmp/lib）
RY_D_TMP=暂存    # 临时文件（/tmp，1777）
RY_D_MNT=挂载    # 临时挂载点（/mnt）
RY_D_MEDIA=介质  # 可移动介质挂载（/media）
RY_D_HOME=家     # 用户家目录根（/home）
RY_D_ROOT=主     # root 家目录（/root）
RY_D_RUN=运行    # 运行时状态（/run）
RY_D_SRV=服务    # 服务/SV 管理文件（/srv）
RY_D_BOOT=引导   # 内核/initrd/引导产物（/boot）
RY_D_ADMIN=管理  # 包管理器等系统管理程序（Alpine /sbin 扩展）
RY_D_OPT=可选    # 可选软件（/opt）

# ---- musl 原生工具链安装前缀（configure 目录）----
# 现行实机验证布局：prefix=/资源，libdir=syslibdir=/库房。
# /资源 作为开发前缀（头文件、开发工具、share），/库房 存放 libc.a、
# 动态加载器 ld-musl 与 crt 对象；运行时 rootfs 内再镜像为 /库。
RY_MUSL_PREFIX=资源
RY_MUSL_LIBDIR=库房
RY_MUSL_SYSLIBDIR=库房

# ---- rootfs 内运行时路径（写入 musl/busybox 编译期默认值）----
# 同时包含中文目录与 FHS 兼容路径（/bin /usr/bin），保证非登录、非交互 shell
# （如 wsl <命令>、脚本子进程）在不读 profile 时也能找到 busybox applet。
# 注意：passwd 的登录 shell 用纯 ASCII 的 /bin/sh——WSL 早期引导/relay 对
# 非 ASCII 的 exec 路径在部分版本返回 EINVAL；中文交互入口仍由 /命令/sh 提供。
RY_PATH_SHELL="/bin/sh"
RY_PATH_SHELL_CN="/命令/sh"
RY_PATH_DEFPATH="/命令:/bin:/usr/bin:/管理:/资源/sbin:/资源/bin"
RY_PATH_ZONEINFO="/资源/share/zoneinfo/"

# ---- busybox 多合一可执行文件与中文主名 ----
RY_BUSYBOX_BIN="命令/多合一"
RY_BUSYBOX_CN_NAME="多合一"

# ---- 镜像默认参数 ----
RY_ROOTFS_BASENAME="中文根"
RY_INIT_NAME="初始"

# 登录 shell profile 使用的标准 PATH（与编译期默认值保持一致）
RY_PROFILE_PATH="$RY_PATH_DEFPATH"

export RY_D_ETC RY_D_BIN RY_D_LIB RY_D_DEV RY_D_PROC RY_D_SYS RY_D_VAR
export RY_D_TMP RY_D_MNT RY_D_MEDIA RY_D_HOME RY_D_ROOT RY_D_RUN
export RY_D_SRV RY_D_BOOT RY_D_ADMIN RY_D_OPT
export RY_MUSL_PREFIX RY_MUSL_LIBDIR RY_MUSL_SYSLIBDIR
export RY_PATH_SHELL RY_PATH_SHELL_CN RY_PATH_DEFPATH RY_PATH_ZONEINFO
export RY_BUSYBOX_BIN RY_BUSYBOX_CN_NAME RY_PROFILE_PATH
