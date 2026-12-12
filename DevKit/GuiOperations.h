#pragma once

#include <filesystem>
#include <nlohmann/json.hpp>

namespace DevKit::Gui {
    // Synchronous, serialized, non-interactive operations shared by JNI and
    // host regression tests. Paths in requests are always workspace-relative.
    nlohmann::json Execute(const std::filesystem::path& workspace, const nlohmann::json& request);
}
