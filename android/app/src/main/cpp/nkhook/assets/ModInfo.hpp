#pragma once
// ModInfo.hpp -- ported from Common/Mod/ModInfo.h (trimmed to what the loader
// reads; the serialize/setter half is DevKit-only).

#include <nlohmann/json.hpp>

#include <optional>
#include <string>
#include <vector>

namespace nkhook::assets {

enum class LoadOrder { BASE, FIRST, ANY, LAST };

class ModInfo {
    std::string name;
    std::string description;
    std::string version;
    std::vector<std::string> authors;
    std::string website;
    std::string discord;
    std::string github;
    std::optional<LoadOrder> loadOrder;
    std::vector<std::string> incompatibilities;
public:
    ModInfo() = default;
    explicit ModInfo(const nlohmann::json& j) { Initialize(j); }

    void Initialize(const nlohmann::json& j);

    const std::string& GetName() const { return name; }
    const std::string& GetDescription() const { return description; }
    const std::string& GetVersion() const { return version; }
    const std::vector<std::string>& GetAuthors() const { return authors; }
    const std::optional<LoadOrder>& GetLoadOrder() const { return loadOrder; }
    const std::vector<std::string>& GetIncompatibilities() const { return incompatibilities; }
};

} // namespace nkhook::assets
