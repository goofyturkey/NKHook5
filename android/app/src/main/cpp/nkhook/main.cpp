// main.cpp -- JNI entry point for libnkhook.so.
//
// The launcher loads the game's libnative.so first, then this library. Nothing
// is hooked until Java calls NKHook.start(), so the game's own JNI_OnLoad and
// early initialisation run untouched.

#include <jni.h>
#include <android/asset_manager_jni.h>

#include "loader.hpp"
#include "../log.hpp"

#include <string>

static JavaVM* g_vm = nullptr;

JNIEXPORT jint JNI_OnLoad(JavaVM* vm, void* /*reserved*/) {
    g_vm = vm;
    NKH_LOGI("libnkhook.so loaded");
    return JNI_VERSION_1_6;
}

JavaVM* nkhookVm() { return g_vm; }

extern "C" JNIEXPORT void JNICALL
Java_com_nkhook_android_NKHook_configure(JNIEnv* env, jclass /*clazz*/,
                                         jstring modsDir, jstring dataDir,
                                         jobject assetManager) {
    const char* mods = env->GetStringUTFChars(modsDir, nullptr);
    const char* data = env->GetStringUTFChars(dataDir, nullptr);
    std::string modsStr = mods ? mods : "";
    std::string dataStr = data ? data : "";
    if (mods) env->ReleaseStringUTFChars(modsDir, mods);
    if (data) env->ReleaseStringUTFChars(dataDir, data);

    AAssetManager* mgr = assetManager ? AAssetManager_fromJava(env, assetManager) : nullptr;
    nkhook::configure(modsStr, dataStr, mgr);
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_nkhook_android_NKHook_start(JNIEnv* /*env*/, jclass /*clazz*/) {
    return nkhook::start() ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_nkhook_android_NKHook_isStarted(JNIEnv* /*env*/, jclass /*clazz*/) {
    return nkhook::started() ? JNI_TRUE : JNI_FALSE;
}
