#pragma once
#include <string>
#include <vector>
#include <windows.h>

namespace Utils {

// Encoding conversions
std::wstring Utf8ToWide(const std::string& utf8);
std::string  WideToUtf8(const std::wstring& wide);

// Split wide string by delimiter
std::vector<std::wstring> Split(const std::wstring& s, wchar_t delim);

// Trim leading/trailing whitespace
std::wstring Trim(const std::wstring& s);

// Get the directory of the running executable (no trailing slash)
std::wstring GetExeDir();

// Escape a single CSV field value (surround with quotes if needed)
std::string CsvEscape(const std::string& field);

// Append text to a multiline EDIT control
void AppendToEdit(HWND hEdit, const std::wstring& text);

// Get RECT of a child control in screen coordinates, converted to client coords of parent
RECT GetChildRect(HWND hParent, int controlId);

} // namespace Utils
