// launcher-fix.cpp -- PLT redirection for the rehosted game.
//
// Geode's Android launcher patches the game library's PLT so that fopen/rename
// on the game's original private paths land in the launcher's own data
// directory. We do the same, but only for the two paths the engine is known to
// hardcode; everything else is left alone. Without this, a game build that
// hardcodes /data/data/com.ninjakiwi.bloonstd5 would write into a directory the
// launcher process cannot create.
//
// This is a small, self-contained implementation (not the Geode one).

#include <android/log.h>
#include <jni.h>
#include <dlfcn.h>
#include <elf.h>
#include <link.h>
#include <sys/mman.h>
#include <unistd.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#define LF_TAG "NKHook5LauncherFix"

namespace {

std::string g_gameDataDir;   // /data/data/com.ninjakiwi.bloonstd5
std::string g_ourDataDir;    // launcher files dir

bool g_patched = false;

constexpr std::uintptr_t kPageSize = 0x1000;

bool setWritable(std::uintptr_t addr, std::size_t len, bool write) {
    auto aligned = addr & ~(kPageSize - 1);
    auto span = (addr - aligned + len + kPageSize - 1) & ~(kPageSize - 1);
    int prot = PROT_READ | (write ? PROT_WRITE : 0);
    return mprotect(reinterpret_cast<void*>(aligned), span, prot) == 0;
}

// Redirect a path that points into the game's original private storage.
std::string redirect(const char* path) {
    if (!path) return {};
    for (const std::string* from : {&g_gameDataDir}) {
        if (from->empty()) continue;
        if (std::strncmp(path, from->c_str(), from->size()) == 0) {
            return g_ourDataDir + (path + from->size());
        }
    }
    return path;
}

FILE* (*g_realFopen)(const char*, const char*) = nullptr;
int (*g_realRename)(const char*, const char*) = nullptr;

FILE* fopenHook(const char* path, const char* mode) {
    auto r = redirect(path);
    return g_realFopen(r.c_str(), mode);
}

int renameHook(const char* from, const char* to) {
    auto f = redirect(from);
    auto t = redirect(to);
    return g_realRename(f.c_str(), t.c_str());
}

// Rewrite one JUMP_SLOT relocation in `mod` whose symbol name matches.
// `Rel` is ElfW(Rela) or ElfW(Rel) depending on DT_PLTREL; the two share
// r_offset and r_info, which is all this uses.
template <typename Rel>
bool patchReloc(ElfW(Addr) base, const char* soname, Rel* rel, std::size_t count,
                ElfW(Sym)* symtab, const char* strtab,
                const char* name, void* replacement) {
    (void)soname;
    for (std::size_t i = 0; i < count; ++i) {
#if defined(__LP64__)
        std::uint32_t symIndex = ELF64_R_SYM(rel[i].r_info);
#else
        std::uint32_t symIndex = ELF32_R_SYM(rel[i].r_info);
#endif
        if (symIndex == 0) continue;
        const char* symName = strtab + symtab[symIndex].st_name;
        if (std::strcmp(symName, name) != 0) continue;
        std::uintptr_t addr = base + rel[i].r_offset;
        if (!setWritable(addr, sizeof(void*), true)) return false;
        *reinterpret_cast<std::uintptr_t*>(addr) =
            reinterpret_cast<std::uintptr_t>(replacement);
        setWritable(addr, sizeof(void*), false);
        __android_log_print(ANDROID_LOG_INFO, LF_TAG, "patched %s in %s", name,
                            soname ? soname : "?");
        return true;
    }
    return false;
}

int onPhdr(dl_phdr_info* info, std::size_t, void*) {
    if (!info->dlpi_name || !std::strstr(info->dlpi_name, "libnative.so"))
        return 0;

    ElfW(Addr) base = info->dlpi_addr;
    ElfW(Dyn)* dyn = nullptr;
    for (int i = 0; i < info->dlpi_phnum; ++i)
        if (info->dlpi_phdr[i].p_type == PT_DYNAMIC)
            dyn = reinterpret_cast<ElfW(Dyn)*>(base + info->dlpi_phdr[i].p_vaddr);
    if (!dyn) return 0;

    ElfW(Sym)* symtab = nullptr;
    const char* strtab = nullptr;
    void* jmprel = nullptr;
    std::size_t pltSize = 0;
    bool isRela = true;

    for (ElfW(Dyn)* d = dyn; d->d_tag != DT_NULL; ++d) {
        switch (d->d_tag) {
            case DT_SYMTAB: symtab = reinterpret_cast<ElfW(Sym)*>(base + d->d_un.d_ptr); break;
            case DT_STRTAB: strtab = reinterpret_cast<const char*>(base + d->d_un.d_ptr); break;
            case DT_JMPREL: jmprel = reinterpret_cast<void*>(base + d->d_un.d_ptr); break;
            // DT_PLTREL says which element type DT_JMPREL holds. arm64 always
            // uses RELA; ARM32 uses RELA on current Android but REL on older
            // libraries, so it is read rather than assumed.
            case DT_PLTREL: isRela = d->d_un.d_val == DT_RELA; break;
#ifdef DT_PLTRELSZ
            case DT_PLTRELSZ: pltSize = d->d_un.d_val; break;
#endif
            default: break;
        }
    }
    // DT_RELASZ/DT_RELSZ are deliberately NOT used as a fallback: they size
    // .rela.dyn, not the PLT, so trusting them would scan past DT_JMPREL.
    if (!symtab || !strtab || !jmprel) return 0;
    if (pltSize == 0) {
        __android_log_print(ANDROID_LOG_WARN, LF_TAG,
                            "no DT_PLTRELSZ; leaving the PLT unpatched");
        return 0;
    }

    const std::size_t elemSize = isRela ? sizeof(ElfW(Rela)) : sizeof(ElfW(Rel));
    const std::size_t relCount = pltSize / elemSize;

    if (isRela) {
        auto* rela = static_cast<ElfW(Rela)*>(jmprel);
        patchReloc(base, info->dlpi_name, rela, relCount, symtab, strtab,
                   "fopen", (void*)&fopenHook);
        patchReloc(base, info->dlpi_name, rela, relCount, symtab, strtab,
                   "rename", (void*)&renameHook);
    } else {
        auto* rel = static_cast<ElfW(Rel)*>(jmprel);
        patchReloc(base, info->dlpi_name, rel, relCount, symtab, strtab,
                   "fopen", (void*)&fopenHook);
        patchReloc(base, info->dlpi_name, rel, relCount, symtab, strtab,
                   "rename", (void*)&renameHook);
    }
    return 0;
}

} // namespace

extern "C" JNIEXPORT void JNICALL
Java_com_nkhook_android_LauncherFix_setDataPaths(JNIEnv* env, jclass,
                                                 jstring gameDir, jstring ourDir) {
    const char* g = env->GetStringUTFChars(gameDir, nullptr);
    const char* o = env->GetStringUTFChars(ourDir, nullptr);
    g_gameDataDir = g ? g : "";
    g_ourDataDir = o ? o : "";
    if (g) env->ReleaseStringUTFChars(gameDir, g);
    if (o) env->ReleaseStringUTFChars(ourDir, o);
}

extern "C" JNIEXPORT void JNICALL
Java_com_nkhook_android_LauncherFix_performPatches(JNIEnv*, jclass) {
    if (g_patched) return;
    g_realFopen = &fopen;
    g_realRename = &rename;
    dl_iterate_phdr(onPhdr, nullptr);
    g_patched = true;
}
