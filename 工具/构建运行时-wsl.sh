#!/bin/sh
# =============================================================================
# 新日月运行时 —— WSL(AlpineCN) + musl + compiler-rt 路线构建/打包/验收入口
#
# 与旧的 工具/构建运行时.sh（Windows 原生 MSYS2 + newlib + CPack ZIP）并存，
# 本脚本对应 2026-12-25 重基线后的实际交付路线：
#   WSL AlpineCN -> /构建/rymb 补丁 CMake -> LLVM clang/lld ->
#   musl + compiler-rt + 自研垫片 -> 新日月.dll + 26 工具 ->
#   暂存目录 -> 7-Zip 自解压安装器 exe（独立发布仓库 ../ryrel）
#
# 用法:
#   sh 工具/构建运行时-wsl.sh <命令>
#
# 命令:
#   config    配置顶层 CMake 构建树（ExternalProject 编排 musl/启动库/cygserver/runtime）
#   build     编译全部目标
#   stage     cmake --install 到暂存目录，并补齐 bin 内 DLL 与分配器探针
#   pack      用 7-Zip 生成单文件自解压安装器到 ryrel/
#   smoke     运行分配器探针 / 路径转换 等 Windows 侧冒烟（需 Windows 互操作）
#   clean     删除构建树与暂存目录（保留 ryrel 发布物，需输入 yes 确认）
#   all       config -> build -> stage -> pack
#
# 兼容中文命令名（配置/编译/暂存/打包/冒烟/干净/全部）。
#
# 可用环境变量覆盖默认值:
#   RY_BUILD_ROOT   顶层 CMake 构建树   默认 /src/rysys-build
#   RY_LLVM_ROOT    LLVM(clang/lld) 树  默认 /src/llvm23
#   RY_SYSROOT      目标系统根          默认 /src/sysroot
#   RY_BUILDER      补丁 CMake 构建器   默认 /构建/rymb/构建器/bin/构建器
#   RY_STAGE_DIR    安装暂存目录        默认 /src/ryrel-stage
#   RY_REL_DIR      发布目录(Windows)   默认 <仓库>/../ryrel（独立发布仓库）
#   RY_VERSION      版本号              默认 0
#   RY_EPOCH        SOURCE_DATE_EPOCH   默认固定 1766620800（可复现）
#   RY_SEVENZ       Windows 7z.exe 路径 默认 /mnt/c/Program Files/7-Zip/7z.exe
#   RY_SFX          7z.sfx 模块         默认 /mnt/c/Program Files/7-Zip/7z.sfx
#
# 说明：shell 变量一律用 ASCII 名，避免在非 UTF-8 locale 下解析中文标识符
# 出错；中文仅出现在文件名字面量与 CMake 中文缓存键（数据）中。
# =============================================================================

set -u

# ---- 路径推导 -------------------------------------------------------------
SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPO_ROOT=$(CDPATH= cd -- "$SCRIPT_DIR/.." && pwd)

# 注意：RY_BUILD_ROOT 是“顶层 CMake/Ninja 编排树”（含 构建.构建文件 与
# ExternalProject 的 *-prefix/stamp）；真正的子构建与产物目录是 /src/rysys-build
# （由顶层 ExternalProject 固定）。已验证的顶层树为 /src/rysys-bld1。
: "${RY_BUILD_ROOT:=/src/rysys-bld1}"
: "${RY_LLVM_ROOT:=/src/llvm23}"
: "${RY_SYSROOT:=/src/sysroot}"
: "${RY_BUILDER:=/构建/rymb/构建器/bin/构建器}"
# 本地化 CMake 把 build.ninja 改名为 构建.构建文件；/src/bin/ninja 包装器负责
# 在当前目录做 -f 映射。CMAKE_MAKE_PROGRAM 必须指向该包装器，不能指向 cmake。
: "${RY_NINJA:=/src/bin/ninja}"
: "${RY_STAGE_DIR:=/src/ryrel-stage}"
# 发布物自 2026-12-26 起由独立仓库 swizl/ryrel 管理，默认输出到与 rysys
# 同级的 ../ryrel 工作区（WSL 内为 /mnt/c/src/wsl/ryrel）；可用 RY_REL_DIR 覆盖。
: "${RY_REL_DIR:=$REPO_ROOT/../ryrel}"
: "${RY_VERSION:=0}"
: "${RY_EPOCH:=1766620800}"
: "${RY_SEVENZ:=/mnt/c/Program Files/7-Zip/7z.exe}"
: "${RY_SFX:=/mnt/c/Program Files/7-Zip/7z.sfx}"

