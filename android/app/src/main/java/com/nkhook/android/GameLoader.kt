package com.nkhook.android

import android.content.Context
import android.content.pm.ApplicationInfo
import android.content.pm.PackageInfo
import java.io.File
import java.io.FileOutputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder

/**
 * Loads the installed game's unmodified libnative.so into this process and then
 * starts the ported NKHook5 loader against it.
 *
 * This is the Geode trick: the game APK is never modified, so its pairip
 * integrity check never sees a repack. We only borrow the native library and
 * the assets.
 */
object GameLoader {
    private const val TAG = "NKHook5Launcher"

    /**
     * The *game's* AssetManager, reflected from the installed game package.
     *
     * libnative's `nativeLoad` ends in `AAssetManager_fromJava(env, arg2)`, and
     * that function reads `AssetManager.mObject` off whatever it is handed. The
     * rehosted activity lives in this launcher's package, so
     * `activity.getAssets()` would be the launcher's own AssetManager -- and
     * handing it the Activity itself is a fatal CheckJNI field access. The
     * engine must get the game's.
     */
    @Volatile
    private var gameAssets: android.content.res.AssetManager? = null

    fun gameAssetManager(): android.content.res.AssetManager? = gameAssets

    /**
     * Where the native loader writes its diagnostics (see NKHook.setLogPath).
     *
     * The app's external files dir is preferred: unlike internal storage it is
     * reachable from a file manager and over MTP/USB, so the log can be read
     * off the device without root. Falls back to internal storage when
     * external storage is unavailable (unmounted, or a device without it).
     */
    fun logFile(context: Context): File {
        val dir = context.getExternalFilesDir(null) ?: context.filesDir
        val file = File(dir, "nkhook5.log")
        // Make sure the native open() cannot fail on a missing directory.
        file.parentFile?.mkdirs()
        return file
    }

    /**
     * @param hookEnabled false runs the game with no hooks at all, to tell a
     *   hook fault apart from a fault in the rehost itself.
     * @return true when libnative is loaded and the mod loader is hooked.
     */
    fun prepare(context: Context, packageInfo: PackageInfo, hookEnabled: Boolean): Boolean {
        val appInfo = packageInfo.applicationInfo ?: return false

        // 0. Install the file log and the native crash handler before anything
        //    else, so a fault in the steps below is still recorded. Loading the
        //    NKHook object is what pulls in libnkhook.so.
        JavaTrace.log("prepare: setLogPath -> ${logFile(context).absolutePath}")
        try {
            NKHook.setLogPath(logFile(context).absolutePath)
        } catch (e: UnsatisfiedLinkError) {
            JavaTrace.log("prepare: setLogPath threw $e")
            NKLog.e(TAG, "libnkhook.so failed to load", e)
            return false
        }
        JavaTrace.log("prepare: setLogPath returned")
        NKLog.i(TAG, "logging to ${logFile(context).absolutePath}")
        // set_log_file() opens with O_CREAT, so the file must exist immediately.
        // If it does not, the native side could not open it (bad path, no
        // permission, unmounted volume) and every diagnostic would be lost.
        val log = logFile(context)
        if (!log.exists()) {
            NKLog.e(TAG, "the native loader could not create ${log.absolutePath}")
        }

        // 1. Make the game's assets resolvable. Without this the loader cannot
        //    reach Assets/BTD5.jet at all.
        JavaTrace.log("prepare: step 1 begin")
        NKLog.i(TAG, "step 1: reflecting the game's assets")
        val assetManager = GamePackageUtils.gameAssetManager(context, packageInfo)
        if (assetManager == null) {
            JavaTrace.log("prepare: step 1 FAILED (no AssetManager)")
            NKLog.e(TAG, "could not obtain the game's AssetManager")
            return false
        }
        JavaTrace.log("prepare: step 1 ok")
        gameAssets = assetManager

        // 2. Load the game's native library (and its dependencies).
        JavaTrace.log("prepare: step 2 begin")
        NKLog.i(TAG, "step 2: loading lib${Constants.GAME_LIB_NAME}.so")
        if (!loadGameNative(context, appInfo)) {
            JavaTrace.log("prepare: step 2 FAILED")
            NKLog.e(TAG, "failed to load lib${Constants.GAME_LIB_NAME}.so")
            return false
        }
        JavaTrace.log("prepare: step 2 ok")

        // 3. Only now that libnative is mapped can its PLT be rewritten.
        JavaTrace.log("prepare: step 3 begin")
        NKLog.i(TAG, "step 3: rewriting libnative's PLT")
        try {
            LauncherFix.setDataPaths(
                "/data/data/${Constants.GAME_PACKAGE}",
                context.filesDir.absolutePath
            )
            LauncherFix.performPatches()
        } catch (e: UnsatisfiedLinkError) {
            JavaTrace.log("prepare: step 3 launcherfix unavailable: $e")
            NKLog.w(TAG, "launcherfix unavailable", e)
        }
        JavaTrace.log("prepare: step 3 ok")

        // 4. Start the mod loader. NKHook's initializer loads libnkhook.so.
        JavaTrace.log("prepare: step 4 begin (hooks=$hookEnabled)")
        NKLog.i(TAG, "step 4: configuring the mod loader (hooks=$hookEnabled)")
        val modsDir = File(context.getExternalFilesDir(null), Constants.MODS_DIRNAME)
        modsDir.mkdirs()
        return try {
            JavaTrace.log("prepare: configure begin")
            NKHook.configure(modsDir.absolutePath, context.filesDir.absolutePath, assetManager)
            JavaTrace.log("prepare: configure returned")
            NKHook.setEnabled(hookEnabled)
            JavaTrace.log("prepare: setEnabled returned")
            val ok = NKHook.start()
            JavaTrace.log("prepare: start() = $ok")
            if (!ok) NKLog.e(TAG, "NKHook.start() refused the game build")
            ok
        } catch (e: UnsatisfiedLinkError) {
            JavaTrace.log("prepare: step 4 threw $e")
            NKLog.e(TAG, "libnkhook.so failed to link", e)
            false
        } catch (e: Throwable) {
            JavaTrace.log("prepare: step 4 threw unexpected $e")
            NKLog.e(TAG, "mod loader initialisation failed", e)
            false
        }
    }

