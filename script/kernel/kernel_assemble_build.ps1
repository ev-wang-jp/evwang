# kernel_assemble_build.ps1
# Unified build entry for the W self-hosting compiler (Windows PowerShell).
#
# Flow:
#   1) CMake builds the C++ seed compiler wlang_win.exe (intermediate)
#   2) Seed compiler bootstraps src_w/frontend/parser.w -> output/kernel/wlang_bootstrap.exe
#   3) Seed compiler is kept under build/ for debugging; final artifact lives in output/kernel/
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File script/kernel/kernel_assemble_build.ps1 [-Clean] [-Debug] [-KeepBuild]
#
# Parameters:
#   -Clean     remove build/ and output/kernel/ then exit
#   -Debug     build seed compiler in Debug config (default: Release)
#   -KeepBuild keep build/ directory after bootstrap (useful for debugging seed compiler)
#
# Final artifact:
#   output/kernel/wlang_bootstrap.exe   pure-W self-hosting W compiler (native Windows x64 PE)

param(
    [switch]$Clean,
    [switch]$Debug,
    [switch]$KeepBuild
)

$ErrorActionPreference = "Stop"

$ScriptDir   = Split-Path -Parent $MyInvocation.MyCommand.Path
$ProjectRoot = Split-Path -Parent (Split-Path -Parent $ScriptDir)
$SrcDir      = "$ProjectRoot\src\kernel\compiler\src"
$BuildDir    = "$SrcDir\build"
$OutDir      = "$ProjectRoot\output\kernel"
$ParserW     = "$ProjectRoot\src\kernel\compiler\src_w\frontend\parser.w"
$Bootstrap   = "$OutDir\wlang_bootstrap.exe"

$Config = if ($Debug) { "Debug" } else { "Release" }

# --- clean ---
if ($Clean) {
    Write-Host "==> clean: removing build/ and output/kernel/"
    if (Test-Path $BuildDir) { Remove-Item -Recurse -Force $BuildDir }
    if (Test-Path $OutDir)   { Remove-Item -Recurse -Force $OutDir }
    Write-Host "==> clean done"
    return
}

if (-not (Test-Path $SrcDir))   { throw "source dir missing: $SrcDir" }
if (-not (Test-Path $ParserW))  { throw "parser.w missing: $ParserW" }

New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

# --- 1. build C++ seed compiler (intermediate) ---
Write-Host "==> [1/3] cmake build seed compiler wlang_win.exe ($Config)"

# Reconfigure build dir if it does not exist or has a different generator
$needConfigure = $true
if (Test-Path "$BuildDir\CMakeCache.txt") {
    $cache = Get-Content "$BuildDir\CMakeCache.txt" -ErrorAction SilentlyContinue
    if ($cache -match "CMAKE_BUILD_TYPE.*$Config" -or $cache -match "CMAKE_GENERATOR.*Visual Studio") {
        $needConfigure = $false
    }
}

if ($needConfigure) {
    Write-Host "    configuring: cmake -S `"$SrcDir`" -B `"$BuildDir`" -A x64 -DCMAKE_BUILD_TYPE=$Config"
    cmake -S $SrcDir -B $BuildDir -A x64 -DCMAKE_BUILD_TYPE=$Config
    if ($LASTEXITCODE -ne 0) { throw "cmake configure failed" }
} else {
    Write-Host "    reusing existing CMake cache"
}

cmake --build $BuildDir --config $Config
if ($LASTEXITCODE -ne 0) { throw "cmake build failed" }

$Seed = "$BuildDir\$Config\wlang_win.exe"
if (-not (Test-Path $Seed)) {
    $Seed = "$BuildDir\wlang_win.exe"
}
if (-not (Test-Path $Seed)) { throw "seed compiler missing: searched $BuildDir\$Config\wlang_win.exe and $BuildDir\wlang_win.exe" }

Write-Host "    seed compiler: $Seed ($((Get-Item $Seed).Length) bytes)"

# --- 2. bootstrap: seed compiler -> pure-W self-hosting compiler (native PE) ---
Write-Host "==> [2/3] bootstrapping parser.w -> wlang_bootstrap.exe (target x86_64-win PE)"

$prevEAP = $ErrorActionPreference
$ErrorActionPreference = "Continue"
$seedOutput = & $Seed $ParserW -o $Bootstrap 2>&1
$seedExit   = $LASTEXITCODE
$ErrorActionPreference = $prevEAP

if ($seedExit -ne 0) {
    Write-Host "    --- seed compiler output (last 40 lines) ---" -ForegroundColor Yellow
    $seedOutput | Select-Object -Last 40
    throw "bootstrap failed (exit code $seedExit)"
}

$lastLine = $seedOutput | Select-Object -Last 1
Write-Host "    $lastLine"

if (-not (Test-Path $Bootstrap)) { throw "final artifact missing: $Bootstrap" }

# --- 3. cleanup intermediates ---
if ($KeepBuild) {
    Write-Host "==> [3/3] keeping build/ (seed compiler retained at $Seed)"
} else {
    Write-Host "==> [3/3] cleaning intermediates (build/)"
    if (Test-Path $BuildDir) { Remove-Item -Recurse -Force $BuildDir }
}
Remove-Item -Force -ErrorAction SilentlyContinue "$OutDir\wlang_win.exe"

$Size = (Get-Item $Bootstrap).Length
Write-Host ""
Write-Host "==> done: $Bootstrap ($Size bytes)" -ForegroundColor Green