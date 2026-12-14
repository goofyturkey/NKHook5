#include "GameProfile.h"

#include <algorithm>
#include <cctype>

using namespace NKHook5::Games;

namespace
{
	std::string ToLower(std::string value)
	{
		std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
			return static_cast<char>(std::tolower(c));
		});
		return value;
	}

	bool Contains(const std::string& haystack, const char* needle)
	{
		return haystack.find(needle) != std::string::npos;
	}
}

GameID Games::DetectFromExeName(const std::string& exeNameLower)
{
	const std::string exeName = ToLower(exeNameLower);

	// Bloons Monkey City: "MonkeyCity-Win.exe", "MonkeyCity.exe", "BMC.exe", ...
	if (Contains(exeName, "monkeycity") || Contains(exeName, "monkey_city") ||
		exeName == "bmc.exe" || Contains(exeName, "bmc-")) {
		return GameID::BMC;
	}

	// Bloons TD 5: "BTD5-Win.exe", "BTD5-Kong.exe", "BloonsTD5.exe", ...
	if (Contains(exeName, "btd5") || Contains(exeName, "bloonstd5") ||
		Contains(exeName, "bloons_td5")) {
		return GameID::BTD5;
	}

	return GameID::Unknown;
}

std::string Games::NormalizeTag(const std::string& tag)
{
	const std::string lower = ToLower(tag);

	if (lower == "btd5" || lower == "bloonstd5" || lower == "bloons td5" ||
		lower == "bloons td 5" || lower == "btd") {
		return "BTD5";
	}
	if (lower == "bmc" || lower == "monkeycity" || lower == "monkey city" ||
		lower == "bloons monkey city" || lower == "monkey-city") {
		return "BMC";
	}
	return "";
}

const char* Games::ToString(GameID id)
{
	switch (id) {
	case GameID::BTD5: return "BTD5";
	case GameID::BMC: return "BMC";
	default: return "UNKNOWN";
	}
}
