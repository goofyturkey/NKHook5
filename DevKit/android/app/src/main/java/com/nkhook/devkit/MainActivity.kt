package com.nkhook.devkit

import android.app.Activity
import android.graphics.Color
import android.graphics.Typeface
import android.os.Bundle
import android.util.Log
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.Spinner
import android.widget.ArrayAdapter
import android.widget.TextView
import android.text.Spannable
import android.text.SpannableString
import android.text.SpannableStringBuilder
import android.text.style.ForegroundColorSpan
import java.io.File

/**
 * Kotlin mirror of the Win32 DevKit GUI (DevKit/Gui/Gui.cpp): a mod picker
 * with Refresh, the same action buttons routed to the same C++ features
 * (minus Launch Game, which is a Windows-only process launch), and a
 * monospace log pane fed by the native Logger sink.
 */
class MainActivity : Activity() {

    private enum class ArgKind { NONE, MOD, NEW_MOD, MOD_AND_FILE }

    private data class Action(val label: String, val feature: String, val argKind: ArgKind)

    // Same table as kActions in Gui.cpp, minus Launch Game (run_mod is a
    // Windows-only process launch) and Clear Log (handled locally).
    private val actions = listOf(
        Action("Setup...", "setup", ArgKind.NONE),
        Action("Create Mod...", "create_mod", ArgKind.NEW_MOD),
        Action("Update Mod", "update_mod", ArgKind.MOD),
        Action("Test Merge...", "run_merge", ArgKind.MOD_AND_FILE),
        Action("Package...", "package", ArgKind.MOD),
        Action("Split Sprites", "split_sprite", ArgKind.MOD)
    )

