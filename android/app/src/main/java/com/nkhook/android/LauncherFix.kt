package com.nkhook.android


/**
 * JNI bridge to liblauncherfix.so -- redirects the game's hardcoded private
 * storage paths into this launcher's data directory.
 */
object LauncherFix {
    init {
        System.loadLibrary(Constants.LAUNCHERFIX_LIB_NAME)
    }

    external fun setDataPaths(gameDataDir: String, ourDataDir: String)

    external fun performPatches()
}
