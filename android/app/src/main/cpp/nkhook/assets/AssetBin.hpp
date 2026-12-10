#pragma once
// AssetBin.hpp -- ported from NKHook5/Assets/AssetBin.h (unchanged logic).

#include <filesystem>
#include <string>

namespace nkhook::assets {
    namespace fs = std::filesystem;

    enum class AssetBin {
        INVALID,
        AUDIO,
        FONTS,
        JSON,
        LOC,
        SCRIPTS,
        SHADERS,
        TEXTURES,
        BIN_COUNT
    };
    static constexpr const char* BinNames[] = {
        "Invalid", "Audio", "Fonts", "JSON", "Loc",
        "Scripts", "Shaders", "Textures", "Invalid"
    };

    inline AssetBin FromString(const std::string& binName) {
        for (size_t i = 0; i < sizeof(BinNames) / sizeof(BinNames[0]); ++i) {
            if (binName == BinNames[i]) return static_cast<AssetBin>(i);
        }
        return AssetBin::INVALID;
    }

    inline AssetBin FromPath(const fs::path& assetPath) {
        auto s = assetPath.string();
        if (s.find("Assets/") == 0) {
            s = s.substr(sizeof("Assets/") - 1);
            auto slash = s.find('/');
            return FromString(s.substr(0, slash));
        }
        return AssetBin::INVALID;
    }

    inline std::string ToString(AssetBin bin) {
        if (bin <= AssetBin::BIN_COUNT && bin >= AssetBin::INVALID)
            return BinNames[static_cast<size_t>(bin)];
        return "Invalid";
    }
} // namespace nkhook::assets
