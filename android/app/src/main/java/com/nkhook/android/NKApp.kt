package com.nkhook.android

import android.app.Application
import android.content.res.AssetManager

/**
 * The launcher's [Application].
 *
 * The rehost lives in this package, so the process's application context -- and
 * therefore its [AssetManager] -- knows nothing about the game. A native module
 * the game's shell loads (`libPDALIFE.so`) opens its configuration with
 * `AssetManager.open("PDALIFE.conf")` on the AssetManager it gets from the
 * process; when that lookup misses, the pending `FileNotFoundException` is
 * still set for its next JNI call and CheckJNI aborts the whole process.
 *
 * Reporting the game's AssetManager here (and in `com.ninjakiwi.MainActivity`)
 * makes those lookups resolve.
 */
class NKApp : Application() {

    override fun getAssets(): AssetManager =
        GameLoader.gameAssetManager() ?: super.getAssets()
}
