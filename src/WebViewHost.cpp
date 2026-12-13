// WebViewHost.h already pulls in objbase.h + wrl.h + WebView2.h in the correct order
#include "WebViewHost.h"
#include "AppState.h"
#include "Scraper.h"
#include "Utils.h"
#include "Sanitize.h"
#include <sstream>

using namespace Microsoft::WRL;

WebViewHost::WebViewHost(AppState* state) : m_state(state) {}

WebViewHost::~WebViewHost() {
    if (m_controller) {
        m_controller->Close();
        m_controller->Release();
        m_controller = nullptr;
    }
    if (m_webview) {
        m_webview->Release();
        m_webview = nullptr;
    }
    if (m_env) {
        m_env->Release();
        m_env = nullptr;
    }
}

void WebViewHost::Init(HWND parentHwnd,
                       const std::wstring& userDataFolder,
                       std::function<void()> onReady) {
    m_parentHwnd = parentHwnd;
    m_onReady    = std::move(onReady);

    m_state->Log(L"WebView2: creating environment, userDataFolder = " + userDataFolder);

    HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(
        nullptr,                    // browser executable folder (use installed)
        userDataFolder.c_str(),     // user data folder
        nullptr,                    // options
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [this, parentHwnd](HRESULT result,
                               ICoreWebView2Environment* env) -> HRESULT {
                if (FAILED(result) || !env) {
                    m_state->Log(L"WebView2: environment creation FAILED hr=" +
                                 std::to_wstring(result));
                    return result;
                }
                m_env = env;
                m_env->AddRef();
                m_state->Log(L"WebView2: environment ready, creating controller...");

                env->CreateCoreWebView2Controller(
                    parentHwnd,
                    Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [this, parentHwnd](HRESULT res,
                                           ICoreWebView2Controller* ctrl) -> HRESULT {
                            if (FAILED(res) || !ctrl) {
                                m_state->Log(L"WebView2: controller creation FAILED hr=" +
                                             std::to_wstring(res));
                                return res;
                            }
                            m_controller = ctrl;
                            m_controller->AddRef();
                            m_controller->get_CoreWebView2(&m_webview);

                            // Position WebView2 to fill the parent area
                            RECT bounds{};
                            GetClientRect(parentHwnd, &bounds);
                            m_controller->put_Bounds(bounds);
                            m_controller->put_IsVisible(TRUE);

                            RegisterCallbacks();

                            m_ready = true;
                            m_state->Log(L"WebView2: controller ready.");
                            if (m_onReady) m_onReady();
                            return S_OK;
                        }).Get());
                return S_OK;
            }).Get());

    if (FAILED(hr)) {
        m_state->Log(L"WebView2: CreateCoreWebView2EnvironmentWithOptions FAILED hr=" +
                     std::to_wstring(hr));
    }
}

void WebViewHost::RegisterCallbacks() {
    if (!m_webview) return;

    // Navigation started
    m_webview->add_NavigationStarting(
        Callback<ICoreWebView2NavigationStartingEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT {
                LPWSTR uri = nullptr;
                args->get_Uri(&uri);
                m_state->Log(std::wstring(L"Navigation started: ") + (uri ? uri : L"(null)"));
                if (uri) CoTaskMemFree(uri);
                return S_OK;
            }).Get(), nullptr);

    // Navigation completed
    m_webview->add_NavigationCompleted(
        Callback<ICoreWebView2NavigationCompletedEventHandler>(
            [this](ICoreWebView2* wv, ICoreWebView2NavigationCompletedEventArgs* args) -> HRESULT {
                BOOL success = FALSE;
                args->get_IsSuccess(&success);
                LPWSTR uri = nullptr;
                wv->get_Source(&uri);
                if (success) {
                    m_state->Log(std::wstring(L"Navigation completed: ") + (uri ? uri : L"(unknown)"));
                } else {
                    COREWEBVIEW2_WEB_ERROR_STATUS status{};
                    args->get_WebErrorStatus(&status);
                    m_state->Log(std::wstring(L"Navigation FAILED (status=") +
                                 std::to_wstring(status) + L"): " + (uri ? uri : L"(unknown)"));
                }
                if (uri) CoTaskMemFree(uri);
                return S_OK;
            }).Get(), nullptr);

    // Web message received — used to receive scraped data from JS
    m_webview->add_WebMessageReceived(
        Callback<ICoreWebView2WebMessageReceivedEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
                // Any page loaded in the WebView can call postMessage. Only
                // accept messages from Facebook pages, where our scripts run.
                LPWSTR source = nullptr;
                if (FAILED(args->get_Source(&source)) || !source) return S_OK;
                std::wstring sourceUri(source);
                CoTaskMemFree(source);
                if (!Sanitize::IsFacebookUrl(sourceUri)) {
                    m_state->Log(L"Ignored web message from non-Facebook page: " + sourceUri);
                    return S_OK;
                }

                LPWSTR msg = nullptr;
                args->TryGetWebMessageAsString(&msg);
                if (!msg) return S_OK;

                std::wstring payload(msg);
                CoTaskMemFree(msg);

                if (Scraper::IsScrapePayload(payload)) {
                    auto rows = Scraper::ParsePayload(payload);
                    rows = Scraper::Deduplicate(std::move(rows));
                    m_state->Log(std::to_wstring(rows.size()) + L" profile URL(s) found this pass.");
                    for (auto& r : rows) {
                        m_state->AddResult(std::move(r));
                    }
                } else if (Scraper::IsAutoScrollDone(payload)) {
                    // AUTO_SCROLL_DONE|<total>
                    auto pos = payload.find(L'|');
                    std::wstring total = (pos != std::wstring::npos) ? payload.substr(pos + 1) : L"?";
                    m_state->Log(L"Auto-scroll finished. Total unique profiles: " + total);
                    if (m_state->onAutoScrollDone) m_state->onAutoScrollDone();
                } else if (Scraper::IsDiagPayload(payload)) {
                    // Pretty-print diagnostic result in the log pane
                    m_state->Log(L"── Diagnostic ──");
                    // Split on | and log each field on its own line
                    size_t pos = 0, next;
                    bool first = true;
                    while ((next = payload.find(L'|', pos)) != std::wstring::npos) {
                        if (!first) m_state->Log(L"  " + payload.substr(pos, next - pos));
                        first = false;
                        pos = next + 1;
                    }
                    if (pos < payload.size()) m_state->Log(L"  " + payload.substr(pos));
                    m_state->Log(L"────────────────");
                }
                return S_OK;
            }).Get(), nullptr);
}

void WebViewHost::Navigate(const std::wstring& url) {
    if (!m_ready || !m_webview) {
        m_state->Log(L"WebView2: not ready, cannot navigate.");
        return;
    }
    m_webview->Navigate(url.c_str());
}

void WebViewHost::ExecuteScript(const std::wstring& script) {
    ExecuteScript(script, nullptr);
}

void WebViewHost::ExecuteScript(const std::wstring& script,
                                std::function<void(const std::wstring&)> cb) {
    if (!m_ready || !m_webview) {
        m_state->Log(L"WebView2: not ready, cannot execute script.");
        return;
    }
    m_webview->ExecuteScript(
        script.c_str(),
        Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
            [cb](HRESULT res, LPCWSTR resultJson) -> HRESULT {
                if (cb) {
                    cb(resultJson ? std::wstring(resultJson) : L"");
                }
                return S_OK;
            }).Get());
}

void WebViewHost::ResizeTo(RECT bounds) {
    if (m_controller) {
        m_controller->put_Bounds(bounds);
    }
}
