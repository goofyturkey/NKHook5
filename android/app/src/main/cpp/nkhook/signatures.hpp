#pragma once
// signatures.hpp -- Android 4.8 libnative.so address table.
//
// The game ships two Android ABIs. They are separate binaries compiled from the
// same source, so their function addresses do NOT match: an RVA that is correct
// for arm64-v8a is meaningless for armeabi-v7a. The table below is therefore
// selected per build, and a build with no table for its ABI reports that
// honestly instead of hooking at the wrong addresses.
//
// --- arm64-v8a ------------------------------------------------------------
// Every value is a Relative Virtual Address (RVA) into the arm64-v8a
// libnative.so shipped in split_config.arm64_v8a.apk of Bloons TD 5 version
// 4.8 (versionCode 1022593), com.ninjakiwi.bloonstd5.
//
// Reference binary (verify before trusting anything here):
//   size    12,016,952 bytes
//   sha256  1bcd20a71877ab25c0a05f0bebfd0ed6addd27c224c2f4b012865f58eb98230a
//   build   b77ff25b0b85415b
//   NDK     r25b (clang 14.0.6), static libc++
//
// Source: btd5-Decomp symbols/android-4.8/{functions,vtables,typeinfo}.csv.
// Values marked UNVERIFIED could not be confirmed against a labelled symbol and
// must be re-derived on device before use (see ANDROID_PORT.md).
//
// --- armeabi-v7a ---------------------------------------------------------
// The decomp project recovered arm64 only, so the v7a table is derived by
// matching the v7a binary against the arm64 one:
//   * 3797 exact pairs from RTTI vtables -- arm32-vtables.py reads every
//     vtable out of the v7a `.data.rel.ro`, vtables.csv says which arm64
//     function each (class, slot) holds.
//   * 366 exact pairs from pretty-function strings -- name-transfer.py finds
//     the v7a function that references its own name, e.g.
//     "IFile *CBaseFileIO::OpenFile(...)".
//   * everything else is interpolated between the bracketing exact pairs and
//     snapped to the nearest `.ARM.exidx` function start; those are marked
//     DERIVED below and were each confirmed by disassembly (the function
//     installs the right vtable, references its own name string, or tail-calls
//     the right target).
//
// Reference binary (the 32-bit libnative.so the game ships):
//   size    8,685,808 bytes
//   sha256  f152a48ccc7a3e49f891c0eec7c905352ab053cac42b1ab3c453ed3b65bf73e2
//   build   83ae8c1c70122496
//
// Regenerate with android/tools/derive-v7a-table.py (see ANDROID_PORT.md).

#include <cstdint>

