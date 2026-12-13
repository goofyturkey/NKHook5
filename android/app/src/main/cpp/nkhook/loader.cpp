#include "loader.hpp"

#include "elf_util.hpp"
#include "hook.hpp"
#include "../log.hpp"
#include "signatures.hpp"

#include "assets/AssetServer.hpp"
#include "assets/ModAssetSource.hpp"
#include "extensions/Extensions.hpp"
#include "patches/PatchManager.hpp"
#include "zip/minizip.hpp"

#include <android/asset_manager.h>
#include <dobby.h>

#include <cctype>
#include <cstring>
#include <filesystem>
#include <sys/mman.h>
#include <unistd.h>
#include <mutex>
#include <new>
#include <vector>

namespace nkhook {

// Wraps the game's BTD5.jet so the zip reader can pull entries out of the APK
// asset without loading the whole archive.
class AAssetReader : public zip::Reader {
    AAsset* asset_;
public:
    explicit AAssetReader(AAsset* a) : asset_(a) {}
    bool Read(std::uint64_t offset, void* dst, std::size_t len) override {
        // The *64 entry points are used on both ABIs: minSdk is 24, where they
        // exist, and off_t is only 32 bits in an armeabi-v7a build -- BTD5.jet
        // is large enough that a 32-bit seek would overflow.
#if __ANDROID_API__ >= 24
        if (AAsset_seek64(asset_, (off64_t)offset, SEEK_SET) < 0) return false;
#else
        if (AAsset_seek(asset_, (off_t)offset, SEEK_SET) < 0) return false;
#endif
        return AAsset_read(asset_, dst, len) == (int)len;
    }
    std::uint64_t Size() override {
#if __ANDROID_API__ >= 24
        return (std::uint64_t)AAsset_getLength64(asset_);
#else
        return (std::uint64_t)AAsset_getLength(asset_);
#endif
    }
};

namespace {

void bootstrapExtensions(assets::AssetServer* server);

// --- configuration --------------------------------------------------------
// Mod archives are read from more than one directory (the shared-storage save
// root and the app's own external files dir), so the loader is configured with
// a ';'-separated list. Paths on Android never contain ';'.
std::vector<std::string> g_modsDirs;
std::string g_dataDir;
AAssetManager* g_assetManager = nullptr;

std::recursive_mutex g_mutex;
bool g_started = false;
bool g_modsLoaded = false;

// The mod archive extensions the launcher accepts.
//   .nkh  canonical NKHook5 format -- the DevKit's own name for it.
//   .zip  alias: byte-for-byte the same container.
//   .jet  Ninja Kiwi's encrypted archive (JetFile). The DevKit can package a
//         mod as .jet, and it is what the game itself ships its data in, so a
//         mod author can hand one over. Its entries are ZipCrypto-encrypted,
//         which is why a password is needed (see modPasswordFor).
// Mirrored by Constants.MOD_EXTENSIONS on the Java side and documented in
// android/README.md.
constexpr const char* kModExtensions[] = {".nkh", ".zip", ".jet"};

bool isModArchiveName(const std::string& lowerExtension) {
    for (const char* ext : kModExtensions)
        if (lowerExtension == ext) return true;
    return false;
}

// A .jet is encrypted with the engine's own password (Common/Files/JetFile.h).
// .nkh/.zip mods are plain zips, so they need no key.
std::string modPasswordFor(const std::string& lowerExtension) {
    return lowerExtension == ".jet" ? sig::JET_PASSWORD : std::string();
}

ModuleInfo g_native{};
zip::Archive g_jet;                 // the game's Assets/BTD5.jet
AAsset* g_jetAsset = nullptr;

// --- CUnzippedFile layout -------------------------------------------------
// The game returns a CUnzippedFile for assets that live inside BTD5.jet. The
// offsets are not in the decomp database, but the Windows class layout is
// (NKHook5/Classes/CUnzippedFile.h, with static_asserts):
//
//   x86    0x00 vptr | 0x04 fileContent | 0x08 FileReadResult (0x10)
//          0x18 fileSize | 0x1C nfw::string filePath   sizeof 0x38
//
// The layout follows the pointer width, so each ABI predicts its own offsets:
//   arm64 (64-bit pointers/size_t, libc++ std::string)
//          0x00 vptr | 0x08 fileContent | 0x10 FileReadResult (0x10)
//          0x20 fileSize | 0x28 nfw::string filePath      sizeof 0x40
//   armv7 (ILP32, same as x86)
//          0x00 vptr | 0x04 fileContent | 0x08 FileReadResult (0x08)
//          0x18 fileSize | 0x1C nfw::string filePath      sizeof 0x38
//
// The arm64 offsets were recovered from the binary, not guessed from x86: the
// CUnzippedFile constructor (`0x88528c`) mallocs 0x40, stores the content
// pointer at +0x08 and a u32 at +0x20, and the destructor (`0x8853e0`) reads
// the filePath heap flag at +0x28 and its data pointer at +0x38. `vf7`
// (`0x8854ac`) reads the size as `ldrsw x21,[x0,#0x20]`. The earlier 0x30/0x38
// prediction was wrong and made the merge write the length over the filePath
// header, corrupting the object.
//
// The predicted offsets are tried first; the scan is the fallback for a build
// that packs the struct differently. See ANDROID_PORT.md §7.
// Keyed on pointer width rather than architecture: LP64 and ILP32 each get
// their own prediction.
#if defined(__LP64__)
constexpr int kPredictedContentOff = 0x08;
constexpr int kPredictedSizeOff = 0x20;
constexpr int kPredictedPathOff = 0x28;
constexpr std::size_t kPredictedObjectSize = 0x40;
#else
// ILP32: the same shape, but the game's libc++ string is 12 bytes (not the 24
// MSVC gives the Windows build), so the object is 0x28, not 0x38. Recovered
// from `CZipFile::LoadFrom`: `movs r0, #0x28; bl operator new`, then the
// vtable at +0x00, content at +0x04, size at +0x18, string at +0x1c.
constexpr int kPredictedContentOff = 0x04;
constexpr int kPredictedSizeOff = 0x18;
constexpr int kPredictedPathOff = 0x1C;
constexpr std::size_t kPredictedObjectSize = 0x28;
#endif

struct UnzippedLayout {
    bool valid = false;
    std::size_t objectSize = kPredictedObjectSize;
    int contentOff = -1;   // void* fileContent
    int sizeOff = -1;      // uint32 fileSize
    int pathOff = -1;      // nfw::string filePath (optional)
};
UnzippedLayout g_layout;

bool readable(const void* p, std::size_t len);

bool isCUnzippedFile(const void* p) {
    if (!p) return false;
    // Compare the object's *vtable pointer* (its first word) with the
    // CUnzippedFile vtable, not the object pointer itself. Comparing `p` made
    // this false for every real object, so the in-place rewrite below never
    // ran and no mod-supplied asset was ever served.
    if (!readable(p, sizeof(void*))) return false;
    void* const* vtableSlot = reinterpret_cast<void* const*>(p);
    return *vtableSlot ==
           reinterpret_cast<void*>(g_native.base + sig::CUnzippedFile_VTABLE);
}

// A non-null OpenFile result has to be an object whose vtable lives inside
// libnative (every IFile implementation the game has is there). If it is not,
// the original call did not really hand back a file: handing the value to the
// game is what turns into a wild dereference a few instructions later (the
// crash this guard exists for faulted on `ldr r0, [r0]` with r0 == 1).
bool plausibleFileObject(const void* p) {
    if (!p) return false;
    if (!readable(p, sizeof(void*))) return false;
    std::uintptr_t vtable = 0;
    std::memcpy(&vtable, p, sizeof(vtable));
    return vtable >= g_native.base && vtable < g_native.base + g_native.size;
}

// --- mod-added (brand new) files -----------------------------------------
// A mod can add a file that BTD5.jet does not contain. The game's OpenFile
// returns null for those, and its caller is not always ready for null: on
// device the game aborted as soon as the Specialty Shop asked for the mod's
// new `Assets/JSON/SpecialtyDefinitions/AllInOne.json`. The Windows port lets
// `CZipFile::LoadFrom` build the object; the game's constructor is not
// labelled, so build it here with the layout recovered above. The game's own
// destructor then frees `fileContent` (and the string) exactly as it would for
// an object it had made itself.
void* makeUnzippedFile(const std::string& path, const std::uint8_t* data,
                       std::size_t len) {
    if (!g_layout.valid) {
        g_layout.contentOff = kPredictedContentOff;
        g_layout.sizeOff = kPredictedSizeOff;
        g_layout.pathOff = kPredictedPathOff;
        g_layout.objectSize = kPredictedObjectSize;
    }

    auto* obj = static_cast<std::uint8_t*>(calloc(1, g_layout.objectSize));
    if (!obj) return nullptr;

    void* vtable =
        reinterpret_cast<void*>(g_native.base + sig::CUnzippedFile_VTABLE);
    std::memcpy(obj, &vtable, sizeof(vtable));

    void* copy = malloc(len ? len : 1);
    if (!copy) {
        free(obj);
        return nullptr;
    }
    if (len) std::memcpy(copy, data, len);
    std::memcpy(obj + g_layout.contentOff, &copy, sizeof(copy));

    std::uint32_t size = static_cast<std::uint32_t>(len);
    std::memcpy(obj + g_layout.sizeOff, &size, sizeof(size));

    // filePath. The game constructs a nfw::string here and ours has the same
    // libc++ layout (the allocator is stateless), so the bytes match. If this
    // build's string ever grows past the space the game left for it, leave the
    // field zeroed instead: a zeroed string is the short form, and the game's
    // destructor then frees nothing.
    if (g_layout.pathOff >= 0 &&
        sizeof(std::string) <=
            g_layout.objectSize - static_cast<std::size_t>(g_layout.pathOff)) {
        new (obj + g_layout.pathOff) std::string(path);
    }
    return obj;
}

// Is `p` readable for `len` bytes? Cheap guard against wild pointers.
bool readable(const void* p, std::size_t len) {
    if (!p || len == 0) return false;
    // msync reports EINVAL for a non-page-aligned address and ENOMEM for a
    // range that is not fully mapped -- so round the start down to a page
    // boundary and include the head offset in the length.
    static const std::uintptr_t pageSize =
        static_cast<std::uintptr_t>(sysconf(_SC_PAGESIZE));
    std::uintptr_t addr = reinterpret_cast<std::uintptr_t>(p);
    std::uintptr_t page = addr & ~(pageSize - 1);
    std::size_t span = static_cast<std::size_t>(addr - page) + len;
    return msync(reinterpret_cast<void*>(page), span, MS_ASYNC) == 0;
}

// Does `off` look like the fileContent/fileSize pair for this object?
bool matchesLayout(const std::uint8_t* bytes, int contentOff, int sizeOff,
                   const std::vector<std::uint8_t>& vanilla) {
    if (contentOff < 0 || sizeOff < 0 || contentOff == sizeOff) return false;
    std::uintptr_t candidate = 0;
    memcpy(&candidate, bytes + contentOff, sizeof(candidate));
    if (candidate == 0) return false;
    const auto* cp = reinterpret_cast<const std::uint8_t*>(candidate);
    std::size_t probeLen = vanilla.size() < 64 ? vanilla.size() : 64;
    if (probeLen && (!readable(cp, probeLen) ||
                     memcmp(cp, vanilla.data(), probeLen) != 0))
        return false;
    std::uint32_t size = 0;
    memcpy(&size, bytes + sizeOff, sizeof(size));
    return size == vanilla.size();
}

// Install the offsets predicted from the disassembly without marking the
// layout confirmed. makeUnzippedFile() already falls back to these, and they
// let the object's own bytes be read before a probe has succeeded.
void ensurePredictedLayout() {
    if (g_layout.valid) return;
    g_layout.contentOff = kPredictedContentOff;
    g_layout.sizeOff = kPredictedSizeOff;
    g_layout.pathOff = kPredictedPathOff;
    g_layout.objectSize = kPredictedObjectSize;
}

// Read fileContent/fileSize back out of a CUnzippedFile.
//
// This is what the Windows port uses as the vanilla document: CZipFile::LoadFrom
// copies `pAsset->fileContent` into vanillaData, so it never has to find the
// file again. Re-reading the archive on Android is not always possible -- the
// localisation .xml documents are not in BTD5.jet -- and giving up in that case
// is exactly "the mod loads but its text does not".
std::vector<std::uint8_t> readObjectContent(const void* obj) {
    std::vector<std::uint8_t> out;
    if (!obj || !readable(obj, g_layout.objectSize)) return out;
    const auto* bytes = static_cast<const std::uint8_t*>(obj);
    void* content = nullptr;
    std::memcpy(&content, bytes + g_layout.contentOff, sizeof(content));
    std::uint32_t size = 0;
    std::memcpy(&size, bytes + g_layout.sizeOff, sizeof(size));
    if (!content || size == 0) return out;
    if (!readable(content, size)) return out;
    out.assign(static_cast<const std::uint8_t*>(content),
               static_cast<const std::uint8_t*>(content) + size);
    return out;
}

void probeLayout(const void* obj, const std::vector<std::uint8_t>& vanilla) {
    if (g_layout.valid || !obj || vanilla.empty()) return;
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(obj);

    // Fast path: the offsets predicted from the Windows class layout.
    if (matchesLayout(bytes, kPredictedContentOff, kPredictedSizeOff, vanilla)) {
        g_layout.contentOff = kPredictedContentOff;
        g_layout.sizeOff = kPredictedSizeOff;
        g_layout.pathOff = kPredictedPathOff;
        g_layout.valid = true;
        NKH_LOGI("CUnzippedFile layout: predicted offsets confirmed "
                 "(fileContent=+0x%x fileSize=+0x%x filePath=+0x%x)",
                 g_layout.contentOff, g_layout.sizeOff, g_layout.pathOff);
        return;
    }

    // Fallback: scan the first 0x40 bytes for a pointer to the vanilla data
    // paired with a u32 equal to its length.
    std::size_t probeLen = vanilla.size() < 64 ? vanilla.size() : 64;

    for (int off = 0; off <= 0x40; off += 4) {
        std::uintptr_t candidate = 0;
        memcpy(&candidate, bytes + off, sizeof(candidate));
        if (candidate == 0) continue;
        const auto* cp = reinterpret_cast<const std::uint8_t*>(candidate);
        if (!readable(cp, probeLen ? probeLen : 1)) continue;
        if (probeLen && memcmp(cp, vanilla.data(), probeLen) != 0) continue;
        g_layout.contentOff = off;
        break;
    }
    if (g_layout.contentOff < 0) {
        NKH_LOGW("CUnzippedFile probe: could not find fileContent");
        return;
    }
    for (int off = 0; off <= 0x40; off += 4) {
        if (off == g_layout.contentOff) continue;
        std::uint32_t v = 0;
        memcpy(&v, bytes + off, sizeof(v));
        if (v == vanilla.size()) { g_layout.sizeOff = off; break; }
    }
    if (g_layout.sizeOff < 0) {
        NKH_LOGW("CUnzippedFile probe: could not find fileSize");
        g_layout.contentOff = -1;
        return;
    }
    g_layout.valid = true;
    NKH_LOGW("CUnzippedFile layout: predicted offsets FAILED, using probed "
             "fileContent=+0x%x fileSize=+0x%x",
             g_layout.contentOff, g_layout.sizeOff);
}

// --- vanilla access -------------------------------------------------------
bool openJet() {
    if (!g_assetManager) return false;
    if (g_jetAsset) return true;
    g_jetAsset = AAssetManager_open(g_assetManager, "Assets/BTD5.jet",
                                    AASSET_MODE_RANDOM);
    if (!g_jetAsset) {
        NKH_LOGW("could not open Assets/BTD5.jet");
        return false;
    }
    auto* reader = new AAssetReader(g_jetAsset);
    if (!g_jet.Open(reader, sig::JET_PASSWORD)) {
        NKH_LOGW("BTD5.jet is not a parseable zip (is it a different container?)");
        g_jet.Close();
        return false;
    }
    NKH_LOGI("BTD5.jet: %zu entries", g_jet.GetEntries().size());
    return true;
}

// Reads a loose file straight out of the game APK's assets/ tree.
//
// BTD5.jet is the canonical store, but not everything is packed into it: the
// localisation documents are the case that matters here, because they are what
// a .rxml patch is applied to. If the base document is not in the archive, the
// patch has nothing to reflect onto and ServeXML quietly falls back to serving
// the file unpatched -- which looks exactly like "the mod loads but its text
// does not".
std::vector<std::uint8_t> readLooseAsset(const std::string& path) {
    std::vector<std::uint8_t> out;
    if (!g_assetManager) return out;
    AAsset* asset = AAssetManager_open(g_assetManager, path.c_str(),
                                       AASSET_MODE_STREAMING);
    if (!asset) return out;
    off64_t len = AAsset_getLength64(asset);
    if (len > 0) {
        out.resize(static_cast<std::size_t>(len));
        int got = AAsset_read(asset, out.data(), out.size());
        if (got < 0) out.clear();
        else if (static_cast<off64_t>(got) < len)
            out.resize(static_cast<std::size_t>(got));
    }
    AAsset_close(asset);
    return out;
}

std::vector<std::uint8_t> readVanilla(const std::string& path) {
    std::vector<std::uint8_t> out;
    if (g_jetAsset || openJet()) {
        if (g_jet.HasEntry(path)) {
            if (g_jet.Read(path, out)) return out;
            NKH_LOGW("failed to read vanilla asset %s", path.c_str());
            out.clear();
        }
    }
    auto loose = readLooseAsset(path);
    if (!loose.empty()) {
        NKH_LOGD("vanilla asset %s: %zu bytes from the APK assets (not in "
                 "BTD5.jet)",
                 path.c_str(), loose.size());
        return loose;
    }
    return out;
}

// --- mod loading ----------------------------------------------------------
void loadMods() {
    if (g_modsLoaded) return;
    g_modsLoaded = true;

    if (g_modsDirs.empty()) {
        NKH_LOGI("no mods directory configured");
        return;
    }

    // Collect (loadOrder, source) pairs first so the compatibility check can
    // run before anything is added to the server.
    std::vector<std::pair<assets::LoadOrder, std::shared_ptr<assets::ModArchive>>> loaded;
    std::vector<std::shared_ptr<assets::ModAssetSource>> owned;

    for (const auto& dir : g_modsDirs) {
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec)) {
        // Not fatal: the shared-storage folder only exists once the user has
        // granted access (or ever dropped a mod there).
        NKH_LOGD("mods directory %s does not exist", dir.c_str());
        continue;
    }
    NKH_LOGI("scanning mods directory %s", dir.c_str());
    for (auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file()) continue;
        auto ext = entry.path().extension().string();
        for (auto& c : ext) c = (char)tolower((unsigned char)c);
        if (!isModArchiveName(ext)) {
            NKH_LOGD("ignoring %s: mods must be .nkh, .zip or .jet",
                     entry.path().filename().string().c_str());
            continue;
        }
        try {
            auto arch = std::make_shared<assets::ModArchive>();
            if (!arch->OpenRead(entry.path(), modPasswordFor(ext))) continue;
            loaded.push_back({arch->GetInfo().GetLoadOrder().value_or(assets::LoadOrder::ANY), arch});
        } catch (const std::exception& ex) {
            NKH_LOGE("mod load failed for %s: %s", entry.path().string().c_str(), ex.what());
        }
    }
    } // for (dir : g_modsDirs)

    int baseCount = 0;
    for (auto& [order, arch] : loaded)
        if (order == assets::LoadOrder::BASE) baseCount++;
    if (baseCount > 1) {
        NKH_LOGE("multiple mods request BASE load order; refusing to load them");
        return;
    }

    static const assets::LoadOrder order[] = {assets::LoadOrder::BASE, assets::LoadOrder::FIRST,
                                            assets::LoadOrder::ANY, assets::LoadOrder::LAST};
    auto* server = assets::AssetServer::GetServer();
    for (auto o : order) {
        for (auto& [ord, arch] : loaded) {
            if (ord != o) continue;
            auto source = std::make_shared<assets::ModAssetSource>(arch, arch->GetInfo().GetName());
            owned.push_back(source);
            server->AddSource(source.get());
            NKH_LOGI("loaded mod '%s' (%s)", arch->GetInfo().GetName().c_str(),
                     arch->GetPath().string().c_str());
        }
    }

    // Keep the sources alive for the process lifetime.
    static std::vector<std::shared_ptr<assets::ModAssetSource>> keep = std::move(owned);

    // Extension bootstrap: feed every custom document its (possibly mod-merged)
    // bytes, then register the status flags.
    bootstrapExtensions(server);
}

