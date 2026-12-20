package com.nkhook.android

import android.app.Activity
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.Typeface
import android.os.Build
import android.os.Bundle
import android.provider.Settings
import android.util.TypedValue
import android.view.Gravity
import android.view.View
import android.view.ViewGroup
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import android.widget.Toast
import com.ninjakiwi.MainActivity as GameActivity

/**
 * Launcher UI. Deliberately built from plain views rather than Compose so the
 * app module has no extra dependencies and builds with a bare AGP install.
 */
class MainActivity : Activity() {

    private lateinit var statusText: TextView
    private lateinit var storageText: TextView
    private lateinit var modList: LinearLayout
    private lateinit var launchButton: Button
    private lateinit var gameButtons: LinearLayout
    private lateinit var refreshButton: Button

    /** The game the launcher currently offers to launch. */
    private var selectedGame: Constants.Game = Constants.defaultGame

    /** Runtime-permission request code for shared-storage access (API <= 29). */
    private val reqStorage = 4702

    /** Refresh presses since the launcher started; 10 unlocks the log buttons. */
    private var refreshTaps = 0

    /** How many Refresh presses reveal the log controls. */
    private val kRefreshTapsForDiagnostics = 10

    private var logPanel: LinearLayout? = null
    private var safeModeButton: Button? = null

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        // Plain-Java timeline; independent of libnkhook.so, so it still records
        // the window where the native log cannot.
        JavaTrace.start(this)
        JavaTrace.log("launcher onCreate")

        selectedGame = Constants.gameById(
            Constants.GameId.fromId(LauncherSettings.selectedGameId(this))
        )

