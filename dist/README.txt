FB URL Crawler - Instructions
==============================

Requirements:
  - Windows 10 (20H2+) or Windows 11
  - Microsoft Edge installed (provides WebView2 Runtime)

How to use:
  1. Run FBUrlCrawler.exe
  2. On first run: log in to Facebook inside the embedded browser.
     (Session saved in FB_SessionData folder next to the EXE)
  3. Paste a Facebook post URL in the address bar, click Go.

  -- Capture Reaction users --
  4. Manually open the reactions popup on the post (click Like/Love count).
  5. Click Auto Crawl and wait for it to scroll through the list.

  -- Capture Commenters --
  4. Stay on the post page, click Auto Crawl.

  6. Click Export CSV to save results.

Notes:
  - FB_SessionData stores your login session. Do not delete it unless you want to log out.
  - Results depend on Facebook's current DOM structure.
  - If WebView2 is missing, install Microsoft Edge.