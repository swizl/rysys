# 新日月运行时安装器 —— Windows 端到端验收脚本
#
# 不依赖 WSL：直接对发布目录下的自解压安装器做 解包 -> 静默安装 -> 布局断言
# -> 探针/工具运行 -> PE 依赖扫描，最后清理临时目录。
# 发布目录自 2026-12-26 起为独立仓库 swizl/ryrel，默认在本仓库的兄弟目录
# ..\ryrel；若不存在则回退旧的仓内 ryrel\（历史布局），也可用 -安装器 显式指定。
#
# 用法（在仓库根或任意目录）:
#   powershell -NoProfile -ExecutionPolicy Bypass -File 测试\安装验收.ps1
#   powershell -NoProfile -ExecutionPolicy Bypass -File 测试\安装验收.ps1 -安装器 <exe路径>
#   powershell -NoProfile -ExecutionPolicy Bypass -File 测试\安装验收.ps1 -保留
#
# 退出码：0 全部通过；1 有失败项。
# 编码：本文件需以 UTF-8 BOM 保存（仓库内为 UTF-8，由调用方/打包保证 BOM）。
param(
  [string]$安装器 = "",
  [string]$SevenZip = "C:\Program Files\7-Zip\7z.exe",
  [switch]$保留
)

$ErrorActionPreference = 'Stop'
$script:失败 = 0
$script:通过 = 0

function 检查 {
  param([string]$名称, [scriptblock]$判定)
  try {
    $ok = & $判定
  } catch {
    $ok = $false
    Write-Host ("  [异常] " + $_.Exception.Message) -ForegroundColor Yellow
  }
  if ($ok) {
    $script:通过++
    Write-Host ("  [PASS] " + $名称) -ForegroundColor Green
  } else {
    $script:失败++
    Write-Host ("  [FAIL] " + $名称) -ForegroundColor Red
  }
}

function 解码-控制台输出 {
  param([byte[]]$字节)
  if ($null -eq $字节 -or $字节.Length -eq 0) { return "" }
  # 运行时自带的新工具按 UTF-8 输出，部分系统/旧工具按 GBK(936)。
  # 先用“严格 UTF-8”（遇非法字节抛异常）尝试，失败再回退 GBK。
  $strict = New-Object System.Text.UTF8Encoding($false, $true)
  try {
    return $strict.GetString($字节)
  } catch {
    try {
      return [Text.Encoding]::GetEncoding(936).GetString($字节)
    } catch {
      return [Text.Encoding]::UTF8.GetString($字节)
    }
  }
}

function 运行-捕获 {
  param([string]$Exe, [string[]]$参数 = @(), [string]$工作目录 = "")
  # 用 Process 直接抓原始字节，避免 Start-Process 重定向按 UTF-8 解码
  # GBK 控制台输出造成的乱码，也避开空 ArgumentList 的校验问题。
  $psi = New-Object System.Diagnostics.ProcessStartInfo
  $psi.FileName = $Exe
  $psi.UseShellExecute = $false
  $psi.RedirectStandardOutput = $true
  $psi.RedirectStandardError = $true
  $psi.CreateNoWindow = $true
  if ($工作目录) { $psi.WorkingDirectory = $工作目录 }
  # ProcessStartInfo.ArgumentList 仅 .NET Core / PowerShell 7+ 可用；
  # Windows PowerShell 5.1 回退到手工引用的 Arguments 字符串。
  if ($psi.PSObject.Properties.Name -contains 'ArgumentList') {
    foreach ($a in $参数) { [void]$psi.ArgumentList.Add($a) }
  } elseif ($参数 -and $参数.Count -gt 0) {
    $psi.Arguments = (($参数 | ForEach-Object {
      if ($_ -match '\s') { '"' + ($_ -replace '"','\"') + '"' } else { $_ }
    }) -join ' ')
  }

  $p = New-Object System.Diagnostics.Process
  $p.StartInfo = $psi
  $outMs = New-Object System.IO.MemoryStream
  $errMs = New-Object System.IO.MemoryStream
  # 异步拷贝原始字节，避免 stdout/stderr 同时写满管道缓冲造成死锁。
  $p.Start() | Out-Null
  $outTask = $p.StandardOutput.BaseStream.CopyToAsync($outMs)
  $errTask = $p.StandardError.BaseStream.CopyToAsync($errMs)
  $p.WaitForExit()
  $outTask.Wait()
  $errTask.Wait()
  $code = $p.ExitCode
  $p.Close()
  return [pscustomobject]@{
    退出码 = $code
    输出   = (解码-控制台输出 $outMs.ToArray())
    错误   = (解码-控制台输出 $errMs.ToArray())
  }
}

