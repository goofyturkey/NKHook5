package com.nkhook.devkit

import android.app.AlertDialog
import android.os.Looper
import android.widget.EditText
import java.util.concurrent.CountDownLatch

/**
 * Thin JNI surface over the shared C++ DevKit feature core (libdevkit.so),
 * plus the log sink and prompt callbacks the native side calls back into.
 *
 * This mirrors the Win32 GUI's wiring: Logger::SetSink -> onLog, and
 * DevKit::Prompt::SetHandlers -> promptStr / promptYesNo.
 *
 * The feature worker is a plain Kotlin thread (see MainActivity), so every
 * native callback runs on a Java thread with a valid JNIEnv — no
 * AttachCurrentThread machinery is needed.
 */
object DevKitNative {
    init {
        System.loadLibrary("devkit")
    }

    /** Chdir's native code to [workDir] and registers the feature set. Idempotent. */
    external fun nativeInit(workDir: String)

    /** Sorted names of the mod directories (subdirs of the working dir containing modinfo.json). */
    external fun nativeListMods(): Array<String>

    /**
     * Runs [name] synchronously on the calling thread. Returns null on
     * success or a human-readable error message (feature missing, threw,
     * etc). Must NOT be called on the UI thread: features ask questions
     * through promptStr/promptYesNo, which block until the UI answers.
     */
    external fun nativeRunFeature(name: String, args: Array<String>): String?

    /** Set by MainActivity; used for dialogs and lifecycle safety. */
    var activity: MainActivity? = null

    /** Set by MainActivity; invoked from the native Logger sink. */
    var logListener: ((level: Int, message: String) -> Unit)? = null

    // ------------------------------------------------------------------
    // Callbacks invoked from native code
    // ------------------------------------------------------------------

    /** Called from the native Logger sink (feature worker thread). */
    @JvmStatic
    fun onLog(level: Int, message: String) {
        logListener?.invoke(level, message)
    }

    /**
     * Called from native DevKit::Prompt::AskStr while a feature runs.
     * Blocks the calling (worker) thread until the UI thread answers.
     * Returns "" when the user cancels — same contract as the Win32 GUI.
     */
    @JvmStatic
    fun promptStr(question: String): String {
        val act = activity ?: return ""
        if (Looper.myLooper() == Looper.getMainLooper()) {
            // Defensive: blocking here would deadlock the UI thread.
            return ""
        }
        val latch = CountDownLatch(1)
        var answer = ""
        act.runOnUiThread {
            val input = EditText(act)
            AlertDialog.Builder(act)
                .setTitle(question)
                .setView(input)
                .setPositiveButton("OK") { _, _ ->
                    answer = input.text.toString()
                    latch.countDown()
                }
                .setNegativeButton("Cancel") { _, _ ->
                    answer = ""
                    latch.countDown()
                }
                .setOnCancelListener {
                    answer = ""
                    latch.countDown()
                }
                .show()
        }
        latch.await()
        return answer
    }

    /** Called from native DevKit::Prompt::AskYN while a feature runs. */
    @JvmStatic
    fun promptYesNo(question: String): Boolean {
        val act = activity ?: return false
        if (Looper.myLooper() == Looper.getMainLooper()) {
            return false
        }
        val latch = CountDownLatch(1)
        var answer = false
        act.runOnUiThread {
            AlertDialog.Builder(act)
                .setTitle(question)
                .setPositiveButton("Yes") { _, _ ->
                    answer = true
                    latch.countDown()
                }
                .setNegativeButton("No") { _, _ ->
                    answer = false
                    latch.countDown()
                }
                .setOnCancelListener {
                    answer = false
                    latch.countDown()
                }
                .show()
        }
        latch.await()
        return answer
    }
}
