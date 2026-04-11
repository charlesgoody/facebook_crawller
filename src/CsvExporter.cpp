#include "CsvExporter.h"
#include "Utils.h"
#include <fstream>
#include <string>

bool CsvExporter::Export(const std::wstring& filePath,
                         const std::vector<ResultRow>& rows,
                         std::wstring& outError) {
    std::ofstream ofs(filePath, std::ios::out | std::ios::binary | std::ios::trunc);
    if (!ofs) {
        outError = L"Cannot open file for writing: " + filePath;
        return false;
    }

    // UTF-8 BOM for Excel compatibility
    ofs.write("\xEF\xBB\xBF", 3);

    // Header
    ofs << "Profile URL,Display Name,Reaction Type\r\n";

    for (const auto& row : rows) {
        std::string url  = Utils::CsvEscape(Utils::WideToUtf8(row.profileUrl));
        std::string name = Utils::CsvEscape(Utils::WideToUtf8(row.displayName));
        std::string rxn  = Utils::CsvEscape(Utils::WideToUtf8(row.reactionType));
        ofs << url << "," << name << "," << rxn << "\r\n";
    }

    if (!ofs) {
        outError = L"Write error while exporting CSV.";
        return false;
    }

    return true;
}
