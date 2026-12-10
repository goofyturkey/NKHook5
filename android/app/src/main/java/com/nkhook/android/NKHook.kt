package com.nkhook.android


/**
 * JNI bridge to libnkhook.so -- the ported NKHook5 mod loader.
 *
 * Call [configure] after libnative.so is loaded (the loader needs the game's
 * AssetManager to reach BTD5.jet), then [start] to install the hooks.
 */
object NKHook {
    init {
        System.loadLibrary(Constants.NKHOOK_LIB_NAME)
    }

    external fun configure(modsDir: String, dataDir: String, assetManager: android.content.res.AssetManager)

    /** Returns false if libnative.so is missing or is not the supported build. */
    external fun start(): Boolean

    external fun isStarted(): Boolean
}