# ---- 0. 定位安装器 ---------------------------------------------------------
$repoRoot = Split-Path -Parent $PSScriptRoot
if (-not $安装器) {
  # 优先独立发布仓库（与 rysys 同级的 ryrel），回退仓内历史目录 ryrel。
  $relDirs = @(
    (Join-Path (Split-Path -Parent $repoRoot) 'ryrel'),
    (Join-Path $repoRoot 'ryrel')
  )
  foreach ($d in $relDirs) {
    $cand = Get-ChildItem $d -Filter '*.exe' -ErrorAction SilentlyContinue |
            Where-Object { $_.Name -notmatch '旧版' } |
            Sort-Object Length -Descending | Select-Object -First 1
    if (-not $cand) {
      # 若只有带“旧版”标记的文件，也允许取最大的一个作为最后回退。
      $cand = Get-ChildItem $d -Filter '*.exe' -ErrorAction SilentlyContinue |
              Sort-Object Length -Descending | Select-Object -First 1
    }
    if ($cand) { $安装器 = $cand.FullName; break }
  }
}

Write-Host "== 新日月安装器验收 ==" -ForegroundColor Cyan
if (-not (Test-Path -LiteralPath $安装器)) {
  Write-Host "找不到安装器：$安装器（可用 -安装器 指定）" -ForegroundColor Red
  exit 1
}
if (-not (Test-Path $SevenZip)) {
  Write-Host "找不到 7-Zip：$SevenZip（用 -SevenZip 指定）" -ForegroundColor Red
  exit 1
}
Write-Host ("安装器: " + $安装器)
Write-Host ("大小  : " + (Get-Item -LiteralPath $安装器).Length + " 字节")

$work = Join-Path $env:TEMP ("ry-accept-" + [Guid]::NewGuid().ToString('N').Substring(0,8))
$ext  = Join-Path $work 'extract'
$dest = Join-Path $work 'Riyue'
New-Item -ItemType Directory -Force -Path $ext | Out-Null

