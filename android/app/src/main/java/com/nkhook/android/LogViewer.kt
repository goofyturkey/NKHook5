package com.nkhook.android

import android.app.AlertDialog
import android.content.Context
import android.text.method.ScrollingMovementMethod
import android.widget.TextView
import java.io.File

/**
 * Shows the native loader's log file in a dialog.
 *
 * The loader runs inside the game process and its diagnostics go to a file
 * (see NKHook.setLogPath) precisely so they survive a native crash. This is the
 * only way to read them without a cable.
 */
object LogViewer {
    fun show(context: Context, file: File, title: String = "NKHook5 log") {
        val text = try {
            if (file.exists()) file.readText() else "(no log file)"
        } catch (e: Exception) {
            "(could not read log: ${e.message})"
        }
        val view = TextView(context).apply {
            this.text = if (text.length > 20_000) text.takeLast(20_000) else text
            textSize = 10f
            typeface = android.graphics.Typeface.MONOSPACE
            movementMethod = ScrollingMovementMethod()
            setPadding(24, 16, 24, 16)
        }
        AlertDialog.Builder(context)
            .setTitle(title)
            .setView(view)
            .setPositiveButton("Close", null)
            .show()
    }
}
