#include "AssetServer.hpp"
#include "../extensions/Extensions.hpp"
#include "../../log.hpp"
#include "../util/Glob.hpp"
#include "../util/MergedDocument.hpp"
#include "../util/Xml/ReflectedDocument.hpp"

// rapidxml_ext.hpp includes rapidxml_print.hpp after declaring its internal
// helpers, which is what makes rapidxml::print compile on GCC/Clang (the stock
// header relies on MSVC's later lookup).
#include <rapidxml_ext.hpp>

#include <algorithm>
#include <iterator>
#include <string>
#include <vector>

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

bool AssetServer::HasModFor(const fs::path& assetPath) {
    if (Has(assetPath)) return true;
    fs::path reflected = assetPath;
    reflected.replace_extension("rxml");
    if (reflected == assetPath) return false;
    return Has(reflected);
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
    // A mod does not have to replace a whole .xml: it can ship a same-named
    // .rxml ("reflection") next to it that selects, deletes, inserts and
    // rewrites individual nodes of the vanilla document. Apply every such
    // patch, then hand the re-serialised document to the game.
    std::vector<std::shared_ptr<Asset>> overrides;
    for (auto* s : sources) {
        auto f = s->Find(assetPath);
        if (f) overrides.push_back(f);
    }
    if (overrides.size() > 1) {
        NKH_LOGW("multiple AssetSources override an XML file (%s); "
                 "prefer .rxml for modded XML when applicable",
                 assetPath.string().c_str());
    }

    // The mod's .xml wins over vanilla as the base document.
    std::string baseXmlStr;
    if (!vanilla.empty()) baseXmlStr.assign(vanilla.begin(), vanilla.end());
    if (!overrides.empty()) {
        const auto& d = overrides.front()->GetData();
        baseXmlStr.assign(d.begin(), d.end());
    }

    fs::path reflectivePath = assetPath;
    reflectivePath.replace_extension("rxml");
    std::vector<std::shared_ptr<Asset>> reflections;
    for (auto* s : sources) {
        auto f = s->Find(reflectivePath);
        if (f) reflections.push_back(f);
    }

    if (baseXmlStr.empty()) {
        // Nothing to patch (no vanilla .xml and no mod .xml). A bare .rxml is
        // not a document on its own, so serve it as a plain asset rather than
        // feeding the game an empty string.
        NKH_LOGW("AssetServer: %s has no vanilla .xml and no mod .xml; "
                 "nothing to reflect a .rxml onto",
                 assetPath.string().c_str());
        return ServeGeneric(assetPath, vanilla);
    }

    try {
        // rapidxml parses in place, so it needs a mutable, null-terminated
        // buffer of its own.
        std::vector<char> buffer(baseXmlStr.begin(), baseXmlStr.end());
        buffer.push_back('\0');
        rapidxml::xml_document<> doc;
        doc.parse<0>(buffer.data());

        for (auto& r : reflections) {
            const auto& d = r->GetData();
            std::string reflectStr(d.begin(), d.end());
            xml::ReflectedDocument rd(reflectStr);
            rd.Reflect(&doc);
        }

        std::string out;
        rapidxml::print(std::back_inserter(out), doc, 0);
        NKH_LOGD("AssetServer: served XML %s (%zu bytes, %zu reflection(s))",
                 assetPath.string().c_str(), out.size(), reflections.size());
        return std::make_shared<Asset>(
            assetPath, std::vector<std::uint8_t>(out.begin(), out.end()));
    } catch (const std::exception& ex) {
        NKH_LOGE("AssetServer: error whilst serving an XML file (%s): %s",
                 assetPath.string().c_str(), ex.what());
    }
    return nullptr;
}

} // namespace nkhook::assets
