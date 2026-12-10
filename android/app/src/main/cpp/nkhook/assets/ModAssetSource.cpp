#include "ModAssetSource.hpp"

#include "../../log.hpp"

namespace nkhook::assets {
    namespace fs = std::filesystem;

ModAssetSource::ModAssetSource(const fs::path& modPath)
    : AssetSource(modPath.stem().string()) {
    modArch = std::make_shared<ModArchive>();
    if (!modArch->OpenRead(modPath)) {
        throw std::runtime_error("Failed to read mod file: " + modPath.string());
    }
}

ModAssetSource::ModAssetSource(std::shared_ptr<ModArchive> arch, std::string name)
    : AssetSource(std::move(name)), modArch(std::move(arch)) {}

bool ModAssetSource::Has(const fs::path& assetPath) {
    return modArch->HasEntry(assetPath.string());
}

std::shared_ptr<Asset> ModAssetSource::Find(const fs::path& assetPath) {
    std::vector<std::uint8_t> data;
    if (!modArch->ReadEntry(assetPath.string(), data) || data.empty())
        return nullptr;
    return std::make_shared<Asset>(assetPath, std::move(data));
}

std::shared_ptr<Asset> ModAssetSource::FindRel(AssetBin bin, const fs::path& relativePath) {
    fs::path lookup = "Assets";
    lookup /= ToString(bin);
    lookup /= relativePath;
    return Find(lookup);
}

std::shared_ptr<Asset> ModAssetSource::FindInBin(AssetBin bin, const std::string& filename) {
    std::string binDir = ToString(bin);
    for (const auto& entry : modArch->GetEntries()) {
        if (entry.rfind("Assets/", 0) != 0) continue;
        fs::path entryPath = entry.substr(sizeof("Assets/") - 1);
        if (entryPath.string().rfind(binDir, 0) != 0) continue;
        if (entryPath.filename() == filename || entryPath.stem() == filename)
            return Find(entry);
    }
    return nullptr;
}

} // namespace nkhook::assets
