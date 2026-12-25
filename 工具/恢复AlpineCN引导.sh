#!/bin/sh
# =============================================================================
# 新日月（rysys）—— AlpineCN 引导/标准路径恢复脚本（P0-2 固化）
#
# 背景：AlpineCN 是“全中文根”的 Alpine musl 系统，标准 FHS 顶层路径被改名为
#   /配置=/etc  /命令=/bin  /管理=/sbin  /资源=/usr  /库房=/var(/lib)
#   /运行=/run  /暂存=/tmp  /本干=/root  /家所=/home /媒体=/media /挂载=/mnt
# 而微软 WSL 的 init 与 binfmt/automount 硬编码标准路径（/etc/wsl.conf、
# /bin/sh、/sbin/ldconfig、/mnt/c），且 WSL 引导时由 Windows 侧投放
# /init 与 /初始化。一旦 /init 指向的 /初始化 丢失（悬空符号链接），
# `wsl -d AlpineCN` 会直接 E_UNEXPECTED，连救援 shell 都进不去。
#
# 本脚本把 2026-12-25 的人工修复固化为幂等操作，只“补桥”，不删除/重命名
# 任何中文目录与既有文件，因此可重复执行、可回滚（备份目录见下）。
#
# 用法（在能进入 AlpineCN 的前提下，或在其它发行版里挂 AlpineCN 的 vhdx）：
#   sh 工具/恢复AlpineCN引导.sh --check            # 只体检，不改系统（默认）
#   sh 工具/恢复AlpineCN引导.sh --apply            # 实际补链接/写配置
#   sh 工具/恢复AlpineCN引导.sh --apply --root /mnt/alpine-root
#                                                 # 离线救援：ROOT 指向挂载的
#                                                 # AlpineCN ext4 根
#   sh 工具/恢复AlpineCN引导.sh --check --no-probe # 跳过 binfmt exe 探测
#
# 退出码：0=全部关键项正常；1=存在缺失/失败（--check 时表示需要 --apply）。
#
# 离线救援（AlpineCN 已无法启动）在 Windows 管理员 PowerShell：
#   wsl --mount --vhd C:\src\wsl\AlpineCN\ext4.vhdx --bare
#   wsl -d Ubuntu-20.04 -u root
#     # 在 Ubuntu 内：找到 /dev/sdX（lsblk），mkdir -p /mnt/alpine-root 并挂载
#     #   mount /dev/sdX /mnt/alpine-root
#     #   sh /mnt/c/src/wsl/rysys/工具/恢复AlpineCN引导.sh --apply --root /mnt/alpine-root
#     #   umount /mnt/alpine-root
#   wsl --unmount \\?\... 或 wsl --mount 对应卸载方式
#
# 说明：脚本正文全部 ASCII（中文仅出现在文件名字面量/写入的配置文本中），
# 以兼容非 UTF-8 locale 的 BusyBox ash；在 WSL 中经 /mnt/c 运行时，若 locale
# 不是 C.UTF-8，建议前缀 `LC_ALL=C.UTF-8`（文件名是字节透传，一般无需）。
# =============================================================================

set -u

ROOT=""
MODE="check"
RUN_PROBE=1
STAMP=$(date +%Y%m%d-%H%M%S 2>/dev/null || echo "stamp")

info() { printf '\033[1;36m[恢复]\033[0m %s\n' "$*"; }
ok()   { printf '\033[1;32m[正常]\033[0m %s\n' "$*"; }
warn() { printf '\033[1;33m[警告]\033[0m %s\n' "$*" >&2; }
err()  { printf '\033[1;31m[缺失]\033[0m %s\n' "$*" >&2; }

# 全局问题计数（check 用）
PROBLEMS=0
problem() { PROBLEMS=$((PROBLEMS + 1)); err "$*"; }

