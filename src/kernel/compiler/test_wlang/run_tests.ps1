# run_tests.ps1 -- 运行编译器全部测试

$ErrorActionPreference = "Continue"

$Wlang = "e:\project\src\kernel\compiler\src\build\Debug\wlang_win.exe"
$TestDir = "e:\project\src\kernel\compiler\test_wlang"

if (-not (Test-Path $Wlang)) {
    Write-Host "Error: wlang compiler not found at $Wlang" -ForegroundColor Red
    exit 1
}

$tests = @("feature", "bitops", "global", "io", "shift", "generic")
$passed = 0
$failed = 0

Write-Host "Running W compiler tests..." -ForegroundColor Cyan
Write-Host ""

foreach ($t in $tests) {
    $src = "$TestDir\$t.w"
    $exe = "$TestDir\$t.exe"

    if (-not (Test-Path $src)) {
        Write-Host "  SKIP  $t.w (not found)" -ForegroundColor Yellow
        continue
    }

    # 编译
    & $Wlang $src -o $exe 2>&1 | Out-Null

    if ($LASTEXITCODE -ne 0) {
        Write-Host "  FAIL  $t (compile error)" -ForegroundColor Red
        $failed++
        continue
    }

    # 运行
    & $exe 2>&1 | Out-Null

    if ($LASTEXITCODE -eq 0) {
        Write-Host "  PASS  $t" -ForegroundColor Green
        $passed++
    } else {
        Write-Host "  FAIL  $t (exit code $LASTEXITCODE)" -ForegroundColor Red
        $failed++
    }

    # 清理
    Remove-Item $exe -ErrorAction SilentlyContinue
}

Write-Host ""
Write-Host "Results: $passed passed, $failed failed" -ForegroundColor $(if ($failed -eq 0) { "Green" } else { "Red" })

if ($failed -gt 0) { exit 1 }