DLL_NAME="新日月.dll"
INSTALLER_NAME="新日月-${RY_VERSION}-x86_64-安装器.exe"

# ---- 日志辅助（BusyBox 无 tail，不依赖它）----------------------------------
info()  { printf '\033[1;36m[ry]\033[0m %s\n' "$*"; }
ok()    { printf '\033[1;32m[ry ok]\033[0m %s\n' "$*"; }
warn()  { printf '\033[1;33m[ry !]\033[0m %s\n' "$*" >&2; }
die()   { printf '\033[1;31m[ry x]\033[0m %s\n' "$*" >&2; exit 1; }

check_builder() {
  [ -x "$RY_BUILDER" ] || die "找不到补丁 CMake 构建器：$RY_BUILDER（设置 RY_BUILDER 覆盖）"
}

# =============================================================================
# config
# =============================================================================
do_config() {
  check_builder
  [ -d "$REPO_ROOT" ] || die "仓库根不存在：$REPO_ROOT"
  info "配置顶层构建树：$RY_BUILD_ROOT"
  mkdir -p "$RY_BUILD_ROOT"

  # LLVM根目录/系统根目录/构建时间戳/日月版本 都是 CMake CACHE 变量（不读同名
  # 环境变量），必须经 -D 传入；中文键名由 UTF-8 shell 与补丁构建器直接处理。
  "$RY_BUILDER" \
    -S "$REPO_ROOT" \
    -B "$RY_BUILD_ROOT" \
    -G Ninja \
    -DCMAKE_MAKE_PROGRAM="$RY_NINJA" \
    -DLLVM根目录="$RY_LLVM_ROOT" \
    -D系统根目录="$RY_SYSROOT" \
    -D构建时间戳="$RY_EPOCH" \
    -D日月版本="$RY_VERSION" \
    "$@" || die "顶层 CMake 配置失败"

  ok "配置完成：$RY_BUILD_ROOT"
}

# =============================================================================
# build
# =============================================================================
do_build() {
  check_builder
  # 本地化 Ninja 生成文件名为「构建.构建文件」（不是 build.ninja）。
  if [ ! -f "$RY_BUILD_ROOT/build.ninja" ] && [ ! -f "$RY_BUILD_ROOT/构建.构建文件" ]; then
    die "未找到 $RY_BUILD_ROOT 下的 build.ninja/构建.构建文件，请先执行：$0 config"
  fi
  info "编译全部目标（含 musl / 启动库 / cygserver / runtime / 工具 / 探针）"
  # 构建器 --build 会在该目录自行识别生成文件；若本地化命名导致识别失败，
  # 回退到 ninja 包装器直接按 构建.构建文件 构建 all。
  if ! "$RY_BUILDER" --build "$RY_BUILD_ROOT"; then
    warn "构建器 --build 失败，尝试 ninja 包装器直接构建"
    ( cd "$RY_BUILD_ROOT" && "$RY_NINJA" all ) || die "编译失败"
  fi
  ok "编译完成"
}

