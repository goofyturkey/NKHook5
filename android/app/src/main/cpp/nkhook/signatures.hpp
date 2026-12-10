#pragma once
// signatures.hpp -- Android 4.8 libnative.so address table.
//
// Every value below is a Relative Virtual Address (RVA) into the arm64-v8a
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

#include <cstdint>

namespace nkhook::sig {

// --- identity guard -------------------------------------------------------
// Password for Assets/BTD5.jet (Common/Files/JetFile.h). Unverified for 4.8.
inline constexpr char JET_PASSWORD[] = "Q%_{6#Px]]";

inline constexpr std::uint32_t kLibNativeSize = 12016952u;
inline constexpr char kLibNativeSha256[] =
    "1bcd20a71877ab25c0a05f0bebfd0ed6addd27c224c2f4b012865f58eb98230a";

// --- CBaseFileIO ----------------------------------------------------------
// IFile *CBaseFileIO::OpenFile(const std::string &, const CFilePolicy &, eFileOpenMode)
inline constexpr std::uintptr_t CBaseFileIO_OpenFile = 0x75934c;
// bool CBaseFileIO::FileExists(const std::string &, const CFilePolicy &)
// UNVERIFIED: first unlabelled function after OpenFile (0x75967c..0x759ae0).
inline constexpr std::uintptr_t CBaseFileIO_FileExists = 0x75967c;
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

} // namespace nkhook::sig
