#include "Setup.h"
#include "../Settings.h"
#include "../Util/Prompt.h"

#include <Logging/Logger.h>

#include <algorithm>
#include <cctype>
#include <iostream>
#include <filesystem>

using namespace Common;
using namespace Common::Logging;
using namespace Common::Logging::Logger;
using namespace DevKit;
using namespace DevKit::Features;
namespace fs = std::filesystem;

Setup::Setup() : Feature("setup", "Setup the NKHook5 MDK") {

}

std::string Setup::ActivatorArgs() {
	return "-s, --setup";
}

bool Setup::FlagOnly()
{
	return true;
}

#define SETUP_SETTING_CHECK(name, setting) Print("\t" name ": %s\n", settings.contains(setting) ? settings[setting].dump().c_str() : "MISSING")
#define HAS_SETTING(setting) settings.contains(setting)

void Setup::Run(std::vector<std::string> args) {
	nlohmann::json& settings = Settings::ReadSettings();

	Print(LogLevel::INFO, "Welcome to the NKHook5 MDK setup!");
	bool noSettings = false;
	if (!settings.is_null()) {
		Print(LogLevel::INFO, "Current settings:");
		SETUP_SETTING_CHECK("Game Directory", "gameDir");
		SETUP_SETTING_CHECK("Executable Name", "exeName");
		SETUP_SETTING_CHECK("Game", "game");
		SETUP_SETTING_CHECK("DRM Variant", "drm");
	}
	else {
		Print(LogLevel::ERR, "No settings found");
		noSettings = true;
	}

	bool clearSettings = noSettings;
	if (!noSettings)
		clearSettings = Prompt::AskYN("Would you like to clear all existing setings?");

	if (!HAS_SETTING("gameDir") || !HAS_SETTING("exeName") || clearSettings) {
		bool retry = true;
		do {
			std::string exeStrPath = Prompt::AskStr("Please enter your game exe full path, Bloons TD 5 or Bloons Monkey City (Do not include quotes! >> \" <<)");
			if (exeStrPath.empty()) {
				//Cancelled from the GUI (console input never returns empty here)
				Print(LogLevel::ERR, "Setup cancelled");
				return;
			}
			fs::path exePath = fs::path(exeStrPath);
			if (fs::exists(exePath)) {
				settings["gameDir"] = exePath.parent_path().string();
				settings["exeName"] = exePath.filename().string();
				retry = false;
			}
			else {
				Print(LogLevel::ERR, "Couldn't find file '%s'", exeStrPath.c_str());
			}
		} while (retry);
	}
	if (!HAS_SETTING("drm") || !HAS_SETTING("game") || clearSettings) {
		std::string exeName = settings["exeName"];
		std::string exeLower = exeName;
		std::transform(exeLower.begin(), exeLower.end(), exeLower.begin(), [](unsigned char c) {
			return static_cast<char>(std::tolower(c));
		});

		//Which game is this exe for?
		if (exeLower.find("monkeycity") != std::string::npos || exeLower.find("bmc") != std::string::npos) {
			settings["game"] = "BMC";
		}
		else if (exeLower.find("btd5") != std::string::npos || exeLower.find("bloonstd5") != std::string::npos) {
			settings["game"] = "BTD5";
		}
		else {
			settings["game"] = "UNKNOWN";
		}

		if (exeName == "BTD5-Win.exe" || exeName == "MonkeyCity-Win.exe") {
			settings["drm"] = "STEAM";
		}
		else if (exeName == "BTD5-Kong.exe") {
			settings["drm"] = "KARTRIDGE";
		}
		else {
			settings["drm"] = "UNKNOWN";
		}
	}

	Settings::SaveSettings();
}