package com.nkhook.android

import android.content.Context
import org.json.JSONObject
import java.io.File
import java.util.zip.ZipFile

/** Reads the launcher's mod directories. */
object ModsRepository {

    /**
     * Every directory mods are read from, in priority order.
     *
     * The first is `<save root>/Mods` (shared storage once access is granted),
     * so mods sit next to the saves. The app's own external files dir is always
     * included as well, so mods dropped there before the save root moved keep
     * loading.
     */
    fun modsDirs(context: Context): List<File> = Storage.modsDirs(context)

    data class Mod(val file: File, val name: String, val version: String, val loadOrder: String)

    /**
     * List mod archives (*.nkh / *.zip / *.jet) with their info.
     *
     * `.nkh` and `.zip` mods are plain zips, so `modinfo.json` is readable here.
     * A `.jet` is ZipCrypto-encrypted, which `java.util.zip` cannot decrypt, so
     * its entry is listed under the file name; the native loader still reads it
     * (and its `modinfo.json`, if present) with the real password.
     *
     * The same file name in two directories is listed once, from the earlier
     * directory, so a mod in the shared folder shadows a stale copy in the
     * app's external dir rather than being loaded twice.
     */
    fun listMods(context: Context): List<Mod> {
        val out = mutableListOf<Mod>()
        val seen = mutableSetOf<String>()
        for (dir in modsDirs(context)) {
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