void bootstrapExtensions(assets::AssetServer* server) {
    using namespace ext;
    auto& em = ExtensionManager::get();

    for (auto* ext : em.GetCustomDocuments()) {
        auto vanilla = readVanilla(ext->GetTarget());
        auto asset = server->Serve(ext->GetTarget(), vanilla);
        if (!asset) {
            NKH_LOGW("bootstrap '%s': no asset for %s (vanilla %zu bytes)",
                     ext->GetName().c_str(), ext->GetTarget().c_str(),
                     vanilla.size());
            continue;
        }
        NKH_LOGI("bootstrap '%s': %s -> %zu bytes (vanilla %zu)",
                 ext->GetName().c_str(), ext->GetTarget().c_str(),
                 asset->GetData().size(), vanilla.size());
        ext->UseData(asset->GetData().data(), asset->GetData().size());
    }

    auto* statusFlags = dynamic_cast<FlagsExtension*>(em.GetByName("StatusFlags"));
    if (!statusFlags) return;
    auto* statusDefs = em.GetByName("StatusDefinitions");
    for (auto& flag : statusFlags->GetFlags()) {
        std::string path = "Assets/JSON/StatusDefinitions/" + flag + ".status";
        auto asset = server->Serve(path, readVanilla(path));
        if (asset && statusDefs)
            statusDefs->UseData(asset->GetData().data(), asset->GetData().size());
    }
}

