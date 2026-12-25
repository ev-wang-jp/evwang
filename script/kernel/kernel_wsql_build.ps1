# kernel_wsql_build.ps1
# W SQL 引擎构建脚本（Windows PowerShell）
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File script/kernel/kernel_wsql_build.ps1 [-Clean]
#
# Dependency:
#   output/kernel/wlang_bootstrap.exe   (run kernel_assemble_build.ps1 first)
#
# Flow:
#   compile src/kernel/wsql/src/main.w -> output/kernel/wsql/wsql.exe
#
# Final artifact:
#   output/kernel/wsql/wsql.exe

param(
    [switch]$Clean
)

$ErrorActionPreference = "Stop"

$ScriptDir   = Split-Path -Parent $MyInvocation.MyCommand.Path
$ProjectRoot = Split-Path -Parent (Split-Path -Parent $ScriptDir)
$OutDir      = "$ProjectRoot\output\kernel\wsql"

# --- clean ---
if ($Clean) {
    Write-Host "==> clean: removing output/kernel/wsql/"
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

$SrcDir  = "$ProjectRoot\src\kernel\wsql\src"
$SrcMain = "$SrcDir\main.w"
$OutExe  = "$OutDir\wsql.exe"

if (-not (Test-Path $SrcMain)) {
    Write-Host "error: missing source: $SrcMain" -ForegroundColor Red
    exit 1
}

# import resolution is CWD-based; cd to src/kernel/wsql/src so std.* modules resolve
Write-Host "==> compile wsql -> wsql.exe"
Push-Location $SrcDir
try {
    & $WLANG "$SrcMain" -o $OutExe
    if ($LASTEXITCODE -ne 0) { throw "compile wsql failed (exit code $LASTEXITCODE)" }
}
finally {
    Pop-Location
}

Write-Host ""
Write-Host "==> done:"
Write-Host ("   {0} ({1} bytes)" -f $OutExe, (Get-Item $OutExe).Length)