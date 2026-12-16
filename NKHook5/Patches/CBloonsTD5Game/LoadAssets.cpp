#include "LoadAssets.h"

#include "../../Assets/CustomAssetLoader.h"
#include "../../Classes/CBloonsTD5Game.h"
#include "../../Games/GameProfile.h"
#include "../../Signatures/Signature.h"

#include <Logging/Logger.h>

#include <filesystem>

namespace NKHook5
{
    namespace Patches
    {
        namespace CBloonsTD5Game
        {
            using namespace Common;
            using namespace Common::Logging;
            using namespace Common::Logging::Logger;
            using namespace Signatures;

            static uint64_t o_func;
            static void __fastcall cb_hook(Classes::CBloonsTD5Game* gameInstance) {
                //Custom-asset loading must never throw into the game's own
                //LoadAssets call - log and continue with the vanilla path.
                try {
                Print(LogLevel::INFO, "Loading custom assets...");
                Print(LogLevel::INFO, "CWD: %s", std::filesystem::current_path().string().c_str());
                Assets::LoadCustomAssetDocuments();
                Print(LogLevel::INFO, "%s began loading assets...", Games::Games::Get().name);
                }
                catch (const std::exception& ex) {
                    Print(LogLevel::ERR, "Custom asset loading failed, continuing vanilla: %s", ex.what());
                }
                catch (...) {
                    Print(LogLevel::ERR, "Custom asset loading failed with an unknown error, continuing vanilla");
                }
                ((void(__thiscall*)(void*))o_func)(gameInstance);
                Print(LogLevel::INFO, "%s assets loaded!", Games::Games::Get().name);
            }

            auto LoadAssets::Apply() -> bool
            {
                const void* address = GetAddressOf(Sigs::CBloonsTD5Game_LoadAssets);
                if(address)
                {
                    auto* detour = new PLH::x86Detour((const uint64_t)address, (const uintptr_t)&cb_hook, &o_func);
                    if(detour->hook())
                    {
                        return true;
                    }
                    else
                    {
                        return false;
                    }
                }
                else
                {
                    return false;
                }
            }
        }
    }
}
