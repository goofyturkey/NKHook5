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
    const auto& entries = archive.GetEntries();
    NKH_LOGI("mod: opened '%s' (%zu entries)", info.GetName().c_str(),
             entries.size());
    // The entry names are what AssetServer::Find matches against, so log them
    // while diagnosing "the mod is loaded but none of its files are found".
    for (std::size_t i = 0; i < entries.size() && i < 30; ++i)
        NKH_LOGI("  mod entry[%zu] = '%s'", i, entries[i].c_str());
    // Text is the .xml/.rxml pair under Assets/Loc; call it out separately
    // because a mod that ships them under a different root or extension looks
    // exactly like "the mod loads but its text does not".
    std::size_t locEntries = 0;
    for (const auto& e : entries)
        if (e.find("Loc/") != std::string::npos ||
            e.ends_with(".xml") || e.ends_with(".rxml"))
            ++locEntries;
    NKH_LOGI("mod: %s carries %zu Loc/.xml/.rxml entries",
             info.GetName().c_str(), locEntries);
    return true;
}

} // namespace nkhook::assets
