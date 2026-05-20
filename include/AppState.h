#pragma once
#include <string>
#include <vector>
#include <functional>

struct ResultRow {
    std::wstring profileUrl;
    std::wstring displayName;   // optional, may be empty
    std::wstring reactionType;  // optional, may be empty
};

// Shared application state passed around by pointer.
// All UI interactions go through callbacks so AppState stays UI-agnostic.
class AppState {
public:
    // Current URL in the input box
    std::wstring currentUrl;

    // Extracted results
    std::vector<ResultRow> results;

    // Source post URL at extraction time
    std::wstring sourcePostUrl;

    // Callback invoked when a new log line is available
    // Set by main.cpp to append text to the debug EDIT control.
    std::function<void(const std::wstring&)> onLog;

    // Callback invoked when results change (add/clear).
    // Set by main.cpp to refresh the ListView.
    std::function<void()> onResultsChanged;

    // Callback invoked when auto-scroll finishes or is stopped.
    // Set by main.cpp to reset the Auto Scrape button.
    std::function<void()> onAutoScrollDone;

    void Log(const std::wstring& msg);
    void Log(const std::string& msg);

    void AddResult(ResultRow row);
    void ClearResults();
};
