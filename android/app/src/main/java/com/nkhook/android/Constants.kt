package com.nkhook.android

/**
 * Package / library names for the game this launcher rehosts.
 *
 * More than one Ninja Kiwi game is supported. They share an engine and the same
 * Java shell (both register their JNI callbacks on `com/ninjakiwi/MainActivity`),
 * but they are separate binaries with separate address tables, so a [Game]
 * carries everything that differs: the package to borrow `libnative.so` and the
 * assets from, the archive the engine reads its data out of, and the build the
 * native loader will accept.
 */
object Constants {
    /** Mirrors `nkhook::sig::GameId`; the launcher passes it to the loader. */
    enum class GameId(val id: Int) {
        BLOONS_TD5(0),
        BLOONS_MONKEY_CITY(1);

        companion object {
            fun fromId(id: Int): GameId =
                entries.firstOrNull { it.id == id } ?: BLOONS_TD5
        }
    }

    data class Game(
        val id: GameId,
        /** Human-readable name, shown in the launcher. */
        val title: String,
        /** Installed package whose libnative.so and assets are borrowed. */
        val packageName: String,
        /** The game's single native module, inside the game APK. */
        val libName: String,
        /**
         * Subfolder of the NKHook5 directory this game's saves and mods live
         * in, so two rehosted games never share a save or a mod list.
         */
        val saveDirName: String,
        /** Version code of the supported build. */
        val supportedVersionCode: Long,
        val supportedVersionName: String,
        /**
         * The private data directory the engine hardcodes. LauncherFix rewrites
         * references to it so saves land in the shared save root.
         */
        val privateDataDir: String
    )

    /** Every game this launcher knows how to rehost. */
    val games = listOf(
        Game(
            id = GameId.BLOONS_TD5,
            title = "Bloons TD 5",
            packageName = "com.ninjakiwi.bloonstd5",
            libName = "native",
            saveDirName = "Bloons TD 5",
            supportedVersionCode = 1022593L,
            supportedVersionName = "4.8",
            privateDataDir = "/data/data/com.ninjakiwi.bloonstd5"
        ),
        Game(
            id = GameId.BLOONS_MONKEY_CITY,
            title = "Bloons Monkey City",
            packageName = "com.ninjakiwi.monkeycity",
            libName = "native",
            saveDirName = "Bloons Monkey City",
            supportedVersionCode = 1022447L,
            supportedVersionName = "1.13",
            privateDataDir = "/data/data/com.ninjakiwi.monkeycity"
        )
    )

    fun gameById(id: GameId): Game = games.first { it.id == id }

    fun gameByPackage(packageName: String): Game? =
        games.firstOrNull { it.packageName == packageName }

    /** The game the launcher selects by default. */
    val defaultGame: Game = games.first()

    // --- backwards-compatible aliases for the original BTD5 target ---------
    // New code should read these off a [Game]; they stay so the existing
    // references keep meaning "whatever game is selected" when only BTD5 is
    // installed.

    val GAME_PACKAGE: String get() = defaultGame.packageName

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
}
