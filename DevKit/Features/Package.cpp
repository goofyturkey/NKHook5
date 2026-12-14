#include "Package.h"
#include "../Proj/Project.h"
#include "../Packager/ExtensionStep.h"
#include "../Packager/JsonStep.h"
#include "../Packager/LocStep.h"
#include "../Packager/TextureStep.h"
#include "../Packager/VanillaStep.h"
#include "../Util/Prompt.h"

#include <Files/File.h>
#include <Files/JetFile.h>
#include <Files/ModArchive.h>
#include <Files/ZipBase.h>
#include <Logging/Logger.h>
#include <Util/Json/StrippedDocument.h>
#include <Util/Json/MergedDocument.h>

#include <iostream>
#include <algorithm>
#include <filesystem>

using namespace Common;
using namespace Common::Files;
using namespace Common::Logging;
using namespace Common::Logging::Logger;
using namespace Common::Util;
using namespace Common::Util::Json;
using namespace DevKit;
using namespace DevKit::Features;
using namespace DevKit::Packager;
using namespace DevKit::Proj;
namespace fs = std::filesystem;

Package::Package() : Feature("package", "Packages a mod into a given mod format")
{
}

std::string Package::ActivatorArgs()
{
	return "-p, --package";
}

int Package::MaxArgs()
{
	return 3;
}