while [ $# -gt 0 ]; do
  case "$1" in
    --apply) MODE="apply" ;;
    --check) MODE="check" ;;
    --no-probe) RUN_PROBE=0 ;;
    --root)
      shift
      [ $# -gt 0 ] || { echo "--root 需要一个目录参数" >&2; exit 2; }
      ROOT="$1"
      ;;
    --root=*) ROOT="${1#--root=}" ;;
    -h|--help)
      sed -n '2,40p' "$0" 2>/dev/null
      exit 0
      ;;
    *) echo "未知参数：$1（用 --help 查看用法）" >&2; exit 2 ;;
  esac
  shift
done

# 规范化 ROOT：在线模式为空（即 /）；离线模式去掉尾部斜杠。
if [ -z "$ROOT" ]; then
  R=""
else
  case "$ROOT" in
    */) R="${ROOT%/}" ;;
    *)  R="$ROOT" ;;
  esac
  [ -d "$R" ] || { echo "--root 目录不存在：$ROOT" >&2; exit 2; }
fi

# 目标路径助手：p "/etc/wsl.conf" -> "$R/etc/wsl.conf"
p() { printf '%s%s' "$R" "$1"; }

# 备份目录（仅 apply 时创建）
BK="$R/恢复备份/$STAMP"

ensure_bk() {
  if [ ! -d "$BK" ]; then
    mkdir -p "$BK" || { echo "无法创建备份目录：$BK" >&2; exit 1; }
  fi
}

# backup_path <绝对目标路径(含R)>：把即将被替换的普通文件/失效链接挪进备份。
backup_path() {
  target="$1"
  [ -e "$target" ] || [ -L "$target" ] || return 0
  ensure_bk
  base=$(printf '%s' "$target" | sed 's#^/##; s#/#__#g')
  if [ -e "$target.bak-$STAMP" ] || [ -L "$target.bak-$STAMP" ]; then
    mv -f "$target" "$BK/$base" 2>/dev/null || true
  else
    mv "$target" "$target.bak-$STAMP" 2>/dev/null \
      || mv -f "$target" "$BK/$base" 2>/dev/null || true
  fi
}

# =============================================================================
# 1) 顶层中文根 -> 标准英文路径的“纯符号链接”桥
#    仅当标准路径不存在时创建相对链接；已存在（目录/文件/链接）一律不替换。
#    关联表（标准名:中文名:相对目标）。
# =============================================================================
LINK_TABLE="
etc:配置:配置
home:家所:家所
lib:库房:库房
lib64:lib:lib
opt:可选:可选
root:本干:本干
var:库房:库房
media:媒体:媒体
"
# 注：lib64 指向同目录的 lib（相对），lib 本身再链到 库房；musl ld 搜索
# /lib64 时可沿链接解析。

bridge_simple_links() {
  info "检查顶层英文路径符号链接桥"
  # 用 here-doc 重定向而非 `printf | while` 管道：后者的 while 在子 shell 中，
  # 累加的 PROBLEMS 无法回传父进程（会导致 --check 永远退出 0）。
  while IFS=: read -r std cn rel; do
    [ -n "$std" ] || continue
    dst="$R/$std"
    if [ -L "$dst" ]; then
      cur=$(readlink "$dst")
      if [ "$cur" = "$rel" ]; then
        ok "/$std -> $rel"
      else
        warn "/$std 已是链接 -> $cur（期望 $rel），保留现状，不覆盖"
      fi
    elif [ -e "$dst" ]; then
      ok "/$std 已存在实体，保留（不替换）"
    else
      if [ "$MODE" = "apply" ]; then
        ln -s "$rel" "$dst" && ok "已创建 /$std -> $rel" \
          || warn "创建 /$std -> $rel 失败"
      else
        problem "缺少 /$std -> $rel（apply 可补）"
      fi
    fi
  done <<LINK_EOF
$LINK_TABLE
LINK_EOF
}