// --- hooks ----------------------------------------------------------------
using OpenFileFn = void* (*)(void* self, const std::string* path,
                             const void* policy, int mode);
OpenFileFn g_origOpenFile = nullptr;

// CBaseFileIO::FileExists is a member function. The Windows declaration is
// (this, path, policy), but the ARM32 build also reads a fourth argument
// register (r3), so the hook forwards all four rather than declaring the
// argument list exactly.
using FileExistsFn = bool (*)(void* self, const std::string* path,
                              const void* policy, void* extra);
FileExistsFn g_origFileExists = nullptr;

// NOTE on `path`: the game's type is nfw::string, i.e.
//   std::basic_string<char, std::char_traits<char>, newframework_allocator<char>>
// (NKHook5/Util/NewFramework.h). The allocator is stateless, so it occupies no
// storage and the object layout is byte-for-byte the libc++ basic_string layout
// that our own std::string uses -- both sides are compiled against the NDK's
// libc++ with the same ABI. Reading it through `const std::string&` is
// therefore layout-safe; we never write through it.
// The first few file requests are the interesting ones: the crash this port is
// chasing happens during start-up, before the game window appears. Tracing them
// (to the file log, unconditionally) shows exactly which request was in flight.
int g_openCalls = 0;
int g_existsCalls = 0;
constexpr int kTraceCalls = 12;