# =============================================================================
# stage（安装到独立前缀，补齐 runtime 安装规则遗漏项）
# =============================================================================
do_stage() {
  check_builder
  [ -d "$RY_BUILD_ROOT" ] || die "构建树不存在：$RY_BUILD_ROOT，请先执行 config/build"

  info "清空暂存目录：$RY_STAGE_DIR"
  rm -rf "$RY_STAGE_DIR"
  mkdir -p "$RY_STAGE_DIR"

  info "cmake --install 顶层构建树 -> $RY_STAGE_DIR"
  # 顶层 安装(脚本 .../安装运行时.配置脚本) 会委托 runtime 子项目安装；
  # 顶层自身安装 musl 的 include/win32 与 7 个客户端库。
  "$RY_BUILDER" --install "$RY_BUILD_ROOT" --prefix "$RY_STAGE_DIR" \
    || die "安装失败"

  # ---- 补齐 1：工具 exe 与 DLL 必须同目录，否则启动报 0xC0000135 ----------
  # runtime 安装规则只把 DLL 装到前缀根，未装到 bin；构建期 post-build 复制
  # 只发生在构建树的 工具/ 目录，因此这里在安装布局上补一次。
  if [ -f "$RY_STAGE_DIR/$DLL_NAME" ]; then
    mkdir -p "$RY_STAGE_DIR/bin"
    cp -f "$RY_STAGE_DIR/$DLL_NAME" "$RY_STAGE_DIR/bin/$DLL_NAME"
    info "已复制 $DLL_NAME 到 bin/"
  else
    warn "暂存根未发现 $DLL_NAME，bin/ 内工具可能无法直接运行"
  fi

  # ---- 补齐 2：分配器探针未在安装规则中，作为验证工具随包发行 -------------
  # 产物固定在 ExternalProject 的 runtime 子构建树；其根默认 /src/rysys-build，
  # 可用 RY_SUB_BUILD_ROOT 覆盖（P1-2 双独立干净构建隔离用）。
  probe=""
  for cand in \
    "${RY_SUB_BUILD_ROOT:-/src/rysys-build}/runtime/分配器探针.exe" \
    "$RY_BUILD_ROOT/runtime/分配器探针.exe" \
    "/src/rysys-build/runtime/分配器探针.exe"; do
    if [ -f "$cand" ]; then probe="$cand"; break; fi
  done
  if [ -n "$probe" ]; then
    cp -f "$probe" "$RY_STAGE_DIR/bin/分配器探针.exe"
    info "已复制分配器探针到 bin/（$probe）"
  else
    warn "未找到分配器探针（可先执行 build）"
  fi

  # ---- 补齐 3：顶层 musl 安装清单未含 lib启动.a / crt0.o，从启动库构建树补 -
  mkdir -p "$RY_STAGE_DIR/musl/lib"
  for a in lib启动.a crt0.o; do
    for cand in \
      "${RY_SUB_BUILD_ROOT:-/src/rysys-build}/startup/$a" \
      "${RY_SUB_BUILD_ROOT:-/src/rysys-build}/startup/build/$a" \
      "/src/rysys-build/startup/$a" \
      "/src/rysys-build/startup/build/$a" \
      "$RY_BUILD_ROOT/startup/$a" \
      "$RY_BUILD_ROOT/启动库/$a" \
      "$RY_BUILD_ROOT/runtime/$a"; do
      if [ -f "$cand" ]; then
        cp -f "$cand" "$RY_STAGE_DIR/musl/lib/$a"
        info "已补充 $a <- $cand"
        break
      fi
    done
  done

  # ---- 可执行位：部分工具（如 路径转换.exe）经 install 后为 0644，WSL
  # binfmt 要求 x 位才能直接 exec（Windows 资源管理器不依赖该位）。--------
  find "$RY_STAGE_DIR" -type f \( -name '*.exe' -o -name '*.dll' \) -exec chmod 0755 {} + 2>/dev/null || true

  # ---- 汇总 ---------------------------------------------------------------
  bin_exe=$(find "$RY_STAGE_DIR/bin" -maxdepth 1 -name '*.exe' 2>/dev/null | wc -l | tr -d ' ')
  inc_h=$(find "$RY_STAGE_DIR/include" -name '*.h' 2>/dev/null | wc -l | tr -d ' ')
  musl_lib=$(find "$RY_STAGE_DIR/musl/lib" -maxdepth 1 -type f 2>/dev/null | wc -l | tr -d ' ')
  ok "暂存完成：bin exe=$bin_exe，include 头=$inc_h，musl/lib 文件=$musl_lib"
  du -sh "$RY_STAGE_DIR" 2>/dev/null || true
}

