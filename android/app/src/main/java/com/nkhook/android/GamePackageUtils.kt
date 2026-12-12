package com.nkhook.android

import android.annotation.SuppressLint
import android.content.Context
import android.content.pm.ApplicationInfo
import android.content.pm.PackageInfo
import android.content.pm.PackageManager
import android.content.res.AssetManager
import android.os.Build

/**
 * Helpers for reading the installed game's APK: its native libraries and its
 * assets. This is the same trick Geode's launcher uses -- the game is never
 * modified, we only borrow its files.
 */
object GamePackageUtils {
    private const val TAG = "NKHook5Launcher"

    fun isGameInstalled(pm: PackageManager): Boolean = try {
        pm.getPackageInfo(Constants.GAME_PACKAGE, 0)
        true
    } catch (e: PackageManager.NameNotFoundException) {
        false
    }

    fun getGameVersionCode(pm: PackageManager): Long {
        val info = pm.getPackageInfo(Constants.GAME_PACKAGE, 0)
        return if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) info.longVersionCode
        else @Suppress("DEPRECATION") info.versionCode.toLong()
    }

    fun getGameVersionName(pm: PackageManager): String =
        pm.getPackageInfo(Constants.GAME_PACKAGE, 0).versionName ?: "?"

    /** Absolute path of lib<name>.so inside the game's APK / native lib dir. */
    fun getGameLibraryPath(appInfo: ApplicationInfo, name: String): String {
        val nativeDir = getNativeLibraryDirectory(appInfo)
        return if (nativeDir.endsWith('/')) "${nativeDir}lib$name.so"
        else "$nativeDir/lib$name.so"
    }

    /**
     * Directory the game's native libraries were extracted to. This is the
     * normal case (extractNativeLibs=true). When the game ships
     * extractNativeLibs=false the directory does not exist and
     * [GameLoader] falls back to copying the library out of the split APK; the
     * `!/lib/<abi>/` path form is handled there.
     *
     * Null when the package manager did not report one (a stub/split-only
     * install); the caller's fallback then extracts from the APK.
     */
    private fun getNativeLibraryDirectory(appInfo: ApplicationInfo): String =
        appInfo.nativeLibraryDir ?: ""

    /**
     * An [AssetManager] that resolves the game's assets.
     *
     * Preferred route is public API: a Context for the game package, whose
     * AssetManager already knows about the base APK and every split. If that
     * fails we fall back to extending our own AssetManager with the game APK's
     * path, which is what Geode's launcher does.
     */
    fun gameAssetManager(context: Context, packageInfo: PackageInfo): AssetManager? {
        try {
            val game = context.createPackageContext(Constants.GAME_PACKAGE, 0)
            NKLog.i(TAG, "game assets resolved via createPackageContext")
            return game.assets
        } catch (e: Exception) {
            NKLog.w(TAG, "createPackageContext failed (${e.message}); " +
                      "falling back to addAssetPath")
        }

        return try {
            val am = context.assets
            addAssetPath(am, packageInfo.applicationInfo?.sourceDir)
            packageInfo.applicationInfo?.splitSourceDirs?.forEach {
                addAssetPath(am, it)
            }
            NKLog.i(TAG, "game assets reflected from ${packageInfo.applicationInfo?.sourceDir}")
            am
        } catch (e: Exception) {
            NKLog.e(TAG, "failed to reflect game assets", e)
            null
        }
    }

    /**
     * Merge the game APK's asset paths into this app's own [AssetManager].
     *
     * [gameAssetManager] deliberately returns a *separate* AssetManager (the game
     * package's own context), because that is what the engine must read. But a
     * native library the shell loads -- `libPDALIFE.so` -- opens its config with
     * `AssetManager.open("PDALIFE.conf")` on whatever AssetManager the process
     * hands it, which is this app's. Without the merge that lookup fails, the
     * pending `FileNotFoundException` is still set when the library makes its
     * next JNI call, and CheckJNI aborts the process.
     *
     * Best-effort: `addAssetPath` is a hidden API and may be blocked, in which
     * case the per-context overrides in `NKApp`/`com.ninjakiwi.MainActivity`
     * cover the same lookup.
     */
    fun mergeGameAssets(context: Context, packageInfo: PackageInfo) {
        val appInfo = packageInfo.applicationInfo ?: return
        val paths = (appInfo.splitSourceDirs?.toList() ?: emptyList()) +
                    listOfNotNull(appInfo.sourceDir)
        for (path in paths) {
            try {
                addAssetPath(context.assets, path)
                NKLog.i(TAG, "merged game assets from $path")
            } catch (e: Throwable) {
                NKLog.w(TAG, "could not merge game assets from $path: ${e.message}")
            }
        }
    }

    /** Reflect the hidden AssetManager.addAssetPath; tolerated if blocked. */
    @SuppressLint("DiscouragedPrivateApi", "PrivateApi")
    private fun addAssetPath(assetManager: AssetManager, path: String?) {
        if (path.isNullOrEmpty()) return
        val method = assetManager.javaClass.getDeclaredMethod(
            "addAssetPath", String::class.java
        )
        method.isAccessible = true
        method.invoke(assetManager, path)
    }
}
