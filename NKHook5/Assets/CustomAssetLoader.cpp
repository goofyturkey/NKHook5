#include "CustomAssetLoader.h"

#include "../Classes/CUnzippedFile.h"
#include "../Classes/CZipFile.h"
#include "../Games/GameProfile.h"
#include "../Signatures/Signature.h"

#include <Extensions/ExtensionManager.h>
#include <Extensions/StatusEffect/StatusFlagsExt.h>
#include <Logging/Logger.h>

#include "../Extensions/StatusEffect/StatusDefinitionsExt.h"

#include <memory>
#include <string>

using namespace Common;
using namespace Common::Extensions;
using namespace Common::Logging;
using namespace Common::Logging::Logger;
using namespace NKHook5;
using namespace NKHook5::Assets;
using namespace NKHook5::Classes;
using namespace NKHook5::Signatures;

void NKHook5::Assets::LoadCustomAssetDocuments()
{
	// Every step below calls into game code by signature; without those
	// signatures we would jump to null, so bail out early instead.
	const bool zipAvailable =
		GetAddressOf(Sigs::CZipFile_CCTOR) != nullptr &&
		GetAddressOf(Sigs::CZipFile_Open) != nullptr &&
		GetAddressOf(Sigs::CZipFile_LoadFrom) != nullptr;
	if (!zipAvailable) {
		Print(LogLevel::WARNING, "CZipFile signatures unavailable - skipping extension document preload");
		return;
	}

	const std::string archivePath = Games::Games::GetAssetArchive();
	if (archivePath.empty()) {
		Print(LogLevel::WARNING, "No asset archive found - skipping extension document preload");
		return;
	}

	Print(LogLevel::INFO, "Loading custom documents from '%s'...", archivePath.c_str());
	auto assetsArchive = std::make_unique<CZipFile>();
	assetsArchive->Open(nfw::string(archivePath.c_str()));

	nfw::string error;
	for (Extension* doc : ExtensionManager::GetCustomDocuments()) {
		const std::string assetPath = doc->GetTarget();
		CUnzippedFile* unzipped = assetsArchive->LoadFrom(nfw::string(assetPath.c_str()), error);
		if (error.length() > 0) {
			Print(LogLevel::ERR, "%s", error.c_str());
		}
		if (unzipped) {
			doc->UseData(unzipped->fileContent, unzipped->fileSize);
			delete unzipped;
		}
		else {
			Print(LogLevel::WARNING, "Custom document '%s' not found in archive", assetPath.c_str());
		}
	}

	auto* statusDefs = ExtensionManager::Get<NKHook5::Extensions::StatusEffect::StatusDefinitionsExt>();
	auto* statusFlags = ExtensionManager::Get<Common::Extensions::StatusEffect::StatusFlagsExt>();
	if (statusDefs != nullptr && statusFlags != nullptr) {
		for (const std::string& flag : statusFlags->GetFlags()) {
			const std::string effectPath = "Assets/JSON/StatusDefinitions/" + flag + ".status";
			CUnzippedFile* unzipped = assetsArchive->LoadFrom(nfw::string(effectPath.c_str()), error);
			if (error.length() > 0) {
				Print(LogLevel::ERR, "%s", error.c_str());
			}
			if (unzipped) {
				statusDefs->UseData(unzipped->fileContent, unzipped->fileSize);
				delete unzipped;
			}
		}
	}
	Print(LogLevel::INFO, "Custom documents loaded!");
}
