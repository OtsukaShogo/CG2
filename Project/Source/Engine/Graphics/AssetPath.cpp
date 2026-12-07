#include "AssetPath.h"
#include <cwctype>
#include <filesystem>
#include "../Core/ConvertString.h"

namespace Engine {

std::wstring MakeAssetKey(const std::string& filePath) {
    // UTF-8 のパスをワイド文字へ変換（日本語パス対応）してから、表記ゆれ・大文字小文字をそろえる
    std::wstring key = std::filesystem::path(ConvertString(filePath)).lexically_normal().generic_wstring();
    for (wchar_t& c : key) {
        c = static_cast<wchar_t>(std::towlower(c));
    }
    return key;
}

void SplitAssetPath(const std::string& filePath, std::string& directoryPath, std::string& filename) {
    const size_t separator = filePath.find_last_of("/\\");
    if (separator == std::string::npos) {
        directoryPath = ".";
        filename = filePath;
        return;
    }
    directoryPath = filePath.substr(0, separator);
    filename = filePath.substr(separator + 1);
}

} // namespace Engine
