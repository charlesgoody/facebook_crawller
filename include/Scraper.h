#pragma once
#include <string>
#include <vector>
#include "AppState.h"

class Scraper {
public:
    // Returns the JS snippet to inject.
    // The script calls window.chrome.webview.postMessage with a pipe-delimited
    // list of profile URLs, prefixed with "SCRAPED|".
    static std::wstring GetExtractionScript();

    // Parse the raw postMessage payload into ResultRows.
    // Expected format: "SCRAPED|url1|url2|..."
    static std::vector<ResultRow> ParsePayload(const std::wstring& payload);

    // Normalize and deduplicate a list of ResultRows.
    static std::vector<ResultRow> Deduplicate(std::vector<ResultRow> rows);

    // Returns true if the payload string is a scraper result message.
    static bool IsScrapePayload(const std::wstring& payload);
};