# =============================================================================
# pack（7-Zip SFX 单文件安装器）
# =============================================================================
do_pack() {
  [ -d "$RY_STAGE_DIR" ] || die "暂存目录不存在：$RY_STAGE_DIR，请先执行：$0 stage"
  [ -x "$RY_SEVENZ" ] || die "找不到 7z.exe：$RY_SEVENZ（设置 RY_SEVENZ 覆盖）"
  [ -f "$RY_SFX" ] || die "找不到 7z.sfx：$RY_SFX（设置 RY_SFX 覆盖）"
  [ -f "$REPO_ROOT/安装/setup.ps1" ] || die "缺少 $REPO_ROOT/安装/setup.ps1"
  [ -f "$REPO_ROOT/安装/sfx配置.txt" ] || die "缺少 $REPO_ROOT/安装/sfx配置.txt"

  mkdir -p "$RY_REL_DIR"

  # 打包工作区放在发布目录（Windows 盘），便于原生 7z.exe 直接访问。
  WORK="$RY_REL_DIR/.pack-work"
  rm -rf "$WORK"
  mkdir -p "$WORK/payload"

  info "组装 payload：$RY_STAGE_DIR -> $WORK/payload"
  cp -a "$RY_STAGE_DIR"/. "$WORK/payload"/

  # PowerShell 5.1 对无 BOM 的 UTF-8 脚本按系统 ANSI(GBK) 解析，会导致中文
  # 参数名/字符串错乱；复制时注入 UTF-8 BOM（EF BB BF）。
  printf '\357\273\277' > "$WORK/setup.bom"
  cat "$REPO_ROOT/安装/setup.ps1" >> "$WORK/setup.bom"
  cp "$WORK/setup.bom" "$WORK/payload/setup.ps1"

  # SFX 配置固定调用 payload\setup.ps1（静默参数已写在 sfx配置.txt）。
  cp "$REPO_ROOT/安装/sfx配置.txt" "$WORK/sfx.txt"

  # ---- 可复现：必须在“所有 payload 文件落位之后”统一 mtime/atime 到
  # SOURCE_DATE_EPOCH。7z 默认记录文件 mtime（NTFS 下还记 ctime/atime），而
  # cp -a 保留的是每次构建新产生的 mtime，且上面刚生成的 setup.ps1 自带当前
  # 时间；若归一放在复制 setup.ps1 之前，该文件仍会让两次归档哈希不同（P1-2
  # 实测：偏移 ~文件尾 的 7z 头时间字段变化）。再配合 7z 的 -mtc=off/-mta=off，
  # 归档成员时间即完全确定。find -exec + 与 POSIX touch -d @<epoch> 兼容 BusyBox。
  if [ -n "$RY_EPOCH" ]; then
    find "$WORK/payload" -exec touch -h -d "@$RY_EPOCH" {} + 2>/dev/null \
      || find "$WORK/payload" -exec touch -d "@$RY_EPOCH" {} + 2>/dev/null \
      || warn "payload 时间归一失败（touch 不支持 -d @epoch？），归档可能不确定"
  fi

  info "生成 7z 载荷"
  rm -f "$WORK/payload.7z"
  work_win=$(wslpath -w "$WORK" 2>/dev/null || echo "$WORK")
  # 可复现开关（7-Zip 22.01）：
  #   -mtc=off 不记录 NTFS 创建时间；-mta=off 不记录访问时间；mtime 已在上面
  #   统一为 SOURCE_DATE_EPOCH。归档内文件顺序由 7z 按名称稳定排序，压缩器
  #   LZMA 为单线程确定性输出（未启用多线程非确定路径）。
  "$RY_SEVENZ" a -t7z -mx=7 -ms=on -mtc=off -mta=off \
    "$work_win\\payload.7z" "$work_win\\payload" >/dev/null \
    || die "7z 压缩失败"

  info "拼接 SFX 模块 -> $INSTALLER_NAME"
  OUT="$RY_REL_DIR/$INSTALLER_NAME"
  if ! rm -f "$OUT" 2>/dev/null; then :; fi
  if [ -e "$OUT" ]; then
    # 旧安装器若被挂起进程占用，改用带序号的新文件名，避免阻断发布。
    n=1
    while [ -e "$RY_REL_DIR/${INSTALLER_NAME%.exe}-$n.exe" ]; do n=$((n+1)); done
    OUT="$RY_REL_DIR/${INSTALLER_NAME%.exe}-$n.exe"
    warn "目标名被占用，改输出：$(basename "$OUT")"
  fi
  cat "$RY_SFX" "$WORK/sfx.txt" "$WORK/payload.7z" > "$OUT" || die "拼接安装器失败"

  # 清理中间工作区（payload.7z 已并入 exe）。
  rm -rf "$WORK"

  sha=$(sha256sum "$OUT" | awk '{print $1}')
  size=$(wc -c < "$OUT" | tr -d ' ')
  ok "安装器已生成：$OUT"
  info "大小：$size 字节"
  info "SHA-256：$sha"
  info "可在 Windows 侧执行 测试/安装验收.ps1 做端到端验收"
}

