#pragma once
// log.hpp -- logcat + file logging for the Android port.
//
// The Windows loader prints to a console. On Android the only useful sink is
// logcat, so every diagnostic goes through __android_log_print. A native crash
// kills the process, and logcat is not always reachable (no cable, no adb), so
// the same lines are also appended to a file the launcher can display. The file
// sink is a raw descriptor written with write(2), which makes it usable from a
// signal handler as well.

#include <android/log.h>
#include <cstdarg>
#include <cstdio>

#define NKH_TAG "NKHook5"

namespace nkhook {

// Start appending every diagnostic to `path`. Pass nullptr/empty to stop. The
// file is truncated on open and flushed per line, so the tail survives a crash.
void set_log_file(const char* path);

// Format and emit one line to logcat and to the file sink (if any).
void log_emit(int level, const char* fmt, ...) __attribute__((format(printf, 2, 3)));

// Async-signal-safe append (write(2) only). Used by the crash handler.
void crash_log(const char* line);

// Path of the open log file, or empty. Read by the crash handler to describe
// where the report went.
const char* log_file_path();

// Fallback used by the crash handler when set_log_file() was never called or
// failed: derive the package name from /proc/self/cmdline and open the log in
// the app's external files dir. Returns true if that produced an open file.
bool set_default_log_file();

} // namespace nkhook

#define NKH_LOGD(...) ::nkhook::log_emit(ANDROID_LOG_DEBUG, __VA_ARGS__)
#define NKH_LOGI(...) ::nkhook::log_emit(ANDROID_LOG_INFO, __VA_ARGS__)
#define NKH_LOGW(...) ::nkhook::log_emit(ANDROID_LOG_WARN, __VA_ARGS__)
#define NKH_LOGE(...) ::nkhook::log_emit(ANDROID_LOG_ERROR, __VA_ARGS__)

// Printf-style helpers used by the ported Common code.
namespace nkhook {
inline void log_debug(const char* fmt, ...) {
    va_list ap; va_start(ap, fmt);
    char buf[1024];
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    nkhook::log_emit(ANDROID_LOG_DEBUG, "%s", buf);
}
inline void log_info(const char* fmt, ...) {
    va_list ap; va_start(ap, fmt);
    char buf[1024];
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    nkhook::log_emit(ANDROID_LOG_INFO, "%s", buf);
}
inline void log_warn(const char* fmt, ...) {
    va_list ap; va_start(ap, fmt);
    char buf[1024];
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    nkhook::log_emit(ANDROID_LOG_WARN, "%s", buf);
}
inline void log_error(const char* fmt, ...) {
    va_list ap; va_start(ap, fmt);
    char buf[1024];
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    nkhook::log_emit(ANDROID_LOG_ERROR, "%s", buf);
}
} // namespace nkhook
