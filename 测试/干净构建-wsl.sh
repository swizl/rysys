#!/bin/sh
# =============================================================================
# 新日月（rysys）—— P1-2 可复现构建双跑校验（WSL/AlpineCN，BusyBox sh 兼容）
#
# 做什么：
#   用两个彼此独立的“编排构建根 + ExternalProject 子构建根 + 暂存 + 发布目录”
#   各跑一次 配置 -> 编译 -> 暂存 -> 打包（固定同一 SOURCE_DATE_EPOCH），然后
#   逐字节比较两次产物：
#     - 新日月.dll（PE，TimeDateStamp 已由 --no-insert-timestamp 归一为 0）
#     - lib新日月.dll.a（导入库，llvm-lib/ar 确定性归档）
#     - bin/*.exe（26 个工具/探针，PE 头时间戳归一为 0）
#     - 最终 新日月-0-x86_64-安装器.exe（SFX+7z，成员 mtime 统一 EPOCH）
#
# 隔离原理：
#   工具/构建运行时-wsl.sh 的 RY_BUILD_ROOT 是顶层 Ninja 编排树；而 musl/启动库/
#   cygserver/runtime 子构建目录由顶层 CMake 缓存变量「构建根目录」派生（默认
#   ${项目源目录}/构建/干净）。两次运行分别用独立的 RY_BUILD_ROOT 与
#   -D构建根目录=<独立目录>，避免共享 /src/rysys-build 污染哈希。
#
# 用法（在 AlpineCN 内、仓库根或任意目录）：
#   sh 测试/干净构建-wsl.sh                 # 双根完整构建并比对（耗时较长）
#   sh 测试/干净构建-wsl.sh --pack-only     # 不重编：用同一已暂存树连打两次包，
#                                           # 仅验证打包/时间戳确定性（快）
#   sh 测试/干净构建-wsl.sh --keep          # 结束后保留两个根与产物（默认清理临时根）
#   EPOCH=1766620800 sh 测试/干净构建-wsl.sh
#
# 退出码：0=所有比对项一致；1=存在不一致或构建失败；2=用法/环境错误。
#
# 说明：本脚本正文 ASCII，中文仅出现在文件名/目标名与透传给 UTF-8 构建器的
# -D 键名中；建议在能正确处理 UTF-8 的 WSL 终端运行（与主构建脚本相同前提）。
# =============================================================================

set -u

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPO_ROOT=$(CDPATH= cd -- "$SCRIPT_DIR/.." && pwd)
BUILD_SH="$REPO_ROOT/工具/构建运行时-wsl.sh"

EPOCH="${EPOCH:-1766620800}"
WORK_BASE="${RY_REPRO_WORK:-/tmp/ry-repro}"
PACK_ONLY=0
KEEP=0

while [ $# -gt 0 ]; do
  case "$1" in
    --pack-only) PACK_ONLY=1 ;;
    --keep) KEEP=1 ;;
    -h|--help)
      sed -n '2,38p' "$0"; exit 0 ;;
    *) echo "未知参数：$1" >&2; exit 2 ;;
  esac
  shift
done

[ -f "$BUILD_SH" ] || { echo "找不到 $BUILD_SH" >&2; exit 2; }

log()  { printf '\033[1;36m[可复现]\033[0m %s\n' "$*"; }
ok()   { printf '\033[1;32m[一致]\033[0m %s\n' "$*"; }
bad()  { printf '\033[1;31m[差异]\033[0m %s\n' "$*" >&2; }

SHA_TOOL="sha256sum"

# sha_file <path>：输出首个 sha256 字段；文件缺失输出 MISSING。
sha_file() {
  if [ -f "$1" ]; then
    $SHA_TOOL "$1" | awk '{print $1}'
  else
    echo "MISSING"
  fi
}

