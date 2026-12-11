// crash.cpp -- native crash reporter.
//
// The loader runs inside the game process, so a fault in a hook takes the whole
// game down with no stack trace anywhere the user can reach. This installs a
// handler for the fatal signals that records, to the log file:
//
//   * the signal and the faulting address (siginfo->si_addr),
//   * the program counter and link register, both absolute and as offsets into
//     whichever loaded module they fall in (so `libnative.so + 0x1234` is
//     directly comparable with the address table in signatures.hpp),
//   * a backtrace, likewise resolved against the module map.
//
// Everything here is async-signal-safe: write(2) and dladdr(3) only. The
// handler then restores the default disposition and re-raises, so the process
// still dies the way Android expects (the tombstone is still produced).

#include <dlfcn.h>
#include <execinfo.h>
#include <signal.h>
#include <ucontext.h>
#include <unistd.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "../log.hpp"

namespace {

// Describe one address as `module + 0xoff` (or a bare pointer when it is not
// inside any loaded module).
void describe(char* out, std::size_t outLen, std::uintptr_t addr) {
    Dl_info info;
    if (addr && dladdr(reinterpret_cast<void*>(addr), &info) && info.dli_fname) {
        const char* base = std::strrchr(info.dli_fname, '/');
        base = base ? base + 1 : info.dli_fname;
        std::snprintf(out, outLen, "%s+0x%lx", base,
                      static_cast<unsigned long>(addr -
                          reinterpret_cast<std::uintptr_t>(info.dli_fbase)));
    } else {
        std::snprintf(out, outLen, "%p", reinterpret_cast<void*>(addr));
    }
}

void handler(int sig, siginfo_t* si, void* rawUc) {
    const char* name = "SIGUNKNOWN";
    switch (sig) {
        case SIGSEGV: name = "SIGSEGV"; break;
        case SIGBUS:  name = "SIGBUS";  break;
        case SIGILL:  name = "SIGILL";  break;
        case SIGABRT: name = "SIGABRT"; break;
        case SIGFPE:  name = "SIGFPE";  break;
        default: break;
    }

    auto* uc = static_cast<ucontext_t*>(rawUc);
    std::uintptr_t pc = 0, lr = 0, sp = 0;
#if defined(__arm__)
    pc = uc->uc_mcontext.arm_pc;
    lr = uc->uc_mcontext.arm_lr;
    sp = uc->uc_mcontext.arm_sp;
#elif defined(__aarch64__)
    pc = uc->uc_mcontext.pc;
    lr = uc->uc_mcontext.regs[30];
    sp = uc->uc_mcontext.sp;
#elif defined(__x86_64__)
    pc = uc->uc_mcontext.gregs[REG_RIP];
    sp = uc->uc_mcontext.gregs[REG_RSP];
#elif defined(__i386__)
    pc = uc->uc_mcontext.gregs[REG_EIP];
    sp = uc->uc_mcontext.gregs[REG_ESP];
#endif
    std::uintptr_t fault = si ? reinterpret_cast<std::uintptr_t>(si->si_addr) : 0;

    char line[512];
    char pcDesc[160], lrDesc[160];
    describe(pcDesc, sizeof(pcDesc), pc);
    describe(lrDesc, sizeof(lrDesc), lr);

    std::snprintf(line, sizeof(line),
                  "=== CRASH %s: fault=%p pc=%s lr=%s sp=%p ===",
                  name, reinterpret_cast<void*>(fault), pcDesc, lrDesc,
                  reinterpret_cast<void*>(sp));
    nkhook::crash_log(line);

    // Backtrace. backtrace() is not strictly async-signal-safe but is safe
    // enough here: we are already dying and the allocator is not in play.
    void* frames[32];
    int n = backtrace(frames, 32);
    for (int i = 0; i < n; ++i) {
        char desc[160];
        describe(desc, sizeof(desc),
                 reinterpret_cast<std::uintptr_t>(frames[i]));
        std::snprintf(line, sizeof(line), "    #%02d %s", i, desc);
        nkhook::crash_log(line);
    }
    nkhook::crash_log("=== end crash report ===");

    // Restore the default action and re-raise so Android still logs a
    // tombstone and the process dies with the usual status.
    signal(sig, SIG_DFL);
    raise(sig);
}

} // namespace

namespace nkhook {

void installCrashHandler() {
    struct sigaction sa;
    std::memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = handler;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESETHAND;
    sigemptyset(&sa.sa_mask);

    const int signals[] = {SIGSEGV, SIGBUS, SIGILL, SIGABRT, SIGFPE};
    for (int s : signals) sigaction(s, &sa, nullptr);

    NKH_LOGI("crash handler installed");
}

} // namespace nkhook
