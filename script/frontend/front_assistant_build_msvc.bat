@echo off
setlocal
chcp 65001 >nul
rem ============================================================
rem  Build PC assistant (src/frontend/assistant, Qt6 desktop)
rem  Toolchain: MSVC x64 + Qt 6.9.3 msvc2022_64 (CMake/Ninja)
rem  Mirrors script/frontend/front_assistant_build.sh logic.
rem  Final artifact: output/frontend/assistant/ (assistant.exe + tools/)
rem ============================================================
set "EDITION=online"
set "ROOT=C:\Users\evwang_test\evwang"
set "ASSISTANT_DIR=%ROOT%\src\frontend\assistant"
set "BUILD_DIR=%ASSISTANT_DIR%\build"
set "OUT_DIR=%ROOT%\output\frontend\assistant"
set "QT=C:\Qt\6.9.3\msvc2022_64"
set "CMAKE=C:\Qt\Tools\CMake_64\bin\cmake.exe"

call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvarsall.bat" x64 >nul 2>&1
if errorlevel 1 ( echo [ERROR] vcvarsall x64 failed & exit /b 1 )

echo ==^> Toolchain: MSVC + Qt6 msvc2022_64, edition=%EDITION%
set "CMAKE_PREFIX_PATH=%QT%"
set "Qt6_DIR=%QT%"
set "CMAKE_BUILD_TYPE=Release"

rem Clean stale build dir (reproducible, mirrors bash script cleanup)
if exist "%BUILD_DIR%" rmdir /s /q "%BUILD_DIR%"

echo ==^> Configure: assistant
"%CMAKE%" -S "%ASSISTANT_DIR%" -B "%BUILD_DIR%" -G Ninja -DCMAKE_BUILD_TYPE=Release -DASSISTANT_EDITION=%EDITION% -DCMAKE_PREFIX_PATH="%QT%"
if errorlevel 1 exit /b 1
echo ==^> Build: assistant
"%CMAKE%" --build "%BUILD_DIR%" --target assistant --config Release
if errorlevel 1 exit /b 1

set "BIN="
if exist "%BUILD_DIR%\assistant.exe" set "BIN=%BUILD_DIR%\assistant.exe"
if exist "%BUILD_DIR%\Release\assistant.exe"  set "BIN=%BUILD_DIR%\Release\assistant.exe"
if exist "%BUILD_DIR%\Debug\assistant.exe"    set "BIN=%BUILD_DIR%\Debug\assistant.exe"
if not defined BIN ( echo [ERROR] no assistant.exe found & exit /b 1 )

echo ==^> Publish to %OUT_DIR%
if exist "%OUT_DIR%" rmdir /s /q "%OUT_DIR%"
mkdir "%OUT_DIR%" >nul 2>&1
copy /y "%BIN%" "%OUT_DIR%\assistant.exe" >nul
if exist "%BUILD_DIR%\tools" xcopy /e /i /y "%BUILD_DIR%\tools" "%OUT_DIR%\tools" >nul

rem sshaskpass 辅助程序（OpenSSH 密码注入必需，随 assistant 一起发布）
set "ASK="
if exist "%BUILD_DIR%\sshaskpass.exe" set "ASK=%BUILD_DIR%\sshaskpass.exe"
if exist "%BUILD_DIR%\Release\sshaskpass.exe" set "ASK=%BUILD_DIR%\Release\sshaskpass.exe"
if exist "%BUILD_DIR%\Debug\sshaskpass.exe" set "ASK=%BUILD_DIR%\Debug\sshaskpass.exe"
if not defined ASK ( echo [ERROR] sshaskpass.exe not found & exit /b 1 )
copy /y "%ASK%" "%OUT_DIR%\sshaskpass.exe" >nul

echo ==^> Deploy Qt runtime + MSVC runtime (windeployqt)
"%QT%\bin\windeployqt.exe" --release --compiler-runtime --no-translations --no-system-d3d-compiler --no-opengl-sw "%OUT_DIR%\assistant.exe"
if errorlevel 1 ( echo [ERROR] windeployqt failed & exit /b 1 )

echo ==^> Clean intermediate build dir
rmdir /s /q "%BUILD_DIR%"

echo.
echo DONE: %OUT_DIR%
exit /b 0