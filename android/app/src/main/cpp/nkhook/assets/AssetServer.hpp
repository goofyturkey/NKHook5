#pragma once
// AssetServer.hpp -- ported from NKHook5/Assets/AssetServer.h.
//
// One AssetServer owns every loaded mod source. Has() answers "does any mod
// supply this path"; Serve() returns the fully merged asset.

#include "Asset.hpp"
#include "AssetSource.hpp"

#include <filesystem>
#include <memory>
#include <vector>

namespace nkhook::assets {
    namespace fs = std::filesystem;

    class AssetServer {
        std::vector<AssetSource*> sources;
        std::vector<std::shared_ptr<Asset>> cache;

        AssetServer() = default;

        std::shared_ptr<Asset> ServeJSON(const fs::path& assetPath,
                                         const std::vector<std::uint8_t>& vanilla);
        std::shared_ptr<Asset> ServeXML(const fs::path& assetPath,
                                        const std::vector<std::uint8_t>& vanilla);
        std::shared_ptr<Asset> ServeGeneric(const fs::path& assetPath,
                                            const std::vector<std::uint8_t>& vanilla);
    public:
        static AssetServer* GetServer();

        void AddSource(AssetSource* source);
        bool Has(const fs::path& assetPath);
        // True when a mod supplies `assetPath` itself *or* a same-named .rxml
        // for it. Serve() would return the vanilla bytes unchanged when only a
        // .rxml exists, so Has() alone cannot tell "a mod wants this file".
        bool HasModFor(const fs::path& assetPath);
        std::shared_ptr<Asset> Serve(const fs::path& assetPath,
                                     const std::vector<std::uint8_t>& vanilla);
    };

} // namespace nkhook::assets
