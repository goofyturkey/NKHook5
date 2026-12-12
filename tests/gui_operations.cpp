#include "../DevKit/GuiOperations.h"
#include <Files/File.h>
#include <Extensions/ExtensionManager.h>
#include <Files/ZipBase.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using nlohmann::json;

int main() {
    const auto workspace = fs::absolute("devkit-gui-test-data");
    const auto before = fs::current_path();
    fs::remove_all(workspace);
    auto run = [&](json request, bool expected = true) {
        json result = DevKit::Gui::Execute(workspace, request);
        if (result.at("ok").get<bool>() != expected)
            throw std::runtime_error(result.dump());
        if (fs::current_path() != before)
            throw std::runtime_error("Working directory was not restored");
        return result;
    };
    try {
        run({{"action", "create"}, {"project", "Example"}}, false);
        fs::create_directories(workspace / "game/Assets/JSON");
        std::ofstream(workspace / "game/Assets/JSON/test.json") << R"({"value":1,"name":"test"})";
        auto listing = run({{"action", "list"}});
        if (!listing.at("assetsReady").get<bool>())
            throw std::runtime_error("Missing assets status");
        run({{"action", "create"}, {"project", "Example"}});
        run({{"action", "create"}, {"project", "Example"}}, false);
        auto files = run({{"action", "files"}, {"project", "Example"}}).at("files");
        if (files != json::array({"JSON/test.json", "modinfo.json"}))
            throw std::runtime_error("JSON browser did not include Vanilla and metadata");
        auto info = run({{"action", "read"}, {"project", "Example"}, {"path", "modinfo.json"}});
        auto metadata = json::parse(info.at("content").get<std::string>());
        metadata["name"] = "My edited mod";
        run({{"action", "save"}, {"project", "Example"}, {"path", "modinfo.json"}, {"content", metadata.dump()}});
        run({{"action", "merge"}, {"project", "Example"}, {"path", "modinfo.json"}}, false);

        run({{"action", "create"}, {"project", "../escape"}}, false);
        auto document = run({{"action", "read"}, {"project", "Example"}, {"path", "JSON/test.json"}});
        if (json::parse(document.at("content").get<std::string>())["value"] != 1)
            throw std::runtime_error("Vanilla fallback failed");
        run({{"action", "save"}, {"project", "Example"}, {"path", "JSON/test.json"}, {"content", R"({"value":2,"name":"test"})"}});
        run({{"action", "save"}, {"project", "Example"}, {"path", "JSON/test.json"}, {"content", "not json"}}, false);
        auto merged = run({{"action", "merge"}, {"project", "Example"}, {"path", "JSON/test.json"}});
        if (merged.at("log").get<std::string>().find("FINAL MERGE") == std::string::npos)
            throw std::runtime_error("Logs were not captured");
        for (const char* path : {"../modinfo.json", "/etc/passwd", "JSON/../../escape.json", "JSON\\test.json"})
            run({{"action", "save"}, {"project", "Example"}, {"path", path}, {"content", "{}"}}, false);
        run({{"action", "package"}, {"project", "Example"}, {"format", "invalid"}}, false);
        for (const char* format : {"nkh", "jet", "assetbundles", "unpacked"}) {
            auto result = run({{"action", "package"}, {"project", "Example"}, {"format", format}});
            if (!fs::is_regular_file(workspace / result.at("output").get<std::string>()))
                throw std::runtime_error("No output archive");
        }
        const size_t extensions = Common::Extensions::ExtensionManager::GetCustomDocuments().size();
        run({{"action", "package"}, {"project", "Example"}, {"format", "nkh"}});
        if (extensions == 0 || Common::Extensions::ExtensionManager::GetCustomDocuments().size() != extensions)
            throw std::runtime_error("Repeated builds accumulated extension state");
        auto projects = run({{"action", "list"}}).at("projects");
        if (projects != json::array({"Example"}))
            throw std::runtime_error("Wrong project list");
        // A failed archive open must be safe to destroy in the GUI process.
        bool rejected = false;
        try {
            Common::Files::ZipBase missing;
            missing.Open(workspace / "missing/directory/archive.zip");
        } catch (const std::runtime_error&) {
            rejected = true;
        }
        if (!rejected)
            throw std::runtime_error("Opening an inaccessible archive unexpectedly succeeded");
        // A .jet imported from storage cannot escape Vanilla during extraction.
        {
            Common::Files::ZipBase jet;
            jet.Open(workspace / "game/Assets/BTD5.jet");
            jet.WriteEntry("Assets/../../escaped.json", {'{', '}'});
            jet.Close();
        }
        run({{"action", "update"}, {"project", "Example"}}, false);
        if (fs::exists(workspace / "escaped.json") || fs::exists(workspace / "Example/escaped.json"))
            throw std::runtime_error("Archive traversal escaped the destination");
        fs::remove_all(workspace);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        fs::remove_all(workspace);
        return 1;
    }
}
