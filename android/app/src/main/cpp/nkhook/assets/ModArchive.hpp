#pragma once
// ModArchive.hpp -- a .nkmod / .zip mod file. Ported from Common/Files/ModArchive
// and ZipBase, but backed by the local zip reader instead of ZipLib.

#include "ModInfo.hpp"
#include "../zip/minizip.hpp"

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace nkhook::assets {
    namespace fs = std::filesystem;

    class ModArchive {
        zip::Archive archive;
        ModInfo info;
        fs::path path;
        bool open = false;
    public:
        ModArchive() = default;
        explicit ModArchive(const fs::path& path) { OpenRead(path); }

        bool OpenRead(const fs::path& path);
        bool OpenWrite(const fs::path& path) { (void)path; return false; }

        bool IsOpen() const { return open; }
        const ModInfo& GetInfo() const { return info; }
        const fs::path& GetPath() const { return path; }

        std::vector<std::string> GetEntries() const { return archive.GetEntries(); }
        bool HasEntry(const std::string& entry) const { return archive.HasEntry(entry); }
        bool ReadEntry(const std::string& entry, std::vector<std::uint8_t>& out) {
            return archive.Read(entry, out);
        }
        void Close() { archive.Close(); open = false; }
    };

} // namespace nkhook::assets
