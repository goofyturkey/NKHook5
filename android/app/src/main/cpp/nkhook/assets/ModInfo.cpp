#include "ModInfo.hpp"

#include "../../log.hpp"

namespace nkhook::assets {

void ModInfo::Initialize(const nlohmann::json& j) {
    auto str = [&](const char* k, std::string& out) {
        if (j.contains(k) && j[k].is_string()) out = j[k].get<std::string>();
    };
    str("name", name);
    str("description", description);
    str("version", version);
    str("website", website);
    str("discord", discord);
    str("github", github);

    if (j.contains("authors") && j["authors"].is_array()) {
        for (auto& a : j["authors"])
            if (a.is_string()) authors.push_back(a.get<std::string>());
    }
    if (j.contains("incompatibilities") && j["incompatibilities"].is_array()) {
        for (auto& a : j["incompatibilities"])
            if (a.is_string()) incompatibilities.push_back(a.get<std::string>());
    }
    if (j.contains("load_order") && j["load_order"].is_string()) {
        auto s = j["load_order"].get<std::string>();
        if (s == "BASE") loadOrder = LoadOrder::BASE;
        else if (s == "FIRST") loadOrder = LoadOrder::FIRST;
        else if (s == "ANY") loadOrder = LoadOrder::ANY;
        else if (s == "LAST") loadOrder = LoadOrder::LAST;
        else NKH_LOGW("mod '%s': unknown load_order '%s'", name.c_str(), s.c_str());
    } else {
        loadOrder = LoadOrder::ANY;
    }
}

} // namespace nkhook::assets
