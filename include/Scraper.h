#pragma once
#include <string>
#include <vector>
#include "AppState.h"

class Scraper {
public:
    // One-shot extraction: scan DOM for profile links and post SCRAPED|... message.
    static std::wstring GetExtractionScript();

    // Auto-scroll: clicks "View more comments" buttons, scrolls page, extracts
    // links across multiple rounds. Posts SCRAPED|... messages incrementally and
    // AUTO_SCROLL_DONE|<total> when finished.
    static std::wstring GetAutoScrollScript();

    // Stop a running auto-scroll by setting window.__fbAutoScrollStop = true.
    static std::wstring GetAutoScrollStopScript();

    // Diagnostic: reports DOM stats without filtering. Posts DIAG|... message.
    static std::wstring GetDiagnosticScript();

    // Parse SCRAPED| payload into ResultRows.
    static std::vector<ResultRow> ParsePayload(const std::wstring& payload);

    // Deduplicate a list of ResultRows by profileUrl.
    static std::vector<ResultRow> Deduplicate(std::vector<ResultRow> rows);

    // Message-type predicates
    static bool IsScrapePayload(const std::wstring& payload);
    static bool IsAutoScrollDone(const std::wstring& payload);
    static bool IsDiagPayload(const std::wstring& payload);
};
