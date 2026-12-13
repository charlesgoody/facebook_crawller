#include <windows.h>
#include <uxtheme.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <string>
#include <memory>

#include "resource.h"
#include "AppState.h"
#include "WebViewHost.h"
#include "Scraper.h"
#include "CsvExporter.h"
#include "Sanitize.h"
#include "Utils.h"

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "uxtheme.lib")

// ── Globals ───────────────────────────────────────────────────────────────────
static AppState     g_state;
static WebViewHost* g_webview = nullptr;

static HWND g_hWnd            = nullptr;
static HWND g_hUrlEdit        = nullptr;
static HWND g_hGoBtn          = nullptr;
static HWND g_hCrawlBtn       = nullptr;
static HWND g_hAutoCrawlBtn   = nullptr;
static HWND g_hDiagnoseBtn    = nullptr;
static HWND g_hExportBtn      = nullptr;
static HWND g_hClearBtn       = nullptr;
static HWND g_hBrowser        = nullptr;
static HWND g_hList           = nullptr;
static HWND g_hDebug          = nullptr;
static HWND g_hStatusBar      = nullptr;

// Font handles — created once, deleted on WM_DESTROY
static HFONT g_hUiFont    = nullptr;
static HFONT g_hDebugFont = nullptr;

// Auto-scroll running state
static bool g_autoScrollRunning = false;

// ── Layout constants ──────────────────────────────────────────────────────────
// Top toolbar
static constexpr int kPad             = 10;   // general padding
static constexpr int kTopBarH         = 66;   // toolbar area height (px)
static constexpr int kBtnH            = 38;   // button / input height
static constexpr int kBtnGoW          =  64;
static constexpr int kBtnCrawlW       = 110;
static constexpr int kBtnAutoCrawlW   = 120;
static constexpr int kBtnDiagnoseW    =  80;
static constexpr int kBtnExportW      = 100;
static constexpr int kBtnClearW       =  70;
// Right debug pane
static constexpr int kDebugW          = 260;
// Bottom result list
static constexpr int kListH           = 160;
// Status bar height (auto-sized by CreateStatusWindow)
static int           kStatusH         = 22;

// Toolbar background colour
static const COLORREF kToolbarBg = RGB(235, 240, 248); // light blue-grey

// ── Font helpers ──────────────────────────────────────────────────────────────
static HFONT CreateScaledFont(HWND hWnd, int pointSize, bool monospace) {
    HDC hdc = GetDC(hWnd);
    int dpi = GetDeviceCaps(hdc, LOGPIXELSY);
    ReleaseDC(hWnd, hdc);

    LOGFONTW lf{};
    lf.lfHeight    = -MulDiv(pointSize, dpi, 72);
    lf.lfWeight    = FW_NORMAL;
    lf.lfCharSet   = DEFAULT_CHARSET;
    lf.lfQuality   = CLEARTYPE_QUALITY;
    if (monospace) {
        lf.lfPitchAndFamily = FIXED_PITCH | FF_MODERN;
        wcscpy_s(lf.lfFaceName, L"Consolas");
    } else {
        lf.lfPitchAndFamily = DEFAULT_PITCH | FF_SWISS;
        wcscpy_s(lf.lfFaceName, L"Segoe UI");
    }
    return CreateFontIndirectW(&lf);
}

static void ApplyFont(HWND h, HFONT f) {
    if (h && f) SendMessageW(h, WM_SETFONT, (WPARAM)f, FALSE);
}

// ── ListView helpers ──────────────────────────────────────────────────────────
static void ListViewInit(HWND hList) {
    ListView_SetExtendedListViewStyle(hList,
        LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_DOUBLEBUFFER);

    struct ColDef { const wchar_t* title; int cx; };
    static const ColDef cols[] = {
        { L"Profile URL",    520 },
        { L"Display Name",   180 },
        { L"Reaction",       110 },
    };
    for (int i = 0; i < 3; ++i) {
        LVCOLUMNW col{};
        col.mask     = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
        col.cx       = cols[i].cx;
        col.pszText  = const_cast<LPWSTR>(cols[i].title);
        col.iSubItem = i;
        ListView_InsertColumn(hList, i, &col);
    }
}