// --- diagnostics ---------------------------------------------------------
// The crash this port is chasing faults a few instructions *after* OpenFile
// returns, so the decisive evidence is "what did the original OpenFile return,
// for which path, with which policy". These rings keep the last few dozen
// calls; crash.cpp dumps them from the signal handler (write(2) only).
constexpr int kRecentFileCalls = 48;
struct FileCall {
    std::uintptr_t seq;
    std::uintptr_t policy;
    std::uintptr_t result;
    std::uint32_t kind;          // 0 = OpenFile, 1 = FileExists
    char path[80];
};
FileCall g_recentCalls[kRecentFileCalls] = {};
std::uintptr_t g_recentSeq = 0;

void recordFileCall(std::uint32_t kind, const std::string& path,
                    const void* policy, const void* result) {
    FileCall& slot = g_recentCalls[(g_recentSeq++) % kRecentFileCalls];
    slot.seq = g_recentSeq;
    slot.kind = kind;
    slot.policy = reinterpret_cast<std::uintptr_t>(policy);
    slot.result = reinterpret_cast<std::uintptr_t>(result);
    std::size_t n = path.size() < sizeof(slot.path) - 1
                        ? path.size() : sizeof(slot.path) - 1;
    std::memcpy(slot.path, path.data(), n);
    slot.path[n] = '\0';
}

