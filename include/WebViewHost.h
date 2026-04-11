#pragma once
// objbase.h must come before WebView2.h so that `interface` is defined as `struct`
// (WIN32_LEAN_AND_MEAN strips objbase.h from windows.h, breaking MIDL typedefs)
#include <windows.h>
#include <objbase.h>
#include <wrl.h>
#include <string>
#include <functional>
#include <WebView2.h>

class AppState;

// Wraps WebView2 environment + controller lifecycle.
// Call Init() once; the rest of the methods are safe to call after
// the onReady callback fires.
class WebViewHost {
public:
    explicit WebViewHost(AppState* state);
    ~WebViewHost();

    // Initialize WebView2 asynchronously.
    // parentHwnd     : HWND of the placeholder / host control region
    // userDataFolder : absolute path for session persistence
    // onReady        : called (on UI thread) when WebView2 is ready
    void Init(HWND parentHwnd,
              const std::wstring& userDataFolder,
              std::function<void()> onReady);

    // Navigate to URL.  Must be called after onReady fires.
    void Navigate(const std::wstring& url);

    // Run JavaScript; result is ignored.
    void ExecuteScript(const std::wstring& script);

    // Run JavaScript; result delivered to callback.
    void ExecuteScript(const std::wstring& script,
                       std::function<void(const std::wstring& result)> cb);

    // Resize the WebView to match the placeholder control's current rect.
    void ResizeTo(RECT bounds);

    // True once Init succeeds.
    bool IsReady() const { return m_ready; }

private:
    AppState*                            m_state  = nullptr;
    HWND                                 m_parentHwnd = nullptr;
    ICoreWebView2Environment*            m_env        = nullptr;
    ICoreWebView2Controller*             m_controller = nullptr;
    ICoreWebView2*                       m_webview    = nullptr;
    bool                                 m_ready      = false;
    std::function<void()>                m_onReady;

    void RegisterCallbacks();
};
