package com.nkhook.android

import android.content.Context
import java.io.File
import java.io.FileWriter

/**
 * Plain-Java timeline, written next to the native log.
 *
 * The native log only exists once libnkhook.so is loaded and every NKHook.log
 * call succeeds. When the process dies before either is true that log is empty
 * (or holds a single line), and the only evidence left is this file, which
 * needs nothing but the framework. Every startup step calls [log]; together the
 * two files show how far the launch got and exactly where it stopped.
 *
 * Deliberately avoids android.util.Log and the NKHook JNI bridge: this must
 * work in the window where those are unavailable.
 */
object JavaTrace {
    private const val FILE = "nkhook5-trace.txt"

    @Volatile
    private var started = false
    private var file: File? = null

    /** Start (and on the first call in this process, reset) the trace. */
    fun start(context: Context) {
        if (!started) {
            started = true
            runCatching { file(context).delete() }
        }
        if (file == null) {
            val dir = context.getExternalFilesDir(null) ?: context.filesDir
            file = File(dir, FILE)
        }
    }

    fun log(msg: String) {
        val f = file ?: return
        try {
            FileWriter(f, true).use { w ->
                w.append(System.currentTimeMillis().toString())
                w.append("  ")
                w.append(msg)
                w.append('\n')
            }
        } catch (_: Throwable) {
            // Tracing must never take the launch down.
        }
    }

    fun file(context: Context): File {
        val dir = context.getExternalFilesDir(null) ?: context.filesDir
        return File(dir, FILE)
    }
}
