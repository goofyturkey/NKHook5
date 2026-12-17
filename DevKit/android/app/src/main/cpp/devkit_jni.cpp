// JNI bridge between the Kotlin DevKit UI (com.nkhook.devkit) and the shared
// C++ feature core. Mirrors DevKit/Gui/Gui.cpp: the feature set registered in
// DevKit/main.cpp (minus Launch Game), Logger::SetSink -> onLog, and
// DevKit::Prompt::SetHandlers -> promptStr / promptYesNo.
//
// The Kotlin side runs features on a plain worker thread, so every callback
// here happens on a Java thread with a valid JNIEnv — no AttachCurrentThread.

#include <jni.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include "FeatureMgr.h"
#include "Features/CreateMod.h"
#include "Features/Package.h"
#include "Features/RunMerge.h"
#include "Features/Setup.h"
#include "Features/SplitSprite.h"
#include "Features/UpdateMod.h"
#include "Logging/Logger.h"
#include "Util/Prompt.h"

using namespace Common;
using namespace Common::Logging;
using namespace DevKit;

namespace {

JavaVM* g_vm = nullptr;
jclass g_nativeClass = nullptr;
jmethodID g_onLog = nullptr;
jmethodID g_askStr = nullptr;
jmethodID g_askYN = nullptr;
bool g_initialized = false;

JNIEnv* Env()
{
    if (!g_vm) {
        return nullptr;
    }
    JNIEnv* env = nullptr;
    if (g_vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
        return nullptr;
    }
    return env;
}

std::string JstrToString(JNIEnv* env, jstring str)
{
    if (!str) {
        return {};
    }
    const char* chars = env->GetStringUTFChars(str, nullptr);
    std::string out = chars ? chars : "";
    if (chars) {
        env->ReleaseStringUTFChars(str, chars);
    }
    return out;
}

// DevKit::Prompt::AskStr handler: hand the question to the UI thread and
// block this (worker) thread until the dialog answers. "" = cancelled.
std::string AndroidAskStr(const std::string& question)
{
    JNIEnv* env = Env();
    if (!env || !g_nativeClass || !g_askStr) {
        return {};
    }
    jstring jq = env->NewStringUTF(question.c_str());
    auto ja = (jstring)env->CallStaticObjectMethod(g_nativeClass, g_askStr, jq);
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
    }
    std::string answer = JstrToString(env, ja);
    if (jq) {
        env->DeleteLocalRef(jq);
    }
    if (ja) {
        env->DeleteLocalRef(ja);
    }
    return answer;
}

// DevKit::Prompt::AskYN handler (mirrors Win32's Yes/No box).
bool AndroidAskYN(const std::string& question)
{
    JNIEnv* env = Env();
    if (!env || !g_nativeClass || !g_askYN) {
        return false;
    }
    jstring jq = env->NewStringUTF(question.c_str());
    jboolean yes = env->CallStaticBooleanMethod(g_nativeClass, g_askYN, jq);
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
    }
    if (jq) {
        env->DeleteLocalRef(jq);
    }
    return yes == JNI_TRUE;
}

} // namespace

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void*)
{
    g_vm = vm;
    return JNI_VERSION_1_6;
}

