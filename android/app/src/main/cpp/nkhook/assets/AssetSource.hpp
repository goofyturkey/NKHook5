#pragma once
// AssetSource.hpp -- ported from NKHook5/Assets/AssetSource.h.

#include "Asset.hpp"

#include <filesystem>
#include <memory>
#include <string>

namespace nkhook::assets {
    namespace fs = std::filesystem;

    class AssetSource {
        std::string sourceName;
    public:
        explicit AssetSource(std::string sourceName) : sourceName(std::move(sourceName)) {}
        virtual ~AssetSource() = default;

        const std::string& GetName() const { return sourceName; }
        virtual bool Has(const fs::path& assetPath) = 0;
        virtual std::shared_ptr<Asset> Find(const fs::path& assetPath) = 0;
        virtual std::shared_ptr<Asset> FindRel(AssetBin bin, const fs::path& relativePath) = 0;
        virtual std::shared_ptr<Asset> FindInBin(AssetBin bin, const std::string& filename) = 0;
    };

} // namespace nkhook::assets
