package com.nkhook.android

import android.app.AlertDialog
import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.Build
import android.os.Environment
import android.provider.MediaStore
import android.widget.TextView
import android.widget.Toast
import java.io.File
import java.io.FileOutputStream

/**
 * Shows the native loader's log and gets it out of the app.
 *
 * The loader runs inside the game process and its diagnostics go to a file
 * (see NKHook.setLogPath) precisely so they survive a native crash. Internal
 * storage is not reachable from a file manager or from MTP on current Android,
 * so the log is also mirrored to the app's external files dir, and this dialog
 * offers Copy / Share / Save-to-Downloads.
 */
object LogViewer {

    /** The copy the viewer shows: the tail, which is where a crash lands. */
    private const val MAX_CHARS = 40_000

    fun show(context: Context, file: File, title: String = "NKHook5 log") {
        val text = try {
            if (file.exists()) file.readText() else "(no log file)"
        } catch (e: Exception) {
            "(could not read log: ${e.message})"
        }.let { if (it.length > MAX_CHARS) it.takeLast(MAX_CHARS) else it }

        // setTextIsSelectable gives the standard long-press selection handles
        // and a Copy action; it installs its own scrolling movement method, so
        // the text is wrapped in a ScrollView rather than given one here.
        val view = TextView(context).apply {
            this.text = text
            textSize = 10f
            typeface = android.graphics.Typeface.MONOSPACE
            setTextIsSelectable(true)
            setPadding(24, 16, 24, 16)
        }

        AlertDialog.Builder(context)
            .setTitle(title)
            .setView(android.widget.ScrollView(context).apply { addView(view) })
            .setPositiveButton("Close", null)
            .setNeutralButton("Copy") { _, _ -> copy(context, text) }
            .setNegativeButton("Share") { _, _ -> share(context, text) }
            .show()
    }

    private fun copy(context: Context, text: String) {
        val cm = context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
        cm.setPrimaryClip(ClipData.newPlainText("NKHook5 log", text))
        Toast.makeText(context, "Log copied to the clipboard", Toast.LENGTH_SHORT).show()
    }

    private fun share(context: Context, text: String) {
        val intent = Intent(Intent.ACTION_SEND).apply {
            type = "text/plain"
            putExtra(Intent.EXTRA_TEXT, text)
            putExtra(Intent.EXTRA_SUBJECT, "NKHook5 log")
        }
        context.startActivity(Intent.createChooser(intent, "NKHook5 log"))
    }

    /**
     * Write the log into the shared Downloads collection so it can be pulled
     * off the device with any file manager or over MTP. On API 29+ this goes
     * through MediaStore and needs no permission; before that it needs
     * WRITE_EXTERNAL_STORAGE, which this app does not request, so it reports
     * failure instead of silently doing nothing.
     */
    fun saveToDownloads(context: Context, file: File): Boolean {
        val text = try {
            file.readText()
        } catch (e: Exception) {
            return false
        }
        val name = "nkhook5-${System.currentTimeMillis()}.log"

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            val values = android.content.ContentValues().apply {
                put(MediaStore.MediaColumns.DISPLAY_NAME, name)
                put(MediaStore.MediaColumns.MIME_TYPE, "text/plain")
                put(MediaStore.MediaColumns.RELATIVE_PATH,
                    Environment.DIRECTORY_DOWNLOADS)
            }
            val resolver = context.contentResolver
            val uri: Uri = resolver.insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, values)
                ?: return false
            return try {
                resolver.openOutputStream(uri)?.use { it.write(text.toByteArray()) } != null
            } catch (e: Exception) {
                false
            }
        }

        return try {
            @Suppress("DEPRECATION")
            val downloads = Environment.getExternalStoragePublicDirectory(
                Environment.DIRECTORY_DOWNLOADS
            )
            if (!downloads.exists() && !downloads.mkdirs()) return false
            FileOutputStream(File(downloads, name)).use { it.write(text.toByteArray()) }
            true
        } catch (e: Exception) {
            false
        }
    }
}
