#include "UpdateMod.h"

#include "../Settings.h"
#include "../Proj/Project.h"

#include <Files/File.h>
#include <Files/JetFile.h>
#include <Logging/Logger.h>

#include <filesystem>
#include <algorithm>

using namespace Common;
using namespace Common::Files;
using namespace Common::Mod;
using namespace Common::Logging;
using namespace Common::Logging::Logger;
using namespace DevKit;
using namespace DevKit::Features;
using namespace DevKit::Proj;
namespace fs = std::filesystem;

UpdateMod::UpdateMod() : Feature("update_mod", "Updates the assets of a specified mod") {

}

std::string UpdateMod::ActivatorArgs()
{
	return "-u, --update-mod";
}

void UpdateMod::Run(std::vector<std::string> args) {
	std::string modName = args[0];
	Print(LogLevel::INFO, "Updating vanilla assets for '%s'...", modName.c_str());
	if (!fs::exists(modName)) {
		Print(LogLevel::ERR, "No mod exists with name '%s'", modName.c_str());
		return;
	}
	Project modProj(modName);
	nlohmann::json settings = Settings::ReadSettings();
	if (!Settings::HasSetting("gameDir")) {
		Print(LogLevel::ERR, "Please setup the MDK before creating/updating a mod!");
		return;
	}
	std::string gameDir = settings["gameDir"];
	fs::path gamePath = gameDir;
	fs::path assetsPath = gamePath / "Assets";
	fs::path modVanillaPath = modProj.GetVanillaPath();
	if (!fs::exists(modVanillaPath)) {
		fs::create_directory(modVanillaPath);
	}
	Print(LogLevel::INFO, "Indexing game files...");
	size_t vanillaFileCount = 0;
	for (const auto& vanillaAsset : fs::recursive_directory_iterator(assetsPath)) {
		vanillaFileCount++;
	}
	size_t index = 0;
	for (const auto& vanillaAsset : fs::recursive_directory_iterator(assetsPath)) {
		index++;
		Logger::Progress(index, vanillaFileCount, "Copying files... ");
		fs::path modCopyPath = modVanillaPath / vanillaAsset.path().string().substr(assetsPath.string().length()+1);
		if (vanillaAsset.is_directory())
			continue;
		fs::create_directories(modCopyPath.parent_path());
		if (fs::exists(modCopyPath)) {
			fs::remove(modCopyPath);
		}
		fs::copy_file(vanillaAsset, modCopyPath);
	}
	fs::path jetPath = modVanillaPath / "BTD5.jet";
	if (fs::exists(jetPath)) {
		JetFile jetFile;
		jetFile.Open(jetPath);
		index = 0;
		size_t jetFileCount = jetFile.GetSize();
		for (const auto& entryName : jetFile.GetEntries()) {
			index++;
			Logger::Progress(index, jetFileCount, "Extracting jet... ");
            // Imported game archives are untrusted. Only extract descendants
            // of Assets, never absolute paths, drive paths or traversal paths.
            std::string normalized = entryName;
            std::replace(normalized.begin(), normalized.end(), '\\', '/');
            if (normalized.rfind("Assets/", 0) != 0)
                continue;
            fs::path relative(normalized.substr(7));
            bool unsafe = relative.empty() || relative.is_absolute() || normalized.find(':') != std::string::npos;
            for (const auto& part : relative)
                unsafe = unsafe || part == ".." || part == ".";
            auto extractLoc = fs::weakly_canonical(modVanillaPath / relative);
            auto inside = extractLoc.lexically_relative(fs::weakly_canonical(modVanillaPath));
            if (unsafe || inside.empty() || *inside.begin() == "..") {
                Print(LogLevel::ERR, "Unsafe archive entry rejected: %s", entryName.c_str());
                continue;
            }
            std::vector<uint8_t> strBytes = jetFile.ReadEntry(entryName);
            std::string jsonStr(strBytes.begin(), strBytes.end());
			//Its a directory, ignore
			if (!extractLoc.has_extension()) {
				continue;
			}
			if (!fs::exists(extractLoc.parent_path())) {
				fs::create_directories(extractLoc.parent_path());
			}
			File extractedFile;
			if (!extractedFile.OpenWrite(extractLoc)) {
				Print(LogLevel::ERR, "Failed to extract '%s'", entryName.c_str());
				continue;
			}
			extractedFile.WriteStr(jsonStr);
			extractedFile.Close();
		}
		jetFile.Close();
		fs::remove(jetPath);
	}
	Print(LogLevel::INFO, "Updated assets");
}