void* openFileHook(void* self, const std::string* path, const void* policy, int mode) {
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    const bool trace = g_openCalls < kTraceCalls;
    ++g_openCalls;
    if (trace)
        NKH_LOGD("OpenFile #%d enter: %s", g_openCalls,
                 path ? path->c_str() : "(null)");

    loadMods();

    std::string p = path ? *path : "";
    void* result = g_origOpenFile(self, path, policy, mode);
    recordFileCall(0, p, policy, result);
    if (trace) NKH_LOGD("OpenFile #%d original -> %p", g_openCalls, result);

    // Localisation lives in Assets/Loc/*.xml, which is exactly the file class
    // the .rxml patch path exists for. Those requests are rare enough that it
    // is worth always logging them: if they never appear, the game loaded its
    // text before the hooks were installed (or through another API), and no
    // amount of ServeXML work will change that.
    const bool isXmlPath = p.ends_with(".xml") || p.ends_with(".rxml") ||
                           p.find("Loc/") != std::string::npos;
    if (isXmlPath)
        NKH_LOGI("OpenFile(XML) #%d: %s -> %p (policy %p)", g_openCalls,
                 p.c_str(), result, policy);

    // Everything below is our own code, called from the game through a C
    // callback. An exception that escapes the callback lands in the game's
    // terminate handler and takes the process down with no report of which
    // asset was being served; catch it here and fall back to whatever the
    // game's own OpenFile returned.
    try {

    // A result that is not an object in libnative is not a file. Returning it
    // is what crashes the game; null is a value the game already handles for
    // "not found", so substitute that and say so.
    if (result && !plausibleFileObject(result)) {
        NKH_LOGE("OpenFile('%s') original returned %p, which is not an object "
                 "in libnative; returning null instead",
                 p.c_str(), result);
        return nullptr;
    }

    if (p.empty()) return result;

    if (!result) {
        // Not in vanilla: the mod added this file. Serve it by building the
        // CUnzippedFile the game would have built (see makeUnzippedFile).
        auto served = assets::AssetServer::GetServer()->Serve(p, readVanilla(p));
        if (served && !served->GetData().empty()) {
            void* obj = makeUnzippedFile(p, served->GetData().data(),
                                         served->GetData().size());
            if (obj) {
                auto* bytes = static_cast<std::uint8_t*>(obj);
                NKH_LOGD("OpenFile('%s'): not in vanilla, built a "
                         "CUnzippedFile from %zu mod bytes (obj=%p "
                         "vtable=%p content=%p size=%u pathOff=%d "
                         "objectSize=%zu)",
                         p.c_str(), served->GetData().size(), obj,
                         *reinterpret_cast<void* const*>(bytes),
                         *reinterpret_cast<void* const*>(
                             bytes + g_layout.contentOff),
                         *reinterpret_cast<std::uint32_t const*>(
                             bytes + g_layout.sizeOff),
                         g_layout.pathOff, g_layout.objectSize);
                return obj;
            }
            NKH_LOGE("OpenFile('%s'): mod supplies it but the object could not "
                     "be built", p.c_str());
        } else {
            NKH_LOGW("OpenFile('%s'): not in vanilla and no mod supplies it; "
                     "returning null", p.c_str());
        }
        return result;
    }

    if (!isCUnzippedFile(result)) {
        // XML is served through the same OpenFile, so a .xml that comes back
        // as some other IFile implementation would silently never be patched.
        // The localisation documents do exactly this on device, so say so at a
        // level that survives a logcat capture, and try to serve it anyway
        // when a mod actually wants the file: build the CUnzippedFile the game
        // would have built (the same object makeUnzippedFile fabricates for a
        // mod-added file) and hand that back.
        const bool xmlPath = p.ends_with(".xml") || p.ends_with(".rxml");
        if (xmlPath) {
            std::uintptr_t vtable = 0;
            if (result) std::memcpy(&vtable, result, sizeof(vtable));
            NKH_LOGI("OpenFile(XML) '%s': result %p is NOT a CUnzippedFile "
                     "(first word %#x); the game built another IFile type, so "
                     "its bytes cannot be rewritten in place",
                     p.c_str(), result, static_cast<unsigned>(vtable));

            auto* server = assets::AssetServer::GetServer();
            if (server->HasModFor(p)) {
                auto served = server->Serve(p, readVanilla(p));
                if (served && !served->GetData().empty()) {
                    ensurePredictedLayout();
                    void* obj = makeUnzippedFile(p, served->GetData().data(),
                                                 served->GetData().size());
                    if (obj) {
                        NKH_LOGW("OpenFile(XML) '%s': substituted a "
                                 "CUnzippedFile built from %zu mod bytes "
                                 "(obj=%p)",
                                 p.c_str(), served->GetData().size(), obj);
                        return obj;
                    }
                    NKH_LOGE("OpenFile(XML) '%s': a mod supplies it but the "
                             "object could not be built", p.c_str());
                }
            }
        }
        return result;
    }

    ensurePredictedLayout();

    auto vanilla = readVanilla(p);
    if (vanilla.empty()) {
        // Mirror CZipFile::LoadFrom: the object the game just built *is* the
        // vanilla file. Reading it back out of the archive is not always
        // possible, and returning early here is exactly "the mod loads but its
        // text does not".
        vanilla = readObjectContent(result);
        if (!vanilla.empty())
            NKH_LOGI("OpenFile(XML) '%s': %zu bytes of vanilla taken from the "
                     "file object (not readable from BTD5.jet or the APK "
                     "assets)",
                     p.c_str(), vanilla.size());
    }
    if (!g_layout.valid) probeLayout(result, vanilla);
    if (!g_layout.valid) {
        // Nothing to compare the object against. The predicted offsets are
        // already what makeUnzippedFile uses, so carry on rather than skipping
        // the mod asset entirely.
        ensurePredictedLayout();
        g_layout.valid = true;
        NKH_LOGW("OpenFile(XML) '%s': layout unconfirmed, using the predicted "
                 "offsets", p.c_str());
    }

    // Hand the vanilla bytes to every extension that targets this file and is
    // not a custom document (mirrors Windows CZipFile::LoadFrom).
    if (!vanilla.empty()) {
        for (auto* e : ext::ExtensionManager::get().GetByTarget(p))
            if (!e->IsCustomDocument()) e->UseData(vanilla.data(), vanilla.size());
    }

    auto served = assets::AssetServer::GetServer()->Serve(p, vanilla);
    if (!served) return result;

    auto& data = served->GetData();
    if (data.empty()) return result;

    auto* obj = reinterpret_cast<std::uint8_t*>(result);
    void* old = nullptr;
    memcpy(&old, obj + g_layout.contentOff, sizeof(old));
    void* copy = malloc(data.size());
    if (!copy) return result;
    memcpy(copy, data.data(), data.size());
    if (old) free(old);
    memcpy(obj + g_layout.contentOff, &copy, sizeof(copy));
    std::uint32_t len = (std::uint32_t)data.size();
    memcpy(obj + g_layout.sizeOff, &len, sizeof(len));

    NKH_LOGD("served %s (%zu bytes, merged)", p.c_str(), data.size());
    // XML is the class the .rxml path exists for, and a logcat capture drops
    // DEBUG lines -- so repeat the outcome at INFO for it.
    if (p.ends_with(".xml") || p.ends_with(".rxml"))
        NKH_LOGI("OpenFile(XML) '%s': served %zu bytes (was %zu vanilla)",
                 p.c_str(), data.size(), vanilla.size());
    return result;

    } catch (const std::exception& ex) {
        NKH_LOGE("OpenFile('%s'): exception while serving: %s",
                 p.c_str(), ex.what());
    } catch (...) {
        NKH_LOGE("OpenFile('%s'): unknown exception while serving", p.c_str());
    }
    return result;
}

