# FBUrlCrawler — Project CLAUDE.md

## Project Purpose

Facebook URL crawler. Lets the user paste a Facebook post URL, log in manually
inside embedded WebView2, open the reaction/comment list, extract visible profile
URLs (with display name and reaction type), display them in a Win32 ListView, and
export to CSV. Supports one-shot extraction (Crawl) and fully automated
scroll-and-collect (Auto Crawl) with a Stop button.

## Language and Toolchain

- C++17, MSVC on Windows (no Clang, no MinGW).
- Build system: CMake + Ninja (MSVC toolchain).
- UI: pure Win32 overlapped window with code-created controls (no dialog resource).
- Embedded browser: Microsoft Edge WebView2 (static loader via `WebView2LoaderStatic.lib`).
- Build from Windows cmd/PowerShell: `build_windows.bat`
- Package for distribution: `package.bat`

## Directory Layout

```
facebook_like_crawller/
├─ CMakeLists.txt
├─ CMakePresets.json
├─ build_windows.bat       -- MSVC build script (configure + build)
├─ package.bat             -- packaging script → dist/FBUrlCrawler.zip
├─ include/
│  ├─ resource.h           -- Win32 control IDs
│  ├─ AppState.h           -- shared application state + callbacks
│  ├─ WebViewHost.h        -- WebView2 wrapper
│  ├─ Scraper.h            -- JS extraction logic declarations
│  ├─ CsvExporter.h        -- CSV export
│  └─ Utils.h              -- string/path helpers
├─ src/
│  ├─ main.cpp             -- Win32 WndProc, layout, entry point
│  ├─ AppState.cpp
│  ├─ WebViewHost.cpp      -- WebView2 init, JS message dispatch
│  ├─ Scraper.cpp          -- all injected JS scripts (extraction, auto-scroll, diag)
│  ├─ CsvExporter.cpp
│  └─ Utils.cpp
├─ res/
│  ├─ resource.rc          -- RC resource (manifest embed, dialog reference)
│  └─ FBUrlCrawler.manifest
└─ third_party/            -- optional local WebView2 SDK (gitignored)
```

## Build Instructions

### Prerequisites

- Visual Studio 2022 (Community / Professional / Enterprise / Build Tools)
  with "Desktop development with C++" workload.
- CMake >= 3.21 and Ninja (both included with VS).
- Microsoft.Web.WebView2 SDK placed under:
  `third_party/Microsoft.Web.WebView2/build/native/`
  - `include/WebView2.h` — headers
  - `x64/WebView2LoaderStatic.lib` — static loader (preferred)

### Build

```bat
build_windows.bat
```

Output: `build\windows-msvc-x64-release\FBUrlCrawler.exe`

### Package for distribution

```bat
package.bat
```

Output: `dist\FBUrlCrawler.zip`
Contents: `FBUrlCrawler.exe` + MSVC runtime DLLs + `README.txt`

### CMake presets used

- Configure: `windows-msvc-x64`
- Build:      `build-windows-msvc-x64-release`

## Session Data

WebView2 user data folder (Facebook login cookies) is stored at:

```
<exe_dir>\FB_SessionData\
```

**Never commit this folder.** It is listed in `.gitignore`.
The user logs in manually on first run; subsequent runs reuse the session.

## Crawling Strategy

JS is injected via `WebViewHost::ExecuteScript`. Results are sent back via
`window.chrome.webview.postMessage` and dispatched in `WebViewHost::RegisterCallbacks`.

### One-shot (Crawl button)

`Scraper::GetExtractionScript()` — scans current DOM, posts `SCRAPED|…` message.

### Auto Crawl (Auto Crawl button)

`Scraper::GetAutoScrollScript()` — runs a repeating `tick()` loop:

1. `collectProfiles()` — harvest profile links from current DOM (runs first, after
   React has rendered the previous scroll's new content).
2. Check stop flag (`window.__fbAutoScrollStop`) and round limit.
3. Click all "View more comments/replies" buttons.
4. `smartScroll()` — finds the tallest scrollable child of any `[role="dialog"]`
   (clientHeight > 100, overflow auto/scroll), scrolls it down, dispatches a
   `scroll` event to trigger Facebook's IntersectionObserver.
5. Wait `ROUND_MS` ms, repeat.

Posts `SCRAPED|…` messages incrementally; posts `AUTO_SCROLL_DONE|<total>` when done.

### Stop

`Scraper::GetAutoScrollStopScript()` — sets `window.__fbAutoScrollStop = true`.
The next `tick()` sees the flag, posts `AUTO_SCROLL_DONE`, and exits.
`AppState::onAutoScrollDone` callback resets the button and status bar.

### Profile URL filter

Accepts: `/profile.php?id=`, `/people/`, bare `/<username>` paths.
Rejects: `groups/`, `photo`, `video`, `posts/`, `reel/`, `marketplace/`, `events/`,
`pages/`, `watch/`, `hashtag/`, `stories/`, `gaming/`, `ads/`, `help/`, `settings/`.
Also rejects the current page URL itself to avoid self-links.

### Diagnostic

`Scraper::GetDiagnosticScript()` — reports DOM stats (total anchors, dialogs,
scrollable elements) without filtering. Posts `DIAG|…` message for display in log pane.

## Key Extension Points

- `Scraper.cpp::GetExtractionScript()` — update DOM selectors when Facebook changes layout.
- `Scraper.cpp::GetAutoScrollScript()` — tune `ROUND_MS`, `MAX_ROUNDS`, scroll amount.
- `WebViewHost::RegisterCallbacks()` — handles all `postMessage` message types.
- `AppState::results` — holds the collected `ResultRow` list (profileUrl, displayName, reactionType).
- `CsvExporter::Export()` — writes UTF-8 BOM CSV.

## UI Layout Constants (main.cpp)

| Constant | Value | Purpose |
|---|---|---|
| `kDebugW` | 260 px | right debug pane width |
| `kListH` | 160 px | bottom result list height |
| `kTopBarH` | 66 px | toolbar area height |
| `kBtnH` | 38 px | button / input height |

Window starts maximised (`SW_SHOWMAXIMIZED`); minimum size 960×640.

## Control IDs (resource.h)

| ID | Value | Control |
|---|---|---|
| `IDC_URL_EDIT` | 1001 | URL input |
| `IDC_GO_BUTTON` | 1002 | Navigate |
| `IDC_CRAWL_BUTTON` | 1003 | One-shot crawl |
| `IDC_EXPORT_BUTTON` | 1004 | Export CSV |
| `IDC_CLEAR_BUTTON` | 1005 | Clear results |
| `IDC_BROWSER_PLACEHOLDER` | 1006 | WebView2 parent |
| `IDC_RESULT_LIST` | 1007 | ListView |
| `IDC_DEBUG_EDIT` | 1008 | Log pane |
| `IDC_AUTO_CRAWL_BUTTON` | 1009 | Auto crawl / Stop |
| `IDC_DIAGNOSE_BUTTON` | 1010 | Diagnostic scan |

## Coding Conventions

- Wide strings (`std::wstring`) for Win32 APIs; UTF-8 `std::string` internally.
- Use `Utils::Utf8ToWide` / `Utils::WideToUtf8` at every boundary.
- COM pointers: manual `AddRef`/`Release` (no WIL dependency).
- Keep each source file focused on one module.
- Log every significant event via `AppState::Log()`.

## Distribution

`package.bat` copies the exe and MSVC runtime DLLs (`MSVCP140.dll`,
`VCRUNTIME140.dll`, `VCRUNTIME140_1.dll`) from `C:\Windows\System32\` into
`dist\FBUrlCrawler\`, then zips to `dist\FBUrlCrawler.zip`.

Target machines need WebView2 runtime (pre-installed on Windows 11 and on Windows 10
with Edge). No other installer required.

## What NOT to commit

| Path | Reason |
|---|---|
| `FB_SessionData/` | Facebook login session cookies |
| `build/` | compiled binaries and build cache |
| `dist/` | packaged distribution files |
| `*.zip` | release archives |
| `*.csv` | exported data — may contain personal profile URLs |
| `third_party/Microsoft.Web.WebView2/` | large binary SDK |

All of the above are in `.gitignore`.

## Known Limitations / Risks

- Facebook DOM changes will break extraction — update `GetExtractionScript()` / `GetAutoScrollScript()`.
- Login and opening the reaction/comment popup are still manual steps.
- Auto-scroll picks the tallest scrollable dialog child; may need adjustment if
  Facebook changes the reactions popup structure.
- WebView2 runtime must be present on the target machine (usually pre-installed).