static void ListViewRefresh(HWND hList, const std::vector<ResultRow>& rows) {
    ListView_DeleteAllItems(hList);
    int idx = 0;
    for (const auto& r : rows) {
        LVITEMW item{};
        item.mask    = LVIF_TEXT;
        item.iItem   = idx;
        item.pszText = const_cast<LPWSTR>(r.profileUrl.c_str());
        ListView_InsertItem(hList, &item);
        ListView_SetItemText(hList, idx, 1,
            const_cast<LPWSTR>(r.displayName.empty()   ? L"" : r.displayName.c_str()));
        ListView_SetItemText(hList, idx, 2,
            const_cast<LPWSTR>(r.reactionType.empty()  ? L"" : r.reactionType.c_str()));
        ++idx;
    }
    // Update status bar
    if (g_hStatusBar) {
        wchar_t buf[128];
        swprintf_s(buf, L"  %d profile URL(s) collected", (int)rows.size());
        SetWindowTextW(g_hStatusBar, buf);
    }
}

// ── Layout ────────────────────────────────────────────────────────────────────
static void DoLayout(HWND hWnd) {
    RECT rc{};
    GetClientRect(hWnd, &rc);
    int W = rc.right;
    int H = rc.bottom - kStatusH;   // leave room for status bar

    // Status bar: full width, pinned to bottom
    if (g_hStatusBar) {
        SetWindowPos(g_hStatusBar, nullptr, 0, H, W, kStatusH, SWP_NOZORDER);
        SendMessageW(g_hStatusBar, WM_SIZE, 0, 0);
    }

    // Debug pane: right column, below toolbar
    int debugX   = W - kDebugW - kPad;
    int contentW = debugX - kPad;   // usable width for browser + list

    // Toolbar row: vertically centered inside kTopBarH
    int btnY = (kTopBarH - kBtnH) / 2;

    // Fixed button area width (all buttons + gaps)
    int fixedBtnsW = kBtnGoW + kBtnCrawlW + kBtnAutoCrawlW + kBtnDiagnoseW
                   + kBtnExportW + kBtnClearW + 5 * kPad;
    int urlW = contentW - kPad - fixedBtnsW - kPad;
    if (urlW < 100) urlW = 100;

    int x = kPad;
    SetWindowPos(g_hUrlEdit,        nullptr, x, btnY, urlW,               kBtnH, SWP_NOZORDER); x += urlW + kPad;
    SetWindowPos(g_hGoBtn,          nullptr, x, btnY, kBtnGoW,            kBtnH, SWP_NOZORDER); x += kBtnGoW + kPad;
    SetWindowPos(g_hCrawlBtn,       nullptr, x, btnY, kBtnCrawlW,         kBtnH, SWP_NOZORDER); x += kBtnCrawlW + kPad;
    SetWindowPos(g_hAutoCrawlBtn,   nullptr, x, btnY, kBtnAutoCrawlW,     kBtnH, SWP_NOZORDER); x += kBtnAutoCrawlW + kPad;
    SetWindowPos(g_hDiagnoseBtn,    nullptr, x, btnY, kBtnDiagnoseW,      kBtnH, SWP_NOZORDER); x += kBtnDiagnoseW + kPad;
    SetWindowPos(g_hExportBtn,      nullptr, x, btnY, kBtnExportW,        kBtnH, SWP_NOZORDER); x += kBtnExportW + kPad;
    SetWindowPos(g_hClearBtn,       nullptr, x, btnY, kBtnClearW,         kBtnH, SWP_NOZORDER);

    // Content rows
    int contentY = kTopBarH + kPad;
    int listY    = H - kListH - kPad;
    int browserH = listY - contentY - kPad;
    if (browserH < 10) browserH = 10;

    SetWindowPos(g_hBrowser, nullptr, kPad, contentY, contentW, browserH, SWP_NOZORDER);
    SetWindowPos(g_hList,    nullptr, kPad, listY,    contentW, kListH,   SWP_NOZORDER);

    // Debug pane: full height of content area
    int debugH = H - kTopBarH - kPad * 2;
    SetWindowPos(g_hDebug, nullptr, debugX, contentY, kDebugW, debugH, SWP_NOZORDER);

    // Resize WebView2
    if (g_webview && g_webview->IsReady()) {
        RECT brc{};
        GetWindowRect(g_hBrowser, &brc);
        MapWindowPoints(HWND_DESKTOP, hWnd, reinterpret_cast<POINT*>(&brc), 2);
        g_webview->ResizeTo(brc);
    }
}