    // --- native library loading --------------------------------------------

    private fun loadGameNative(context: Context, appInfo: ApplicationInfo): Boolean {
        val path = GamePackageUtils.getGameLibraryPath(appInfo, Constants.GAME_LIB_NAME)
        NKLog.i(TAG, "game native library path: $path")
        return try {
            loadAllGameLibraries(context, appInfo)
            true
        } catch (e: UnsatisfiedLinkError) {
            // A different app's native dir may be outside our linker namespace.
            NKLog.w(TAG, "direct load rejected (${e.message}); copying to cache", e)
            val copy = copyToCache(context, appInfo, Constants.GAME_LIB_NAME, path)
            NKLog.i(TAG, "retrying from the cache copy: $copy")
            System.load(copy)
            true
        }
    }

    /**
     * Loads every native library the game APK ships, not just `libnative.so`
     * and its `DT_NEEDED` closure.
     *
     * The original Java shell called `System.loadLibrary(...)` for each of
     * them. The rehost is a from-scratch shell, so without this an optional
     * module the engine (or the shell itself) loads later is missing. The
     * recursive walk loads a library's own `DT_NEEDED` siblings first, so the
     * order is a valid topological order rather than whatever the APK lists.
     */
    private fun loadAllGameLibraries(context: Context, appInfo: ApplicationInfo) {
        val names = GamePackageUtils.gameLibraryNames(appInfo)
        NKLog.i(TAG, "game libraries: ${names.joinToString(", ")}")
        JavaTrace.log("game libraries: ${names.joinToString(", ")}")

        if (names.isEmpty()) {
            // No enumerable list (a stub/split-only install): fall back to the
            // DT_NEEDED walk for libnative alone.
            loadLibraryPath(
                context, appInfo, Constants.GAME_LIB_NAME,
                GamePackageUtils.getGameLibraryPath(appInfo, Constants.GAME_LIB_NAME)
            )
            return
        }

        val loaded = mutableSetOf<String>()
        // libnative first: its dependencies are what the engine needs.
        loadLibraryTree(context, appInfo, Constants.GAME_LIB_NAME, names, loaded)
        if (Constants.GAME_LIB_NAME !in loaded) {
            throw UnsatisfiedLinkError("lib${Constants.GAME_LIB_NAME}.so could not be loaded")
        }
        // Then anything else the APK ships, dependencies already satisfied.
        for (name in names) {
            if (name == Constants.GAME_LIB_NAME) continue
            loadLibraryTree(context, appInfo, name, names, loaded)
        }
    }

