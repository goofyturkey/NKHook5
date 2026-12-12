package com.nkhook.android

import android.app.Activity
import android.app.AlertDialog
import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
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

    private const val REQ_WRITE_STORAGE = 4701

    /** Set while a save is waiting for the storage permission to be answered. */
    @Volatile
    private var pendingSave: File? = null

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
     * Save from an activity: on API <= 28 this asks for
     * `WRITE_EXTERNAL_STORAGE` first and finishes the save when it is granted.
     *
     * The permission is a runtime one on API 23+, so a manifest entry alone is
     * not enough — without the request the write fails with EACCES and the user
     * just sees "Could not save", which is exactly the bug this fixes.
     */
    fun saveToDownloads(activity: Activity, file: File) {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.Q &&
            activity.checkSelfPermission(android.Manifest.permission.WRITE_EXTERNAL_STORAGE) !=
            PackageManager.PERMISSION_GRANTED
        ) {
            pendingSave = file
            activity.requestPermissions(
                arrayOf(android.Manifest.permission.WRITE_EXTERNAL_STORAGE),
                REQ_WRITE_STORAGE
            )
            Toast.makeText(
                activity, "Allow storage access to save to Downloads", Toast.LENGTH_SHORT
            ).show()
            return
        }
        report(activity, write(activity, file), "log")
    }

    /** Called from the host activity's `onRequestPermissionsResult`. */
    fun handlePermissionResult(
        activity: Activity,
        requestCode: Int,
        grantResults: IntArray
    ): Boolean {
        if (requestCode != REQ_WRITE_STORAGE) return false
        val file = pendingSave
        pendingSave = null
        if (file == null) return true
        val granted = grantResults.isNotEmpty() &&
            grantResults[0] == PackageManager.PERMISSION_GRANTED
        if (!granted) {
            Toast.makeText(
                activity, "Storage permission denied — not saved", Toast.LENGTH_LONG
            ).show()
            return true
        }
        report(activity, write(activity, file), "log")
        return true
    }

    private fun report(context: Context, ok: Boolean, what: String) {
        Toast.makeText(
            context,
            if (ok) "Saved to Downloads" else "Could not save the $what",
            Toast.LENGTH_LONG
        ).show()
    }

    /**
     * Write the log into the shared Downloads collection so it can be pulled
     * off the device with any file manager or over MTP. On API 29+ this goes
     * through MediaStore and needs no permission; before that it writes
     * straight into the public Downloads directory, which needs
     * WRITE_EXTERNAL_STORAGE (requested by [saveToDownloads]).
     */
    fun saveToDownloads(context: Context, file: File): Boolean = write(context, file)

    private fun write(context: Context, file: File): Boolean {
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
