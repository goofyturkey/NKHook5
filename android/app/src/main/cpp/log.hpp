#pragma once
// log.hpp -- logcat logging for the Android port.
//
// The Windows loader prints to a console. On Android the only useful sink is
// logcat, so every diagnostic goes through __android_log_print. The launcher
// app has a log viewer that reads the same tag.

#include <android/log.h>
#include <cstdarg>
#include <cstdio>

#define NKH_TAG "NKHook5"

#define NKH_LOGD(...) __android_log_print(ANDROID_LOG_DEBUG, NKH_TAG, __VA_ARGS__)
#define NKH_LOGI(...) __android_log_print(ANDROID_LOG_INFO, NKH_TAG, __VA_ARGS__)
#define NKH_LOGW(...) __android_log_print(ANDROID_LOG_WARN, NKH_TAG, __VA_ARGS__)
#define NKH_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, NKH_TAG, __VA_ARGS__)

// Printf-style helpers used by the ported Common code.
namespace nkhook {
inline void log_debug(const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    __android_log_print(ANDROID_LOG_DEBUG, NKH_TAG, "%s", buf);
}
inline void log_info(const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    __android_log_print(ANDROID_LOG_INFO, NKH_TAG, "%s", buf);
}
inline void log_warn(const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    __android_log_print(ANDROID_LOG_WARN, NKH_TAG, "%s", buf);
}
inline void log_error(const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    __android_log_print(ANDROID_LOG_ERROR, NKH_TAG, "%s", buf);
}
} // namespace nkhook
