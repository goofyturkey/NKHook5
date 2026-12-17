#include "GameProfile.h"

#include "../Utils.h"

#include <Logging/Logger.h>

#include <Windows.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <optional>

using namespace Common::Logging::Logger;

namespace NKHook5::Games
{

namespace fs = std::filesystem;

namespace
{
	std::optional<GameID> currentId;
	std::string cachedArchive;
	bool archiveResolved = false;

	std::string ToLower(std::string value)
	{
		std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
			return static_cast<char>(std::tolower(c));
		});
		return value;
	}

	GameProfile MakeBTD5Profile()
	{
		GameProfile profile;
		profile.id = GameID::BTD5;
		profile.name = "Bloons TD 5";
		profile.shortName = "BTD5";
		profile.exeNames = {
			"btd5-win.exe",
			"btd5-kong.exe",
			"btd5.exe",
			"btd5-deluxe.exe",
			"bloonstd5.exe",
		};
		profile.gameClasses = {
			"CBloonsTD5Game",
		};
		profile.assetArchives = {
			"Assets/BTD5.jet",
		};
		return profile;
	}

	GameProfile MakeBMCProfile()
	{
		GameProfile profile;
		profile.id = GameID::BMC;
		profile.name = "Bloons Monkey City";
		profile.shortName = "BMC";
		profile.exeNames = {
			"monkeycity-win.exe",
			"monkeycity.exe",
			"monkey-city.exe",
			"bmc.exe",
			"bloonsmonkeycity.exe",
		};
		// BMC is built on the multiplatform BTD5 engine, so the main class is either
		// BMC-specific or literally the BTD5 one. Both candidates are probed.
		profile.gameClasses = {
			"CBloonsMonkeyCityGame",
			"CBloonsTD5Game",
		};
		profile.assetArchives = {
			"Assets/MonkeyCity.jet",
			"Assets/BMC.jet",
			"Assets/BloonsMonkeyCity.jet",
			"Assets/BTD5.jet",
		};
		return profile;
	}

	GameProfile MakeUnknownProfile()
	{
		// Unknown games behave like BTD5 (same engine family) but stay flagged
		GameProfile profile = MakeBTD5Profile();
		profile.id = GameID::Unknown;
		profile.shortName = "UNKNOWN";
		return profile;
	}

	const GameProfile& ProfileFor(GameID id)
	{
		static const GameProfile btd5 = MakeBTD5Profile();
		static const GameProfile bmc = MakeBMCProfile();
		static const GameProfile unknown = MakeUnknownProfile();
		switch (id) {
		case GameID::BMC: return bmc;
		case GameID::Unknown: return unknown;
		case GameID::BTD5:
		default: return btd5;
		}
	}

	std::string ExeFileNameLower()
	{
		char buffer[MAX_PATH]{};
		GetModuleFileNameA(nullptr, buffer, MAX_PATH);
		return ToLower(fs::path(buffer).filename().string());
	}
}

GameID Games::Detect()
{
	const std::string exeName = ExeFileNameLower();
	GameID detected = DetectFromExeName(exeName);

	// Exe name didn't give it away -> fall back to probing for the games' RTTI class names
	if (detected == GameID::Unknown) {
		if (Utils::FindStringInModule(".?AVCBloonsMonkeyCityGame@@") != 0) {
			detected = GameID::BMC;
		}
		else if (Utils::FindStringInModule(".?AVCBloonsTD5Game@@") != 0) {
			detected = GameID::BTD5;
		}
	}

	if (detected == GameID::Unknown) {
		Print(LogLevel::WARNING, "Could not identify the host game from '%s' or RTTI, assuming Bloons TD 5", exeName.c_str());
	}

	currentId = detected;
	const GameProfile& profile = ProfileFor(detected);
	Print(LogLevel::INFO, "Detected game: %s (%s)", profile.name, exeName.empty() ? "unknown exe" : exeName.c_str());
	return detected;
}

const GameProfile& Games::Get()
{
	if (!currentId.has_value()) {
		Detect();
	}
	return ProfileFor(*currentId);
}

GameID Games::GetCurrent()
{
	return Get().id;
}

std::string Games::GetAssetArchive()
{
	if (archiveResolved) {
		return cachedArchive;
	}
	archiveResolved = true;

	const GameProfile& profile = Get();
	std::error_code ec;

	// Prefer the profile's known archive names
	for (const std::string& candidate : profile.assetArchives) {
		if (fs::exists(candidate, ec)) {
			cachedArchive = candidate;
			Print(LogLevel::INFO, "Using asset archive: %s", candidate.c_str());
			return cachedArchive;
		}
	}

	// Fall back to whatever jet file the game ships
	if (fs::is_directory("Assets", ec)) {
		std::vector<std::string> jets;
		for (const auto& entry : fs::directory_iterator("Assets", ec)) {
			if (entry.is_regular_file() && entry.path().extension() == ".jet") {
				jets.push_back(entry.path().filename().string());
			}
		}
		std::sort(jets.begin(), jets.end());
		if (!jets.empty()) {
			cachedArchive = "Assets/" + jets.front();
			Print(LogLevel::INFO, "Using asset archive: %s", cachedArchive.c_str());
			return cachedArchive;
		}
	}

	if (!profile.assetArchives.empty()) {
		cachedArchive = profile.assetArchives.front();
		Print(LogLevel::WARNING, "No asset archive found, defaulting to '%s'", cachedArchive.c_str());
	}
	return cachedArchive;
}

bool Games::MatchesAny(const std::vector<std::string>& gameTags)
{
	if (gameTags.empty()) {
		return true;
	}
	std::string currentTag = Get().shortName;
	// An unidentified game behaves like BTD5, so BTD5 mods still apply
	if (currentTag == "UNKNOWN") {
		currentTag = "BTD5";
	}
	for (const std::string& tag : gameTags) {
		if (NormalizeTag(tag) == currentTag) {
			return true;
		}
	}
	return false;
}

} // namespace NKHook5::Games
