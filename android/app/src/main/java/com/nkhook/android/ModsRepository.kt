package com.nkhook.android

import android.content.Context
import org.json.JSONObject
import java.io.File
import java.util.zip.ZipFile

/** Reads the launcher's mod directories. */
object ModsRepository {

    /**
     * Every directory mods are read from for [game], in priority order.
     *
     * The first is that game's own `Mods` folder, next to its saves. The
     * pre-split shared folders are appended so mods dropped there before saves
     * and mods were separated keep loading.
     */
    fun modsDirs(context: Context, game: Constants.Game): List<File> =
        Storage.modsDirs(context, game)

    data class Mod(val file: File, val name: String, val version: String, val loadOrder: String)

    /**
     * List mod archives (*.nkh / *.zip / *.jet) with their info, for [game].
     *
     * `.nkh` and `.zip` mods are plain zips, so `modinfo.json` is readable here.
     * A zip without one is listed under its file name.
     *
     * The same file name in two directories is listed once, from the earlier
     * directory, so a mod in the game's own folder shadows a stale copy in the
     * legacy shared folder rather than being loaded twice.
     */
    fun listMods(context: Context, game: Constants.Game): List<Mod> {
        val out = mutableListOf<Mod>()
        val seen = mutableSetOf<String>()
        for (dir in modsDirs(context, game)) {
            val files = dir.listFiles()?.sortedBy { it.name.lowercase() } ?: continue
            for (f in files) {
                if (!f.isFile) continue
                val ext = f.extension.lowercase()
                if (ext !in Constants.MOD_EXTENSIONS) continue
                if (!seen.add(f.name.lowercase())) continue
                var name = f.nameWithoutExtension
                var version = ""
                var order = "ANY"
                try {
                    ZipFile(f).use { zip ->
                        val e = zip.getEntry("modinfo.json") ?: return@use
                        val text = zip.getInputStream(e).bufferedReader().use { it.readText() }
                        val json = JSONObject(text)
                        name = json.optString("name", name)
                        version = json.optString("version", "")
                        order = json.optString("load_order", "ANY")
                    }
                } catch (_: Exception) {
                    // Not a readable zip / no modinfo -- still list it.
                }
                out.add(Mod(f, name, version, order))
            }
        }
        return out
    }
}