// Chdir to the app-writable working directory and register the feature set.
// Idempotent: safe to call again after a configuration change.
extern "C" JNIEXPORT void JNICALL
Java_com_nkhook_devkit_DevKitNative_nativeInit(JNIEnv* env, jobject, jstring workDir)
{
    if (g_initialized) {
        return;
    }

    // DevKit is CWD-relative (mods, Projects, settings.json), and the
    // process starts at "/", so move to the directory the UI hands us.
    const std::string dir = JstrToString(env, workDir);
    if (!dir.empty()) {
        std::error_code ec;
        std::filesystem::current_path(dir, ec);
    }

    jclass cls = env->FindClass("com/nkhook/devkit/DevKitNative");
    if (cls) {
        g_nativeClass = (jclass)env->NewGlobalRef(cls);
        g_onLog = env->GetStaticMethodID(g_nativeClass, "onLog", "(ILjava/lang/String;)V");
        g_askStr = env->GetStaticMethodID(g_nativeClass, "promptStr", "(Ljava/lang/String;)Ljava/lang/String;");
        g_askYN = env->GetStaticMethodID(g_nativeClass, "promptYesNo", "(Ljava/lang/String;)Z");
        env->DeleteLocalRef(cls);
    }

    // Same registrations as DevKit/main.cpp (RunMod is commented out even
    // on Windows; Launch Game lives in the Win32 GUI itself, so Android
    // simply has no button for it).
    FeatureMgr::RegisterFeature(new Features::Setup());
    FeatureMgr::RegisterFeature(new Features::CreateMod());
    FeatureMgr::RegisterFeature(new Features::UpdateMod());
    FeatureMgr::RegisterFeature(new Features::RunMerge());
    FeatureMgr::RegisterFeature(new Features::Package());
    FeatureMgr::RegisterFeature(new Features::SplitSprite());

    Prompt::SetHandlers(AndroidAskStr, AndroidAskYN);

    // Logger sink -> Kotlin onLog, same role as Gui.cpp's AppendLog sink.
    Logger::SetSink([](Logger::LogLevel level, const std::string& message) {
        JNIEnv* env = Env();
        if (!env || !g_nativeClass || !g_onLog) {
            return;
        }
        jstring jm = env->NewStringUTF(message.c_str());
        env->CallStaticVoidMethod(g_nativeClass, g_onLog, (jint)level, jm);
        if (env->ExceptionCheck()) {
            env->ExceptionDescribe();
            env->ExceptionClear();
        }
        if (jm) {
            env->DeleteLocalRef(jm);
        }
    });

    g_initialized = true;
}

// Sorted mod directory names: subdirectories of the working directory that
// contain a modinfo.json (same rule as Gui.cpp's RefreshMods).
extern "C" JNIEXPORT jobjectArray JNICALL
Java_com_nkhook_devkit_DevKitNative_nativeListMods(JNIEnv* env, jobject)
{
    std::vector<std::string> mods;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(std::filesystem::current_path(), ec)) {
        std::error_code entryEc;
        if (!entry.is_directory(entryEc)) {
            continue;
        }
        if (!std::filesystem::exists(entry.path() / "modinfo.json", entryEc)) {
            continue;
        }
        mods.push_back(entry.path().filename().string());
    }
    std::sort(mods.begin(), mods.end());

    jclass strCls = env->FindClass("java/lang/String");
    jobjectArray arr = env->NewObjectArray((jsize)mods.size(), strCls, nullptr);
    for (jsize i = 0; i < (jsize)mods.size(); i++) {
        jstring js = env->NewStringUTF(mods[i].c_str());
        env->SetObjectArrayElement(arr, i, js);
        env->DeleteLocalRef(js);
    }
    if (strCls) {
        env->DeleteLocalRef(strCls);
    }
    return arr;
}

// Runs a feature synchronously on the calling thread. Returns null on
// success, or the failure message (feature missing / threw) — the Kotlin
// worker logs it like Win32's catch block does.
extern "C" JNIEXPORT jstring JNICALL
Java_com_nkhook_devkit_DevKitNative_nativeRunFeature(JNIEnv* env, jobject, jstring name, jobjectArray jargs)
{
    const std::string featureName = JstrToString(env, name);
    Features::Feature* feature = FeatureMgr::FindByName(featureName);
    if (!feature) {
        return env->NewStringUTF("This feature is not available in this build");
    }

    std::vector<std::string> args;
    if (jargs) {
        const jsize n = env->GetArrayLength(jargs);
        for (jsize i = 0; i < n; i++) {
            auto ja = (jstring)env->GetObjectArrayElement(jargs, i);
            args.push_back(JstrToString(env, ja));
            if (ja) {
                env->DeleteLocalRef(ja);
            }
        }
    }

    try {
        feature->Run(args);
    }
    catch (const std::exception& ex) {
        const std::string msg = std::string("Feature failed: ") + ex.what();
        return env->NewStringUTF(msg.c_str());
    }
    catch (...) {
        return env->NewStringUTF("Feature failed with an unknown error");
    }
    return nullptr;
}