# =============================================================================
# 2) /usr 下标准子目录 -> /资源/<同名中文或英文目录>
#    实测 AlpineCN 的 /资源 下保留英文 bin/include/libexec/local/sbin/share，
#    仅 /usr 顶层被中文化，因此这里做英文到英文的绝对桥。
#    /usr/lib 是“真实合并目录”（含 WSL 注入），不能整体替换，故不处理。
# =============================================================================
bridge_usr() {
  info "检查 /usr 标准子目录桥"
  for sub in bin include libexec local sbin share; do
    dst="$R/usr/$sub"
    src="$R/资源/$sub"
    if [ -L "$dst" ]; then
      ok "/usr/$sub -> $(readlink "$dst")"
    elif [ -e "$dst" ]; then
      ok "/usr/$sub 已存在实体目录，保留"
    elif [ -d "$src" ]; then
      if [ "$MODE" = "apply" ]; then
        mkdir -p "$R/usr"
        ln -s "/资源/$sub" "$dst" && ok "已创建 /usr/$sub -> /资源/$sub" \
          || warn "创建 /usr/$sub 失败"
      else
        problem "缺少 /usr/$sub -> /资源/$sub（apply 可补）"
      fi
    else
      warn "/资源/$sub 也不存在，跳过 /usr/$sub（该中文系统布局可能不同）"
    fi
  done
}

# =============================================================================
# 3) /bin 与 /sbin 合并目录：补齐 WSL init / musl 动态链接器硬编码入口
#    WSL init 需要 /bin/sh；musl 程序需要 /lib/ld-musl-x86_64.so.1 与
#    /sbin/ldconfig（WSL 会探测，缺失只告警，但补齐更稳）。
#    合并目录是真实目录，只在其中“补缺”，指向中文目录里的对应文件。
# =============================================================================
ensure_merged_entry() {
  # ensure_merged_entry <标准链接路径(含R)> <中文源绝对路径(含R)> <显示名>
  linkpath="$1"; srcpath="$2"; label="$3"
  if [ -e "$linkpath" ] || [ -L "$linkpath" ]; then
    if [ -x "$linkpath" ] || [ -L "$linkpath" ]; then
      ok "$label 已就位"
    else
      warn "$label 存在但不可执行，保留：$linkpath"
    fi
    return 0
  fi
  if [ ! -e "$srcpath" ]; then
    warn "源不存在，无法补 $label：$srcpath"
    return 0
  fi
  if [ "$MODE" = "apply" ]; then
    mkdir -p "$(dirname "$linkpath")"
    # 用绝对目标（在目标根内是合法绝对路径），与 P0-1 人工修复一致。
    ln -s "$srcpath" "$linkpath" && ok "已补 $label -> $srcpath" \
      || warn "补 $label 失败"
  else
    problem "缺少 $label（apply 可补，源 $srcpath）"
  fi
}

bridge_merged_dirs() {
  info "检查 /bin、/sbin 合并入口"
  # /bin/sh -> /命令/sh（busybox/ash）
  ensure_merged_entry "$R/bin/sh" "$R/命令/sh" "/bin/sh"
  # musl 动态链接器：标准名 /lib/ld-musl-x86_64.so.1 -> /库房/ld-musl-*.so.1
  ldreal=""
  for cand in "$R"/库房/ld-musl-x86_64.so.1 "$R"/lib/ld-musl-x86_64.so.1 \
              "$R"/资源/lib/ld-musl-x86_64.so.1; do
    if [ -e "$cand" ]; then ldreal="$cand"; break; fi
  done
  if [ -z "$ldreal" ]; then
    # 中文目录里用 glob 找带版本号的 loader
    for cand in "$R"/库房/ld-musl-*.so.* "$R"/资源/lib/ld-musl-*.so.*; do
      [ -e "$cand" ] && { ldreal="$cand"; break; }
    done
  fi
  if [ -n "$ldreal" ]; then
    ensure_merged_entry "$R/lib/ld-musl-x86_64.so.1" "$ldreal" "/lib/ld-musl-x86_64.so.1"
  else
    warn "未找到 musl 动态链接器实体（ld-musl-x86_64.so.1）"
  fi
  # /sbin/ldconfig：Alpine 可能为 /管理/ldconfig 或 busybox 提供
  ldc=""
  for cand in "$R/管理/ldconfig" "$R/命令/ldconfig" "$R/资源/sbin/ldconfig"; do
    [ -e "$cand" ] && { ldc="$cand"; break; }
  done
  if [ -n "$ldc" ]; then
    ensure_merged_entry "$R/sbin/ldconfig" "$ldc" "/sbin/ldconfig"
  else
    # WSL 仅在 ldconfig=true 时强依赖；wsl.conf 已关闭 ldconfig，故仅提示。
    warn "无 /sbin/ldconfig（wsl.conf 已 ldconfig=false，可忽略）"
  fi
}

