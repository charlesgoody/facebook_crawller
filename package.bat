@echo off
setlocal enabledelayedexpansion
cd /d "%~dp0"

set "EXE_SRC=build\windows-msvc-x64-release\FBUrlCrawler.exe"
set "DIST_DIR=dist\FBUrlCrawler"
set "ZIP_OUT=dist\FBUrlCrawler.zip"

if not exist "%EXE_SRC%" (
    echo [ERROR] %EXE_SRC% not found. Run build_windows.bat first.
    exit /b 1
)

:: Clean and recreate dist folder
if exist "%DIST_DIR%" rmdir /s /q "%DIST_DIR%"
mkdir "%DIST_DIR%"

:: Copy executable
copy /y "%EXE_SRC%" "%DIST_DIR%\" >nul
echo [OK] Copied FBUrlCrawler.exe

:: Copy MSVC runtime DLLs
for %%D in (MSVCP140.dll VCRUNTIME140.dll VCRUNTIME140_1.dll) do (
    if exist "C:\Windows\System32\%%D" (
        copy /y "C:\Windows\System32\%%D" "%DIST_DIR%\" >nul
        echo [OK] Copied %%D
    ) else (
        echo [WARN] %%D not found in System32 -- skipping
    )
)

:: Write README
(
echo FB URL Crawler
echo ==============
echo.
echo 需求 / Requirements
echo --------------------
echo   Windows 10 or Windows 11 ^(x64^)
echo   Microsoft Edge WebView2 Runtime
echo     - Windows 11 ^& Edge 已内建，通常無需額外安裝。
echo     - Windows 10 若未安裝，請至以下連結下載：
echo       https://developer.microsoft.com/en-us/microsoft-edge/webview2/
echo.
echo 使用方式 / How to use
echo ----------------------
echo   1. 解壓縮後直接執行 FBUrlCrawler.exe
echo   2. 在 Facebook 找到目標貼文，複製其 URL
echo   3. 貼入程式上方網址列，按 Go 進入頁面
echo   4. 首次使用請在內嵌瀏覽器中登入 Facebook（登入資訊會保留）
echo   5. 打開貼文的按讚 / 留言名單
echo   6. 按 Crawl 擷取目前可見的個人資料連結
echo      或按 Auto Crawl 自動向下捲動並持續擷取
echo   7. 按 Export CSV 將結果匯出為 CSV 檔案
echo.
echo 注意 / Notes
echo -------------
echo   - 登入資訊存於 FB_SessionData\ 資料夾，勿分享給他人
echo   - 僅供個人研究使用，請遵守 Facebook 使用條款
) > "%DIST_DIR%\README.txt"
echo [OK] Created README.txt

:: Delete old zip if exists
if exist "%ZIP_OUT%" del /q "%ZIP_OUT%"

:: Create zip using PowerShell
powershell -NoProfile -Command "Compress-Archive -Path '%DIST_DIR%\*' -DestinationPath '%ZIP_OUT%' -Force"
if errorlevel 1 (
    echo [ERROR] Failed to create zip.
    exit /b 1
)

echo.
echo ============================================================
echo  Package ready: %ZIP_OUT%
echo ============================================================
exit /b 0
