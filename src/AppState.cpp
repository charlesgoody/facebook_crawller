#include "AppState.h"
#include "Utils.h"
#include <chrono>
#include <ctime>
#include <sstream>

void AppState::Log(const std::wstring& msg) {
    if (!onLog) return;
    // Prepend a simple timestamp HH:MM:SS
    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t ts[32]{};
    swprintf_s(ts, L"[%02d:%02d:%02d] ", st.wHour, st.wMinute, st.wSecond);
    onLog(std::wstring(ts) + msg + L"\r\n");
}

void AppState::Log(const std::string& msg) {
    Log(Utils::Utf8ToWide(msg));
}

void AppState::AddResult(ResultRow row) {
    // Basic dedup by URL
    for (const auto& r : results) {
        if (r.profileUrl == row.profileUrl) return;
    }
    results.push_back(std::move(row));
    if (onResultsChanged) onResultsChanged();
}

void AppState::ClearResults() {
    results.clear();
    if (onResultsChanged) onResultsChanged();
}
