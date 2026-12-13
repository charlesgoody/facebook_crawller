#pragma once
// Pure standard-library helpers for handling untrusted data that comes from
// web pages (profile URLs, display names). Kept free of <windows.h> so they can
// be unit-tested on any platform.
#include <cwctype>
#include <string>

namespace Sanitize {

// Returns true only for http(s) URLs whose host is facebook.com or a
// subdomain of it (www., m., mbasic., web., ...). Anything else, including
// local paths, file:// URLs, UNC paths and other schemes, is rejected.
// Used before a URL is handed to ShellExecuteW or trusted as a scrape source.
inline bool IsFacebookUrl(const std::wstring& url) {
    if (url.empty() || url.size() > 4096) return false;
    for (wchar_t c : url) {
        if (c < 0x20 || c == 0x7F || c == L'\\' || c == L' ') return false;
    }

    std::wstring lower;
    lower.reserve(url.size());
    for (wchar_t c : url) lower += static_cast<wchar_t>(std::towlower(c));

    size_t hostStart;
    if (lower.rfind(L"https://", 0) == 0)      hostStart = 8;
    else if (lower.rfind(L"http://", 0) == 0)  hostStart = 7;
    else return false;

    size_t hostEnd = lower.find_first_of(L"/?#", hostStart);
    std::wstring authority = lower.substr(hostStart,
        hostEnd == std::wstring::npos ? std::wstring::npos : hostEnd - hostStart);

    // Reject user-info ("https://facebook.com@evil.example/") outright.
    if (authority.find(L'@') != std::wstring::npos) return false;

    std::wstring host = authority.substr(0, authority.find(L':'));
    if (host.empty()) return false;
    if (host.back() == L'.') host.pop_back();   // "facebook.com." is the same host

    static const std::wstring kRoot = L"facebook.com";
    if (host == kRoot) return true;
    const std::wstring suffix = L"." + kRoot;
    return host.size() > suffix.size() &&
           host.compare(host.size() - suffix.size(), suffix.size(), suffix) == 0;
}

// Spreadsheet apps treat cells starting with = + - @ (and tab / CR) as
// formulas, so a crafted Facebook display name such as
// =HYPERLINK("http://evil","click") would run when the CSV is opened.
// Prefix such values with a single quote so they are shown as plain text.
inline std::string NeutralizeFormula(const std::string& field) {
    if (!field.empty()) {
        char c = field[0];
        if (c == '=' || c == '+' || c == '-' || c == '@' || c == '\t' || c == '\r')
            return "'" + field;
    }
    return field;
}

} // namespace Sanitize