# 找暂存目录里的关键产物（DLL 在根，导入库在 lib，exe 在 bin）。
# 用法：collect_manifest <stage_dir> <out_manifest_file>
collect_manifest() {
  stage="$1"; out="$2"
  : > "$out"
  {
    # 关键二进制（相对路径 + sha），排序保证清单顺序稳定。
    for rel in "新日月.dll" "lib/lib新日月.dll.a"; do
      if [ -f "$stage/$rel" ]; then
        printf '%s  %s\n' "$(sha_file "$stage/$rel")" "$rel"
      else
        printf 'MISSING  %s\n' "$rel"
      fi
    done
    # 全部 exe（bin 下扁平），按文件名排序。
    if [ -d "$stage/bin" ]; then
      for f in "$stage"/bin/*.exe; do
        [ -e "$f" ] || continue
        printf '%s  bin/%s\n' "$(sha_file "$f")" "$(basename "$f")"
      done | sort -k2
    fi
  } >> "$out"
}

# =============================================================================
# 快速模式：同一 stage 连打两次包，只比对最终安装器。
# =============================================================================
if [ "$PACK_ONLY" = "1" ]; then
  log "PACK-ONLY：用现有暂存目录连打两次包（EPOCH=$EPOCH）"
  A="$WORK_BASE/packA"; B="$WORK_BASE/packB"
  rm -rf "$A" "$B"; mkdir -p "$A" "$B"
  RY_EPOCH="$EPOCH" RY_REL_DIR="$A" sh "$BUILD_SH" pack >"$A/pack.log" 2>&1 \
    || { bad "pack A 失败，见 $A/pack.log"; tail -20 "$A/pack.log" >&2; exit 1; }
  RY_EPOCH="$EPOCH" RY_REL_DIR="$B" sh "$BUILD_SH" pack >"$B/pack.log" 2>&1 \
    || { bad "pack B 失败，见 $B/pack.log"; tail -20 "$B/pack.log" >&2; exit 1; }
  IA="$A/新日月-0-0-x86_64-安装器.exe"
  # 安装器名中的版本来自 RY_VERSION（默认 0）；用 glob 容错定位。
  IA=$(ls "$A"/*.exe 2>/dev/null | head -1)
  IB=$(ls "$B"/*.exe 2>/dev/null | head -1)
  HA=$(sha_file "$IA"); HB=$(sha_file "$IB")
  echo "A $HA  $(basename "$IA")"
  echo "B $HB  $(basename "$IB")"
  if [ "$HA" = "$HB" ] && [ "$HA" != "MISSING" ]; then
    ok "两次 pack 安装器哈希一致：$HA"
    [ "$KEEP" = "1" ] || rm -rf "$WORK_BASE"
    exit 0
  fi
  bad "两次 pack 安装器不一致（或缺失）"
  cmp -l "$IA" "$IB" 2>/dev/null | head -10
  exit 1
fi

# =============================================================================
# 完整双独立构建
# =============================================================================
ROOT_A="$WORK_BASE/rootA"
ROOT_B="$WORK_BASE/rootB"
BLD_A="$WORK_BASE/buildA"   # 顶层 Ninja 编排树 A
BLD_B="$WORK_BASE/buildB"
SUB_A="$WORK_BASE/subA"     # CMake「构建根目录」：musl/startup/... 子构建 A
SUB_B="$WORK_BASE/subB"
STG_A="$WORK_BASE/stageA"
STG_B="$WORK_BASE/stageB"
REL_A="$WORK_BASE/relA"
REL_B="$WORK_BASE/relB"

rm -rf "$ROOT_A" "$ROOT_B" "$BLD_A" "$BLD_B" "$SUB_A" "$SUB_B" \
       "$STG_A" "$STG_B" "$REL_A" "$REL_B" 2>/dev/null
mkdir -p "$BLD_A" "$BLD_B" "$STG_A" "$STG_B" "$REL_A" "$REL_B"

# run_one <标签> <编排树> <子构建根> <stage> <rel>
run_one() {
  tag="$1"; bld="$2"; sub="$3"; stg="$4"; rel="$5"
  log "[$tag] 配置（编排树=$bld 子构建根=$sub）"
  RY_EPOCH="$EPOCH" \
  RY_BUILD_ROOT="$bld" \
  RY_STAGE_DIR="$stg" \
  RY_REL_DIR="$rel" \
    sh "$BUILD_SH" config "-D构建根目录=$sub" >"$WORK_BASE/$tag-config.log" 2>&1 \
    || { bad "[$tag] config 失败"; tail -30 "$WORK_BASE/$tag-config.log" >&2; return 1; }

  log "[$tag] 编译（耗时较长）"
  RY_EPOCH="$EPOCH" \
  RY_BUILD_ROOT="$bld" \
    sh "$BUILD_SH" build >"$WORK_BASE/$tag-build.log" 2>&1 \
    || { bad "[$tag] build 失败"; tail -40 "$WORK_BASE/$tag-build.log" >&2; return 1; }

  log "[$tag] 暂存"
  RY_EPOCH="$EPOCH" \
  RY_BUILD_ROOT="$bld" \
  RY_SUB_BUILD_ROOT="$sub" \
  RY_STAGE_DIR="$stg" \
    sh "$BUILD_SH" stage >"$WORK_BASE/$tag-stage.log" 2>&1 \
    || { bad "[$tag] stage 失败"; tail -30 "$WORK_BASE/$tag-stage.log" >&2; return 1; }

  log "[$tag] 打包"
  RY_EPOCH="$EPOCH" \
  RY_STAGE_DIR="$stg" \
  RY_REL_DIR="$rel" \
    sh "$BUILD_SH" pack >"$WORK_BASE/$tag-pack.log" 2>&1 \
    || { bad "[$tag] pack 失败"; tail -30 "$WORK_BASE/$tag-pack.log" >&2; return 1; }
  return 0
}

log "==== 构建 A ===="
run_one A "$BLD_A" "$SUB_A" "$STG_A" "$REL_A" || exit 1
log "==== 构建 B ===="
run_one B "$BLD_B" "$SUB_B" "$STG_B" "$REL_B" || exit 1

# ---- 产物清单比对 ----
log "生成产物清单并比对"
collect_manifest "$STG_A" "$WORK_BASE/manA.txt"
collect_manifest "$STG_B" "$WORK_BASE/manB.txt"

DIFFS=0
while IFS= read -r lineA; do
  rel=$(printf '%s' "$lineA" | awk '{print $2}')
  shaA=$(printf '%s' "$lineA" | awk '{print $1}')
  lineB=$(grep -F "  $rel" "$WORK_BASE/manB.txt" | head -1)
  shaB=$(printf '%s' "$lineB" | awk '{print $1}')
  if [ -z "$lineB" ]; then
    bad "B 缺少产物：$rel"; DIFFS=$((DIFFS+1)); continue
  fi
  if [ "$shaA" = "$shaB" ]; then
    ok "$rel  $shaA"
  else
    bad "$rel  A=$shaA  B=$shaB"; DIFFS=$((DIFFS+1))
  fi
done < "$WORK_BASE/manA.txt"

# ---- 最终安装器比对 ----
INST_A=$(ls "$REL_A"/*.exe 2>/dev/null | head -1)
INST_B=$(ls "$REL_B"/*.exe 2>/dev/null | head -1)
HA=$(sha_file "$INST_A"); HB=$(sha_file "$INST_B")
echo "安装器 A: $HA  $INST_A"
echo "安装器 B: $HB  $INST_B"
if [ "$HA" = "$HB" ] && [ "$HA" != "MISSING" ]; then
  ok "最终安装器哈希一致：$HA"
else
  bad "最终安装器不一致：A=$HA B=$HB"; DIFFS=$((DIFFS+1))
fi

echo "------------------------------------------------------------------"
if [ "$DIFFS" -eq 0 ]; then
  ok "P1-2 通过：两次独立干净构建的全部关键产物与安装器字节一致（EPOCH=$EPOCH）"
  [ "$KEEP" = "1" ] && log "产物保留在 $WORK_BASE" || rm -rf "$WORK_BASE"
  exit 0
fi
bad "P1-2 失败：$DIFFS 项不一致。日志与清单保留在 $WORK_BASE"
exit 1
