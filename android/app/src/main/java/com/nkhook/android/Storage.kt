package com.nkhook.android

import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.Build
import android.os.Environment
import android.provider.Settings
import java.io.File

/**
 * Where the game's save files live.
 *
 * The engine asks the activity for a storage path (`getInternalStoragePath`,
 * `getSaveDirectory`, `getStorageDirectory`, `getDataDirectory`) and then writes
 * its saves there with `fopen()`. Internal storage works but is invisible to
 * the user, so progress is lost on a reinstall or when moving to a new device.
 *
 * The default is therefore a folder at the top level of shared storage --
 * `/storage/emulated/0/NKHook5`, a sibling of `Download` -- which a file
 * manager can reach and which survives a reinstall of the launcher. Each game
 * gets its own subfolder inside it (`NKHook5/Bloons TD 5`,
 * `NKHook5/Bloons Monkey City`), so two rehosted games keep separate progress
 * and separate mod lists.
 *
 * That folder is only writable when the app holds *All files access*
 * (`MANAGE_EXTERNAL_STORAGE`) on Android 11+, or `WRITE_EXTERNAL_STORAGE` on
 * Android 10 and older. Without it the save root falls back to the app's own
 * external files dir, which needs no permission but is wiped on uninstall.
 * The launcher UI says which one is in use and offers the grant.
 */
object Storage {

    /** Top-level folder in shared storage, next to `Download`. */
    const val ROOT_DIR_NAME = "NKHook5"

    /** Name of the probe file used to test writability. */
    private const val PROBE_NAME = ".nkhook5-write-test"

    @Volatile
    private var cachedBase: File? = null

    @Volatile
    private var cachedIsPublic = false

    /**
     * `/storage/emulated/0/NKHook5`, whether or not it is writable yet. Used to
     * show the user where saves *would* go, and by [grantIntent].
     */
    @Suppress("DEPRECATION")
    fun publicRoot(): File {
        val base = Environment.getExternalStorageDirectory()
            ?: File("/storage/emulated/0")
        return File(base, ROOT_DIR_NAME)
    }

    /**
     * True when [publicRoot] can actually be created and written. This is the
     * only check that matters: it is a real `mkdirs()` + write + delete, so it
     * reflects what the game's `fopen()` will be allowed to do.
     */
    fun isPublicRootUsable(): Boolean = try {
        val root = publicRoot()
        if ((!root.exists() && !root.mkdirs()) || !root.isDirectory) {
            false
        } else {
            val probe = File(root, PROBE_NAME)
            try {
                probe.outputStream().use { it.write(1) }
                probe.delete()
                true
            } catch (e: Exception) {
                false
            }
        }
    } catch (e: Exception) {
        false
    }

    /**
     * The NKHook5 folder itself (or, when shared storage is not writable, the
     * app's own external files dir) -- the parent every game's save folder
     * lives in. Cached, because the engine asks for its path repeatedly and
     * each call would otherwise write a probe file. [refresh] drops the cache
     * (the launcher calls it in `onResume`, so a grant made in Settings is
     * picked up when the user comes back).
     */
    fun baseRoot(context: Context): File {
        cachedBase?.let { return it }
        val root = if (isPublicRootUsable()) {
            publicRoot()
        } else {
            val ext = context.getExternalFilesDir(null)
            if (ext != null && (ext.exists() || ext.mkdirs())) ext else context.filesDir
        }
        cachedIsPublic = root.absolutePath == publicRoot().absolutePath
        cachedBase = root
        return root
    }

    /**
     * The directory [game] keeps its saves in:
     * `<NKHook5>/<game.saveDirName>` in shared storage, or the same subfolder of
     * the app's external files dir when shared storage is not writable.
     *
     * Each rehosted game gets its own folder, so two games' progress never
     * shares a directory. The folder is created if needed -- the engine writes
     * straight into it with `fopen()` and does not make parents.
     */
    fun saveRoot(context: Context, game: Constants.Game): File {
        val dir = File(baseRoot(context), game.saveDirName)
        if (!dir.exists() && !dir.mkdirs()) {
            NKLog.w("NKHook5Launcher", "could not create ${dir.absolutePath}")
        }
        return dir
    }

    fun refresh() {
        cachedBase = null
        cachedIsPublic = false
    }

    /** True when the save root is the shared-storage folder rather than the fallback. */
    fun usingPublicRoot(): Boolean = cachedIsPublic

    /**
     * Every directory mods are read from for [game], in priority order.
     *
     * The first entry is `<game's save folder>/Mods`, so mods sit next to that
     * game's saves. After it come the pre-split locations -- `<NKHook5>/Mods`
     * and `<external files dir>/Mods` -- which both games shared before saves
     * and mods were separated; they are still scanned so a mod already dropped
     * there keeps loading. [ModsRepository] deduplicates by file name, so the
     * per-game copy wins.
     */
    fun modsDirs(context: Context, game: Constants.Game): List<File> {
        val out = mutableListOf<File>()
        val seen = mutableSetOf<String>()
        // Per-game first, then the pre-split shared folders. When shared
        // storage is not writable baseRoot() *is* the external files dir, so
        // the legacy entries can collide with each other -- hence the dedup.
        val candidates = mutableListOf(
            File(saveRoot(context, game), Constants.MODS_DIRNAME),
            File(baseRoot(context), Constants.MODS_DIRNAME)
        )
        context.getExternalFilesDir(null)?.let {
            candidates.add(File(it, Constants.MODS_DIRNAME))
        }
        for (f in candidates) {
            if (seen.add(f.absolutePath)) out.add(f)
        }
        return out
    }

    /**
     * Intent that opens the screen where the user grants the access shared
     * storage needs. On Android 10 and older this is a runtime permission
     * request instead, which the caller makes with `requestPermissions`.
     */
    fun grantIntent(context: Context): Intent? {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R) return null
        val pkg = Uri.parse("package:" + context.packageName)
        val appSpecific = Intent(
            Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION, pkg
        )
        return if (appSpecific.resolveActivity(context.packageManager) != null) {
            appSpecific
        } else {
            Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION)
        }
    }
}