# =============================================================================
# 4) /etc/wsl.conf（写到中文真实目录 /配置/wsl.conf，经 etc->配置 可见）
#    采用“受管标记块”：若已存在则保留用户其它内容，仅替换本脚本管理的块；
#    整块缺失则追加。避免覆盖用户自定义。
# =============================================================================
WSL_BEGIN="# >>> rysys-alpinecn-managed >>>"
WSL_END="# <<< rysys-alpinecn-managed <<<"

wsl_conf_body() {
  cat <<EOF
$WSL_BEGIN
# 由 工具/恢复AlpineCN引导.sh 维护；WSL init 硬编码标准路径，automount 回 /mnt。
[automount]
enabled = true
root = /mnt
options = "metadata,umask=022,fmask=011"
mountFsTab = false
ldconfig = false

[interop]
enabled = true
appendWindowsPath = true

[network]
generateResolvConf = true

[boot]
systemd = false
$WSL_END
EOF
}

ensure_wsl_conf() {
  info "检查 /etc/wsl.conf（实际文件 $R/配置/wsl.conf）"
  real="$R/配置/wsl.conf"

  # 先按“关键键是否正确”判断健康，而不是强求受管标记块——P0-1 人工写入的
  # 无标记配置语义已正确，不应误报。
  automount_ok=0; root_ok=0; ldconfig_off=0
  if [ -f "$real" ]; then
    # 仅检查 [automount] 段之后的赋值（本文件 automount 段在首位，足够用）。
    if awk '/^\[automount\]/{a=1;next} /^\[/{a=0} a && /^[[:space:]]*enabled[[:space:]]*=[[:space:]]*true/{f=1} END{exit f?0:1}' "$real" 2>/dev/null; then
      automount_ok=1
    fi
    if grep -Eq '^[[:space:]]*root[[:space:]]*=[[:space:]]*/mnt([[:space:]]|$)' "$real" 2>/dev/null; then
      root_ok=1
    fi
    if grep -Eq '^[[:space:]]*ldconfig[[:space:]]*=[[:space:]]*false' "$real" 2>/dev/null; then
      ldconfig_off=1
    fi
  fi

  if [ "$automount_ok" = 1 ] && [ "$root_ok" = 1 ] && [ "$ldconfig_off" = 1 ]; then
    ok "wsl.conf 关键项正确（automount=/mnt, ldconfig=false）"
    return 0
  fi

  if [ "$MODE" != "apply" ]; then
    problem "wsl.conf 缺失或关键项不正确（enabled/root=/mnt/ldconfig=false；apply 可写入受管块）"
    return 0
  fi

  mkdir -p "$R/配置"
  if [ -f "$real" ]; then
    cp -a "$real" "$real.bak-$STAMP" 2>/dev/null || true
    # 若已存在不成对的旧受管块标记，保守起见不做行内手术，直接追加新块
    # （wsl.conf 后出现的段/键会覆盖前者，符合 ini 语义）。
  fi
  {
    [ -f "$real" ] && [ -s "$real" ] && printf '\n'
    wsl_conf_body
  } >> "$real"
  ok "已追加 wsl.conf 受管块（旧文件备份为 *.bak-$STAMP）"
}

