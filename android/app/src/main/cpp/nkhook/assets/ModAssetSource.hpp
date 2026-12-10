#pragma once
// ModAssetSource.hpp -- ported from NKHook5/Assets/ModAssetSource.h.

#include "AssetSource.hpp"
#include "ModArchive.hpp"

#include <filesystem>
#include <memory>

namespace nkhook::assets {
    namespace fs = std::filesystem;

    class ModAssetSource : public AssetSource {
        std::shared_ptr<ModArchive> modArch;
    public:
        explicit ModAssetSource(const fs::path& modPath);
        ModAssetSource(std::shared_ptr<ModArchive> arch, std::string name);

        const std::shared_ptr<ModArchive>& GetModArch() const { return modArch; }
        bool Has(const fs::path& assetPath) override;
        std::shared_ptr<Asset> Find(const fs::path& assetPath) override;
        std::shared_ptr<Asset> FindRel(AssetBin bin, const fs::path& relativePath) override;
        std::shared_ptr<Asset> FindInBin(AssetBin bin, const std::string& filename) override;
    };

} // namespace nkhook::assets
