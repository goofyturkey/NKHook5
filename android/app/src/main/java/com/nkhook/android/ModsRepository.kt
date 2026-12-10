package com.nkhook.android

import android.content.Context
import org.json.JSONObject
import java.io.File
import java.util.zip.ZipFile

/** Reads the launcher's mod directory. */
object ModsRepository {

    fun modsDir(context: Context): File {
        val dir = File(context.getExternalFilesDir(null), Constants.MODS_DIRNAME)
        if (!dir.exists()) dir.mkdirs()
        return dir
    }

    data class Mod(val file: File, val name: String, val version: String, val loadOrder: String)

    /** List candidate mod archives (*.nkmod / *.zip / *.jet) with their info. */
    fun listMods(context: Context): List<Mod> {
        val dir = modsDir(context)
        val out = mutableListOf<Mod>()
        val files = dir.listFiles()?.sortedBy { it.name.lowercase() } ?: emptyList()
        for (f in files) {
            if (!f.isFile) continue
            val ext = f.extension.lowercase()
            if (ext != "nkmod" && ext != "zip" && ext != "jet") continue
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
        return out
    }
}
