#include "PatchManager.h"
#include <iostream>

#include "../Games/GameProfile.h"

#include <Logging/Logger.h>

#include "CApp/Init_Debugger_Patch.h"
#include "CApplyStatusEffectTask/Fire.h"
#include "CBaseFileIO/FileExists.h"
#include "CBaseFileIO/OpenFile.h"
#include "CBasePositionableObject/Constructor.h"
#include "CBloon/Update.h"
#include "CBloonFactory/Constructor.h"
#include "CBloonsBaseScreen/Init.h"
#include "CBloonsTD5Game/Constructor.h"
#include "CBloonsTD5Game/LoadAssets.h"
#include "CCollectableTask/Clone.h"
#include "CCollectableTask/Update.h"
#include "CDGSplashScreen/Init.h"
#include "CEffectTask/FireAt.h"
#include "CEffectTask/ReadTask_Patch.h"
#include "CFlagStringConvertor/FlagToString.h"
#include "CFlagStringConvertor/LoadCategory.h"
#include "CFlagStringConvertor/StringToFlag.h"
//#include "CGameScreen/Init.h"
#include "CPlayerProfileV1/InternalLoad.h"
#include "CPlayerProfileV1/Save.h"
#include "CProjectile/Clone.h"
#include "CProjectile/Update.h"
#include "CSettingsScreen/InitLayout.h"
#include "CSettingsScreen/Input.h"
#include "CSettingsScreen/Process.h"
#include "CTextureManager/GetSpriteInfoPtr.h"
#include "CTowerFactory/Constructor.h"
#include "CTowerFactory/GetTowerName.h"
#include "CWeapon/Fire.h"
#include "CWeaponFactory/Constructor.h"
#include "CWeaponFactory/ParseTask.h"
#include "CZipFile/LoadFrom.h"
#include "C_GameSFXManager/Play.h"
#include "GLRenderLayer/Draw.h"
#include "OpenGL/Swapbuffers.h"
#include "Screens/GetScreenForParadigm.h"
#include "Unknown/CrtMalloc.h"
#include "Unknown/GetDeltaLock60FPS.h"
#include "Unknown/WinMain.h"

using namespace NKHook5::Patches;
using namespace Common::Logging::Logger;

void PatchManager::ApplyAll()
{
    size_t attempted = 0;
    auto apply = [&attempted](IPatch* patch) {
        attempted++;
        PatchManager::ApplyPatch(patch);
    };

    apply(new CApp::Init_Debugger_Patch());
    apply(new CApplyStatusEffectTask::Fire());
    apply(new CBaseFileIO::FileExists());
    apply(new CBaseFileIO::OpenFile());
    //apply(new CBasePositionableObject::Constructor());
    apply(new CBloon::Update());
    apply(new CBloonFactory::Constructor());
    apply(new CBloonsBaseScreen::Init());
    apply(new CBloonsTD5Game::Constructor());
    apply(new CBloonsTD5Game::LoadAssets());
    apply(new CCollectableTask::Clone());
    apply(new CCollectableTask::Update());
	apply(new CDGSplashScreen::Init());
	apply(new CEffectTask::FireAt());
    apply(new CEffectTask::ReadTask_Patch());
    apply(new CFlagStringConvertor::FlagToString());
    apply(new CFlagStringConvertor::LoadCategory());
    apply(new CFlagStringConvertor::StringToFlag());
    //apply(new CGameScreen::Init());
    apply(new CPlayerProfileV1::InternalLoad());
    //apply(new CPlayerProfileV1::Save());
    apply(new CProjectile::Clone());
    apply(new CProjectile::Update());
    apply(new CSettingsScreen::InitLayout());
    //apply(new CSettingsScreen::Input());
    //apply(new CSettingsScreen::Process());
    apply(new CTextureManager::GetSpriteInfoPtr());
    apply(new CTowerFactory::Constructor());
    //apply(new CTowerFactory::GetTowerName());
    //apply(new CWeapon::Fire());
    apply(new CWeaponFactory::Constructor());
    apply(new CWeaponFactory::ParseTask());
    apply(new CZipFile::LoadFrom());
    apply(new C_GameSFXManager::Play());
    //apply(new GLRenderLayer::Draw());
    apply(new OpenGL::Swapbuffers());
    apply(new Screens::GetScreenForParadigm());
    apply(new Unknown::CrtMalloc());
    //apply(new Unknown::GetDeltaLock60FPS());
    apply(new Unknown::WinMain());

    const size_t applied = PatchManager::patches->size();
    Print(LogLevel::INFO, "Applied %zu/%zu patches for %s", applied, attempted, Games::Games::Get().name);
    if (applied < attempted) {
        Print(LogLevel::WARNING, "%zu patch(es) could not be applied (missing signature or hook failure) - their features are disabled", attempted - applied);
    }
}

bool PatchManager::ApplyPatch(IPatch* toAdd)
{
    //PolyHook (and pattern-derived byte patches) can throw; one bad patch
    //must degrade to "disabled" instead of taking the whole game down.
    try
    {
    if(toAdd->Apply())
    {
        PatchManager::patches->push_back(toAdd);
        std::cout << "Successfully applied \'" << toAdd->GetName() << "\' patch!" << std::endl;
        return true;
    }
    else
    {
        std::cout << "Failed to apply patch: " << toAdd->GetName() << std::endl;
        return false;
    }
    }
    catch (const std::exception& ex)
    {
        std::cout << "Failed to apply patch: " << toAdd->GetName() << " (" << ex.what() << ")" << std::endl;
        return false;
    }
    catch (...)
    {
        std::cout << "Failed to apply patch: " << toAdd->GetName() << " (unknown exception)" << std::endl;
        return false;
    }
}