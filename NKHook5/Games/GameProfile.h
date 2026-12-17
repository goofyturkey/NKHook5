#pragma once

#include <string>
#include <vector>

namespace NKHook5::Games
{
	/* Which Ninja Kiwi game we are currently injected into */
	enum class GameID
	{
		Unknown,
		BTD5, // Bloons TD 5 (Steam / Kongregate / Kartridge)
		BMC,  // Bloons Monkey City (Steam / Microsoft Store)
	};

	/* Everything NKHook5 needs to know about one supported game */
	struct GameProfile
	{
		GameID id = GameID::Unknown;
		const char* name = "Unknown";      // Display name, e.g. "Bloons Monkey City"
		const char* shortName = "UNKNOWN"; // Tag used by mods' "games" field, e.g. "BMC"
		// Lowercase executable file names used to identify the game (substring match)
		std::vector<std::string> exeNames;
		// RTTI class names of the game's main class, best candidate first.
		// Used both for detection and for constructor discovery via vtable xrefs.
		std::vector<std::string> gameClasses;
		// Candidate paths of the game's asset archive, best candidate first
		std::vector<std::string> assetArchives;
	};

	class Games
	{
	public:
		// Pure detection from a lowercase exe file name (no Win32, unit-testable)
		static GameID DetectFromExeName(const std::string& exeNameLower);

		// Detects the host game (exe name first, RTTI as a fallback) and caches it.
		// Falls back to the BTD5 profile when the game cannot be identified.
		static GameID Detect();

		// Profile of the current game (auto-detects on first use)
		static const GameProfile& Get();
		static GameID GetCurrent();

		static const char* ToString(GameID id);

		// Resolves the game's asset archive by probing the disk; cached after first call
		static std::string GetAssetArchive();

		// True if `gameTags` (a mod's "games" list) includes the current game.
		// An empty list means "supports every game".
		static bool MatchesAny(const std::vector<std::string>& gameTags);

		// Normalizes a user-facing game tag ("bmc", "Bloons Monkey City", ...)
		// to the canonical short name ("BMC"), or an empty string if unknown
		static std::string NormalizeTag(const std::string& tag);
	};
}
