package com.nkhook.android


/**
 * JNI bridge to libnkhook.so -- the ported NKHook5 mod loader.
 *
 * Call [setLogPath] as early as possible (the file sink also receives the crash
 * report), then [configure] once libnative.so is loaded, then [start] to install
 * the hooks.
 */
object NKHook {
    init {
        System.loadLibrary(Constants.NKHOOK_LIB_NAME)
    }

    /** Mirror every diagnostic into `path` so a crash can be reported without adb. */
    external fun setLogPath(path: String?)

    /**
     * Turn the hooks on or off. With hooking off the loader resolves libnative
     * but installs nothing, so the game runs unmodified; that isolates a hook
     * fault from a fault in the rehost itself.
     */
    external fun setEnabled(enabled: Boolean)

    /** Mirror a Java-side message into the file log (see NKHook.log, native). */
    external fun log(line: String)

    /**
     * @param gameId [Constants.GameId.id] -- selects the address table, the
     *   asset archive and the accepted build on the native side.
     */
    external fun configure(
        modsDir: String,
        dataDir: String,
        assetManager: android.content.res.AssetManager,
        gameId: Int
    )

    /** Returns false if libnative.so is missing or is not the supported build. */
    external fun start(): Boolean

    external fun isStarted(): Boolean
}