void Package::Run(std::vector<std::string> args)
{
	std::string modName = args[0];
	ModFmt modFmt = ModFmt::NONE;
	fs::path modDir = modName;

	if (args.size() > 1) {
		std::transform(args[1].begin(), args[1].end(), args[1].begin(), [](unsigned char c) { return std::tolower(c); });
		if (args[1] == "nkh") {
			modFmt = ModFmt::NKH;
		}
		else if (args[1] == "assetbundles") {
			modFmt = ModFmt::ASSETBUNDLES;
		}
		else if (args[1] == "jet") {
			modFmt = ModFmt::JET;
		}
		else if (args[1] == "unpacked") {
			modFmt = ModFmt::UNPACKED;
		}
		else {
			modFmt = ModFmt::NONE;
		}
	}
	if (modFmt == ModFmt::NONE) {
		Print("When packaging a mod, you must choose a format.");
		Print("The NKHook5 DevKit supports many formats for mods. Each have their own pros and cons.");
		Print("NOTE: Some formats require the vanilla assets to be packaged with them. To avoid copyright infringement, its wise to not distribute mods with these formats.");
		Print("");
		Print("1. nkh");
		Print("\tFormat made for mods that use NKHook5 and its features");
		Print("\tPros:");
		Print("\t- Small file size (easy to distribute)");
		Print("\t- No vanilla assets required");
		Print("\t- Can take full advantage of NKHook5's features");
		Print("\t- Allows your mod to work with other mods by default");
		Print("\tCons:");
		Print("\t- Requires NKHook5 to use");
		Print("\t- May be a little slower on older machines (due to extreme compression)");
		Print("2. AssetBundles");
		Print("\tA format made by Ninja Kiwi to allow them to update certain parts of their games to save on resources");
		Print("\tPros:");
		Print("\t- Does not require NKHook5");
		Print("\t- No vanilla assets required");
		Print("\t- Can allow your mod to work with other mods");
		Print("\tCons:");
		Print("\t- May not be able to make use of NKHook5's features");
		Print("\t- Proprietary");
		Print("3. jet");
		Print("\tA format made by Ninja Kiwi for protecting assets from being tampered (how naive)");
		Print("\tPros:");
		Print("\t- Most popular format for mods before AssetBundles was used");
		Print("\tCons:");
		Print("\t- Requires vanilla assets");
		Print("\t- Requires user to replace files to use");
		Print("\t- The devkit only packages JSON assets into the file");
		Print("4. Unpacked archive");
		Print("\tNot really a format for mod use, but can be used to share mod source code");
		Print("\tPros:");
		Print("\t- Git not required for mod collaboration");
		Print("\tCons:");
		Print("\t- Only one person can edit a file in the mod at a time to avoid conflict");
		Print("\t- Very hard to install as a mod");
		Print("\t- Large file size");
		Print("\t- Includes vanilla assets");
		const int choice = Prompt::AskChoice("Which format would you like to use? (1-4): ", 1, 4);
		if (choice < 1) {
			Print(LogLevel::ERR, "No format selected");
			return;
		}
		modFmt = (ModFmt)choice;
	}

	if (modFmt == ModFmt::NONE) {
		Print(LogLevel::ERR, "Please specify a valid mod format!");
		return;
	}

	Project modProj;
	modProj.Open(modName);

	if (modFmt == ModFmt::UNPACKED) {
		Print(LogLevel::INFO, "Creating unpacked package...");
		ZipBase unpackedArch;
		if (!unpackedArch.Open(modName + "_sources.zip")) {
			Print(LogLevel::ERR, "Failed to open archive to unpack");
			return;
		}
		size_t idx = -1;
		for (const auto& dirEntry : fs::recursive_directory_iterator(modDir)) {
			idx++;
			if (dirEntry.is_directory()) {
				continue;
			}
			fs::path entryPath = dirEntry.path();
			File entryFile;
			if (!entryFile.OpenRead(entryPath)) {
				Print(LogLevel::ERR, "Failed to read file '%s'", entryPath.string().c_str());
				continue;
			}
			std::vector<uint8_t> dataBytes = entryFile.ReadBytes();
			if (dataBytes.empty()) {
				Print(LogLevel::ERR, "File read was empty for '%s', skipping...", entryPath.string().c_str());
				continue;
			}
			entryFile.Close();
			if (!unpackedArch.WriteEntry(entryPath.string(), dataBytes)) {
				Print(LogLevel::ERR, "Failed to save entry '%s'", entryPath.string().c_str());
				continue;
			}
			//Logger::Print("Packed file '%s'\n", entryPath.string().c_str());
			Logger::Progress(idx, 0, "Packaged files: ");
		}
		unpackedArch.Close();
		Print(LogLevel::INFO, "Done!");
	}

	if (modFmt == ModFmt::JET) {
		Print(LogLevel::INFO, "Creating jet package...");
		JetFile jetFile;
		if (!jetFile.Open(modName + ".jet")) {
			Print(LogLevel::ERR, "Failed to create jet file");
			return;
		}

		//Load extensions
		ExtensionStep extensionStep;
		extensionStep.Execute(modProj, jetFile);

		//Add the vanilla files
		VanillaStep vanillaStep(true, VanillaTarget::JSON);
		vanillaStep.Execute(modProj, jetFile);

		//Add the json files & merge the vanilla files if needed
		JsonStep jsonStep(JsonPkgRule::MERGE);
		jsonStep.Execute(modProj, jetFile);

		//Add locale files
		LocStep locStep;
		locStep.Execute(modProj, jetFile);

		jetFile.Close();
		Print(LogLevel::INFO, "Done!");
	}

	if (modFmt == ModFmt::ASSETBUNDLES) {
		Print(LogLevel::INFO, "Creating jet package...");
		JetFile jetFile;
		if (!jetFile.Open(modName + ".jet")) {
			Print(LogLevel::ERR, "Failed to create jet file");
			return;
		}
		
		//Load extensions
		ExtensionStep extensionStep;
		extensionStep.Execute(modProj, jetFile);

		JsonStep jsonStep(JsonPkgRule::MERGE);
		jsonStep.Execute(modProj, jetFile);

		//Add locale files
		LocStep locStep;
		locStep.Execute(modProj, jetFile);

		jetFile.Close();

		Print(LogLevel::INFO, "Creating AssetBundles package...");
		ZipBase assetBundle;
		if (!assetBundle.Open(modName + ".zip")) {
			Print(LogLevel::ERR, "Failed to create zip file");
			return;
		}

		//Write packages.json file
		nlohmann::json packagesJson = nlohmann::json::array({
			modName + ".jet"
		});
		std::string packagesStr = packagesJson.dump(4);
		std::vector<uint8_t> packagesBytes = std::vector<uint8_t>(packagesStr.begin(), packagesStr.end());
		assetBundle.WriteEntry("AssetBundles/packages.json", packagesBytes);

		//Write jet bundle to file
		File fJetFile;
		if (!fJetFile.OpenRead(modName + ".jet")) {
			Print(LogLevel::ERR, "Failed to open jet file");
			return;
		}
		assetBundle.WriteEntry("AssetBundles/" + modName + ".jet", fJetFile.ReadBytes());
		assetBundle.Close();
		fJetFile.Close();
		fs::remove(fJetFile.GetPath());

		Print(LogLevel::INFO, "Done!");
	}

	if (modFmt == ModFmt::NKH) {
		Print(LogLevel::INFO, "Creating NKH package...");
		fs::path resultPath = modName + ".nkh";
		if (fs::exists(resultPath)) {
			Print(LogLevel::INFO, "Deleting existing .nkh file...");
			fs::remove(resultPath);
		}
		ModArchive modFile;
		if (!modFile.OpenWrite(resultPath)) {
			Print(LogLevel::ERR, "Failed to open archive to unpack");
			return;
		}
		
		//Load extensions
		ExtensionStep extensionStep;
		extensionStep.Execute(modProj, modFile);

		//Add stripped JSON
		JsonStep jsonStep(JsonPkgRule::STRIP);
		jsonStep.Execute(modProj, modFile);

		//Add textures
		TextureStep textureStep;
		textureStep.Execute(modProj, modFile);

		//Add locale files
		LocStep locStep;
		locStep.Execute(modProj, modFile);

		modFile.SetInfo(modProj.GetInfo());

		modFile.Close();
		Print(LogLevel::INFO, "Done!");
	}
}