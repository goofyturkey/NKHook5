#include "FlagManager.hpp"

#include "../../log.hpp"

#include <climits>

namespace nkhook {

void FlagManager::Register(std::uint64_t numeric, const std::string& text) {
    flags.emplace(numeric, text);
}

std::uint64_t FlagManager::Register(const std::string& text) {
    std::uint64_t selectedId = 0;
    for (std::size_t i = 0; i < INT_MAX; i++) {
        if (IsIDAvailable(i)) {
            selectedId = i;
            break;
        }
    }
    if (selectedId == 0) {
        NKH_LOGE("Failed to register flag '%s', couldn't find an available ID!",
                 text.c_str());
        return 0;
    }
    Register(selectedId, text);
    return selectedId;
}

bool FlagManager::IsIDAvailable(std::uint64_t id) {
    if (id == 0) return false;
    for (const auto& flagData : flags)
        if (flagData.first == id) return false;
    return true;
}

bool FlagManager::IsVanilla(std::uint64_t id) {
    for (int i = 0; i < 100; i++) {
        std::uint64_t numericId = static_cast<std::uint64_t>(1) << i;
        if (numericId == id) return true;
    }
    return false;
}

std::uint64_t FlagManager::GetFlag(const std::string& name) {
    for (const auto& flagData : flags)
        if (flagData.second == name) return flagData.first;
    return 0;
}

std::string FlagManager::GetName(std::uint64_t flag) {
    for (const auto& flagData : flags)
        if (flagData.first == flag) return flagData.second;
    return "INVALID";
}

const std::map<std::uint64_t, std::string>& FlagManager::GetAll() {
    return flags;
}

} // namespace nkhook