# =============================================================================
# 5) musl 搜索路径 /etc/ld-musl-x86_64.path
#    中文化后默认路径可能不含标准 /lib、/usr/lib；补上标准目录，保证编译产物
#    与 WSL 注入库可被找到。采用“逐行补缺”，不去重不删用户行。
# =============================================================================
ensure_musl_path() {
  info "检查 /etc/ld-musl-x86_64.path"
  mp="$R/配置/ld-musl-x86_64.path"
  needed="/lib /usr/lib /usr/local/lib"
  if [ ! -f "$mp" ]; then
    if [ "$MODE" != "apply" ]; then
      problem "缺少 ld-musl-x86_64.path（apply 可写 $mp）"
      return 0
    fi
    mkdir -p "$R/配置"
    : > "$mp"
  fi
  for d in $needed; do
    if grep -qxF "$d" "$mp" 2>/dev/null; then
      ok "musl path 含 $d"
    else
      if [ "$MODE" = "apply" ]; then
        printf '%s\n' "$d" >> "$mp" && ok "musl path 追加 $d"
      else
        problem "musl path 缺少 $d（apply 可追加）"
      fi
    fi
  done
}

# =============================================================================
# 6) /init -> /初始化 与 /初始化 实体
#    WSL 每次启动会在根投放 /init（通常即完整 WSL init 二进制，约 2.8MB）。
#    历史故障：/init 曾是指向 /初始化 的悬空链接而 /初始化 丢失 => E_UNEXPECTED。
#    策略（保守）：
#      - 若 /init 是可执行实体：直接复制为 /初始化（两者本应同源），并确保
#        /init 最终为指向 /初始化 的相对/绝对链接？——不强制改 /init，因为
#        WSL 会自行管理 /init；只保证 /初始化 存在且为可执行 ELF，供旧链接使用。
#      - 若 /init 是指向 /初始化 的链接且目标缺失：尝试从 Windows 侧 WSL
#        安装目录取 init，或从 $R/init 实体恢复；都没有则给出离线救援指引。
# =============================================================================
ensure_init() {
  info "检查 /init 与 /初始化"
  init_link="$R/init"
  init_cn="$R/初始化"

  # 已经健康：/初始化 是可执行普通文件（ELF），且 /init 可执行或为有效链接。
  cn_ok=0
  if [ -f "$init_cn" ] && [ -x "$init_cn" ]; then
    # 魔数 7f ELF
    magic=$(head -c 4 "$init_cn" 2>/dev/null | od -An -tx1 2>/dev/null | tr -d ' \n')
    case "$magic" in 7f454c46*) cn_ok=1 ;; esac
  fi

  init_ok=0
  if [ -x "$init_link" ] && [ -f "$init_link" ]; then
    init_ok=1
  elif [ -L "$init_link" ] && [ -e "$init_link" ]; then
    init_ok=1
  fi

  if [ "$cn_ok" = "1" ]; then
    ok "/初始化 为有效 ELF 可执行文件"
  fi
  if [ "$init_ok" = "1" ]; then
    ok "/init 存在且可解析"
    # 若 /初始化 缺失但 /init 是实体，复制一份，修复悬空的历史链接目标。
    if [ "$cn_ok" != "1" ] && [ -f "$init_link" ] && [ ! -L "$init_link" ]; then
      if [ "$MODE" = "apply" ]; then
        cp -a "$init_link" "$init_cn" && chmod 0755 "$init_cn" \
          && ok "已从实体 /init 复制恢复 /初始化"
      else
        problem "/初始化 缺失，但可从实体 /init 复制恢复（apply）"
      fi
    fi
  else
    problem "/init 缺失或为悬空链接（这是 E_UNEXPECTED 的典型根因）"
    if [ "$MODE" = "apply" ]; then
      # 尝试来源 1：Windows 侧 WSL 自带 init（经 /mnt/c，仅在线模式可用）
      src=""
      if [ -z "$R" ]; then
        for cand in \
          /mnt/c/Windows/System32/lxss/init \
          "/mnt/c/Program Files/WSL/init" \
          /mnt/c/ProgramData/WSL/init; do
          [ -f "$cand" ] && { src="$cand"; break; }
        done
      fi
      # 来源 2：根内其它备份
      if [ -z "$src" ]; then
        for cand in "$R/init.bak-$STAMP" "$R"/init.bak-* "$R/初始化.bak-"*; do
          [ -f "$cand" ] && { src="$cand"; break; }
        done
      fi
      if [ -n "$src" ]; then
        cp -a "$src" "$init_cn" && chmod 0755 "$init_cn" \
          && ok "已从 $src 恢复 /初始化"
      else
        warn "未能自动取得 WSL init 二进制。请在 Windows 管理员 PowerShell 执行"
        warn "  wsl --update   # 或修复安装 Microsoft-Windows-Subsystem-Linux"
        warn "随后 wsl -d AlpineCN 会重新投放 /init，再运行本脚本 --apply 复制为 /初始化；"
        warn "若仍 E_UNEXPECTED，请用 --root 离线救援（见脚本头注释）。"
      fi
    fi
  fi

  # 若 /init 是指向 /初始化 的悬空链接，而我们已恢复 /初始化，则链接自然生效；
  # 不主动把实体 /init 改成链接（避免与 WSL 投放逻辑冲突）。
}

