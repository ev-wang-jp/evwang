# build.ps1 -- wdb 构建脚本
# 需要：wlang 编译器（../compiler/src/build/Debug/wlang_win.exe）

$ErrorActionPreference = "Stop"

$Wlang = "e:\project\src\kernel\compiler\src\build\Debug\wlang_win.exe"
$SrcDir = "e:\project\src\kernel\wdb\src"
$OutDir = "e:\project\src\kernel\wdb\build"
$OutExe = "$OutDir\wdb.exe"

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