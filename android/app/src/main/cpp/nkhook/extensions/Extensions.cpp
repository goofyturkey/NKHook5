#include "Extensions.hpp"

#include "../../log.hpp"

namespace nkhook::ext {

void JsonExtension::UseData(void* content, std::size_t contentLen) {
    std::string str(static_cast<char*>(content), contentLen);
    try {
        auto json = nlohmann::json::parse(str, nullptr, true, true);
        UseJsonData(json);
    } catch (const std::exception& ex) {
        NKH_LOGE("JsonExtension '%s': %s", GetName().c_str(), ex.what());
    }
}

void FlagsExtension::UseJsonData(nlohmann::json data) {
    try {
        if (!data.is_array()) {
            NKH_LOGE("A Flags.json file is not an array type! All flag lists MUST be arrays!");
            return;
        }
        for (auto& flag : data) {
            if (!flag.is_string()) continue;
            registeredFlags.push_back(flag.get<std::string>());
            NKH_LOGI("[%s] registered custom flag '%s'", GetName().c_str(),
                     registeredFlags.back().c_str());
        }
    } catch (const std::exception& ex) {
        NKH_LOGE("error parsing FlagExtension: %s", ex.what());
    }
    UseFlagData(registeredFlags);
}

MergeIgnoreExtension::MergeIgnoreExtension()
    : JsonExtension("MergeIgnore", "Assets/JSON/MergeIgnore.json") {}

void MergeIgnoreExtension::UseJsonData(nlohmann::json content) {
    try {
        if (!content.is_array()) {
            NKH_LOGW("MergeIgnore.json MUST be an array!");
            return;
        }
        for (auto& g : content) {
            if (!g.is_string()) continue;
            ignoreGlobs.push_back(g.get<std::string>());
        }
    } catch (const std::exception& ex) {
        NKH_LOGE("error parsing MergeIgnore.json: %s", ex.what());
    }
}

StatusDefinitionsExt::StatusDefinitionsExt()
    : Extension("StatusDefinitions", "Assets/JSON/StatusDefinitions/") {}

void StatusDefinitionsExt::UseData(void* content, std::size_t contentLen) {
    // The status definitions are consumed by the game itself; nothing to do
    // beyond keeping the bytes alive for the asset server.
    (void)content; (void)contentLen;
}

ExtensionManager& ExtensionManager::get() {
    static ExtensionManager instance;
    return instance;
}

ExtensionManager::ExtensionManager() {
    // Order matters only for lookup by name; targets are unique.
    add(new MergeIgnoreExtension());
    add(new FlagsExtension("BloonFlags", "Assets/JSON/BloonDefinitions/Flags.json"));
    add(new FlagsExtension("TowerFlags", "Assets/JSON/TowerDefinitions/Flags.json"));
    add(new FlagsExtension("WeaponFlags", "Assets/JSON/WeaponDefinitions/Flags.json"));
    add(new FlagsExtension("StatusFlags", "Assets/JSON/StatusDefinitions/Flags.json"));
    add(new StatusDefinitionsExt());
}

Extension* ExtensionManager::GetByName(const std::string& name) {
    for (auto* e : extensions)
        if (e->GetName() == name) return e;
    return nullptr;
}

std::vector<Extension*> ExtensionManager::GetByTarget(const std::string& target) {
    std::vector<Extension*> out;
    for (auto* e : extensions)
        if (e->GetTarget() == target) out.push_back(e);
    return out;
}

std::vector<Extension*> ExtensionManager::GetCustomDocuments() {
    std::vector<Extension*> out;
    for (auto* e : extensions)
        if (e->IsCustomDocument()) out.push_back(e);
    return out;
}

} // namespace nkhook::ext