    /** Depth-first: a library's game-provided DT_NEEDED siblings before it. */
    private fun loadLibraryTree(
        context: Context,
        appInfo: ApplicationInfo,
        name: String,
        names: List<String>,
        loaded: MutableSet<String>
    ): Boolean {
        if (!loaded.add(name)) return true
        val path = GamePackageUtils.getGameLibraryPath(appInfo, name)
        val needed = try {
            neededLibraries(path)
        } catch (e: Exception) {
            NKLog.w(TAG, "could not read DT_NEEDED for $name", e)
            emptyList()
        }
        for (dep in needed) {
            val depName = dep.removePrefix("lib").removeSuffix(".so")
            if (depName == name) continue
            if (depName in names) loadLibraryTree(context, appInfo, depName, names, loaded)
        }
        return loadOne(context, appInfo, name, path)
    }

    /** One library, from its extracted path or, failing that, from the APK. */
    private fun loadOne(
        context: Context,
        appInfo: ApplicationInfo,
        name: String,
        path: String
    ): Boolean {
        val ok = try {
            NKLog.i(TAG, "System.load($path)")
            JavaTrace.log("System.load($path)")
            System.load(path)
            true
        } catch (e: UnsatisfiedLinkError) {
            // A different app's native dir may be outside our linker namespace.
            NKLog.w(
                TAG, "direct load of lib$name.so rejected (${e.message}); " +
                     "copying to cache", e
            )
            try {
                System.load(copyToCache(context, appInfo, name, path))
                true
            } catch (e2: Throwable) {
                NKLog.w(TAG, "lib$name.so not loaded: ${e2.message}")
                false
            }
        }
        if (ok) {
            JavaTrace.log("System.load(lib$name.so) returned")
            NKLog.i(TAG, "lib$name.so loaded")
        }
        return ok
    }

    /** Loads a library plus any DT_NEEDED siblings that ship in the game APK. */
    private fun loadLibraryPath(
        context: Context,
        appInfo: ApplicationInfo,
        name: String,
        path: String
    ) {
        val needed = try {
            neededLibraries(path)
        } catch (e: Exception) {
            NKLog.w(TAG, "could not read DT_NEEDED for $name", e)
            emptyList()
        }
        NKLog.i(TAG, "$name needs: ${needed.joinToString(", ")}")
        JavaTrace.log("$name needs: ${needed.joinToString(", ")}")
        for (dep in needed) {
            if (dep == "libnative.so") continue
            try {
                val depPath = GamePackageUtils.getGameLibraryPath(appInfo, dep.removePrefix("lib").removeSuffix(".so"))
                System.load(depPath)
            } catch (e: UnsatisfiedLinkError) {
                // Not present in the game APK; assume the system provides it.
                NKLog.d(TAG, "dependency $dep not loaded: ${e.message}")
            }
        }
        NKLog.i(TAG, "System.load($path)")
        JavaTrace.log("System.load($path)")
        System.load(path)
        JavaTrace.log("System.load($path) returned")
        NKLog.i(TAG, "lib$name.so loaded")
    }

