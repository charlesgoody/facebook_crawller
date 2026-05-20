@echo off
setlocal enabledelayedexpansion
cd /d "%~dp0"

echo ============================================================
echo  FBPostScraper - Windows MSVC Build
echo ============================================================

:: ── Locate vcvars64.bat ──────────────────────────────────────────────────────
set "VCVARS="
for %%P in (
    "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
    "C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat"
    "C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat"
    "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
    "C:\Program Files\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
) do (
    if exist %%P (
        set "VCVARS=%%~P"
        goto :found_vcvars
    )
)

echo [ERROR] Could not find vcvars64.bat.
echo         Install Visual Studio 2022 Build Tools (Desktop development with C++ workload).
exit /b 1

:found_vcvars
echo [INFO] Using: !VCVARS!
call "!VCVARS!"
if errorlevel 1 (
    echo [ERROR] vcvars64.bat failed.
    exit /b 1
)

:: ── Configure ────────────────────────────────────────────────────────────────
echo.
echo [STEP] CMake configure ...
cmake --preset windows-msvc-x64 -S .
if errorlevel 1 (
    echo [ERROR] CMake configure failed.
    exit /b 1
)

:: ── Build ────────────────────────────────────────────────────────────────────
echo.
echo [STEP] CMake build ...
cmake --build --preset build-windows-msvc-x64-release
if errorlevel 1 (
    echo [ERROR] Build failed.
    exit /b 1
)

echo.
echo ============================================================
echo  Build succeeded.
echo  Output: build\windows-msvc-x64-release\FBPostScraper.exe
echo ============================================================
exit /b 0
