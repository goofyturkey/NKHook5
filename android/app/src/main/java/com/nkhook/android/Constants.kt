package com.nkhook.android

/** Package / library names for the game this launcher rehosts. */
object Constants {
    const val GAME_PACKAGE = "com.ninjakiwi.bloonstd5"

    /** The game's single native module, inside the game APK. */
    const val GAME_LIB_NAME = "native"

    /** Our loader module (built from app/src/main/cpp). */
    const val NKHOOK_LIB_NAME = "nkhook"
    const val LAUNCHERFIX_LIB_NAME = "launcherfix"

    /** Where mods live, inside this launcher's external files dir. */
    const val MODS_DIRNAME = "Mods"

    /**
     * The canonical mod archive extension: a zip with `modinfo.json` at the
     * root and asset entries under `Assets/<Bin>/...` -- the same layout the
     * Windows loader and DevKit produce. This is the DevKit's own name for the
     * format.
     */
    const val MOD_EXTENSION = "nkh"

    /**
     * Extensions the launcher picks up. `.zip` is an alias for the same
     * container as `.nkh`.
     *
     * `.jet` is deliberately absent: that is Ninja Kiwi's own encrypted archive
     * (what the game ships its data in), not a mod format. Treating one as a mod
     * would load a whole second copy of the game's assets.
     */
    val MOD_EXTENSIONS = listOf(MOD_EXTENSION, "zip")

    /** Asset paths the engine reads relative to the APK assets root. */
    const val JET_PATH = "Assets/BTD5.jet"

    /** Version code of the supported game build (4.8). */
    const val SUPPORTED_VERSION_CODE = 1022593L
    const val SUPPORTED_VERSION_NAME = "4.8"
}
