# kernel_assemble_build.ps1
# Unified build entry for the W self-hosting compiler (Windows PowerShell).
#
# Flow:
#   1) CMake builds the C++ seed compiler wlang_win.exe (intermediate, temp build dir only)
#   2) Seed compiler bootstraps src_w/frontend/parser.w -> output/kernel/wlang_bootstrap.exe
#   3) Clean up all intermediates (build/ dir), keep only the final self-hosting compiler
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File script/kernel/kernel_assemble_build.ps1 [-Clean]
#
# Final artifact (the only one):
#   output/kernel/wlang_bootstrap.exe   pure-W self-hosting W compiler (native Windows x64 PE)

param(
    [switch]$Clean
)

$ErrorActionPreference = "Stop"

$ScriptDir   = Split-Path -Parent $MyInvocation.MyCommand.Path
$ProjectRoot = Split-Path -Parent (Split-Path -Parent $ScriptDir)
$SrcDir      = "$ProjectRoot\src\kernel\compiler\src"
$BuildDir    = "$SrcDir\build"
$OutDir      = "$ProjectRoot\output\kernel"
$ParserW     = "$ProjectRoot\src\kernel\compiler\src_w\frontend\parser.w"
$Bootstrap   = "$OutDir\wlang_bootstrap.exe"

# --- clean ---
if ($Clean) {
    Write-Host "==> clean: removing build/ and output/kernel/"
    if (Test-Path $BuildDir) { Remove-Item -Recurse -Force $BuildDir }
    if (Test-Path $OutDir)   { Remove-Item -Recurse -Force $OutDir }
    Write-Host "==> clean done"
    return
}

New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

# --- 1. build C++ seed compiler (intermediate) ---
Write-Host "==> [1/3] cmake build seed compiler wlang_win.exe"
cmake -S $SrcDir -B $BuildDir -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release
if ($LASTEXITCODE -ne 0) { throw "cmake configure failed" }

cmake --build $BuildDir --config Release
if ($LASTEXITCODE -ne 0) { throw "cmake build failed" }

$Seed = "$BuildDir\Release\wlang_win.exe"
if (-not (Test-Path $Seed)) { throw "seed compiler missing: $Seed" }

# --- 2. bootstrap: seed compiler -> pure-W self-hosting compiler (native PE) ---
Write-Host "==> [2/3] bootstrapping parser.w -> wlang_bootstrap.exe"
$prevEAP = $ErrorActionPreference
$ErrorActionPreference = "Continue"
$seedOutput = & $Seed $ParserW -o $Bootstrap 2>&1
$seedExit   = $LASTEXITCODE
$ErrorActionPreference = $prevEAP

if ($seedExit -ne 0) {
    $seedOutput | Select-Object -Last 40
    throw "bootstrap failed (exit code $seedExit)"
}
$seedOutput | Select-Object -Last 1

# --- 3. clean intermediates, keep only the final self-hosting compiler ---
Write-Host "==> [3/3] cleaning intermediates (build/ and seed compiler)"
if (Test-Path $BuildDir) { Remove-Item -Recurse -Force $BuildDir }
Remove-Item -Force -ErrorAction SilentlyContinue "$OutDir\wlang_win.exe"

if (-not (Test-Path $Bootstrap)) { throw "final artifact missing: $Bootstrap" }
$Size = (Get-Item $Bootstrap).Length
Write-Host "==> done: $Bootstrap ($Size bytes)"