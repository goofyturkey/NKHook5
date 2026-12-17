#include "WinMain.h"

#include "../../Signatures/Signature.h"
#include <Windows.h>
#include <filesystem>

#include <Logging/Logger.h>

namespace NKHook5
{
    namespace Patches
    {
        namespace Unknown
        {
            using namespace Signatures;
            using namespace Common::Logging::Logger;

            uint64_t o_func;

            //Clears the injected command line in place. Guarded by SEH: if
            //this hook ever fires on something that is not the real WinMain
            //(a byte pattern matching the wrong place on this game build),
            //writing through a bogus pointer must not take the process down.
            //No objects with destructors in here (MSVC C2712).
            static bool ClearCmdLineBytes(char* argv)
            {
                __try {
                    if (argv != nullptr) {
                        argv[0] = 0;
                        argv[1] = 0;
                        return true;
                    }
                }
                __except (EXCEPTION_EXECUTE_HANDLER) {
                }
                return false;
            }

            void __stdcall hkWinMain(HINSTANCE param_1, HINSTANCE param_2, char* argv, int nShowCmd) {
                if (ClearCmdLineBytes(argv)) {
                    Print(LogLevel::DEBUG, "CMDLINE: %s", argv);
                    Print(LogLevel::DEBUG, "Cleared CMDLINE");
                }
                else {
                    Print(LogLevel::DEBUG, "CMDLINE has not been cleared");
                }
                return PLH::FnCast(o_func, &hkWinMain)(param_1, param_2, argv, nShowCmd);
            }

            auto WinMain::Apply() -> bool
            {
                const void* address = Signatures::GetAddressOf(Sigs::Unknown_WinMain);
                if (address)
                {
                    PLH::x86Detour* detour = new PLH::x86Detour((const uint64_t)address, (const uintptr_t)&hkWinMain, &o_func);
                    if (detour->hook())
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