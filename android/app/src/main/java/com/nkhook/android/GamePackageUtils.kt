package com.nkhook.android

import android.annotation.SuppressLint
import android.content.Context
import android.content.pm.ApplicationInfo
import android.content.pm.PackageInfo
import android.content.res.AssetManager
import android.os.Build
import android.util.Log

/**
 * Helpers for reading the installed game's APK: its native libraries and its
 * assets. This is the same trick Geode's launcher uses -- the game is never
 * modified, we only borrow its files.
 */
object GamePackageUtils {
    private const val TAG = "NKHook5Launcher"

    fun isGameInstalled(pm: android.content.pm.PackageManager): Boolean = try {
        pm.getPackageInfo(Constants.GAME_PACKAGE, 0)
        true
    } catch (e: android.content.pm.PackageManager.NameNotFoundException) {
        false
    }

    fun getGameVersionCode(pm: android.content.pm.PackageManager): Long {
        val info = pm.getPackageInfo(Constants.GAME_PACKAGE, 0)
        return if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) info.longVersionCode
        else @Suppress("DEPRECATION") info.versionCode.toLong()
    }

    fun getGameVersionName(pm: android.content.pm.PackageManager): String =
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
     */
    private fun getNativeLibraryDirectory(appInfo: ApplicationInfo): String =
        appInfo.nativeLibraryDir

    /**
     * Reflect AssetManager.addAssetPath so the game's own assets resolve in this
     * process. addAssetPath is hidden but it is the documented escape hatch.
     */
    @SuppressLint("DiscouragedPrivateApi", "PrivateApi")
    fun addAssetsFromPackage(assetManager: AssetManager, packageInfo: PackageInfo) {
        try {
            val method = assetManager.javaClass.getDeclaredMethod(
                "addAssetPath", String::class.java
            )
            method.isAccessible = true
            method.invoke(assetManager, packageInfo.applicationInfo?.sourceDir)
            packageInfo.applicationInfo?.splitSourceDirs?.forEach {
                method.invoke(assetManager, it)
            }
            Log.i(TAG, "game assets reflected from ${packageInfo.applicationInfo?.sourceDir}")
        } catch (e: Exception) {
            Log.e(TAG, "failed to reflect game assets", e)
        }
    }
}
