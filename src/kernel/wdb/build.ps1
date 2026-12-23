# build.ps1 -- wdb 构建脚本
# 需要：wlang 编译器（../compiler/src/build/Debug/wlang_win.exe）
# 路径基于脚本自身位置自动定位，无需硬编码盘符。

$ErrorActionPreference = "Stop"

# wdb 根目录 = 本脚本所在目录
$WdbRoot = $PSScriptRoot
# 编译器默认与 wdb 同级（kernel/compiler/...）；若不在，按需修改 $CompilerRoot
$CompilerRoot = Split-Path -Parent $WdbRoot | Join-Path -ChildPath "compiler\src\build\Debug"

$Wlang = Join-Path $CompilerRoot "wlang_win.exe"
$SrcDir = Join-Path $WdbRoot "src"
$OutDir = Join-Path $WdbRoot "build"
$OutExe = Join-Path $OutDir "wdb.exe"

# 检查编译器
if (-not (Test-Path $Wlang)) {
    Write-Host "Error: wlang compiler not found at $Wlang" -ForegroundColor Red
    Write-Host "Please build the compiler first: cd ..\compiler\src && cmake --build build --config Debug"
    exit 1
}

# 创建输出目录
if (-not (Test-Path $OutDir)) {
    New-Item -ItemType Directory -Path $OutDir | Out-Null
}

Write-Host "Building wdb..." -ForegroundColor Cyan

# 编译主入口
& $Wlang "$SrcDir\main.w" -o $OutExe

if ($LASTEXITCODE -eq 0) {
    Write-Host "Build succeeded: $OutExe" -ForegroundColor Green
} else {
    Write-Host "Build failed with exit code $LASTEXITCODE" -ForegroundColor Red
    exit $LASTEXITCODE
}