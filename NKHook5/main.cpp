#include <Windows.h>
#include <string>
#include <iostream>
#include <cstdio>
#include <fstream>
#include <streambuf>

#include <Extensions/ExtensionManager.h>
#include <Logging/Logger.h>

#include "Extensions/StatusEffect/StatusDefinitionsExt.h"
#include "Games/GameProfile.h"
#include "Patches/PatchManager.h"
#include "Signatures/Signature.h"

std::string* testModDir = nullptr;

namespace
{
    //Duplicates a stream into NKHook5.log so the console keeps its normal
    //output while every line also survives the process (a crash closes the
    //allocated console before anyone can read it).
    class TeeBuf : public std::streambuf
    {
        std::streambuf* primary;
        std::streambuf* mirror;
    public:
        TeeBuf(std::streambuf* primary, std::streambuf* mirror) : primary(primary), mirror(mirror) {}
    protected:
        int_type overflow(int_type ch) override
        {
            if (ch != traits_type::eof()) {
                primary->sputc(traits_type::to_char_type(ch));
                mirror->sputc(traits_type::to_char_type(ch));
            }
            return traits_type::not_eof(ch);
        }
        std::streamsize xsputn(const char* data, std::streamsize count) override
        {
            primary->sputn(data, count);
            mirror->sputn(data, count);
            return count;
        }
        int sync() override
        {
            const int a = primary->pubsync();
            const int b = mirror->pubsync();
            return a != 0 ? a : b;
        }
    };

    void InstallLogTee()
    {
        static bool installed = false;
        if (installed) {
            return;
        }
        installed = true;
        //Kept alive for the process lifetime on purpose
        static auto* logStream = new std::ofstream("NKHook5.log", std::ios::out | std::ios::trunc);
        if (!logStream->is_open()) {
            return;
        }
        std::streambuf* logBuf = logStream->rdbuf();
        static auto* coutTee = new TeeBuf(std::cout.rdbuf(), logBuf);
        static auto* cerrTee = new TeeBuf(std::cerr.rdbuf(), logBuf);
        std::cout.rdbuf(coutTee);
        std::cerr.rdbuf(cerrTee);
    }
}

using namespace Common;
using namespace Common::Logging;
using namespace Common::Logging::Logger;

int initialize() {
    //Everything after this point is mirrored into NKHook5.log so a crash can
    //still be diagnosed after the console disappears with the process.
    InstallLogTee();

#ifdef _DEBUG
    Print(LogLevel::INFO, "Press enter to launch NKH...");
    std::cin.get();
#endif
    Print(LogLevel::INFO, "Loading NKHook5...");

    //Any exception thrown during init used to escape DllMain and take the
    //whole game down without a trace; catch it, tell the user, and let the
    //game continue without NKHook5 instead of closing silently.
    const char* phase = "startup";
    try {
        phase = "command line parsing";
        wchar_t* cmdLine = GetCommandLineW();
        int argc;
        wchar_t** argv = CommandLineToArgvW(cmdLine, &argc);

        bool wantsModLaunch = false;
        wchar_t* wcModDir = nullptr;
        if (argv) {
            for (int i = 0; i < argc; i++) {
                if (wantsModLaunch) {
                    wcModDir = argv[i];
                    continue;
                }
                if (lstrcmpW(argv[i], L"--LaunchMod")) {
                    wantsModLaunch = true;
                    continue;
                }
                wprintf(L"Unknown arg at %d: %s\n", i, argv[i]);
            }
        }
        if (wcModDir) {
            std::wstring modWStr(wcModDir);
            testModDir = new std::string(modWStr.begin(), modWStr.end());
            Print(LogLevel::INFO, "Launching mod: %s", testModDir->c_str());
        }

        phase = "game detection";
        Print(LogLevel::INFO, "Detecting game...");
        NKHook5::Games::Games::Detect();
        const NKHook5::Games::GameProfile& gameProfile = NKHook5::Games::Games::Get();

        phase = "signature search";
        Print(LogLevel::INFO, "Searching signatures for %s...", gameProfile.name);
        NKHook5::Signatures::FindAll();
        Print(LogLevel::INFO, "Search complete! (Please report any search issues!!!)");

        phase = "extension loading";
        Print(LogLevel::INFO, "Loading Extensions...");
        Common::Extensions::ExtensionManager::AddAll();
        Common::Extensions::ExtensionManager::AddExtension<NKHook5::Extensions::StatusEffect::StatusDefinitionsExt>();
        Print(LogLevel::INFO, "All extensions loaded!");

        phase = "patch application";
        Print(LogLevel::INFO, "Loading all patches...");
        NKHook5::Patches::PatchManager::ApplyAll();
        Print(LogLevel::INFO, "All patches loaded!");
    }
    catch (const std::exception& ex) {
        Print(LogLevel::ERR, "NKHook5 failed during %s: %s", phase, ex.what());
        char message[600];
        snprintf(message, sizeof(message),
            "NKHook5 failed during %s:\n\n%s\n\n"
            "The game will continue without NKHook5.\nSee NKHook5.log for details.",
            phase, ex.what());
        MessageBoxA(nullptr, message, "NKHook5", MB_OK | MB_ICONERROR);
        return -1;
    }
    catch (...) {
        Print(LogLevel::ERR, "NKHook5 failed during %s: unknown exception", phase);
        char message[400];
        snprintf(message, sizeof(message),
            "NKHook5 failed during %s (unknown exception).\n\n"
            "The game will continue without NKHook5.\nSee NKHook5.log for details.",
            phase);
        MessageBoxA(nullptr, message, "NKHook5", MB_OK | MB_ICONERROR);
        return -1;
    }

    Print(LogLevel::INFO, "Loaded NKHook5!");
#ifdef _DEBUG
    Print(LogLevel::INFO, "Press enter to boot game...");
    std::cin.get();
#endif

    return 0;
}

//SEH wrapper: an access violation inside initialize() (for example a
//signature that resolved to the wrong place and was then dereferenced)
//would otherwise escape DllMain and kill the game instantly. C++ exceptions
//are handled inside initialize(); this catches the hardware-level faults.
//Must stay free of objects with destructors (MSVC C2712).
static void RunInitializeSEH()
{
    __try {
        initialize();
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        const unsigned long code = GetExceptionCode();
        //Best effort: write straight to the log file as well, in case the
        //stream tee never got installed (crash during early init).
        FILE* logFile = nullptr;
        if (fopen_s(&logFile, "NKHook5.log", "a") == 0 && logFile) {
            fprintf(logFile, "\nNKHook5: initialization crashed with SEH exception 0x%08lX\n", code);
            fclose(logFile);
        }
        fprintf(stderr, "\nNKHook5: initialization crashed with SEH exception 0x%08lX\n", code);
        fflush(stderr);
        char message[250];
        snprintf(message, sizeof(message),
            "NKHook5 failed to initialize (error 0x%08lX).\n\n"
            "The game will continue without NKHook5.\nSee NKHook5.log for details.",
            code);
        MessageBoxA(nullptr, message, "NKHook5", MB_OK | MB_ICONERROR);
    }
}


extern "C" __declspec(dllexport) bool __stdcall DllMain(
    HINSTANCE hinstDLL,  // handle to DLL module
    DWORD fdwReason,     // reason for calling function
    LPVOID lpReserved )  // reserved
{
    // Perform actions based on the reason for calling.
    switch( fdwReason ) 
    { 
        case DLL_PROCESS_ATTACH:
            RunInitializeSEH();
            break;
    }
    return TRUE;  // Successful DLL_PROCESS_ATTACH.
}