bool fileExistsHook(void* self, const std::string* path, const void* policy,
                    void* extra) {
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    const bool trace = g_existsCalls < kTraceCalls;
    ++g_existsCalls;
    if (trace)
        NKH_LOGD("FileExists #%d enter: %s", g_existsCalls,
                 path ? path->c_str() : "(null)");
    loadMods();
    std::string p = path ? *path : "";
    try {
        if (!p.empty() && assets::AssetServer::GetServer()->Has(p)) {
            recordFileCall(1, p, policy, reinterpret_cast<void*>(1));
            return true;
        }
    } catch (const std::exception& ex) {
        NKH_LOGE("FileExists('%s'): exception while serving: %s",
                 p.c_str(), ex.what());
    } catch (...) {
        NKH_LOGE("FileExists('%s'): unknown exception while serving", p.c_str());
    }
    bool exists = g_origFileExists(self, path, policy, extra);
    recordFileCall(1, p, policy, reinterpret_cast<void*>(exists ? 1 : 0));
    return exists;
}

// Async-signal-safe dump of the rings above; called by the crash handler.
void dumpRecentFileCallsImpl() {
    char line[256];
    std::snprintf(line, sizeof(line), "=== last file calls (oldest first) ===");
    crash_log(line);
    const std::uintptr_t oldest =
        g_recentSeq > kRecentFileCalls ? g_recentSeq - kRecentFileCalls : 1;
    for (std::uintptr_t s = oldest; s <= g_recentSeq; ++s) {
        const FileCall& c = g_recentCalls[(s - 1) % kRecentFileCalls];
        if (c.seq != s) continue;
        std::snprintf(line, sizeof(line),
                      "#%llu %s policy=%p result=%p path=%s",
                      (unsigned long long)s, c.kind ? "Exists" : "Open",
                      reinterpret_cast<void*>(c.policy),
                      reinterpret_cast<void*>(c.result), c.path);
        crash_log(line);
    }
    std::snprintf(line, sizeof(line), "=== end file calls ===");
    crash_log(line);
}

} // namespace

