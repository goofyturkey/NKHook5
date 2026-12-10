#include "AssetServer.hpp"
#include "../extensions/Extensions.hpp"
#include "../../log.hpp"
#include "../util/Glob.hpp"
#include "../util/MergedDocument.hpp"

#include <algorithm>

namespace nkhook::assets {
    namespace fs = std::filesystem;

static AssetServer* g_server = nullptr;

AssetServer* AssetServer::GetServer() {
    if (!g_server) g_server = new AssetServer();
    return g_server;
}

void AssetServer::AddSource(AssetSource* source) {
    sources.push_back(source);
}

bool AssetServer::Has(const fs::path& assetPath) {
    for (auto* s : sources)
        if (s->Has(assetPath)) return true;
    return false;
}

std::shared_ptr<Asset> AssetServer::Serve(const fs::path& assetPath,
                                          const std::vector<std::uint8_t>& vanilla) {
    for (auto& cached : cache) {
        if (cached && cached->GetFullPath() == assetPath) return cached;
    }

    std::shared_ptr<Asset> result;
    auto filename = assetPath.filename().string();

    if (filename.ends_with(".xml")) {
        result = ServeXML(assetPath, vanilla);
    } else {
        AssetBin bin = FromPath(assetPath);
        if (bin == AssetBin::JSON || filename.ends_with(".json"))
            result = ServeJSON(assetPath, vanilla);
        else if (bin == AssetBin::TEXTURES)
            result = ServeGeneric(assetPath, vanilla);
        else
            result = ServeGeneric(assetPath, vanilla);
    }

    if (result) cache.push_back(result);
    return result;
}

std::shared_ptr<Asset> AssetServer::ServeGeneric(const fs::path& assetPath,
                                                 const std::vector<std::uint8_t>& vanilla) {
    std::vector<std::shared_ptr<Asset>> finds;
    for (auto* s : sources) {
        auto f = s->Find(assetPath);
        if (f) finds.push_back(f);
    }
    if (!finds.empty()) return finds[0];
    if (!vanilla.empty()) return std::make_shared<Asset>(assetPath, vanilla);
    return nullptr;
}

std::shared_ptr<Asset> AssetServer::ServeJSON(const fs::path& assetPath,
                                              const std::vector<std::uint8_t>& vanilla) {
    auto* mergeIgnores = dynamic_cast<ext::MergeIgnoreExtension*>(
        ext::ExtensionManager::get().GetByName("MergeIgnore"));
    bool ignoreMerge = false;
    if (mergeIgnores) {
        for (auto& g : mergeIgnores->GetIgnores()) {
            auto glob = util::Glob(g);
            if (glob.Match(assetPath.string())) { ignoreMerge = true; break; }
        }
    }

    std::vector<std::shared_ptr<Asset>> finds;
    for (auto* s : sources) {
        auto f = s->Find(assetPath);
        if (f) finds.push_back(f);
    }

    try {
        util::MergedDocument merged;
        if (!vanilla.empty() && !ignoreMerge) {
            std::string v(vanilla.begin(), vanilla.end());
            merged.Add(nlohmann::ordered_json::parse(v, nullptr, true, true));
        }
        auto extensions = ext::ExtensionManager::get().GetByTarget(assetPath.string());
        for (auto& f : finds) {
            std::string s(f->GetData().begin(), f->GetData().end());
            auto j = nlohmann::ordered_json::parse(s, nullptr, true, true);
            if (extensions.empty()) merged.Add(j);
            else merged.Add(j, util::MergeMode::INSERTIVE);
        }
        auto out = merged.GetMerged().dump(2);
        std::vector<std::uint8_t> bytes(out.begin(), out.end());
        return std::make_shared<Asset>(assetPath, std::move(bytes));
    } catch (const std::exception& ex) {
        NKH_LOGE("AssetServer: merge failed for %s: %s", assetPath.string().c_str(), ex.what());
        // Fall back to the first mod find, then vanilla.
        if (!finds.empty()) return finds[0];
        if (!vanilla.empty()) return std::make_shared<Asset>(assetPath, vanilla);
        return nullptr;
    }
}

std::shared_ptr<Asset> AssetServer::ServeXML(const fs::path& assetPath,
                                             const std::vector<std::uint8_t>& vanilla) {
    // XML reflection (ReflectedDocument) is not ported yet; behave like a
    // generic asset so mods that replace whole XML files still work.
    (void)assetPath;
    return ServeGeneric(assetPath, vanilla);
}

} // namespace nkhook::assets
