# run_tests.ps1 -- 运行编译器全部测试
# Uses C backend + cl.exe to build and run tests (native PE backend is WIP)

$ErrorActionPreference = "Continue"

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$TestDir   = $ScriptDir
$Wlang     = "$ScriptDir\..\src\build\Debug\wlang_win.exe"

if (-not (Test-Path $Wlang)) {
    $Wlang = "$ScriptDir\..\src\build\Release\wlang_win.exe"
}
if (-not (Test-Path $Wlang)) {
    Write-Host "Error: wlang compiler not found. Searched:" -ForegroundColor Red
    Write-Host "  $ScriptDir\..\src\build\Debug\wlang_win.exe"
    Write-Host "  $ScriptDir\..\src\build\Release\wlang_win.exe"
    exit 1
}

# --- locate cl.exe via vswhere + Launch-VsDevShell ---
$clExe = $null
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
if (Get-Command cl.exe -ErrorAction SilentlyContinue) {
    $clExe = "cl.exe"
    Write-Host "cl.exe found" -ForegroundColor DarkGray
} else {
    Write-Host "Warning: cl.exe not found, tests will be skipped" -ForegroundColor Yellow
}

$tests = @("feature", "bitops", "global", "io", "shift", "generic")
$passed = 0
$failed = 0

Write-Host "Running W compiler tests..." -ForegroundColor Cyan
Write-Host ""

foreach ($t in $tests) {
    $src = "$TestDir\$t.w"
    $cfile = "$TestDir\_$t.c"
    $exe = "$TestDir\_$t.exe"

    if (-not (Test-Path $src)) {
        Write-Host "  SKIP  $t.w (not found)" -ForegroundColor Yellow
        continue
    }

    if (-not $clExe) {
        Write-Host "  SKIP  $t (cl.exe unavailable)" -ForegroundColor Yellow
        continue
    }

    # compile W -> C
    Push-Location $TestDir
    try {
        & $Wlang $src -target c -o $cfile 2>&1 | Out-Null
    } finally {
        Pop-Location
    }

    if ($LASTEXITCODE -ne 0 -or -not (Test-Path $cfile)) {
        Write-Host "  FAIL  $t (compile error)" -ForegroundColor Red
        $failed++
        continue
    }

    # compile C -> exe with cl
    & cl.exe /nologo /O2 /Fe$exe $cfile 2>&1 | Out-Null

    if ($LASTEXITCODE -ne 0 -or -not (Test-Path $exe)) {
        Write-Host "  FAIL  $t (cl link error)" -ForegroundColor Red
        $failed++
        Remove-Item $cfile -ErrorAction SilentlyContinue
        continue
    }

    # run
    & $exe 2>&1 | Out-Null

    if ($LASTEXITCODE -eq 0) {
        Write-Host "  PASS  $t" -ForegroundColor Green
        $passed++
    } else {
        Write-Host "  FAIL  $t (exit code $LASTEXITCODE)" -ForegroundColor Red
        $failed++
    }

    # cleanup
    Remove-Item $cfile -ErrorAction SilentlyContinue
    Remove-Item $exe -ErrorAction SilentlyContinue
    Remove-Item "$TestDir\_$t.obj" -ErrorAction SilentlyContinue
}

Write-Host ""
Write-Host "Results: $passed passed, $failed failed" -ForegroundColor $(if ($failed -eq 0) { "Green" } else { "Red" })

if ($failed -gt 0) { exit 1 }