    private lateinit var status: TextView
    private lateinit var spinner: Spinner
    private lateinit var logView: TextView
    private var mods: Array<String> = emptyArray()
    private var busy = false

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        DevKitNative.activity = this

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(24, 24, 24, 24)
        }

        root.addView(TextView(this).apply {
            text = "NKHook5 DevKit"
            textSize = 20f
            typeface = Typeface.DEFAULT_BOLD
        })

        status = TextView(this).apply {
            textSize = 12f
            setTextColor(Color.DKGRAY)
        }
        root.addView(status)

        // Mod picker + Refresh, like the Win32 combo box.
        val pickerRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
        }
        spinner = Spinner(this)
        pickerRow.addView(spinner, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))
        pickerRow.addView(Button(this).apply {
            text = "Refresh"
            setOnClickListener { refreshMods() }
        })
        root.addView(pickerRow)

        // Action buttons, two per row.
        actions.chunked(2).forEach { pair ->
            val row = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
            pair.forEach { action ->
                row.addView(Button(this).apply {
                    text = action.label
                    layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
                    setOnClickListener { startAction(action) }
                })
            }
            if (pair.size == 1) {
                row.addView(View(this), LinearLayout.LayoutParams(0, 0, 1f))
            }
            root.addView(row)
        }

        root.addView(Button(this).apply {
            text = "Clear Log"
            setOnClickListener { logView.text = "" }
        })

        // Log pane: monospace, selectable, trimmed like the Win32 edit control.
        logView = TextView(this).apply {
            typeface = Typeface.MONOSPACE
            textSize = 11f
            setTextIsSelectable(true)
            setBackgroundColor(Color.rgb(245, 245, 245))
            setPadding(8, 8, 8, 8)
        }
        root.addView(ScrollView(this).apply {
            layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f)
            addView(logView)
        })

        setContentView(root)

        // DevKit resolves mods/Projects/settings.json against the CWD; the
        // process starts at "/", which is not writable, so move to the app's
        // own files directory first (same pattern as nativeInit's chdir).
        val workDir: File = getExternalFilesDir(null) ?: filesDir
        try {
            // Assigning the listener touches DevKitNative, which runs its
            // init block (System.loadLibrary). Any failure — a missing
            // runtime .so, a bad ABI, ... — must land in the log pane
            // instead of killing the activity.
            DevKitNative.logListener = { level, message ->
                runOnUiThread { appendLog(level, message) }
            }
            DevKitNative.nativeInit(workDir.absolutePath)
            status.text = "Working directory: $workDir"
        } catch (t: Throwable) {
            Log.e("NKHookDevKit", "Native init failed", t)
            appendLog(1, "Native init failed: $t")
            status.text = "Native library failed to load — see log"
        }
        refreshMods()
    }

    override fun onDestroy() {
        DevKitNative.logListener = null
        DevKitNative.activity = null
        super.onDestroy()
    }

    private fun refreshMods() {
        mods = try {
            DevKitNative.nativeListMods()
        } catch (t: Throwable) {
            appendLog(1, "Listing mods failed: $t")
            emptyArray()
        }
        spinner.adapter = ArrayAdapter(
            this,
            android.R.layout.simple_spinner_dropdown_item,
            mods
        )
    }

    private fun selectedMod(): String = spinner.selectedItem as? String ?: ""

    private fun startAction(action: Action) {
        if (busy) {
            status.text = "Busy — wait for the current feature to finish"
            return
        }
        busy = true
        status.text = "Running: ${action.label}"

        // Features may ask their own questions through DevKit::Prompt while
        // running, so they get their own thread (like Win32's detached
        // std::thread) and report back when done.
        Thread {
            val args = buildArgs(action)
            if (args == null) {
                // Cancelled at a prompt (or no mod selected).
                runOnUiThread {
                    busy = false
                    status.text = "Ready"
                }
                return@Thread
            }
            val err = DevKitNative.nativeRunFeature(action.feature, args)
            runOnUiThread {
                busy = false
                if (err != null) {
                    appendLog(1, err)
                }
                status.text = "Ready"
            }
        }.start()
    }

    /**
     * Builds the feature argument list on the worker thread so prompts never
     * block the UI thread. Returns null when the user cancels or required
     * input is missing — matching Win32's StartAction flow.
     */
    private fun buildArgs(action: Action): Array<String>? {
        val args = mutableListOf<String>()
        when (action.argKind) {
            ArgKind.NONE -> Unit
            ArgKind.MOD -> {
                val mod = selectedMod()
                if (mod.isEmpty()) {
                    runOnUiThread { status.text = "Create or select a mod first" }
                    return null
                }
                args.add(mod)
            }
            ArgKind.NEW_MOD -> {
                val name = DevKitNative.promptStr("Name for the new mod:")
                if (name.isEmpty()) return null
                args.add(name)
            }
            ArgKind.MOD_AND_FILE -> {
                val mod = selectedMod()
                if (mod.isEmpty()) {
                    runOnUiThread { status.text = "Create or select a mod first" }
                    return null
                }
                val file = DevKitNative.promptStr(
                    "File to merge, relative to the mod's Mod folder " +
                        "(e.g. JSON/Towers/dartmonkey.json):"
                )
                if (file.isEmpty()) return null
                args.add(mod)
                args.add(file)
            }
        }
        return args.toTypedArray()
    }

    private fun appendLog(level: Int, message: String) {
        // Same trimming as Gui.cpp's AppendLog: keep the pane from growing
        // without bound (300k -> 200k characters). Colours are applied per
        // line with spans, mirroring the Win32 edit control's ranges.
        val color = when (level) {
            1 -> Color.rgb(180, 0, 0)     // ERR
            2 -> Color.rgb(0, 128, 0)     // SUCCESS
            4 -> Color.rgb(160, 110, 0)   // WARNING
            else -> Color.BLACK
        }
        val line = SpannableString("$message\n")
        line.setSpan(ForegroundColorSpan(color), 0, line.length, Spannable.SPAN_EXCLUSIVE_EXCLUSIVE)

        val text = SpannableStringBuilder(logView.text)
        text.append(line)
        if (text.length > 300_000) {
            text.delete(0, text.length - 200_000)
        }
        logView.text = text

        // Auto-scroll to the newest line.
        (logView.parent as? ScrollView)?.post {
            (logView.parent as ScrollView).fullScroll(View.FOCUS_DOWN)
        }
    }
}
