// crash.cpp -- native crash reporter.
//
// The loader runs inside the game process, so a fault in a hook takes the whole
// game down with no stack trace anywhere the user can reach. This installs a
// handler for the fatal signals that records, to the log file:
//
//   * the signal and the faulting address (siginfo->si_addr),
//   * the program counter and link register, both absolute and as offsets into
//     whichever loaded module they fall in (so `libnative.so + 0x1234` is
//     directly comparable with the address table in signatures.hpp).
//
//   * a backtrace, resolved the same way (the unwinder, not bionic's
//     backtrace(), which is only declared from API 30 while __ANDROID_API__ is
//     the *build* level -- minSdk 24 -- so it would compile out everywhere).
//
// Everything here is async-signal-safe: write(2) and dladdr(3) only (the
// unwinder walks tables, it does not allocate). The handler then restores the
// default disposition and re-raises, so the process still dies the way Android
// expects (the tombstone is still produced).

#include <dlfcn.h>
#include <fcntl.h>
#include <signal.h>
#include <ucontext.h>
#include <unistd.h>
#include <unwind.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "../log.hpp"
#include "loader.hpp"

namespace {

constexpr int kMaxFrames = 40;

// Describe one address as `module + 0xoff` (or a bare pointer when it is not
// inside any loaded module).
void describe(char* out, std::size_t outLen, std::uintptr_t addr) {
    if (!addr) {
        std::snprintf(out, outLen, "null");
        return;
    }
    Dl_info info;
    if (dladdr(reinterpret_cast<void*>(addr), &info) && info.dli_fname) {
        const char* base = std::strrchr(info.dli_fname, '/');
        base = base ? base + 1 : info.dli_fname;
        std::snprintf(out, outLen, "%s+0x%lx", base,
                      static_cast<unsigned long>(addr -
                          reinterpret_cast<std::uintptr_t>(info.dli_fbase)));
    } else {
        std::snprintf(out, outLen, "%p", reinterpret_cast<void*>(addr));
    }
}

struct BacktraceArgs {
    void* frames[kMaxFrames];
    int count = 0;
};

_Unwind_Reason_Code collectFrame(_Unwind_Context* ctx, void* rawArgs) {
    auto* args = static_cast<BacktraceArgs*>(rawArgs);
    if (args->count >= kMaxFrames) return _URC_END_OF_STACK;
    args->frames[args->count++] =
        reinterpret_cast<void*>(static_cast<std::uintptr_t>(_Unwind_GetIP(ctx)));
    return _URC_NO_REASON;
}

// Append the library part of /proc/self/maps. Which modules are mapped at the
// moment of the fault is often the fastest way to place it: a report without
// libnative.so is a fault in the rehost/setup, one with it is a fault in the
// game or in a hook. open/read/write only, so it is safe in a signal handler.
void dumpModules() {
    int fd = ::open("/proc/self/maps", O_RDONLY);
    if (fd < 0) return;

    char buf[4096];
    char line[320];
    std::size_t lineLen = 0;
    int lines = 0;
    for (;;) {
        ssize_t n = ::read(fd, buf, sizeof(buf));
        if (n <= 0) break;
        for (ssize_t i = 0; i < n; ++i) {
            char c = buf[i];
            if (c == '\n') {
                line[lineLen] = 0;
                if (lines < 160 && std::strstr(line, ".so")) {
                    ++lines;
                    nkhook::crash_log(line);
                }
                lineLen = 0;
            } else if (lineLen + 1 < sizeof(line)) {
                line[lineLen++] = c;
            }
        }
    }
    if (lineLen) {
        line[lineLen] = 0;
        if (lines < 160 && std::strstr(line, ".so")) nkhook::crash_log(line);
    }
    ::close(fd);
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

    // si_code distinguishes an abort raised by abort() (SI_TKILL) from a fatal
    // signal delivered by another route, and si_pid/si_uid say who sent it.
    std::snprintf(line, sizeof(line),
                  "=== CRASH %s: fault=%p pc=%s lr=%s sp=%p si_code=%d pid=%d uid=%d ===",
                  name, reinterpret_cast<void*>(fault), pcDesc, lrDesc,
                  reinterpret_cast<void*>(sp), si ? si->si_code : -1,
                  si ? si->si_pid : -1, si ? si->si_uid : -1);
    nkhook::crash_log(line);

    BacktraceArgs bt;
    _Unwind_Backtrace(collectFrame, &bt);
    for (int i = 0; i < bt.count; ++i) {
        char desc[160];
        describe(desc, sizeof(desc),
                 reinterpret_cast<std::uintptr_t>(bt.frames[i]));
        std::snprintf(line, sizeof(line), "    #%02d %s", i, desc);
        nkhook::crash_log(line);
    }
    // The file hooks are the usual suspects: dump what the last calls returned
    // before describing the mapping.
    nkhook::dumpRecentFileCalls();

    nkhook::crash_log("=== mapped libraries ===");
    dumpModules();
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
