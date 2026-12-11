package com.nkhook.android

import android.util.Log

/**
 * Logs to logcat *and* to the native file log.
 *
 * The Java half of the loader (library loading, asset-manager reflection) runs
 * before `NKHook.configure()`, so its diagnostics would otherwise only reach
 * logcat -- and a crash in that window is exactly what we need to see.
 */
object NKLog {
    private fun write(level: Char, tag: String, msg: String) {
        when (level) {
            'd' -> Log.d(tag, msg)
            'w' -> Log.w(tag, msg)
            'e' -> Log.e(tag, msg)
            else -> Log.i(tag, msg)
        }
        try {
            NKHook.log("$level $tag: $msg")
        } catch (_: Throwable) {
            // The native library is not loaded yet, or is already gone.
        }
    }

    fun d(tag: String, msg: String) = write('d', tag, msg)
    fun i(tag: String, msg: String) = write('i', tag, msg)
    fun w(tag: String, msg: String) = write('w', tag, msg)
    fun e(tag: String, msg: String) = write('e', tag, msg)

    fun w(tag: String, msg: String, t: Throwable) {
        write('w', tag, "$msg: $t")
        for (el in t.stackTrace.take(12)) write('w', tag, "    at $el")
    }

    /** `Throwable` variant, so a stack trace lands in the file too. */
    fun e(tag: String, msg: String, t: Throwable) {
        write('e', tag, "$msg: $t")
        for (el in t.stackTrace.take(12)) write('e', tag, "    at $el")
    }
}