try {
  # ---- 1. 解包 -------------------------------------------------------------
  Write-Host "`n== 1. 7z 解包 ==" -ForegroundColor Cyan
  & $SevenZip x $安装器 "-o$ext" -y | Out-Null
  检查 "7z 解包退出码为 0" { $LASTEXITCODE -eq 0 }

  $setup = Join-Path $ext 'payload\setup.ps1'
  if (-not (Test-Path $setup)) { $setup = Join-Path $ext 'setup.ps1' }
  检查 "解包内容含 setup.ps1" { Test-Path $setup }

  # ---- 2. 静默安装 ---------------------------------------------------------
  Write-Host "`n== 2. 静默安装 ==" -ForegroundColor Cyan
  if (Test-Path $setup) {
    $sp = Start-Process -FilePath 'powershell.exe' `
      -ArgumentList @('-NoProfile','-ExecutionPolicy','Bypass','-File', $setup,
                      '-安装目录', $dest, '-静默') `
      -NoNewWindow -Wait -PassThru
    检查 "setup.ps1 退出码为 0" { $sp.ExitCode -eq 0 }
  }

  # ---- 3. 布局断言 ----------------------------------------------------------
  Write-Host "`n== 3. 安装布局 ==" -ForegroundColor Cyan
  检查 "安装目录已生成" { Test-Path $dest }

  $dll = Get-ChildItem -LiteralPath $dest -Filter '*.dll' -ErrorAction SilentlyContinue |
         Select-Object -First 1
  检查 "根目录存在运行时 DLL" { $null -ne $dll }

  $binDir = Join-Path $dest 'bin'
  检查 "bin 目录存在" { Test-Path $binDir }
  $toolExes = @(Get-ChildItem -LiteralPath $binDir -Filter '*.exe' -ErrorAction SilentlyContinue)
  检查 "bin 内 exe 数量 >= 20（实际 $($toolExes.Count)）" { $toolExes.Count -ge 20 }
  检查 "bin 内有 DLL 副本（工具同目录依赖）" {
    Test-Path (Join-Path $binDir $dll.Name)
  }
  检查 "bin 内含分配器探针" { Test-Path (Join-Path $binDir '分配器探针.exe') }
  检查 "include 头文件数量 >= 100" {
    @(Get-ChildItem (Join-Path $dest 'include') -Recurse -Filter '*.h' -ErrorAction SilentlyContinue).Count -ge 100
  }
  检查 "lib 含导入库 *.dll.a" {
    @(Get-ChildItem (Join-Path $dest 'lib') -Filter '*.dll.a' -ErrorAction SilentlyContinue).Count -ge 1
  }
  检查 "musl\lib 含 libc.a" { Test-Path (Join-Path $dest 'musl\lib\libc.a') }
  检查 "musl\lib 含 crt0.o" { Test-Path (Join-Path $dest 'musl\lib\crt0.o') }
  检查 "musl\include 含头文件" {
    @(Get-ChildItem (Join-Path $dest 'musl\include') -Recurse -Filter '*.h' -ErrorAction SilentlyContinue).Count -ge 1
  }
  检查 "share\licenses 存在许可证" {
    @(Get-ChildItem (Join-Path $dest 'share') -Recurse -File -ErrorAction SilentlyContinue).Count -ge 1
  }

  # ---- 4. 工具与探针运行 ----------------------------------------------------
  Write-Host "`n== 4. 运行验证 ==" -ForegroundColor Cyan
  Push-Location $binDir
  try {
    $probe = Join-Path $binDir '分配器探针.exe'
    if (Test-Path $probe) {
      $r1 = 运行-捕获 -Exe $probe -工作目录 $binDir
      检查 "分配器探针退出码 0" { $r1.退出码 -eq 0 }
      检查 "探针输出含 通过/pass" {
        ($r1.输出 + $r1.错误) -match '通过|pass|PASS'
      }
    }

    $conv = Join-Path $binDir '路径转换.exe'
    if (Test-Path $conv) {
      $r2 = 运行-捕获 -Exe $conv -参数 @('-u','C:\') -工作目录 $binDir
      检查 "路径转换退出码 0" { $r2.退出码 -eq 0 }
      检查 "路径转换输出含 /c 或 /cygdrive/c" {
        ($r2.输出 + $r2.错误) -match '/(cygdrive/)?c'
      }
    }

    $pslist = Join-Path $binDir '进程列表.exe'
    if (Test-Path $pslist) {
      $r3 = 运行-捕获 -Exe $pslist -工作目录 $binDir
      检查 "进程列表退出码 0" { $r3.退出码 -eq 0 }
    }
  } finally {
    Pop-Location
  }

  # ---- 5. PE 依赖扫描 -------------------------------------------------------
  Write-Host "`n== 5. 运行时洁净扫描 ==" -ForegroundColor Cyan
  if ($dll) {
    $bytes = [IO.File]::ReadAllBytes($dll.FullName)
    $ascii = [Text.Encoding]::ASCII.GetString($bytes)
    $bad = @('libgcc_s','libgcc','libstdc++','libwinpthread','libunwind','libssp') |
           Where-Object { $ascii.Contains($_) }
    检查 "DLL 不含 GCC 运行时依赖（$($bad -join ',')）" { $bad.Count -eq 0 }
  }

  # ---- 汇总 -----------------------------------------------------------------
  Write-Host "`n==============================================" -ForegroundColor Cyan
  Write-Host ("通过: " + $script:通过 + "   失败: " + $script:失败) -ForegroundColor $(
    if ($script:失败 -eq 0) { 'Green' } else { 'Red' })
  Write-Host ("安装目录（保留检查）: " + $dest)
  Write-Host "==============================================" -ForegroundColor Cyan
}
finally {
  if (-not $保留) {
    # 安装目录在 TEMP 下，统一清理；-保留 时供人工检查。
    Remove-Item $work -Recurse -Force -ErrorAction SilentlyContinue
  } else {
    Write-Host "已指定 -保留，临时目录未删除：$work" -ForegroundColor Yellow
  }
}

if ($script:失败 -gt 0) { exit 1 } else { exit 0 }
