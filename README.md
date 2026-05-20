# FB URL Crawler

[![Build & Release](https://github.com/YOUR_USERNAME/facebook_like_crawller/actions/workflows/build.yml/badge.svg)](https://github.com/YOUR_USERNAME/facebook_like_crawller/actions/workflows/build.yml)
[![Release](https://img.shields.io/github/v/release/YOUR_USERNAME/facebook_like_crawller)](https://github.com/YOUR_USERNAME/facebook_like_crawller/releases/latest)
[![Platform](https://img.shields.io/badge/platform-Windows%2010%2F11-blue)](https://github.com/YOUR_USERNAME/facebook_like_crawller/releases/latest)

A Windows desktop tool for inspecting Facebook post reactions and comments.  
Paste a post URL, log in once inside the embedded browser, then extract all
visible profile URLs — one-shot or fully automated with auto-scroll.

---

## Features

- **Embedded browser** — full Edge WebView2 inside the app; log in once and sessions persist across restarts.
- **One-shot Crawl** — extract all profile links visible in the current DOM with a single click.
- **Auto Crawl** — automatically clicks "View more" buttons, scrolls the reaction/comment list, and collects URLs in rounds until the list is exhausted.
- **Stop anytime** — the Auto Crawl button becomes "Stop" while running; click it to halt cleanly after the current round.
- **Diagnostic** — inspect DOM stats (total anchors, dialogs, scrollable elements) without filtering, useful when selectors need updating.
- **CSV export** — save all collected profile URLs, display names, and reaction types to a UTF-8 CSV file.

---

## Quick Start

1. Go to the [**Releases**](https://github.com/YOUR_USERNAME/facebook_like_crawller/releases/latest) page.
2. Download `FBUrlCrawler.zip` and extract it anywhere.
3. Run `FBUrlCrawler.exe`.

### Requirements

| Requirement | Notes |
|---|---|
| Windows 10 / 11 (x64) | |
| Edge WebView2 Runtime | Pre-installed on Windows 11 and on Windows 10 with Edge. [Download](https://developer.microsoft.com/microsoft-edge/webview2/) if missing. |

No installer needed. The MSVC runtime DLLs are bundled in the zip.

---

## Usage

1. Copy a Facebook post URL (e.g. `https://www.facebook.com/someone/posts/123...`).
2. Paste it into the URL bar at the top of the app and press **Go**.
3. **First run:** log in to Facebook inside the embedded browser.  
   Your session is saved in `FB_SessionData\` next to the exe and reused on subsequent runs.
4. Open the post's reaction list or comments section inside the browser.
5. Choose an extraction mode:
   - **Crawl** — captures all profile links currently visible in the DOM.
   - **Auto Crawl** — keeps scrolling and collecting until no new profiles appear.  
     Click **Stop** at any time to halt after the current round.
6. Results appear in the table below the browser.
7. Click **Export CSV** to save the results.

> **Tip:** Use **Diagnose** if the crawler returns zero results — it logs raw DOM
> stats and helps identify when Facebook has changed its page structure.

---

## Build from Source

### Prerequisites

| Tool | Notes |
|---|---|
| Visual Studio 2022 | Community / Professional / Enterprise / Build Tools. "Desktop development with C++" workload required. |
| CMake ≥ 3.21 | Included with VS. |
| Ninja | Included with VS Build Tools. |
| WebView2 SDK | Place the NuGet package under `third_party/Microsoft.Web.WebView2/` (see below). |

**WebView2 SDK setup:**

```powershell
nuget install Microsoft.Web.WebView2 -OutputDirectory third_party -ExcludeVersion
```

Or download manually and place at:
```
third_party/Microsoft.Web.WebView2/build/native/include/   ← headers
third_party/Microsoft.Web.WebView2/build/native/x64/       ← WebView2LoaderStatic.lib
```

### Build

```bat
build_windows.bat
```

Output: `build\windows-msvc-x64-release\FBUrlCrawler.exe`

### Package for distribution

```bat
package.bat
```

Output: `dist\FBUrlCrawler.zip` — exe + bundled MSVC DLLs + README.

---

## Project Structure

```
├─ src/
│  ├─ main.cpp          Win32 window, layout, button handlers
│  ├─ Scraper.cpp       All injected JavaScript (extraction, auto-scroll, diagnostic)
│  ├─ WebViewHost.cpp   WebView2 init and JS message dispatch
│  ├─ AppState.cpp      Shared state and callbacks
│  ├─ CsvExporter.cpp   UTF-8 BOM CSV writer
│  └─ Utils.cpp         String/path helpers
├─ include/             Header files
├─ res/                 Win32 resource script and manifest
├─ build_windows.bat    MSVC build script
└─ package.bat          Distribution packager
```

The JavaScript extraction logic lives entirely in `Scraper.cpp`.  
Update `GetExtractionScript()` and `GetAutoScrollScript()` there when Facebook changes its DOM structure.

---

## Disclaimer

This tool is intended for **personal research and educational purposes only**.  
Use it in accordance with [Facebook's Terms of Service](https://www.facebook.com/terms.php).  
The author is not responsible for any misuse.

Login session data is stored locally in `FB_SessionData\` and is **never transmitted** anywhere by this application.