# =============================================================================
# smoke（经 Windows 互操作运行安装/构建树中的 PE）
# =============================================================================
do_smoke() {
  info "Windows 侧冒烟（优先使用已暂存目录，否则用构建树）"
  win_bin=""
  if [ -d "$RY_STAGE_DIR/bin" ]; then
    win_bin="$RY_STAGE_DIR/bin"
  elif [ -d "/src/rysys-build/runtime/工具" ]; then
    win_bin="/src/rysys-build/runtime/工具"
  elif [ -d "$RY_BUILD_ROOT/runtime/工具" ]; then
    win_bin="$RY_BUILD_ROOT/runtime/工具"
  else
    die "未找到工具目录（暂存目录或 /src/rysys-build/runtime/工具），请先 stage/build"
  fi

  probe="$win_bin/分配器探针.exe"
  if [ -f "$probe" ]; then
    info "运行 分配器探针.exe"
    "$probe" || die "分配器探针失败"
    ok "分配器探针通过"
  else
    warn "缺少分配器探针：$probe"
  fi

  conv="$win_bin/路径转换.exe"
  if [ -f "$conv" ]; then
    info "运行 路径转换.exe -u C:\\"
    out=$("$conv" -u 'C:\' 2>/dev/null | tr -d '\r')
    printf '    输出：%s\n' "$out"
    case "$out" in
      */c/*|*/cygdrive/c*) ok "路径转换输出符合预期" ;;
      *) warn "路径转换输出未匹配 /c 或 /cygdrive/c（请人工确认）" ;;
    esac
  else
    warn "缺少路径转换工具：$conv"
  fi
}

# =============================================================================
# clean
# =============================================================================
do_clean() {
  info "将删除："
  printf '  - 构建树   %s\n' "$RY_BUILD_ROOT"
  printf '  - 暂存目录 %s\n' "$RY_STAGE_DIR"
  printf '  - 打包临时 %s/.pack-work\n' "$RY_REL_DIR"
  printf '  （保留发布目录中的 *.exe 与说明）\n'
  printf '输入 yes 确认删除：'
  read -r ans
  [ "$ans" = "yes" ] || { info "已取消"; exit 0; }
  rm -rf "$RY_BUILD_ROOT" "$RY_STAGE_DIR" "$RY_REL_DIR/.pack-work"
  ok "清理完成"
}

# =============================================================================
# 入口分发（ASCII 命令 + 中文别名）
# =============================================================================
cmd="${1:-}"
case "$cmd" in
  config|配置)   shift; do_config "$@" ;;
  build|编译)    do_build ;;
  stage|暂存)    do_stage ;;
  pack|打包)     do_pack ;;
  smoke|冒烟)    do_smoke ;;
  clean|干净)    do_clean ;;
  all|全部)      do_config && do_build && do_stage && do_pack ;;
  *)
    echo "新日月运行时 WSL 构建/打包入口"
    echo "用法：sh 工具/构建运行时-wsl.sh {config|build|stage|pack|smoke|clean|all}"
    echo "  config  配置顶层 CMake 构建树（ExternalProject 编排）"
    echo "  build   编译全部目标"
    echo "  stage   安装到 RY_STAGE_DIR 并补齐 bin 内 DLL 与探针"
    echo "  pack    生成 7z 自解压安装器到 RY_REL_DIR"
    echo "  smoke   运行探针与路径转换"
    echo "  clean   删除构建树/暂存（交互确认）"
    echo "  all     config->build->stage->pack"
    die "缺少或未知命令：${cmd:-（空）}"
    ;;
esac
