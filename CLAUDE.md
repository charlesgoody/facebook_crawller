# FBPostScraper — Project CLAUDE.md

## Project Purpose

Single-post Facebook reaction inspector. Lets the user paste one Facebook post URL,
log in manually inside embedded WebView2, open the reaction list, extract visible
reactor profile URLs, display them in a Win32 ListView, and export to CSV.

## Language and Toolchain

- C++17, MSVC on Windows (no Clang, no MinGW).
- Build system: CMake + Ninja (MSVC toolchain).
- UI: pure Win32 dialog/window controls + RC resource layout.
- Embedded browser: Microsoft Edge WebView2 (via NuGet package or local SDK).
- Source can be edited from WSL; build must run through Windows MSVC via
  `cmd.exe /c build_windows.bat` from WSL, or directly on Windows.

## Directory Layout

```
FBPostScraper/
├─ CMakeLists.txt
├─ CMakePresets.json
├─ build_windows.bat
├─ include/
│  ├─ resource.h       -- Win32 control IDs
│  ├─ AppState.h       -- shared application state
│  ├─ WebViewHost.h    -- WebView2 wrapper
│  ├─ Scraper.h        -- JS extraction logic
│  ├─ CsvExporter.h    -- CSV export
│  └─ Utils.h          -- string/path helpers
├─ src/
│  ├─ main.cpp
│  ├─ AppState.cpp
│  ├─ WebViewHost.cpp
│  ├─ Scraper.cpp
│  ├─ CsvExporter.cpp
│  └─ Utils.cpp
├─ res/
│  └─ resource.rc
└─ third_party/        -- optional local WebView2 SDK
```

## Build Instructions

### Prerequisites

- Visual Studio 2022 Build Tools with "Desktop development with C++" workload.
- CMake >= 3.21 (included with VS or standalone).
- Ninja (included with VS Build Tools).
- Microsoft.Web.WebView2 NuGet package **or** manually placed SDK under
  `third_party/Microsoft.Web.WebView2/` with:
  - `build/native/include/` — headers
  - `build/native/x64/` — `WebView2LoaderStatic.lib` or `WebView2Loader.dll` + `.lib`

### Build steps (from Windows cmd or WSL)

```bat
cd C:\path\to\facebook_like_crawller
build_windows.bat
```

Output: `build\windows-msvc-x64-release\FBPostScraper.exe`

### CMake presets used

- Configure: `windows-msvc-x64`
- Build:      `build-windows-msvc-x64-release`

## Session Data

WebView2 user data folder is stored at:

```
<exe_dir>\FB_SessionData\
```

The user logs in manually on first run; subsequent runs reuse the session.

## Scraping Strategy

JS is injected via `ExecuteScript`. The current strategy:

1. Scan visible `<a>` anchors in the DOM.
2. Filter for Facebook profile-like hrefs (`/profile.php?id=`, `/people/`, plain `/<username>`).
3. Exclude obvious non-profile URLs (groups, photos, posts, reels, marketplace, etc.).
4. Deduplicate and return a pipe-delimited list.

The JS string lives in `Scraper.cpp` — update selectors there when Facebook changes its DOM.

## Key Extension Points

- `Scraper.cpp::GetExtractionScript()` — swap JS selectors here without touching UI code.
- `WebViewHost` posts extracted data via `window.chrome.webview.postMessage`.
- `AppState::results` holds the collected `ResultRow` list.
- `CsvExporter::Export()` writes UTF-8 BOM CSV.

## Coding Conventions

- Wide strings (`std::wstring`) for Win32 APIs; UTF-8 `std::string` internally.
- Use `Utils::Utf8ToWide` / `Utils::WideToUtf8` at every boundary.
- RAII for COM pointers (`wil::com_ptr` if WIL is available; otherwise manual AddRef/Release).
- Keep each source file focused on one module; no large catch-all files.
- Log every significant event to the debug EDIT control via `AppState::Log()`.

## Known Limitations / Risks

- Facebook DOM changes will break extraction — expect to update `GetExtractionScript()`.
- Manual login and manual reaction popup open are required in v1.
- No automatic scrolling of the reaction list (Phase 3 feature).
- WebView2 runtime must be installed on the target machine (or ship the fixed-version runtime).
