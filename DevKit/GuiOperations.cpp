#include "GuiOperations.h"
#include "FeatureMgr.h"
#include "Settings.h"

#include <Files/File.h>
#include <Logging/Logger.h>

#include <algorithm>
#include <fstream>
#include <mutex>
#include <set>
#include <stdexcept>

namespace fs = std::filesystem;
using nlohmann::json;
using namespace Common::Logging::Logger;

namespace {
    std::mutex operationMutex;
    constexpr size_t maxText = 1024 * 1024;

    class WorkingDirectory {
        fs::path previous = fs::current_path();
    public:
        explicit WorkingDirectory(const fs::path& next) { fs::current_path(next); }
        ~WorkingDirectory() { std::error_code ignored; fs::current_path(previous, ignored); }
    };

    bool isProjectName(const std::string& name) {
        return !name.empty() && name.size() <= 64 && name.front() != ' ' && name.back() != ' ' &&
            std::all_of(name.begin(), name.end(), [](unsigned char c) {
                return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                    (c >= '0' && c <= '9') || c == '-' || c == '_' || c == ' ';
            });
    }

    fs::path safeRelative(const fs::path& base, const std::string& input) {
        fs::path relative(input);
        if (relative.empty() || relative.is_absolute() || input.find('\\') != std::string::npos)
            throw std::runtime_error("Use a relative path with forward slashes.");
        for (const auto& part : relative)
            if (part == ".." || part == ".")
                throw std::runtime_error("Parent directory paths are not allowed.");
        auto destination = fs::weakly_canonical(base / relative);
        auto inside = destination.lexically_relative(fs::weakly_canonical(base));
        if (inside.empty() || *inside.begin() == "..")
            throw std::runtime_error("The path leaves the project directory.");
        return destination;
    }

    void requireProject(const std::string& name) {
        if (!fs::is_regular_file(fs::path(name) / "modinfo.json"))
            throw std::runtime_error("Create or select a project first.");
    }
}

json DevKit::Gui::Execute(const fs::path& workspace, const json& request) {
    std::lock_guard<std::mutex> lock(operationMutex);
    json result = {{"ok", false}, {"log", ""}};
    std::string log;
    bool hadError = false;
    SetSink([&](LogLevel level, const std::string& line) {
        hadError = hadError || level == LogLevel::ERR;
        if (log.size() < maxText)
            log.append(line.substr(0, maxText - log.size())).append("\n");
    });
    struct ResetSink { ~ResetSink() { SetSink({}); } } resetSink;
    try {
        fs::create_directories(workspace);
        WorkingDirectory directory(fs::canonical(workspace));
        FeatureMgr::RegisterDefaults();
        const std::string action = request.at("action").get<std::string>();
        const std::string project = request.value("project", std::string());
        if (action == "list") {
            result["projects"] = json::array();
            std::vector<std::string> projects;
            for (const auto& entry : fs::directory_iterator(".")) {
                std::string name = entry.path().filename().string();
                if (entry.is_directory() && isProjectName(name) &&
                    fs::is_regular_file(entry.path() / "modinfo.json"))
                    projects.push_back(name);
            }
            std::sort(projects.begin(), projects.end());
            result["projects"] = projects;
            result["assetsReady"] = fs::is_directory("game/Assets");
        } else {
            if (!isProjectName(project))
                throw std::runtime_error("Project names must be 1–64 letters, numbers, spaces, hyphens or underscores.");
            if (action != "create")
                requireProject(project);
            if (action == "files") {
                std::set<std::string> paths{"modinfo.json"};
                for (const auto& folder : {"Vanilla", "Mod"}) {
                    fs::path base = fs::path(project) / folder;
                    if (!fs::is_directory(base)) continue;
                    for (const auto& file : fs::recursive_directory_iterator(base)) {
                        if (file.is_regular_file() && file.path().extension() == ".json")
                            paths.insert(file.path().lexically_relative(base).generic_string());
                        if (paths.size() > 2000)
                            throw std::runtime_error("Too many JSON files to browse. Enter a relative path instead.");
                    }
                }
                result["files"] = paths;
            } else if (action == "read" || action == "save" || action == "merge") {
                const std::string path = request.at("path").get<std::string>();
                const bool metadata = path == "modinfo.json";
                auto file = safeRelative(metadata ? fs::path(project) : fs::path(project) / "Mod", path);
                if (metadata && action == "merge")
                    throw std::runtime_error("Project metadata is not merged with Vanilla assets.");
                if (file.extension() != ".json")
                    throw std::runtime_error("The editor and merge preview accept .json files only.");
                if (action == "read") {
                    // Open a modded file first, falling back to its vanilla copy.
                    if (!metadata && !fs::exists(file))
                        file = safeRelative(fs::path(project) / "Vanilla", path);
                    if (!fs::is_regular_file(file) || fs::file_size(file) > maxText)
                        throw std::runtime_error("Choose an existing JSON file no larger than 1 MiB.");
                    Common::Files::File input(file);
                    result["content"] = input.ReadStr();
                } else if (action == "save") {
                    std::string content = request.at("content").get<std::string>();
                    if (content.size() > maxText)
                        throw std::runtime_error("The JSON editor limit is 1 MiB.");
                    auto validated = json::parse(content, nullptr, true, true);
                    if (metadata && (!validated.is_object() || !validated.contains("name") || !validated["name"].is_string()))
                        throw std::runtime_error("Project metadata must be an object with a string name.");
                    fs::create_directories(file.parent_path());
                    auto temporary = file;
                    temporary += ".tmp";
                    std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
                    output << content;
                    output.close();
                    if (!output)
                        throw std::runtime_error("Could not save JSON. Check available storage.");
                    fs::rename(temporary, file);
                    Print("Saved %s", path.c_str());
                } else {
                    if (!fs::is_regular_file(file) || !fs::is_regular_file(safeRelative(fs::path(project) / "Vanilla", path)))
                        throw std::runtime_error("Merge preview needs both Mod and Vanilla versions of this JSON file.");
                    FeatureMgr::FindByName("run_merge")->Run({project, path});
                }
            } else if (action == "create" || action == "update") {
                if (!fs::is_directory("game/Assets"))
                    throw std::runtime_error("Import a game-assets ZIP first.");
                if (action == "create" && fs::exists(project))
                    throw std::runtime_error("A project with this name already exists.");
                Settings::ReadSettings() = {{"gameDir", fs::absolute("game").string()}, {"drm", "ANDROID"}};
                FeatureMgr::FindByName(action == "create" ? "create_mod" : "update_mod")->Run({project});
            } else if (action == "package") {
                const std::string format = request.at("format").get<std::string>();
                if (format != "nkh" && format != "jet" && format != "assetbundles" && format != "unpacked")
                    throw std::runtime_error("Choose a supported package format.");
                const std::string output = project + (format == "nkh" ? ".nkh" : format == "jet" ? ".jet" :
                    format == "unpacked" ? "_sources.zip" : ".zip");
                // A failed rebuild must never be mistaken for the previous build.
                fs::remove(output);
                FeatureMgr::FindByName("package")->Run({project, format});
                if (!fs::is_regular_file(output) || fs::file_size(output) == 0)
                    throw std::runtime_error("No package was produced. See the build log.");
                if (!hadError)
                    result["output"] = output;
            } else {
                throw std::runtime_error("Unknown operation.");
            }
        }
        result["ok"] = !hadError;
        result["message"] = hadError ? "Operation reported errors. See the log." : "Done";
    } catch (const std::exception& error) {
        result["message"] = error.what();
        log += std::string("Error: ") + error.what() + "\n";
    }
    result["log"] = log;
    return result;
}
