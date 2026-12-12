package com.nkhook.android

import android.annotation.SuppressLint
import android.content.Context
import android.content.pm.ApplicationInfo
import android.content.pm.PackageInfo
import android.content.pm.PackageManager
import android.content.res.AssetManager
import android.os.Build
import java.io.File
import java.util.zip.ZipFile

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
     * Every native library the installed game ships for this process's ABI,
     * without the `lib` prefix / `.so` suffix.
     *
     * The original Java shell loaded these with `System.loadLibrary(...)`;
     * the rehost has to do the same, or a module the engine loads later (or an
     * optional renderer the shell started up) is simply missing. The normal
     * case is the directory the package manager extracted to; when the game
     * ships `extractNativeLibs=false` that directory is empty and the names
     * are read out of the APK instead.
     */
    fun gameLibraryNames(appInfo: ApplicationInfo): List<String> {
        val dir = appInfo.nativeLibraryDir
        if (!dir.isNullOrEmpty()) {
            val found = File(dir).listFiles()
                ?.filter { it.isFile && it.name.endsWith(".so") }
                ?.map { it.name.removePrefix("lib").removeSuffix(".so") }
            if (!found.isNullOrEmpty()) return found.sorted()
        }

        val abi = gameAbi(appInfo) ?: return emptyList()
        val prefix = "lib/$abi/"
        val names = mutableListOf<String>()
        for (apk in gameApks(appInfo)) {
            try {
                ZipFile(apk).use { zip ->
                    val entries = zip.entries()
                    while (entries.hasMoreElements()) {
                        val n = entries.nextElement().name
                        if (n.startsWith(prefix) && n.endsWith(".so")) {
                            names.add(n.removePrefix(prefix).removeSuffix(".so"))
                        }
                    }
                }
            } catch (_: Exception) {
                // Unreadable APK; try the next split.
            }
        }
        return names.distinct().sorted()
    }

    /** The APKs (base + splits) that make up the installed game. */
    fun gameApks(appInfo: ApplicationInfo): List<String> =
        (appInfo.splitSourceDirs?.toList() ?: emptyList()) + listOfNotNull(appInfo.sourceDir)

    /**
     * The ABI to read out of the APK when the package manager did not extract
     * the libraries. Prefers the first of [Build.SUPPORTED_ABIS] that actually
     * contains `libnative.so`, so a multi-ABI APK is not read with the wrong
     * ABI on an armv7 device.
     */
    fun gameAbi(appInfo: ApplicationInfo): String? {
        val apks = gameApks(appInfo)
        for (abi in Build.SUPPORTED_ABIS) {
            val entry = "lib/$abi/lib${Constants.GAME_LIB_NAME}.so"
            for (apk in apks) {
                try {
                    ZipFile(apk).use { zip -> if (zip.getEntry(entry) != null) return abi }
                } catch (_: Exception) {
                    // Not a readable APK; try the next one.
                }
            }
        }
        return Build.SUPPORTED_ABIS.firstOrNull()
    }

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
