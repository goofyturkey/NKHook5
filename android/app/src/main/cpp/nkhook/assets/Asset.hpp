#pragma once
// Asset.hpp -- ported from NKHook5/Assets/Asset.h.

#include "AssetBin.hpp"

#include <filesystem>
#include <cstdint>
#include <vector>

namespace nkhook::assets {
    namespace fs = std::filesystem;

    class Asset {
        AssetBin assetBin = AssetBin::INVALID;
        fs::path assetPath;               // relative to the bin
        std::vector<std::uint8_t> assetData;
    public:
        Asset() = default;
        Asset(fs::path assetPath);
        Asset(fs::path assetPath, std::vector<std::uint8_t> assetData);

        const AssetBin& GetBin() const;
        const fs::path& GetRelPath() const;
        fs::path GetFullPath() const;
        std::vector<std::uint8_t>& GetData();
        const std::vector<std::uint8_t>& GetData() const;
    };
} // namespace nkhook::assets