    private fun copyToCache(
        context: Context,
        appInfo: ApplicationInfo,
        name: String,
        path: String
    ): String {
        val out = File(context.cacheDir, "lib$name.so")
        if (out.exists() && out.length() > 0) return out.absolutePath
        // Normal case: the package manager extracted the library to disk.
        if (!path.contains("!/") && File(path).exists()) {
            File(path).inputStream().use { src ->
                FileOutputStream(out).use { dst -> src.copyTo(dst) }
            }
            return out.absolutePath
        }

        // extractNativeLibs=false: the library is still inside an APK/split.
        // Pull the entry out with ZipFile rather than the hidden
        // AssetManager.openNonAssetFd, which is not in the public SDK.
        val abi = GamePackageUtils.gameAbi(appInfo) ?: android.os.Build.SUPPORTED_ABIS[0]
        val entry = "lib/$abi/lib$name.so"
        for (apk in GamePackageUtils.gameApks(appInfo)) {
            try {
                java.util.zip.ZipFile(apk).use { zip ->
                    val e = zip.getEntry(entry) ?: return@use
                    zip.getInputStream(e).use { src ->
                        FileOutputStream(out).use { dst -> src.copyTo(dst) }
                    }
                    return out.absolutePath
                }
            } catch (_: Exception) {
                // Not in this APK; try the next one.
            }
        }
        throw UnsatisfiedLinkError("could not extract $entry from the game APK")
    }

    /** Minimal ELF64/ELF32 DT_NEEDED reader. */
    private fun neededLibraries(path: String): List<String> {
        val f = File(path)
        if (!f.exists()) return emptyList()
        val bytes = f.readBytes()
        if (bytes.size < 64) return emptyList()
        val is64 = bytes[4] == 2.toByte()
        val le = ByteOrder.LITTLE_ENDIAN
        fun u16(off: Int) = ByteBuffer.wrap(bytes, off, 2).order(le).short.toInt() and 0xFFFF
        fun u32(off: Int) = ByteBuffer.wrap(bytes, off, 4).order(le).int.toLong() and 0xFFFFFFFFL
        fun u64(off: Int) = ByteBuffer.wrap(bytes, off, 8).order(le).long

        val (phOff, phentsize, phnum) = if (is64)
            Triple(u64(0x20), u16(0x36), u16(0x38))
        else
            Triple(u32(0x1C), u16(0x2A), u16(0x2C))

        // PT_LOAD segments, used to turn the vaddrs in the dynamic table back
        // into file offsets. A stripped library has no section headers, so the
        // program headers are the only mapping available.
        if (phOff + phnum.toLong() * phentsize > bytes.size) return emptyList()
        val loads = mutableListOf<Triple<Long, Long, Long>>() // vaddr, offset, filesz
        var dynVa = 0L
        for (i in 0 until phnum) {
            val base = (phOff + i * phentsize).toInt()
            val pType = u32(base)
            if (pType == 1L) { // PT_LOAD
                val off = if (is64) u64(base + 0x08) else u32(base + 0x04)
                val va = if (is64) u64(base + 0x10) else u32(base + 0x08)
                val sz = if (is64) u64(base + 0x20) else u32(base + 0x10)
                loads.add(Triple(va, off, sz))
            } else if (pType == 2L) { // PT_DYNAMIC
                dynVa = if (is64) u64(base + 0x10) else u32(base + 0x08)
            }
        }
        if (dynVa == 0L) return emptyList()

        fun v2o(va: Long): Long? {
            for ((v, o, sz) in loads) {
                if (va >= v && va < v + sz) return o + (va - v)
            }
            return null
        }

        val dynOff = v2o(dynVa) ?: return emptyList()

        var strtab = 0L
        val needed = mutableListOf<String>()
        var off = dynOff
        while (off + (if (is64) 16 else 8) <= bytes.size) {
            val tag = if (is64) u64(off.toInt()) else u32(off.toInt())
            val value = if (is64) u64(off.toInt() + 8) else u32(off.toInt() + 4)
            if (tag == 0L) break
            if (tag == 5L) strtab = value            // DT_STRTAB (vaddr)
            if (tag == 1L) needed.add(value.toString()) // DT_NEEDED (strtab offset)
            off += if (is64) 16 else 8
        }
        if (strtab == 0L || needed.isEmpty()) return emptyList()

        // Resolve string offsets to names.
        val strtabOff = v2o(strtab) ?: return emptyList()
        return needed.mapNotNull { so ->
            val idx = so.toLongOrNull() ?: return@mapNotNull null
            val start = strtabOff + idx
            if (start < 0 || start >= bytes.size) return@mapNotNull null
            var end = start.toInt()
            while (end < bytes.size && bytes[end] != 0.toByte()) end++
            String(bytes, start.toInt(), end - start.toInt())
        }
    }
}
