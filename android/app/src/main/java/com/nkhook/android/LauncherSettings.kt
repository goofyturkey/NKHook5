package com.nkhook.android

import android.content.Context

/**
 * Launcher toggles. Kept in the default preferences so both activities (the
 * launcher UI and the rehosted game activity) see the same values.
 */
object LauncherSettings {
    private const val PREFS = "nkhook5"

    private const val KEY_HOOK = "hook_enabled"
    private const val KEY_LOG = "show_log"
    private const val KEY_GAME = "game_id"

    /** Defaults to true; the user can turn hooking off to isolate a crash. */
    fun hookEnabled(context: Context): Boolean =
        prefs(context).getBoolean(KEY_HOOK, true)

    fun setHookEnabled(context: Context, enabled: Boolean) {
        prefs(context).edit().putBoolean(KEY_HOOK, enabled).apply()
    }

    /** Which game the launcher offers; persists across launches. */
    fun selectedGameId(context: Context): Int =
        prefs(context).getInt(KEY_GAME, Constants.GameId.BLOONS_TD5.id)

    fun setSelectedGameId(context: Context, id: Int) {
        prefs(context).edit().putInt(KEY_GAME, id).apply()
    }

    private fun prefs(context: Context) =
        context.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
}
