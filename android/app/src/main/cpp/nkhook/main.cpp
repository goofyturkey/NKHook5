// main.cpp -- JNI entry point for libnkhook.so.
//
// The launcher loads the game's libnative.so first, then this library. Nothing
// is hooked until Java calls NKHook.start(), so the game's own JNI_OnLoad and
// early initialisation run untouched.

#include <jni.h>
#include <android/asset_manager_jni.h>

#include "loader.hpp"
#include "signatures.hpp"
#include "../log.hpp"

#include <string>

static JavaVM* g_vm = nullptr;

namespace nkhook {
void installCrashHandler();
}

JNIEXPORT jint JNI_OnLoad(JavaVM* vm, void* /*reserved*/) {
    g_vm = vm;
    nkhook::installCrashHandler();
    NKH_LOGI("libnkhook.so loaded");
    return JNI_VERSION_1_6;
}

JavaVM* nkhookVm() { return g_vm; }

extern "C" JNIEXPORT void JNICALL
Java_com_nkhook_android_NKHook_setLogPath(JNIEnv* env, jclass /*clazz*/,
                                          jstring path) {
    const char* p = path ? env->GetStringUTFChars(path, nullptr) : nullptr;
    nkhook::set_log_file(p);
    if (p) env->ReleaseStringUTFChars(path, p);
    NKH_LOGI("file logging started");
}

extern "C" JNIEXPORT void JNICALL
Java_com_nkhook_android_NKHook_setEnabled(JNIEnv* /*env*/, jclass /*clazz*/,
                                          jboolean enabled) {
    nkhook::setEnabled(enabled == JNI_TRUE);
}

/**
 * Mirror a Java-side message into the file log.
 *
 * The Java half of the loader (library loading, asset-manager reflection) runs
 * before the native loader is configured, so its diagnostics would otherwise be
 * logcat-only -- and a crash in exactly that window is the one we most need to
 * see. This is the escape hatch.
 */
extern "C" JNIEXPORT void JNICALL
Java_com_nkhook_android_NKHook_log(JNIEnv* env, jclass /*clazz*/, jstring line) {
    if (!line) return;
    const char* s = env->GetStringUTFChars(line, nullptr);
    if (!s) return;
    NKH_LOGI("%s", s);
    env->ReleaseStringUTFChars(line, s);
}

extern "C" JNIEXPORT void JNICALL
Java_com_nkhook_android_NKHook_configure(JNIEnv* env, jclass /*clazz*/,
                                         jstring modsDir, jstring dataDir,
                                         jobject assetManager, jint gameId) {
    const char* mods = env->GetStringUTFChars(modsDir, nullptr);
    const char* data = env->GetStringUTFChars(dataDir, nullptr);
    std::string modsStr = mods ? mods : "";
    std::string dataStr = data ? data : "";
    if (mods) env->ReleaseStringUTFChars(modsDir, mods);
    if (data) env->ReleaseStringUTFChars(dataDir, data);

    AAssetManager* mgr = assetManager ? AAssetManager_fromJava(env, assetManager) : nullptr;
    nkhook::configure(modsStr, dataStr, mgr,
                      static_cast<nkhook::sig::GameId>(gameId));
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_nkhook_android_NKHook_start(JNIEnv* /*env*/, jclass /*clazz*/) {
    return nkhook::start() ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_nkhook_android_NKHook_isStarted(JNIEnv* /*env*/, jclass /*clazz*/) {
    return nkhook::started() ? JNI_TRUE : JNI_FALSE;
}
