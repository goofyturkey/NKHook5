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

    /** Asset paths the engine reads relative to the APK assets root. */
    const val JET_PATH = "Assets/BTD5.jet"

    /** Version code of the supported game build (4.8). */
    const val SUPPORTED_VERSION_CODE = 1022593L
    const val SUPPORTED_VERSION_NAME = "4.8"
}
