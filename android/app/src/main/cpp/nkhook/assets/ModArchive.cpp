#include "ModArchive.hpp"

#include "../../log.hpp"

namespace nkhook::assets {

bool ModArchive::OpenRead(const fs::path& modPath) {
    return OpenRead(modPath, std::string());
}

bool ModArchive::OpenRead(const fs::path& modPath, const std::string& password) {
    path = modPath;
    if (!archive.OpenFile(modPath.string(), password)) {
        NKH_LOGW("mod: failed to open archive %s", modPath.string().c_str());
        return false;
    }
    open = true;

    std::vector<std::uint8_t> infoJson;
    if (archive.Read("modinfo.json", infoJson)) {
        try {
            auto j = nlohmann::json::parse(infoJson.begin(), infoJson.end(), nullptr, true, true);
            info.Initialize(j);
        } catch (const std::exception& ex) {
            NKH_LOGE("mod: bad modinfo.json in %s: %s", modPath.string().c_str(), ex.what());
            info.Initialize(nlohmann::json::object());
            info.Initialize(nlohmann::json{{"name", modPath.stem().string()}});
        }
    } else {
        NKH_LOGW("mod: %s has no modinfo.json; using filename as name",
                 modPath.string().c_str());
        info.Initialize(nlohmann::json{{"name", modPath.stem().string()}});
    }
    NKH_LOGI("mod: opened '%s' (%zu entries)", info.GetName().c_str(),
             archive.GetEntries().size());
    return true;
}

} // namespace nkhook::assets
