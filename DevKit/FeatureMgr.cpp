#include "FeatureMgr.h"

#include <map>

#include <CLI/CLI.hpp>

using namespace DevKit;
using namespace DevKit::Features;

static std::map<Feature*, CLI::Option*> allFeatures;

Feature* FeatureMgr::RegisterFeature(Feature* registrant) {
	allFeatures.emplace(registrant, nullptr);
	return registrant;
}

std::map<Feature*, CLI::Option*>& FeatureMgr::AllFeatures()
{
	return allFeatures;
}

Feature* FeatureMgr::FindByName(std::string featureName)
{
	for (const auto& [f, opt] : allFeatures) {
		if (f->GetName() == featureName) {
			return f;
		}
	}
	return nullptr;
}


#include "Features/CreateMod.h"
#include "Features/Package.h"
#include "Features/RunMerge.h"
#include "Features/Setup.h"
#include "Features/SplitSprite.h"
#include "Features/UpdateMod.h"
#ifdef _DEBUG
#include "Features/Test.h"
#endif
#include <mutex>

void FeatureMgr::RegisterDefaults() {
    static std::once_flag registered;
    std::call_once(registered, [] {
        RegisterFeature(new Setup());
        RegisterFeature(new CreateMod());
        RegisterFeature(new UpdateMod());
        RegisterFeature(new RunMerge());
        RegisterFeature(new Package());
        RegisterFeature(new SplitSprite());
#ifdef _DEBUG
        RegisterFeature(new Test());
#endif
    });
}
