#pragma once
#include <string>
#include <vector>
#include "AppState.h"

class CsvExporter {
public:
    // Write rows to path as UTF-8 BOM CSV.
    // Returns true on success; fills outError on failure.
    static bool Export(const std::wstring& filePath,
                       const std::vector<ResultRow>& rows,
                       std::wstring& outError);
};
