// Linker stub for Dobby on armeabi-v7a. See dobby.h in this directory for why
// the real library is not built for 32-bit.
//
// Nothing calls this today: nkhook::start() returns before installing any hook
// when sig::kArchSupported is false. It exists so libnkhook.so links, and so
// that an accidental hook attempt is loud rather than a null-pointer call.

#include "dobby.h"

#include <android/log.h>

int DobbyHook(void *address, void * /*fake_func*/, void ** /*out_origin_func*/) {
    __android_log_print(ANDROID_LOG_ERROR, "NKHook5",
                        "DobbyHook(%p) called on armeabi-v7a, where hooking is "
                        "not built; ignoring", address);
    return -1;
}