// Public entry point used by crash.cpp (see loader.hpp).
void dumpRecentFileCalls() { dumpRecentFileCallsImpl(); }

void configure(const std::string& modsDirs, const std::string& dataDir,
               AAssetManager* assetManager) {
    g_modsDirs.clear();
    std::size_t start = 0;
    while (start <= modsDirs.size()) {
        auto end = modsDirs.find(';', start);
        if (end == std::string::npos) end = modsDirs.size();
        if (end > start) g_modsDirs.push_back(modsDirs.substr(start, end - start));
        start = end + 1;
    }
    g_dataDir = dataDir;
    g_assetManager = assetManager;
    NKH_LOGI("configured: data=%s", dataDir.c_str());
    for (const auto& d : g_modsDirs) NKH_LOGI("configured: mods dir %s", d.c_str());
    if (g_modsDirs.empty()) NKH_LOGW("configured: no mods directories");
}

namespace {
bool g_enabled = true;
}

void setEnabled(bool enabled) {
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    g_enabled = enabled;
    NKH_LOGW("hooking %s", enabled ? "enabled" : "DISABLED (game runs unmodified)");
}

bool start() {
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    if (g_started) return true;

    if (!g_enabled) {
        // Diagnostic mode: no hooks, no asset redirection. The game should run
        // exactly as it would without NKHook5; if it still dies, the fault is
        // in the rehost (libnative + the Java shell), not in a hook.
        NKH_LOGW("hooking disabled; starting the game unmodified");
        g_started = true;
        return true;
    }

    if (!sig::kArchSupported) {
        // There is no address table for this ABI, so there is nothing safe to
        // hook. Report it and leave the game unmodified rather than applying
        // another ABI's addresses.
        NKH_LOGW("NKHook5: no libnative.so address table for this ABI; "
                 "running the game unmodified");
        g_started = true;
        return true;
    }

    const char* abiName =
#if defined(__arm__)
        "armeabi-v7a";
#elif defined(__aarch64__)
        "arm64-v8a";
#else
        "other";
#endif
    NKH_LOGI("ABI: %s, pointer width %d, arch table %s", abiName,
             (int)sizeof(void*) * 8,
             sig::kArchSupported ? "present" : "MISSING");

    if (!findLibNative(g_native)) {
        NKH_LOGE("libnative.so not found in this process");
        // List what *is* mapped, so a load failure is diagnosable from the log.
        for (auto& m : enumerateModules())
            NKH_LOGD("  module %s base=%p size=%zu", m.name.c_str(),
                     (void*)m.base, m.size);
        return false;
    }
    NKH_LOGI("libnative.so at %p (size %zu) path=%s", (void*)g_native.base,
             g_native.size, g_native.path.c_str());

    if (!verifyLibNative(g_native)) {
        NKH_LOGE("libnative.so is not the supported 4.8 build; refusing to hook");
        return false;
    }

    // Open the game archive up front so the first asset request is fast.
    openJet();

    NKH_LOGI("hook targets: OpenFile=libnative+0x%lx FileExists=libnative+0x%lx",
             (unsigned long)sig::CBaseFileIO_OpenFile,
             (unsigned long)sig::CBaseFileIO_FileExists);

    if (!hookRva(g_native.base, sig::CBaseFileIO_OpenFile,
                 (void*)&openFileHook, (void**)&g_origOpenFile)) {
        NKH_LOGE("failed to hook CBaseFileIO::OpenFile");
        return false;
    }
    if (!hookRva(g_native.base, sig::CBaseFileIO_FileExists,
                 (void*)&fileExistsHook, (void**)&g_origFileExists)) {
        NKH_LOGW("failed to hook CBaseFileIO::FileExists (continuing)");
    }

    // The patch layer (factory singletons + flag registration) is independent
    // of the file hooks; a failure there must not stop asset loading.
    patches::PatchManager::ApplyAll();

    g_started = true;
    NKH_LOGI("NKHook5 Android loader started");
    return true;
}

bool started() { return g_started; }

std::uintptr_t nativeBase() { return g_native.base; }

} // namespace nkhook
