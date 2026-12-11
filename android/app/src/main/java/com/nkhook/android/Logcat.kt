package com.nkhook.android

import android.content.Context
import java.io.File

/**
 * Best-effort logcat dump.
 *
 * An ART fatal (CheckJNI, `LOG(FATAL)`) prints its reason to logcat and then
 * aborts, so the reason is nowhere in the file log. Whether an app can read
 * the buffer back depends on the platform: logd only hands an unprivileged
 * reader its own UID's lines, and some builds refuse the connection outright.
 * This tries anyway -- when it works, the abort reason lands in a file the
 * launcher can display and save like the others.
 */
object Logcat {
    private const val FILE = "nkhook5-logcat.txt"

    @Volatile
    private var captured = false

    fun file(context: Context): File {
        val dir = context.getExternalFilesDir(null) ?: context.filesDir
        return File(dir, FILE)
    }

    /** Dump the buffer once per process (or again when forced). Never throws. */
    fun capture(context: Context, force: Boolean = false) {
        if (captured && !force) return
        captured = true
        val appContext = context.applicationContext
        Thread {
            val text = try {
                val p = Runtime.getRuntime().exec(
                    arrayOf("logcat", "-d", "-v", "time", "-t", "2000")
                )
                val out = p.inputStream.bufferedReader().readText()
                val err = p.errorStream.bufferedReader().readText()
                p.waitFor()
                if (out.isBlank() && err.isNotBlank()) "logcat failed: $err" else out
            } catch (e: Throwable) {
                "logcat could not be run: $e"
            }
            try {
                file(appContext).writeText(text)
            } catch (_: Throwable) {
                // Nothing useful to do; the file log is the primary evidence.
            }
        }.start()
    }
}