        val pad = dp(16)
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(pad, pad, pad, pad)
        }

        root.addView(TextView(this).apply {
            text = "NKHook5"
            textSize = 22f
            setTypeface(Typeface.DEFAULT, Typeface.BOLD)
        })
        root.addView(TextView(this).apply {
            text = "Loads mods into an unmodified copy of the game."
            textSize = 13f
            setPadding(0, dp(4), 0, dp(12))
        })

        statusText = TextView(this).apply { textSize = 13f }
        root.addView(statusText)

        launchButton = Button(this).apply {
            text = "Launch"
            isEnabled = false
            setOnClickListener { launch() }
        }
        root.addView(launchButton)

        // Game picker: every package we know how to rehost. Each button shows
        // whether that game is installed and at a supported build, and the
        // selection is remembered.
        root.addView(TextView(this).apply {
            text = "Game"
            textSize = 16f
            setTypeface(Typeface.DEFAULT, Typeface.BOLD)
            setPadding(0, dp(16), 0, dp(4))
        })
        gameButtons = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        root.addView(gameButtons)
        refreshGameButtons()

        refreshButton = Button(this).apply {
            text = "Refresh"
            setOnClickListener { onRefreshTapped() }
        }
        root.addView(refreshButton)

        root.addView(TextView(this).apply {
            text = "Storage"
            textSize = 16f
            setTypeface(Typeface.DEFAULT, Typeface.BOLD)
            setPadding(0, dp(16), 0, dp(4))
        })
        storageText = TextView(this).apply { textSize = 12f }
        root.addView(storageText)
        root.addView(Button(this).apply {
            text = "Allow access to the save folder"
            setOnClickListener { requestStorageAccess() }
        })

        root.addView(TextView(this).apply {
            text = "Mods"
            textSize = 16f
            setTypeface(Typeface.DEFAULT, Typeface.BOLD)
            setPadding(0, dp(16), 0, dp(4))
        })
        val modExtensions = Constants.MOD_EXTENSIONS.joinToString(" / ") { ".$it" }
        root.addView(TextView(this).apply {
            text = "Drop $modExtensions mod files in:\n" +
                   ModsRepository.modsDirs(this@MainActivity, selectedGame)
                       .joinToString("\n") { it.absolutePath }
            textSize = 11f
            setPadding(0, 0, 0, dp(8))
        })

        // The mod list is part of the page, not a scrollable of its own: the
        // whole screen scrolls, so a long mod list pushes the diagnostics
        // buttons down instead of trapping them behind a nested scroll.
        modList = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            layoutParams = LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT
            )
        }
        root.addView(modList)

        root.addView(TextView(this).apply {
            text = "Diagnostics"
            textSize = 16f
            setTypeface(Typeface.DEFAULT, Typeface.BOLD)
            setPadding(0, dp(16), 0, dp(4))
        })

        // "Enable mod hooks" was a checkbox; a button reads better and makes
        // the safe state (hooks off) the label rather than the absence of a
        // tick.
        val safeButton = Button(this).apply {
            text = safeModeLabel()
            setOnClickListener {
                val hooksNowEnabled = !LauncherSettings.hookEnabled(this@MainActivity)
                LauncherSettings.setHookEnabled(this@MainActivity, hooksNowEnabled)
                safeModeButton?.text = safeModeLabel()
                statusText.text = if (hooksNowEnabled) {
                    "Hooks enabled."
                } else {
                    "Safe mode: the game will run unmodified, so a crash then " +
                        "means the rehost itself is at fault, not a hook."
                }
            }
        }
        safeModeButton = safeButton
        root.addView(safeButton)

        // The log controls live in their own container so the whole group can
        // be hidden until the Refresh tap count unlocks it.
        logPanel = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            visibility = View.GONE
        }
        logPanel!!.addView(Button(this).apply {
            text = "View log"
            setOnClickListener {
                LogViewer.show(this@MainActivity, GameLoader.logFile(this@MainActivity))
            }
        })
        logPanel!!.addView(Button(this).apply {
            text = "View Java trace"
            setOnClickListener {
                LogViewer.show(this@MainActivity, JavaTrace.file(this@MainActivity))
            }
        })
        logPanel!!.addView(Button(this).apply {
            text = "Save log to Downloads"
            setOnClickListener {
                // Activity overload: on API <= 28 it requests the storage
                // permission first and finishes the save when it is granted.
                LogViewer.saveToDownloads(
                    this@MainActivity, GameLoader.logFile(this@MainActivity)
                )
            }
        })
        logPanel!!.addView(Button(this).apply {
            text = "Save Java trace to Downloads"
            setOnClickListener {
                LogViewer.saveToDownloads(
                    this@MainActivity, JavaTrace.file(this@MainActivity)
                )
            }
        })
        logPanel!!.addView(Button(this).apply {
            text = "Capture logcat"
            setOnClickListener {
                Logcat.capture(this@MainActivity, force = true)
                Toast.makeText(
                    this@MainActivity, "Logcat captured", Toast.LENGTH_SHORT
                ).show()
            }
        })
        logPanel!!.addView(Button(this).apply {
            text = "View logcat"
            setOnClickListener {
                LogViewer.show(
                    this@MainActivity, Logcat.file(this@MainActivity), "logcat"
                )
            }
        })
        logPanel!!.addView(TextView(this).apply {
            text = "Log file: ${GameLoader.logFile(this@MainActivity).absolutePath}\n" +
                   "Open it with View log (long-press the text to copy), or save a\n" +
                   "copy to Downloads. After a crash it records the faulting address."
        })
        root.addView(logPanel!!)

        // The page is a single scrolling column: the launcher has more content
        // than a phone screen holds (status, storage, every mod, then the
        // diagnostics), and only the mod list used to scroll -- so the buttons
        // at the bottom were unreachable on a small screen.
        setContentView(ScrollView(this).apply {
            isFillViewport = true
            addView(root)
        })
        refresh()
    }

    override fun onResume() {
        super.onResume()
        // The save root is cached; drop the cache so a grant made in Settings
        // while the launcher was in the background is picked up.
        Storage.refresh()
        refresh()
        // Coming back to the launcher after a crash is the moment the abort
        // reason is still in the buffer.
        Logcat.capture(this)
    }

    private fun refresh() {
        modList.removeAllViews()
        val pm = packageManager
        val installed = GamePackageUtils.isGameInstalled(pm, selectedGame)
        val version = if (installed) {
            val vc = GamePackageUtils.getGameVersionCode(pm, selectedGame)
            val vn = GamePackageUtils.getGameVersionName(pm, selectedGame)
            "$vn (code $vc)"
        } else "not installed"

        val supported = installed &&
                GamePackageUtils.getGameVersionCode(pm, selectedGame) ==
                selectedGame.supportedVersionCode

        // Both ABIs are hooked; say which table is in play so a report can be
        // tied to the right libnative.so.
        val primaryAbi = Build.SUPPORTED_ABIS.firstOrNull() ?: ""
        val abiNote = when {
            primaryAbi == "arm64-v8a" -> "64-bit device ✓"
            primaryAbi == "armeabi-v7a" -> "32-bit device ✓"
            else -> primaryAbi
        }

        statusText.text = buildString {
            append("${selectedGame.title}: $version\n")
            append(if (supported) "Supported build ✓\n" else
                   "WARNING: NKHook5 targets " +
                   "${selectedGame.supportedVersionName} " +
                   "(code ${selectedGame.supportedVersionCode})\n")
            append(abiNote)
        }
        launchButton.text = "Launch ${selectedGame.title}"
        launchButton.isEnabled = installed
        refreshGameButtons()

        val saveRoot = Storage.saveRoot(this, selectedGame)
        val publicRoot = Storage.publicRoot()
        storageText.text = buildString {
            append("Saves: ${saveRoot.absolutePath}\n")
            if (Storage.usingPublicRoot()) {
                append("Shared storage ✓ — survives a reinstall.\n")
            } else {
                append("Falling back to app storage: shared storage is not ")
                append("writable. Tap below to allow access to\n")
                append(publicRoot.absolutePath).append("\n")
                append("(needed so progress survives a reinstall).")
            }
        }

        val mods = ModsRepository.listMods(this, selectedGame)
        if (mods.isEmpty()) {
            modList.addView(TextView(this).apply { text = "No mods found." })
        }
        for (m in mods) {
            modList.addView(TextView(this).apply {
                text = "${m.name}  v${m.version}\n  ${m.file.name}  [${m.loadOrder}]"
                textSize = 13f
                setPadding(0, dp(8), 0, dp(8))
            })
        }
    }

    /** Rebuilds the game picker from the currently selected game. */
    private fun refreshGameButtons() {
        gameButtons.removeAllViews()
        for (g in Constants.games) {
            val label = g.title
            gameButtons.addView(Button(this).apply {
                text = label
                textSize = 12f
                isSelected = g.id == selectedGame.id
                isEnabled = GamePackageUtils.isGameInstalled(packageManager, g)
                setOnClickListener {
                    selectedGame = g
                    LauncherSettings.setSelectedGameId(this@MainActivity, g.id.id)
                    refresh()
                }
            })
        }
    }

    /**
     * Refresh press. The log buttons stay hidden until this has been pressed
     * ten times: they are diagnostics, and the launcher should not open looking
     * like a log viewer.
     */
    private fun onRefreshTapped() {
        if (++refreshTaps < kRefreshTapsForDiagnostics) {
            if (refreshTaps == kRefreshTapsForDiagnostics - 1)
                Toast.makeText(this, "One more…", Toast.LENGTH_SHORT).show()
        } else {
            showLogPanel()
        }
        refresh()
    }

    /** "Safe mode" is the inverted form of the old "Enable mod hooks" tick. */
    private fun safeModeLabel(): String =
        if (LauncherSettings.hookEnabled(this)) "Safe mode: OFF"
        else "Safe mode: ON"

    /** Reveals the log controls once Refresh has been pressed enough times. */
    private fun showLogPanel() {
        val panel = logPanel ?: return
        if (panel.visibility == View.VISIBLE) return
        panel.visibility = View.VISIBLE
        Toast.makeText(this, "Diagnostics unlocked", Toast.LENGTH_SHORT).show()
    }

    /**
     * Asks for the access shared storage needs. Android 11+ has no runtime
     * prompt for this: the user has to toggle All files access in Settings, so
     * we send them to the right screen. Android 10 and older use the ordinary
     * runtime permission.
     */
    private fun requestStorageAccess() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            val intent = Storage.grantIntent(this)
                ?: Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION)
            try {
                startActivity(intent)
            } catch (e: Exception) {
                Toast.makeText(
                    this, "Could not open the storage settings: ${e.message}",
                    Toast.LENGTH_LONG
                ).show()
            }
            return
        }
        requestPermissions(
            arrayOf(android.Manifest.permission.WRITE_EXTERNAL_STORAGE), reqStorage
        )
    }

    /**
     * Only the storage-permission answers are ours; everything else goes to the
     * framework. The log save that was waiting is completed by [LogViewer].
     */
    override fun onRequestPermissionsResult(
        requestCode: Int,
        permissions: Array<out String>,
        grantResults: IntArray
    ) {
        if (LogViewer.handlePermissionResult(this, requestCode, grantResults)) return
        if (requestCode == reqStorage) {
            Storage.refresh()
            refresh()
            val granted = grantResults.isNotEmpty() &&
                    grantResults[0] == PackageManager.PERMISSION_GRANTED
            Toast.makeText(
                this,
                if (granted) "Shared storage available"
                else "Storage permission denied — saves stay in app storage",
                Toast.LENGTH_LONG
            ).show()
            return
        }
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
    }

    private fun launch() {
        // A new launch gets a fresh trace; the previous run's trace is left
        // alone so a crash can still be read back afterwards.
        JavaTrace.reset(this)
        JavaTrace.log("launch: starting the game activity")
        try {
            val intent = Intent(this, GameActivity::class.java)
            intent.putExtra(GameActivity.EXTRA_GAME_ID, selectedGame.id.id)
            startActivity(intent)
        } catch (e: Exception) {
            Toast.makeText(this, "Could not launch: ${e.message}", Toast.LENGTH_LONG).show()
        }
    }

    private fun dp(v: Int): Int =
        TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v.toFloat(),
                                  resources.displayMetrics).toInt()
}
