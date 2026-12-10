#pragma once
// FlagManager.hpp -- port of NKHook5/Util/FlagManager.h.
//
// The game maps every bloon/tower/weapon/status *type* to a 64-bit flag:
// vanilla types are `1 << index`, mod types are allocated by this manager.
// Mods register their names through the Flags.json custom documents, and the
// CFlagStringConvertor hooks below translate between names and flags.

#include <cstdint>
#include <map>
#include <string>

namespace nkhook {

class FlagManager {
    std::map<std::uint64_t, std::string> flags;

public:
    FlagManager() = default;

    // True for the vanilla `1 << index` ids the game registered itself.
    static bool IsVanilla(std::uint64_t id);

    // Registers at a specific id.
    void Register(std::uint64_t numeric, const std::string& text);
    // Registers at the lowest free id.
    std::uint64_t Register(const std::string& text);
    bool IsIDAvailable(std::uint64_t id);

    std::uint64_t GetFlag(const std::string& name);
    std::string GetName(std::uint64_t flag);
    const std::map<std::uint64_t, std::string>& GetAll();
};

} // namespace nkhook