namespace nkhook::sig {

// The .jet password is a property of the archive format, not of the ABI, so it
// is shared by both tables (Common/Files/JetFile.h).
inline constexpr char JET_PASSWORD[] = "Q%_{6#Px]]";

#if defined(__aarch64__)
#define NKH_ARCH_AARCH64 1
#else
#define NKH_ARCH_AARCH64 0
#endif

#if NKH_ARCH_AARCH64

// True when this build has an address table for its own ABI. Checked by
// start(): a 32-bit build without a table runs the game unmodified instead of
// hooking at arm64 addresses.
inline constexpr bool kArchSupported = true;

// --- identity guard -------------------------------------------------------
// Size of the file. The mapped span is larger by .bss, hence the slop in
// verifyLibNative().
inline constexpr std::uint32_t kLibNativeSize = 12016952u;
// NT_GNU_BUILD_ID, which is what verifyLibNative() actually reads out of the
// mapped library and compares against. btd5-Decomp records it as
// b77ff25b0b85415b (the full note is 16 hex chars, so the comparison is a
// prefix match).
inline constexpr char kLibNativeBuildId[] = "b77ff25b0b85415b";
// SHA-256 of the file. Not used by the guard -- kept so the reference binary
// can still be identified by hand.
inline constexpr char kLibNativeSha256[] =
    "1bcd20a71877ab25c0a05f0bebfd0ed6addd27c224c2f4b012865f58eb98230a";

// --- CBaseFileIO ----------------------------------------------------------
// IFile *CBaseFileIO::OpenFile(const std::string &, const CFilePolicy &, eFileOpenMode)
inline constexpr std::uintptr_t CBaseFileIO_OpenFile = 0x75934c;
// bool CBaseFileIO::FileExists(const std::string &, const CFilePolicy &)
// Recovered, not guessed: 0x7598e8 walks the same per-policy entry list as
// OpenFile (0x75934c) but returns bool (0/1) and takes three arguments
// (this, path, policy). It has hundreds of callers. The earlier candidate
// 0x75967c is the *zip opener* that OpenFile's policy dispatch calls; hooking
// it as a bool-returning function made OpenFile return 1 (the hook's "true").
inline constexpr std::uintptr_t CBaseFileIO_FileExists = 0x7598e8;
inline constexpr std::uintptr_t CBaseFileIO_CCTOR = 0x758b10;
inline constexpr std::uintptr_t CBaseFileIO_FileDelete = 0x759ae0;
inline constexpr std::uintptr_t CBaseFileIO_FileCopy = 0x759c48;
inline constexpr std::uintptr_t CBaseFileIO_FileRename = 0x759f58;
inline constexpr std::uintptr_t CBaseFileIO_DTOR = 0x75a730;

// --- CBaseFileIO::CFile ---------------------------------------------------
inline constexpr std::uintptr_t CFile_CCTOR = 0x77d670;
inline constexpr std::uintptr_t CFile_Open = 0x77d998;
inline constexpr std::uintptr_t CFile_ReadBytes_Internal = 0x77e698;
inline constexpr std::uintptr_t CFile_ReadBytes = 0x77ea28;

// --- DroidFileIO (Android concrete IO) ------------------------------------
inline constexpr std::uintptr_t DroidFileIO_CCTOR = 0x77f904;
inline constexpr std::uintptr_t DroidFileIO_GetFreeDiskSpace = 0x77ff64;

// --- C_ZipArchive (Android's packed-archive reader; Windows' CZipFile) ----
// bool C_ZipArchive::Init(const std::string &, const int32, const eFileOpenMode)
inline constexpr std::uintptr_t CZipArchive_Init = 0x8843a8;

// --- CUnzippedFile --------------------------------------------------------
// vtable at 0xb36de0; dtor 0x8853e0. Constructor is not labelled.
inline constexpr std::uintptr_t CUnzippedFile_VTABLE = 0xb36de0;
inline constexpr std::uintptr_t CUnzippedFile_DTOR = 0x8853e0;

// --- CBloonsTD5Game -------------------------------------------------------
// vtable 0xb01440; dtor 0x384488. Constructor / LoadAssets are not labelled.
inline constexpr std::uintptr_t CBloonsTD5Game_VTABLE = 0xb01440;
inline constexpr std::uintptr_t CBloonsTD5Game_DTOR = 0x384488;
inline constexpr std::uintptr_t CBloonsTD5Game_VF4 = 0x384acc;

// --- vtables / typeinfo (for RTTI lookups) --------------------------------
inline constexpr std::uintptr_t VTABLE_CBaseFileIO = 0xb2cbf0;
inline constexpr std::uintptr_t VTABLE_CFile = 0xb2fb78;
inline constexpr std::uintptr_t VTABLE_DroidFileIO = 0xb2fc80;
inline constexpr std::uintptr_t TYPEINFO_CBaseFileIO = 0xb2cc30;
inline constexpr std::uintptr_t TYPEINFO_DroidFileIO = 0xb2fcc0;

// --- factories (manual.csv / flag-tables.md, Android 4.8) ----------------
// CBloonFactory::CBloonFactory. UNVERIFIED: functions.csv labels the same
// address as CFlagStringConvertor::CFlagStringConvertor, because the bloon
// factory's constructor is (or tails into) the base one. flag-tables.md names
// it CBloonFactory::CBloonFactory explicitly.
inline constexpr std::uintptr_t CBloonFactory_CCTOR = 0x38b75c;
// CTowerFactory::CTowerFactory
inline constexpr std::uintptr_t CTowerFactory_CCTOR = 0x3d2e30;
// CWeaponFactory::CWeaponFactory
inline constexpr std::uintptr_t CWeaponFactory_CCTOR = 0x387eb0;

// --- CFlagStringConvertor (flag-tables.md, Android 4.8) -------------------
// Windows "LoadCategory": registers one category's name list.
inline constexpr std::uintptr_t CFlagStringConvertor_RegisterCategory = 0x37c92c;
// Windows "StringToFlag": name -> flag.
inline constexpr std::uintptr_t CFlagStringConvertor_Lookup = 0x379d78;
// Windows "FlagToString": flag -> name. No labelled counterpart in the symbol
// database yet, so the patch is not registered.
inline constexpr std::uintptr_t CFlagStringConvertor_FlagToString = 0;

// --- other patch targets (manual.csv) -------------------------------------
// CTextureManager::GetSpriteInfoPtr -- needs the SSpriteInfo/CTexture layout.
inline constexpr std::uintptr_t CTextureManager_GetSpriteInfoPtr = 0x84f148;
// CPlayerProfileV1::InternalLoad -- needs the CPlayerProfileV1 layout.
inline constexpr std::uintptr_t CPlayerProfileV1_InternalLoad = 0x47dbf0;
// C_GameSFXManager::Play -- needs the C_GameSFXManager layout.
inline constexpr std::uintptr_t C_GameSFXManager_Play = 0x4337fc;

// --- gameplay hook points (gameplay.csv, Android 4.8) ---------------------
inline constexpr std::uintptr_t Economy_AddCash = 0x4713a8;
inline constexpr std::uintptr_t Economy_SpendCash = 0x4713f0;
inline constexpr std::uintptr_t CEventManager_Dispatch = 0x799920;
inline constexpr std::uintptr_t CGameScreen_ProcessGame = 0x5c54cc;
inline constexpr std::uintptr_t CBloonManager_BloonPopped = 0x401858;
inline constexpr std::uintptr_t CBloonManager_BloonLeaked = 0x402278;
inline constexpr std::uintptr_t CTowerManager_TowerPlaced = 0x43ed64;
inline constexpr std::uintptr_t CTowerUpgraded = 0x441010;

// --- licensing (CGoogleLicensing, Android 4.8) ---------------------------
// The engine's licence state machine. `Init` registers the `nativeLicenseResult`
// up-call on com/ninjakiwi/LicenseChecker; `StartLicenseCheck` drives the
// `check(Ljava/lang/String;)V` call into Java and records the answer at
// `[this + 4]` (1 = licensed, 2 = denied, 3 = checking, 0 = error), with the
// reason at `[this + 8]`.
//   void CGoogleLicensing::Init()
inline constexpr std::uintptr_t CGoogleLicensing_Init = 0x7a518c;
//   virtual void CGoogleLicensing::StartLicenseCheck(const std::string &)
inline constexpr std::uintptr_t CGoogleLicensing_StartLicenseCheck = 0x7a54f0;
// CMainMenuScreen_Phone::vf17 -- the screen's per-frame Process.
inline constexpr std::uintptr_t CMainMenuScreen_Phone_Process = 0x73e68c;
// The licence gate inside Process: the `tbnz w0, #0, skip` that guards the
// failure block (the block that logs "App has failed license check" and pushes
// LicenseScreen). Overwriting it with an unconditional `b` to the same target
// makes that block unreachable. Both addresses are exact (see
// ANDROID_PORT.md 7.9).
inline constexpr std::uintptr_t CMainMenuScreen_Phone_LicenseGate = 0x73f77c;
inline constexpr std::uintptr_t CMainMenuScreen_Phone_LicenseGateTarget = 0x73f850;

#else // NKH_ARCH_AARCH64

// --- armeabi-v7a ---------------------------------------------------------
// Tags: EXACT = recovered from an RTTI vtable or a pretty-function string.
//       DERIVED = interpolated between exact anchors, then confirmed by
//       disassembly (right vtable installed / right name string referenced /
//       right tail-call target).
inline constexpr bool kArchSupported = true;

inline constexpr std::uint32_t kLibNativeSize = 8685808u;
inline constexpr char kLibNativeBuildId[] = "83ae8c1c70122496";
inline constexpr char kLibNativeSha256[] =
    "f152a48ccc7a3e49f891c0eec7c905352ab053cac42b1ab3c453ed3b65bf73e2";

inline constexpr std::uintptr_t CBaseFileIO_OpenFile = 0x4e4a14;   // EXACT
// 0x4e4e08: same shape as the arm64 0x7598e8 (policy walk, bool result, three
// arguments) and 54 call sites. 0x4e4c78 is the zip opener OpenFile calls.
inline constexpr std::uintptr_t CBaseFileIO_FileExists = 0x4e4e08; // RECOVERED
inline constexpr std::uintptr_t CBaseFileIO_CCTOR = 0x4e445c;      // DERIVED
inline constexpr std::uintptr_t CBaseFileIO_FileDelete = 0x4e4f40; // EXACT
inline constexpr std::uintptr_t CBaseFileIO_FileCopy = 0x4e505c;   // EXACT
inline constexpr std::uintptr_t CBaseFileIO_FileRename = 0x4e52b0; // EXACT
inline constexpr std::uintptr_t CBaseFileIO_DTOR = 0x4e5814;       // EXACT

inline constexpr std::uintptr_t CFile_CCTOR = 0x4fe660;            // DERIVED
inline constexpr std::uintptr_t CFile_Open = 0x4fe90c;             // EXACT
inline constexpr std::uintptr_t CFile_ReadBytes_Internal = 0x4ff298; // EXACT
inline constexpr std::uintptr_t CFile_ReadBytes = 0x4ff560;        // EXACT

inline constexpr std::uintptr_t DroidFileIO_CCTOR = 0x500010;      // DERIVED
inline constexpr std::uintptr_t DroidFileIO_GetFreeDiskSpace = 0x5004cc; // EXACT

inline constexpr std::uintptr_t CZipArchive_Init = 0x5bbf5c;       // EXACT

inline constexpr std::uintptr_t CUnzippedFile_VTABLE = 0x827c20;   // EXACT
inline constexpr std::uintptr_t CUnzippedFile_DTOR = 0x5bcb1c;     // EXACT

inline constexpr std::uintptr_t CBloonsTD5Game_VTABLE = 0x80cc34;  // EXACT
inline constexpr std::uintptr_t CBloonsTD5Game_DTOR = 0x202508;    // EXACT
inline constexpr std::uintptr_t CBloonsTD5Game_VF4 = 0x202a24;     // EXACT

inline constexpr std::uintptr_t VTABLE_CBaseFileIO = 0x822a54;     // EXACT
inline constexpr std::uintptr_t VTABLE_CFile = 0x824238;           // EXACT
inline constexpr std::uintptr_t VTABLE_DroidFileIO = 0x8242bc;     // EXACT
inline constexpr std::uintptr_t TYPEINFO_CBaseFileIO = 0x822a74;   // EXACT
inline constexpr std::uintptr_t TYPEINFO_DroidFileIO = 0x8242dc;   // EXACT

inline constexpr std::uintptr_t CBloonFactory_CCTOR = 0x2088f0;    // DERIVED
inline constexpr std::uintptr_t CTowerFactory_CCTOR = 0x23d5e4;    // DERIVED
inline constexpr std::uintptr_t CWeaponFactory_CCTOR = 0x204f50;   // DERIVED

inline constexpr std::uintptr_t CFlagStringConvertor_RegisterCategory = 0x1fcc48; // DERIVED
inline constexpr std::uintptr_t CFlagStringConvertor_Lookup = 0x1faab0;           // DERIVED
// No labelled counterpart in the symbol database, so the patch is not
// registered (same as arm64).
inline constexpr std::uintptr_t CFlagStringConvertor_FlagToString = 0;

inline constexpr std::uintptr_t CTextureManager_GetSpriteInfoPtr = 0x595ae4; // EXACT
inline constexpr std::uintptr_t CPlayerProfileV1_InternalLoad = 0x2bc784;    // EXACT
inline constexpr std::uintptr_t C_GameSFXManager_Play = 0x28591c;            // EXACT

inline constexpr std::uintptr_t Economy_AddCash = 0x2b323c;        // DERIVED
inline constexpr std::uintptr_t Economy_SpendCash = 0x2b327c;      // DERIVED
inline constexpr std::uintptr_t CEventManager_Dispatch = 0x513168; // DERIVED
inline constexpr std::uintptr_t CGameScreen_ProcessGame = 0x3afd38; // EXACT
inline constexpr std::uintptr_t CBloonManager_BloonPopped = 0x2616e0; // DERIVED
inline constexpr std::uintptr_t CBloonManager_BloonLeaked = 0x261e74; // EXACT
inline constexpr std::uintptr_t CTowerManager_TowerPlaced = 0x28de58;  // EXACT
inline constexpr std::uintptr_t CTowerUpgraded = 0x28f7cc;         // DERIVED

// --- licensing (CGoogleLicensing, Android 4.8) ---------------------------
// See the arm64 half above for what these are. The v7a addresses were recovered
// by name-transfer (the pretty-function strings "void CGoogleLicensing::Init()"
// and "virtual void CGoogleLicensing::StartLicenseCheck(...)"), so they are
// EXACT pairs against the arm64 symbol database.
inline constexpr std::uintptr_t CGoogleLicensing_Init = 0x51b90c;              // EXACT
inline constexpr std::uintptr_t CGoogleLicensing_StartLicenseCheck = 0x51bb8c;  // EXACT
inline constexpr std::uintptr_t CMainMenuScreen_Phone_Process = 0x4d178c;       // EXACT
// `cbnz r0, +0x5c` at 0x4d2486 is the licence-failure gate inside Process
// (0x4d2482 `bl 0x444208`, which loads `[this + 0x78]`). Replacing the 2-byte
// `cbnz` with a 2-byte `b.n` to the same target makes the failure path
// unreachable, so the main menu never opens LicenseScreen.
inline constexpr std::uintptr_t CMainMenuScreen_Phone_LicenseGate = 0x4d2486;
inline constexpr std::uintptr_t CMainMenuScreen_Phone_LicenseGateTarget = 0x4d24e6;

#endif // NKH_ARCH_AARCH64

// --- per-game selection --------------------------------------------------
//
// The launcher rehosts more than one Ninja Kiwi game. They share an engine and
// a Java shell (both register natives on com/ninjakiwi/MainActivity), but they
// are separate binaries, so every address above is only valid for the game it
// was recovered from. A game is selected at runtime (NKHook.configure) and the
// loader then uses `activeGame()` for the identity check, the archive path and
// every hook target.
//
// A field of 0 means "this game has no such target"; the patch layer already
// treats 0 as "skip this patch".
enum class GameId : int {
    BloonsTD5 = 0,
    BloonsMonkeyCity = 1,
};

struct GameSig {
    const char* name;
    /// False when this game has no table for the ABI being run. start() then
    /// refuses to hook rather than using the other ABI's addresses.
    bool archSupported;
    std::uint32_t libNativeSize;
    const char* libNativeBuildId;
    const char* jetPath;
    std::uintptr_t openFile;
    std::uintptr_t fileExists;
    std::uintptr_t unzippedVtable;
    std::uintptr_t licensingInit;
    std::uintptr_t licensingStartLicenseCheck;
    std::uintptr_t licenseGate;
    std::uintptr_t licenseGateTarget;
    std::uintptr_t bloonFactoryCctor;
    std::uintptr_t towerFactoryCctor;
    std::uintptr_t weaponFactoryCctor;
    std::uintptr_t flagRegisterCategory;
    std::uintptr_t flagLookup;
};

#if NKH_ARCH_AARCH64

inline constexpr GameSig kBloonsTD5 = {
    "Bloons TD 5",
    true,
    kLibNativeSize,
    kLibNativeBuildId,
    "Assets/BTD5.jet",
    CBaseFileIO_OpenFile,
    CBaseFileIO_FileExists,
    CUnzippedFile_VTABLE,
    CGoogleLicensing_Init,
    CGoogleLicensing_StartLicenseCheck,
    CMainMenuScreen_Phone_LicenseGate,
    CMainMenuScreen_Phone_LicenseGateTarget,
    CBloonFactory_CCTOR,
    CTowerFactory_CCTOR,
    CWeaponFactory_CCTOR,
    CFlagStringConvertor_RegisterCategory,
    CFlagStringConvertor_Lookup,
};

// Bloons Monkey City 1.13 (versionCode 1022447), com.ninjakiwi.monkeycity.
// Recovered from the two libnative.so files of that build (arm64-v8a and
// armeabi-v7a); see ANDROID_PORT.md 7.12 for the derivation of each value.
// Note there is no CBaseFileIO::FileExists in this engine build, and no
// licence-failure gate (the game has no LicenseScreen), so those are 0.
inline constexpr GameSig kBloonsMonkeyCity = {
    "Bloons Monkey City",
    true,
    22412664u,
    "8f0c6c5d2277c728d8b11c73bcf85e07bd7ae09b",
    "Assets/data.jet",
    0xb6ce90,   // CBaseFileIO::OpenFile (pretty-string xref, 57 callers)
    0,          // no CBaseFileIO::FileExists in this build
    0x153eb28,  // CUnzippedFile vtable (RTTI typeinfo 0x153eba0)
    0xbbff74,   // CGoogleLicensing::Init
    0xbc02fc,   // CGoogleLicensing::StartLicenseCheck (state at [this+8])
    0, 0,       // no licence-failure gate in this game
    // Factory constructors -- the functions CBloonsTD5Game::LoadContent calls
    // right after allocating each factory (call sites 0x6857d0 / 0x6857e4 /
    // 0x6857f8, allocation sizes 0x120 / 0xc8 / 0xc0). The decomp labels them
    // CBaseFactory<...>::CBaseFactory; each installs its concrete vtable
    // through a GOT global (CTowerFactory 0x14ed970, CWeaponFactory 0x14edbe0,
    // CBloonFactory 0x14ed1e8).
    0x68e700,   // CBloonFactory constructor
    0x687940,   // CTowerFactory constructor
    0x68a330,   // CWeaponFactory constructor
    0x696140,   // CFlagStringConvertor::RegisterCategory
    0x6831f8,   // CFlagStringConvertor::Lookup
};

#else // NKH_ARCH_AARCH64

inline constexpr GameSig kBloonsTD5 = {
    "Bloons TD 5",
    true,
    kLibNativeSize,
    kLibNativeBuildId,
    "Assets/BTD5.jet",
    CBaseFileIO_OpenFile,
    CBaseFileIO_FileExists,
    CUnzippedFile_VTABLE,
    CGoogleLicensing_Init,
    CGoogleLicensing_StartLicenseCheck,
    CMainMenuScreen_Phone_LicenseGate,
    CMainMenuScreen_Phone_LicenseGateTarget,
    CBloonFactory_CCTOR,
    CTowerFactory_CCTOR,
    CWeaponFactory_CCTOR,
    CFlagStringConvertor_RegisterCategory,
    CFlagStringConvertor_Lookup,
};

inline constexpr GameSig kBloonsMonkeyCity = {
    "Bloons Monkey City",
    true,
    14656816u,
    "dcfe9d052cfa6bbea0ed1a5bf9a87c8951cae5e2",
    "Assets/data.jet",
    0x8beb2c,   // CBaseFileIO::OpenFile (pretty-string + write-mode xrefs)
    0,
    0xddda00,   // CUnzippedFile vtable (RTTI typeinfo 0xddda3c)
    0x8fb96c,   // CGoogleLicensing::Init
    0x8fbc58,   // CGoogleLicensing::StartLicenseCheck (state at [this+4])
    0, 0,
    // Factory constructors. Each is the function CBloonsTD5Game::LoadContent
    // calls right after allocating the factory object, so these are the
    // addresses the game actually reaches (v7a call sites in LoadContent:
    // 0x4ed906/0x4ed914/0x4ed922, allocation sizes 0x84/0x68/0x64).
    //
    // Each ctor first installs its *base* vtable with a PC-relative literal
    // (e.g. tower 0x4ef404 -> 0xdb43e0, CBaseFactory<STowerInfo, CBaseTower>),
    // then overwrites it with the concrete vtable loaded through a GOT global:
    //   ldr rX,[pc,#imm]; add rX,pc; ldr rY,[rX]; add rY,#8; str rY,[this]
    // The literal holds `GOT slot - pc_of_add`, e.g. tower `ldr r2,[pc,#-0x10c]`
    // at 0x4ef568 -> 0xde6ba8 -> 0xdb581c, `+8` -> CTowerFactory 0xdb5824.
    //
    // The other two factories are not hooked (nothing needs their `this`), but
    // they are recorded here so the mapping stays complete: upgrade
    // 0x4f7218 (0x4ed93e, alloc 0x54, vtable 0xdb58fc) and bloon-ability
    // 0x4f732c (0x4ed9f2, alloc 0x64, vtable 0xdb53d8).
    0x4f63d4,   // CBloonFactory constructor (vtable 0xdb5438)
    0x4ef3f0,   // CTowerFactory constructor (vtable 0xdb5824)
    0x4f1f80,   // CWeaponFactory constructor (vtable 0xdb5934)
    0x4fc758,   // CFlagStringConvertor::RegisterCategory
    0x4ebcdc,   // CFlagStringConvertor::Lookup
};

#endif // NKH_ARCH_AARCH64

inline GameId g_activeGame = GameId::BloonsTD5;

inline const GameSig& activeGame() {
    return g_activeGame == GameId::BloonsMonkeyCity ? kBloonsMonkeyCity
                                                    : kBloonsTD5;
}

inline void setActiveGame(GameId id) { g_activeGame = id; }

} // namespace nkhook::sig
