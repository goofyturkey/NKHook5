#include "Asset.hpp"

namespace nkhook::assets {

Asset::Asset(fs::path assetPath) {
    this->assetBin = FromPath(assetPath);
    auto s = assetPath.string();
    if (s.find("Assets/") == 0) s = s.substr(sizeof("Assets/") - 1);
    auto binLen = ToString(this->assetBin).size();
    if (s.size() > binLen) s = s.substr(binLen + 1);
    this->assetPath = s;
}

Asset::Asset(fs::path assetPath, std::vector<std::uint8_t> assetData) {
    this->assetBin = FromPath(assetPath);
    auto s = assetPath.string();
    if (s.find("Assets/") == 0) s = s.substr(sizeof("Assets/") - 1);
    auto binLen = ToString(this->assetBin).size();
    if (s.size() > binLen) s = s.substr(binLen + 1);
    this->assetPath = s;
    this->assetData = std::move(assetData);
}

const AssetBin& Asset::GetBin() const { return assetBin; }
const fs::path& Asset::GetRelPath() const { return assetPath; }

fs::path Asset::GetFullPath() const {
    fs::path result = "Assets";
    result /= ToString(assetBin);
    result /= assetPath;
    return result;
}

std::vector<std::uint8_t>& Asset::GetData() { return assetData; }
const std::vector<std::uint8_t>& Asset::GetData() const { return assetData; }

} // namespace nkhook::assets