// ── Export dialog ─────────────────────────────────────────────────────────────
static void DoExport(HWND hWnd) {
    if (g_state.results.empty()) {
        MessageBoxW(hWnd, L"No results to export.", L"Export", MB_ICONINFORMATION);
        return;
    }
    wchar_t path[MAX_PATH] = L"reactions.csv";
    OPENFILENAMEW ofn{};
    ofn.lStructSize  = sizeof(ofn);
    ofn.hwndOwner    = hWnd;
    ofn.lpstrFilter  = L"CSV Files (*.csv)\0*.csv\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile    = path;
    ofn.nMaxFile     = MAX_PATH;
    ofn.lpstrDefExt  = L"csv";
    ofn.Flags        = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    if (!GetSaveFileNameW(&ofn)) return;

    std::wstring err;
    if (CsvExporter::Export(path, g_state.results, err)) {
        g_state.Log(std::wstring(L"CSV exported → ") + path);
        MessageBoxW(hWnd, (std::wstring(L"Saved to:\n") + path).c_str(),
                    L"Export Complete", MB_ICONINFORMATION);
    } else {
        g_state.Log(L"CSV export failed: " + err);
        MessageBoxW(hWnd, err.c_str(), L"Export Error", MB_ICONERROR);
    }
}

// ── Window procedure ──────────────────────────────────────────────────────────
static LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {

    // ── Creation ──────────────────────────────────────────────────────────────
    case WM_CREATE: {
        HINSTANCE hInst = GetModuleHandleW(nullptr);

        // URL edit
        g_hUrlEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | WS_TABSTOP,
            0,0,10,10, hWnd, (HMENU)IDC_URL_EDIT, hInst, nullptr);
        SendMessageW(g_hUrlEdit, EM_SETCUEBANNER, TRUE,
            (LPARAM)L"Paste Facebook post URL here and press Go ...");

        // Buttons
        g_hGoBtn = CreateWindowW(L"BUTTON", L"Go",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
            0,0,10,10, hWnd, (HMENU)IDC_GO_BUTTON, hInst, nullptr);

        g_hCrawlBtn = CreateWindowW(L"BUTTON", L"Crawl",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
            0,0,10,10, hWnd, (HMENU)IDC_CRAWL_BUTTON, hInst, nullptr);

        g_hAutoCrawlBtn = CreateWindowW(L"BUTTON", L"Auto Crawl",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
            0,0,10,10, hWnd, (HMENU)IDC_AUTO_CRAWL_BUTTON, hInst, nullptr);

        g_hDiagnoseBtn = CreateWindowW(L"BUTTON", L"Diagnose",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
            0,0,10,10, hWnd, (HMENU)IDC_DIAGNOSE_BUTTON, hInst, nullptr);

        g_hExportBtn = CreateWindowW(L"BUTTON", L"Export CSV",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
            0,0,10,10, hWnd, (HMENU)IDC_EXPORT_BUTTON, hInst, nullptr);

        g_hClearBtn = CreateWindowW(L"BUTTON", L"Clear",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
            0,0,10,10, hWnd, (HMENU)IDC_CLEAR_BUTTON, hInst, nullptr);

        // Browser placeholder (filled by WebView2)
        g_hBrowser = CreateWindowW(L"STATIC", L"",
            WS_CHILD | WS_VISIBLE | SS_BLACKRECT,
            0,0,10,10, hWnd, (HMENU)IDC_BROWSER_PLACEHOLDER, hInst, nullptr);

        // Result ListView
        g_hList = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
            WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_SINGLESEL | WS_TABSTOP,
            0,0,10,10, hWnd, (HMENU)IDC_RESULT_LIST, hInst, nullptr);
        ListViewInit(g_hList);

        // Debug log (read-only multiline edit)
        g_hDebug = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY | WS_VSCROLL,
            0,0,10,10, hWnd, (HMENU)IDC_DEBUG_EDIT, hInst, nullptr);

        // Status bar
        g_hStatusBar = CreateWindowW(STATUSCLASSNAMEW, L"  Ready",
            WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP,
            0,0,0,0, hWnd, nullptr, hInst, nullptr);
        {
            RECT sr{};
            GetWindowRect(g_hStatusBar, &sr);
            kStatusH = sr.bottom - sr.top;
            if (kStatusH < 18) kStatusH = 22;
        }

        // Fonts
        g_hUiFont    = CreateScaledFont(hWnd, 11, false);
        g_hDebugFont = CreateScaledFont(hWnd, 10, true);

        ApplyFont(g_hUrlEdit,   g_hUiFont);
        ApplyFont(g_hGoBtn,         g_hUiFont);
        ApplyFont(g_hCrawlBtn,      g_hUiFont);
        ApplyFont(g_hAutoCrawlBtn,  g_hUiFont);
        ApplyFont(g_hDiagnoseBtn,   g_hUiFont);
        ApplyFont(g_hExportBtn,     g_hUiFont);
        ApplyFont(g_hClearBtn,      g_hUiFont);
        ApplyFont(g_hList,      g_hUiFont);
        ApplyFont(g_hStatusBar, g_hUiFont);
        ApplyFont(g_hDebug,     g_hDebugFont);

        // AppState callbacks
        g_state.onLog = [](const std::wstring& m) {
            Utils::AppendToEdit(g_hDebug, m);
        };
        g_state.onResultsChanged = []() {
            ListViewRefresh(g_hList, g_state.results);
        };
        g_state.onAutoScrollDone = []() {
            g_autoScrollRunning = false;
            if (g_hAutoCrawlBtn) {
                SetWindowTextW(g_hAutoCrawlBtn, L"Auto Crawl");
                EnableWindow(g_hAutoCrawlBtn, TRUE);
            }
            if (g_hStatusBar) SetWindowTextW(g_hStatusBar, L"  Auto-crawl complete.");
        };

        // WebView2
        std::wstring udFolder = Utils::GetExeDir() + L"\\FB_SessionData";
        g_webview = new WebViewHost(&g_state);
        g_webview->Init(g_hBrowser, udFolder, [hWnd]() {
            g_webview->Navigate(L"about:blank");
            g_state.Log(L"Ready — paste a Facebook post URL and press Go.");
            RECT brc{};
            GetWindowRect(g_hBrowser, &brc);
            MapWindowPoints(HWND_DESKTOP, hWnd, reinterpret_cast<POINT*>(&brc), 2);
            g_webview->ResizeTo(brc);
        });

        g_state.Log(L"FB URL Crawler started.");
        g_state.Log(L"Session: " + Utils::GetExeDir() + L"\\FB_SessionData");
        return 0;
    }

    // ── Background painting ───────────────────────────────────────────────────
    case WM_ERASEBKGND: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        RECT rc{};
        GetClientRect(hWnd, &rc);

        // Toolbar band
        HBRUSH brTool = CreateSolidBrush(kToolbarBg);
        RECT rcTool   = { 0, 0, rc.right, kTopBarH };
        FillRect(hdc, &rcTool, brTool);
        DeleteObject(brTool);

        // Content area
        RECT rcBody = { 0, kTopBarH, rc.right, rc.bottom };
        FillRect(hdc, &rcBody, (HBRUSH)(COLOR_BTNFACE + 1));
        return 1;
    }

    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hWnd, &ps);
        RECT rc{};
        GetClientRect(hWnd, &rc);

        // Separator line below toolbar
        HPEN penSep = CreatePen(PS_SOLID, 1, RGB(196, 208, 224));
        HPEN old    = (HPEN)SelectObject(hdc, penSep);
        MoveToEx(hdc, 0, kTopBarH - 1, nullptr);
        LineTo(hdc, rc.right, kTopBarH - 1);
        SelectObject(hdc, old);
        DeleteObject(penSep);

        EndPaint(hWnd, &ps);
        return 0;
    }

    // ── Sizing ────────────────────────────────────────────────────────────────
    case WM_SIZE:
        DoLayout(hWnd);
        return 0;

    case WM_GETMINMAXINFO: {
        auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
        mmi->ptMinTrackSize = { 960, 640 };
        return 0;
    }

    // ── Commands ──────────────────────────────────────────────────────────────
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        switch (id) {

        case IDC_GO_BUTTON: {
            wchar_t buf[2048]{};
            GetWindowTextW(g_hUrlEdit, buf, 2048);
            std::wstring url = Utils::Trim(buf);
            if (url.empty()) { g_state.Log(L"URL is empty."); break; }
            if (url.find(L"://") == std::wstring::npos)
                url = L"https://" + url;
            g_state.currentUrl = url;
            g_state.Log(L"Navigating → " + url);
            if (g_webview) g_webview->Navigate(url);
            if (g_hStatusBar) SetWindowTextW(g_hStatusBar, L"  Navigating...");
            break;
        }

        case IDC_CRAWL_BUTTON: {
            if (!g_webview || !g_webview->IsReady()) {
                g_state.Log(L"WebView2 not ready.");
                break;
            }
            g_state.Log(L"Running one-shot extraction ...");
            if (g_hStatusBar) SetWindowTextW(g_hStatusBar, L"  Crawling...");
            g_webview->ExecuteScript(Scraper::GetExtractionScript(),
                [](const std::wstring& r) {
                    g_state.Log(L"Script returned: " + r);
                    if (g_hStatusBar) SetWindowTextW(g_hStatusBar, L"  Crawl complete.");
                });
            break;
        }

        case IDC_AUTO_CRAWL_BUTTON: {
            if (!g_webview || !g_webview->IsReady()) {
                g_state.Log(L"WebView2 not ready.");
                break;
            }
            if (g_autoScrollRunning) {
                // Stop: inject flag into JS and disable button until JS confirms
                g_state.Log(L"Stop requested — waiting for current tick to finish...");
                if (g_hStatusBar) SetWindowTextW(g_hStatusBar, L"  Stopping...");
                EnableWindow(g_hAutoCrawlBtn, FALSE);
                g_webview->ExecuteScript(Scraper::GetAutoScrollStopScript());
            } else {
                // Start
                g_autoScrollRunning = true;
                SetWindowTextW(g_hAutoCrawlBtn, L"Stop");
                g_state.Log(L"Auto-crawl started — clicking 'View more' and scrolling ...");
                if (g_hStatusBar) SetWindowTextW(g_hStatusBar, L"  Auto-crawling...");
                g_webview->ExecuteScript(Scraper::GetAutoScrollScript(),
                    [](const std::wstring& r) {
                        g_state.Log(L"Auto-crawl script launched: " + r);
                    });
            }
            break;
        }

        case IDC_DIAGNOSE_BUTTON: {
            if (!g_webview || !g_webview->IsReady()) {
                g_state.Log(L"WebView2 not ready.");
                break;
            }
            g_state.Log(L"Running diagnostic scan ...");
            g_webview->ExecuteScript(Scraper::GetDiagnosticScript(),
                [](const std::wstring& r) {
                    g_state.Log(L"Diagnostic script launched: " + r);
                });
            break;
        }

        case IDC_EXPORT_BUTTON:
            DoExport(hWnd);
            break;

        case IDC_CLEAR_BUTTON:
            g_state.ClearResults();
            g_state.Log(L"Results cleared.");
            if (g_hStatusBar) SetWindowTextW(g_hStatusBar, L"  Cleared.");
            break;
        }
        return 0;
    }

    // Enter in URL box triggers Go
    case WM_KEYDOWN:
        if (wParam == VK_RETURN && GetFocus() == g_hUrlEdit)
            SendMessageW(hWnd, WM_COMMAND, MAKEWPARAM(IDC_GO_BUTTON, BN_CLICKED), 0);
        return 0;

    // ── Notifications ─────────────────────────────────────────────────────────
    case WM_NOTIFY: {
        auto* nm = reinterpret_cast<NMHDR*>(lParam);
        if (nm->idFrom == IDC_RESULT_LIST && nm->code == NM_DBLCLK) {
            auto* nmi = reinterpret_cast<NMITEMACTIVATE*>(lParam);
            if (nmi->iItem >= 0 && nmi->iItem < (int)g_state.results.size()) {
                const std::wstring& url = g_state.results[nmi->iItem].profileUrl;
                // Never hand an arbitrary string to ShellExecute: it would run
                // local programs or open UNC paths. Only open Facebook URLs.
                if (Sanitize::IsFacebookUrl(url)) {
                    ShellExecuteW(nullptr, L"open", url.c_str(),
                        nullptr, nullptr, SW_SHOWNORMAL);
                } else {
                    g_state.Log(L"Refused to open non-Facebook URL: " + url);
                }
            }
        }
        return 0;
    }

    // ── Cleanup ───────────────────────────────────────────────────────────────
    case WM_DESTROY:
        delete g_webview;
        g_webview = nullptr;
        if (g_hUiFont)    { DeleteObject(g_hUiFont);    g_hUiFont    = nullptr; }
        if (g_hDebugFont) { DeleteObject(g_hDebugFont); g_hDebugFont = nullptr; }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

// ── Entry point ───────────────────────────────────────────────────────────────
int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(hr)) {
        MessageBoxW(nullptr, L"COM initialization failed.", L"Fatal", MB_ICONERROR);
        return 1;
    }

    INITCOMMONCONTROLSEX icex{ sizeof(icex),
        ICC_LISTVIEW_CLASSES | ICC_BAR_CLASSES | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icex);

    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInstance;
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"FBUrlCrawler_MainWnd";
    wc.hIcon         = LoadIconW(nullptr, IDI_APPLICATION);
    wc.hIconSm       = LoadIconW(nullptr, IDI_APPLICATION);
    RegisterClassExW(&wc);

    g_hWnd = CreateWindowExW(
        WS_EX_APPWINDOW,
        L"FBUrlCrawler_MainWnd",
        L"FB URL Crawler",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 1340, 860,
        nullptr, nullptr, hInstance, nullptr);

    if (!g_hWnd) {
        MessageBoxW(nullptr, L"Window creation failed.", L"Fatal", MB_ICONERROR);
        CoUninitialize();
        return 1;
    }

    ShowWindow(g_hWnd, SW_SHOWMAXIMIZED);
    UpdateWindow(g_hWnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    CoUninitialize();
    return static_cast<int>(msg.wParam);
}
