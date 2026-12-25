# 新日月运行时自解压安装脚本（由 7z SFX 释放后调用）
# 用法:
#   powershell -ExecutionPolicy Bypass -File setup.ps1 [-安装目录 C:\Riyue] [-静默]
# 兼容两种释放布局：
#   1) 7z 归档内含 payload/ 目录（打包脚本默认）
#   2) 内容直接平铺在脚本同级目录（手工解包 ZIP/7z 时）
#
# 注意：本文件在仓库中以 UTF-8 保存；打包脚本会在复制进 SFX 时注入
# UTF-8 BOM，以保证 Windows PowerShell 5.1 正确识别中文参数名与字符串。
param(
  [string]$安装目录 = "$env:SystemDrive\Riyue",
  [switch]$静默
)

$ErrorActionPreference = 'Stop'

$here = $PSScriptRoot
if ([string]::IsNullOrEmpty($here)) { $here = Split-Path -Parent $MyInvocation.MyCommand.Path }

if (Test-Path (Join-Path $here 'payload')) {
  $src = Join-Path $here 'payload'
} else {
  $src = $here
}

if (-not (Test-Path $src)) {
  Write-Host "安装数据缺失：找不到 payload 目录或安装内容。" -ForegroundColor Red
  exit 1
}

Write-Host "=============================================="
Write-Host " 新日月运行时 (x86_64-pc-riyue) 安装"
Write-Host " 源目录  : $src"
Write-Host " 目标目录: $安装目录"
Write-Host "=============================================="

if (-not $静默) {
  $answer = Read-Host "确认安装？[Y/N]"
  if ($answer -notmatch '^[Yy]') {
    Write-Host "已取消。"
    exit 2
  }
}

New-Item -ItemType Directory -Force -Path $安装目录 | Out-Null
Copy-Item -Path (Join-Path $src '*') -Destination $安装目录 -Recurse -Force

# 把 bin 加入当前用户 PATH（幂等：已包含则不重复）。
$binDir = Join-Path $安装目录 'bin'
if (Test-Path $binDir) {
  $userPath = [Environment]::GetEnvironmentVariable('Path', 'User')
  if ([string]::IsNullOrEmpty($userPath)) {
    [Environment]::SetEnvironmentVariable('Path', $binDir, 'User')
  } elseif ($userPath -notlike "*$binDir*") {
    [Environment]::SetEnvironmentVariable('Path', "$userPath;$binDir", 'User')
    Write-Host "已把 $binDir 加入当前用户 PATH（新开终端生效）。"
  }
}

$dll = Get-ChildItem -LiteralPath $安装目录 -Filter '*.dll' -ErrorAction SilentlyContinue |
       Select-Object -First 1
$toolCount = 0
if (Test-Path $binDir) { $toolCount = @(Get-ChildItem -LiteralPath $binDir -Filter '*.exe').Count }

Write-Host ""
Write-Host "安装完成。" -ForegroundColor Green
if ($dll) { Write-Host (" 运行时 DLL : " + $dll.FullName) }
Write-Host (" 可执行文件 : " + $toolCount + " 个（位于 bin）")
Write-Host (" 客户端开发包: " + (Join-Path $安装目录 'musl'))

if (-not $静默) {
  Read-Host "按回车键退出" | Out-Null
}
exit 0