# =============================================================================
# 7) 可选：binfmt 互操作冒烟（仅在线、未指定 --no-probe、存在暂存 exe 时）
#    用 glob 定位“路径转换.exe”，避免在脚本源码里硬编码中文参数经命令行损坏；
#    这里文件内容是 UTF-8，sh 直接执行无传参编码问题。
# =============================================================================
probe_binfmt() {
  [ "$RUN_PROBE" = "1" ] || { info "跳过 binfmt 探测（--no-probe）"; return 0; }
  [ -z "$R" ] || { info "离线 --root 模式跳过 binfmt 探测"; return 0; }
  info "binfmt/互操作冒烟（路径转换.exe -u C:\\）"
  conv=""
  for x in /src/ryrel-stage/bin/路径转换.exe \
           /src/rysys-build/runtime/工具/路径转换.exe; do
    [ -f "$x" ] && { conv="$x"; break; }
  done
  if [ -z "$conv" ]; then
    # 退化为按输出特征扫描（最多扫前若干个，避免交互工具挂起：不做无参执行）
    for x in /src/ryrel-stage/bin/*.exe; do
      [ -e "$x" ] || continue
      out=$("$x" -u 'C:\' 2>/dev/null) || continue
      case "$out" in /cygdrive/c/*|/c/*) conv="$x"; break ;; esac
    done
  fi
  if [ -n "$conv" ]; then
    out=$("$conv" -u 'C:\' 2>/dev/null)
    rc=$?
    case "$out" in
      /cygdrive/c/*|/c/*) ok "路径转换输出 $out（rc=$rc）" ;;
      *) problem "路径转换异常：rc=$rc out=$out" ;;
    esac
  else
    warn "未找到 路径转换.exe（先在仓库执行 构建运行时-wsl.sh stage），跳过"
  fi
}

# =============================================================================
# 主流程
# =============================================================================
[ "$(id -u 2>/dev/null || echo 0)" = "0" ] || warn "建议以 root 运行（改 / 下链接与 /etc 需要权限）"

if [ "$MODE" = "apply" ]; then
  info "模式：APPLY（ROOT=${R:-/（在线）}，备份 $BK）"
else
  info "模式：CHECK（只读体检；ROOT=${R:-/（在线）}）"
fi

bridge_simple_links
bridge_usr
bridge_merged_dirs
ensure_wsl_conf
ensure_musl_path
ensure_init
probe_binfmt

echo "------------------------------------------------------------------"
if [ "$MODE" = "check" ]; then
  if [ "$PROBLEMS" -eq 0 ]; then
    ok "全部关键引导项正常，无需恢复。"
    exit 0
  else
    warn "发现 $PROBLEMS 类缺失/异常；确认后执行："
    warn "  sh 工具/恢复AlpineCN引导.sh --apply ${ROOT:+--root $ROOT}"
    exit 1
  fi
else
  ok "恢复流程完成。建议在 Windows PowerShell 执行 wsl --shutdown 后重新："
  ok "  wsl -d AlpineCN -- sh -c \"uname -a; ls /bin/sh /mnt/c >/dev/null && echo BOOT_OK\""
  exit 0
fi
