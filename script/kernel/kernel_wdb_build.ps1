# kernel_wdb_build.ps1
# W 调试器构建脚本（Windows PowerShell）
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File script/kernel/kernel_wdb_build.ps1 [-Clean]
#
# Dependency:
#   output/kernel/wlang_bootstrap.exe   (run kernel_assemble_build.ps1 first)
#   cl.exe (MSVC) 或 gcc (MinGW)         用于编译 shim/debug_shim_win.c
#
# Flow:
#   1. wlang 编译 src/kernel/wdb/src/main.w -> wdb.obj
#   2. cl 编译 shim/debug_shim_win.c -> debug_shim_win.obj
#   3. link wdb.obj + debug_shim_win.obj -> wdb.exe
#
# Final artifact:
#   output/kernel/wdb/wdb.exe

param(
    [switch]$Clean
)

$ErrorActionPreference = "Stop"

$ScriptDir   = Split-Path -Parent $MyInvocation.MyCommand.Path
$ProjectRoot = Split-Path -Parent (Split-Path -Parent $ScriptDir)
$OutDir      = "$ProjectRoot\output\kernel\wdb"

# --- clean ---
if ($Clean) {
    Write-Host "==> clean: removing output/kernel/wdb/"
    if (Test-Path $OutDir) { Remove-Item -Recurse -Force $OutDir }
    Write-Host "==> clean done"
    return
}

$WLANG = "$ProjectRoot\output\kernel\wlang_bootstrap.exe"
if (-not (Test-Path $WLANG)) {
    Write-Host "error: compiler not found: $WLANG" -ForegroundColor Red
    Write-Host "       run first: powershell -ExecutionPolicy Bypass -File script/kernel/kernel_assemble_build.ps1" -ForegroundColor Red
    exit 1
}

New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

# --- locate MSVC (cl.exe / link.exe) ---
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $vswhere) {
        $vsPath = & $vswhere -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null
        if ($vsPath) {
            $devShell = Get-ChildItem -Path "$vsPath\Common7\Tools" -Filter "Launch-VsDevShell.ps1" -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
            if ($devShell) {
                Write-Host "Loading MSVC environment..." -ForegroundColor DarkGray
                & $devShell.FullName -Arch amd64 -HostArch amd64 2>$null | Out-Null
            }
        }
    }
}
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    Write-Host "error: cl.exe not found. Install Visual Studio with C++ workload." -ForegroundColor Red
    exit 1
}

$SrcDir    = "$ProjectRoot\src\kernel\wdb\src"
$ShimDir   = "$ProjectRoot\src\kernel\wdb\shim"
$SrcMain   = "$SrcDir\main.w"
$ShimC     = "$ShimDir\debug_shim_win.c"
$WdbObj    = "$OutDir\wdb.obj"
$ShimObj   = "$OutDir\debug_shim_win.obj"
$OutExe    = "$OutDir\wdb.exe"

if (-not (Test-Path $SrcMain)) {
    Write-Host "error: missing source: $SrcMain" -ForegroundColor Red
    exit 1
}
if (-not (Test-Path $ShimC)) {
    Write-Host "error: missing shim: $ShimC" -ForegroundColor Red
    exit 1
}

# --- 1. wlang 编译 W 代码 -> wdb.obj ---
Write-Host "==> [1/3] wlang compile main.w -> wdb.obj"
Push-Location $SrcDir
try {
    & $WLANG "$SrcMain" -c -o $WdbObj
    if ($LASTEXITCODE -ne 0) { throw "wlang compile failed (exit $LASTEXITCODE)" }
}
finally {
    Pop-Location
}

# --- 2. cl 编译 Win32 shim ---
Write-Host "==> [2/3] cl compile debug_shim_win.c -> debug_shim_win.obj"
& cl.exe /nologo /c /O2 /Fo"$ShimObj" $ShimC
if ($LASTEXITCODE -ne 0) { throw "cl compile shim failed (exit $LASTEXITCODE)" }

# --- 3. 链接 ---
Write-Host "==> [3/3] link wdb.obj + debug_shim_win.obj -> wdb.exe"
& link.exe /nologo /OUT:"$OutExe" $WdbObj $ShimObj kernel32.lib
if ($LASTEXITCODE -ne 0) { throw "link failed (exit $LASTEXITCODE)" }

Write-Host ""
Write-Host "==> done:"
Write-Host ("   {0} ({1} bytes)" -f $OutExe, (Get-Item $OutExe).Length)