#include "elf_util.hpp"

#include <dlfcn.h>
#include <elf.h>
#include <link.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>

#include <algorithm>
#include <cstring>
#include <cstdio>

#include "../log.hpp"
#include "signatures.hpp"

namespace nkhook {

namespace {

struct Segment {
    std::uint32_t type = 0;     // p_type
    std::uintptr_t vaddr = 0;   // p_vaddr (runtime addr = base + p_vaddr)
    std::uintptr_t offset = 0;  // p_offset
    std::uintptr_t filesz = 0;  // p_filesz
    std::uintptr_t memsz = 0;   // p_memsz
    std::uint32_t flags = 0;    // p_flags
};

// Program headers of one module, read straight out of its mapped ELF header.
// Section headers are deliberately NOT used: libnative.so is stripped, so
// e_shoff/e_shnum are zero and anything built on them silently finds nothing.
std::vector<Segment> segmentsOf(const ModuleInfo& mod) {
    std::vector<Segment> out;
    auto* eh = reinterpret_cast<const ElfW(Ehdr)*>(mod.base);
    if (memcmp(eh->e_ident, ELFMAG, 4) != 0) return out;
    auto* ph = reinterpret_cast<const ElfW(Phdr)*>(mod.base + eh->e_phoff);
    for (int i = 0; i < eh->e_phnum; ++i) {
        if (ph[i].p_type != PT_LOAD && ph[i].p_type != PT_NOTE) continue;
        Segment s;
        s.type = ph[i].p_type;
        s.vaddr = ph[i].p_vaddr;
        s.offset = ph[i].p_offset;
        s.filesz = ph[i].p_filesz;
        s.memsz = ph[i].p_memsz;
        s.flags = ph[i].p_flags;
        out.push_back(s);
    }
    return out;
}

int onPhdr(dl_phdr_info* info, size_t /*size*/, void* data) {
    auto* out = static_cast<std::vector<ModuleInfo>*>(data);
    ModuleInfo m;
    m.name = info->dlpi_name ? info->dlpi_name : "";
    m.base = info->dlpi_addr;

    std::uintptr_t lo = ~std::uintptr_t(0), hi = 0;
    for (int i = 0; i < info->dlpi_phnum; ++i) {
        const auto& ph = info->dlpi_phdr[i];
        if (ph.p_type != PT_LOAD) continue;
        lo = std::min<std::uintptr_t>(lo, info->dlpi_addr + ph.p_vaddr);
        hi = std::max<std::uintptr_t>(hi, info->dlpi_addr + ph.p_vaddr + ph.p_memsz);
    }
    m.size = (hi > lo) ? (hi - lo) : 0;

    // Resolve the backing file path from /proc/self/maps by matching the base.
    FILE* f = fopen("/proc/self/maps", "r");
    if (f) {
        char line[512];
        while (fgets(line, sizeof(line), f)) {
            unsigned long a = 0, b = 0;
            if (sscanf(line, "%lx-%lx", &a, &b) == 2 &&
                a <= info->dlpi_addr && info->dlpi_addr < b) {
                const char* p = strchr(line, '/');
                if (p) {
                    m.path = p;
                    while (!m.path.empty() &&
                           (m.path.back() == '\n' || m.path.back() == '\r'))
                        m.path.pop_back();
                }
                break;
            }
        }
        fclose(f);
    }
    if (m.name.empty()) m.name = m.path;
    out->push_back(m);
    return 0;
}

} // namespace

std::vector<ModuleInfo> enumerateModules() {
    std::vector<ModuleInfo> out;
    dl_iterate_phdr(onPhdr, &out);
    return out;
}

bool findLibNative(ModuleInfo& out) {
    auto mods = enumerateModules();
    for (auto& m : mods) {
        // The game library is libnative.so; our own hook module is libnkhook.so.
        if (m.name.find("libnative.so") != std::string::npos ||
            m.path.find("libnative.so") != std::string::npos) {
            out = m;
            return true;
        }
    }
    return false;
}

std::string readBuildId(const ModuleInfo& mod) {
    // PT_NOTE is present even in a stripped library; section headers are not.
    for (const auto& seg : segmentsOf(mod)) {
        if (seg.type != PT_NOTE) continue;
        auto* note = reinterpret_cast<const ElfW(Nhdr)*>(mod.base + seg.offset);
        std::size_t remaining = seg.filesz;
        while (remaining >= sizeof(ElfW(Nhdr))) {
            auto* n = note;
            std::size_t nameBytes = (n->n_namesz + 3) & ~std::size_t(3);
            std::size_t descBytes = (n->n_descsz + 3) & ~std::size_t(3);
            std::size_t total = sizeof(ElfW(Nhdr)) + nameBytes + descBytes;
            if (total > remaining) break;
            const auto* desc = reinterpret_cast<const std::uint8_t*>(n + 1) + nameBytes;
            if (n->n_type == NT_GNU_BUILD_ID && n->n_descsz >= 8) {
                char hex[64];
                std::size_t count = n->n_descsz < 20 ? n->n_descsz : 20;
                for (std::size_t j = 0; j < count; ++j)
                    snprintf(hex + j * 2, 3, "%02x", desc[j]);
                return std::string(hex, count * 2);
            }
            note = reinterpret_cast<const ElfW(Nhdr)*>(
                reinterpret_cast<const std::uint8_t*>(n) + total);
            remaining -= total;
        }
    }
    return {};
}

bool verifyLibNative(const ModuleInfo& mod, const sig::GameSig& game) {
    // The mapped span is the PT_LOAD extent, which includes .bss and is
    // therefore larger than the file -- by 0.8 MiB on the 32-bit Monkey City
    // build and 1.5 MiB on its 64-bit one. Only a gross mismatch means "wrong
    // build", so the tolerance scales with the binary (12.5%, 1 MiB floor)
    // rather than being a fixed 1 MiB.
    const std::uintptr_t kMinSlop = 0x100000;  // 1 MiB
    const std::uintptr_t slop =
        std::max(kMinSlop, static_cast<std::uintptr_t>(game.libNativeSize / 8));
    if (mod.size > game.libNativeSize + slop ||
        mod.size + slop < game.libNativeSize) {
        NKH_LOGW("libnative.so mapped span %zu is nowhere near the expected %u "
                 "(wrong game version?)",
                 mod.size, game.libNativeSize);
        return false;
    }
    if (mod.size != game.libNativeSize)
        NKH_LOGI("libnative.so mapped span %zu (file is %u; difference is .bss)",
                 mod.size, game.libNativeSize);

    auto build = readBuildId(mod);
    if (build.empty()) {
        NKH_LOGW("libnative.so has no readable build id; continuing unverified");
        return true;
    }
    // An empty expected value means this ABI has no reference binary recorded
    // (armeabi-v7a today); there is nothing to compare against.
    const char* expected = game.libNativeBuildId;
    const std::size_t expectedLen = std::strlen(expected);
    if (expectedLen == 0) {
        NKH_LOGW("no reference build id for this ABI; continuing unverified "
                 "(build id %s)", build.c_str());
        return true;
    }
    // The recorded build id is a prefix of the full note, so compare prefixes.
    if (build.size() < expectedLen ||
        build.compare(0, expectedLen, expected) != 0) {
        NKH_LOGW("libnative.so build id %s does not start with the expected "
                 "%s (wrong game version?)", build.c_str(), expected);
        return false;
    }
    NKH_LOGI("libnative.so verified (build id %s)", build.c_str());
    return true;
}

// --- PC-relative address materialisation scanner ---------------------------
// AArch64: ADRP Xd, page ; ADD Xd, Xd, #lo  ->  Xd = page(PC) + lo.
// Scans the executable PT_LOAD segments (section headers are gone in a
// stripped library). ARM32 is not implemented -- see the #else branch.
std::uintptr_t findVtableReference(const ModuleInfo& mod, std::uintptr_t vtableRva) {
#if defined(__aarch64__)
    for (const auto& seg : segmentsOf(mod)) {
        if (!(seg.flags & PF_X) || seg.filesz < 8) continue;
        const auto* code = reinterpret_cast<const std::uint32_t*>(mod.base + seg.offset);
        std::size_t count = seg.filesz / 4;
        for (std::size_t j = 0; j + 1 < count; ++j) {
            std::uint32_t a = code[j], b = code[j + 1];
            if ((a & 0x9F000000u) != 0x90000000u) continue;   // ADRP
            if ((b & 0xFF800000u) != 0x91000000u) continue;   // ADD (imm)
            int rd = a & 0x1F;
            int rn = (b >> 5) & 0x1F;
            if (rd != rn) continue;
            long immhi = (a >> 29) & 3;
            long immlo = (a >> 24) & 0x3F;
            long imm = (immlo << 2) | immhi;                  // 21-bit
            if (imm & (1L << 20)) imm -= (1L << 21);
            std::uintptr_t pc = mod.base + seg.vaddr + j * 4;
            long page = (long)(pc & ~std::uintptr_t(0xFFF)) + (imm << 12);
            long add = (b >> 10) & 0xFFF;
            if ((std::uintptr_t)(page + add) == mod.base + vtableRva)
                return pc;
        }
    }
    return 0;
#else
    // ARM32: not implemented. The equivalent references are built with
    // MOVW+MOVT or a PC-relative literal load rather than ADRP+ADD, and the
    // encoding depends on whether the library was built as Thumb-2 or ARM --
    // which cannot be settled without the armeabi-v7a binary. This helper is
    // only used by the not-yet-ported "serve a brand new file" path (see
    // ANDROID_PORT.md §8), so returning 0 degrades that one feature rather
    // than the loader.
    (void)mod;
    (void)vtableRva;
    return 0;
#endif
}

} // namespace nkhook
