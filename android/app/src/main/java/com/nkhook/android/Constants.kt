package com.nkhook.android

/** Package / library names for the game this launcher rehosts. */
object Constants {
    const val GAME_PACKAGE = "com.ninjakiwi.bloonstd5"

    /** The game's single native module, inside the game APK. */
    const val GAME_LIB_NAME = "native"

    /**
     * Other native modules the game's Java shell loads by name.
     *
     * These are *not* implied by `libnative.so`'s `DT_NEEDED` -- the engine does
     * not link against them -- so the only thing that loads them is an explicit
     * `System.loadLibrary(...)` in the shell. The rehost is a from-scratch
     * shell, so it has to make those calls itself.
     */
    val GAME_EXTRA_LIBS = listOf("PDALIFE")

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
     * container, and `.jet` is Ninja Kiwi's encrypted archive -- the DevKit can
     * package a mod as one, so a mod author can hand it over directly.
     */
    val MOD_EXTENSIONS = listOf(MOD_EXTENSION, "zip", "jet")

    /** Asset paths the engine reads relative to the APK assets root. */
    const val JET_PATH = "Assets/BTD5.jet"

    /** Version code of the supported game build (4.8). */
    const val SUPPORTED_VERSION_CODE = 1022593L
    const val SUPPORTED_VERSION_NAME = "4.8"
}
