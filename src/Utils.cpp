#include "Utils.h"
#include "Sanitize.h"
#include <windows.h>
#include <sstream>
#include <algorithm>

namespace Utils {

std::wstring Utf8ToWide(const std::string& utf8) {
    if (utf8.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0,
                                  utf8.data(), static_cast<int>(utf8.size()),
                                  nullptr, 0);
    if (len <= 0) return {};
    std::wstring result(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0,
                        utf8.data(), static_cast<int>(utf8.size()),
                        result.data(), len);
    return result;
}

std::string WideToUtf8(const std::wstring& wide) {
    if (wide.empty()) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0,
                                  wide.data(), static_cast<int>(wide.size()),
                                  nullptr, 0, nullptr, nullptr);
    if (len <= 0) return {};
    std::string result(len, '\0');
    WideCharToMultiByte(CP_UTF8, 0,
                        wide.data(), static_cast<int>(wide.size()),
                        result.data(), len, nullptr, nullptr);
    return result;
}

std::vector<std::wstring> Split(const std::wstring& s, wchar_t delim) {
    std::vector<std::wstring> out;
    std::wstringstream ss(s);
    std::wstring token;
    while (std::getline(ss, token, delim)) {
        out.push_back(token);
    }
    return out;
}

std::wstring Trim(const std::wstring& s) {
    const wchar_t* ws = L" \t\r\n";
    auto start = s.find_first_not_of(ws);
    if (start == std::wstring::npos) return {};
    auto end = s.find_last_not_of(ws);
    return s.substr(start, end - start + 1);
}

std::wstring GetExeDir() {
    wchar_t buf[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring path(buf);
    auto pos = path.find_last_of(L"\\/");
    if (pos != std::wstring::npos)
        return path.substr(0, pos);
    return path;
}

std::string CsvEscape(const std::string& rawField) {
    // Neutralise spreadsheet formulas first (CSV / formula injection).
    const std::string field = Sanitize::NeutralizeFormula(rawField);
    // If field contains comma, quote, or newline -> wrap in quotes and escape inner quotes
    bool needsQuotes = field.find_first_of(",\"\n\r") != std::string::npos;
    if (!needsQuotes) return field;
    std::string out;
    out.reserve(field.size() + 2);
    out += '"';
    for (char c : field) {
        if (c == '"') out += '"'; // double the quote
        out += c;
    }
    out += '"';
    return out;
}

void AppendToEdit(HWND hEdit, const std::wstring& text) {
    if (!hEdit) return;
    // Move caret to end
    int len = GetWindowTextLengthW(hEdit);
    SendMessageW(hEdit, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    SendMessageW(hEdit, EM_REPLACESEL, FALSE, (LPARAM)text.c_str());
    // Scroll to bottom
    SendMessageW(hEdit, WM_VSCROLL, SB_BOTTOM, 0);
}

RECT GetChildRect(HWND hParent, int controlId) {
    HWND hChild = GetDlgItem(hParent, controlId);
    if (!hChild) return {};
    RECT rc{};
    GetWindowRect(hChild, &rc);
    MapWindowPoints(HWND_DESKTOP, hParent, reinterpret_cast<POINT*>(&rc), 2);
    return rc;
}

} // namespace Utils
