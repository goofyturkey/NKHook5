#ifndef dobby_h
#define dobby_h
// Minimal Dobby interface for the armeabi-v7a build.
//
// Dobby's ARM32 backend does not build: its 2023 refactor (jmpews/Dobby
// a588a0df35) replaced the CodeBuffer assembler backend with CodeMemBuffer and
// migrated the arm64/x64 paths, but left core/assembler/assembler-arm.h and the
// ARM relocation/trampoline sources on the old API -- including a header the
// refactor deleted outright. The files are a mix of pre- and post-refactor
// code, so this is a port rather than a fix, and it cannot be validated
// without a 32-bit device.
//
// The v7a loader never hooks anything anyway (see nkhook/signatures.hpp:
// kArchSupported is false because there is no armeabi-v7a address table), so
// this header exists only to satisfy the linker. If a v7a table is ever added,
// replace the whole directory with a real Dobby build.

#ifdef __cplusplus
extern "C" {
#endif

// Returns 0 on success. Always fails here.
int DobbyHook(void *address, void *fake_func, void **out_origin_func);

#ifdef __cplusplus
}
#endif

#endif // dobby_h
