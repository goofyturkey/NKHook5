package com.ninjakiwi

import android.annotation.SuppressLint
import android.app.Activity
import android.app.ActivityManager
import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.SystemClock
import android.provider.Settings
import android.util.Log
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.Surface
import android.view.SurfaceHolder
import android.view.SurfaceView
import android.view.WindowManager
import android.graphics.PixelFormat
import android.view.Choreographer

/**
 * The rehosted Bloons TD 5 activity.
 *
 * This class deliberately keeps the original package and class name: libnative
 * registers its callbacks with RegisterNatives on "com/ninjakiwi/MainActivity",
 * so the launcher must present a class with that exact name and these exact
 * native method signatures.
 *
 * The class is a from-scratch reimplementation of the small Java shell the
 * engine expects (surface + JNI callbacks + storage/device getters). It is not
 * the game's original code.
 *
 * # Why the up-call surface is so large
 *
 * The engine does not only use the RegisterNatives callbacks. It builds a
 * `CJavaClass` from the activity (GetObjectClass + NewGlobalRef) and then calls
 * `GetMethodID` for every Java method it wants, by name *and* JNI signature
 * (`0x501868` is the GetMethodID wrapper, `0x527aec`/`0x527550` are generic
 * call trampolines). A lookup that misses throws `NoSuchMethodError`; because
 * the engine immediately makes another JNI call afterwards, the pending
 * exception trips CheckJNI and aborts the process with SIGABRT.
 *
 * So: every method the engine resolves must exist here with the exact
 * signature it asks for. The signatures below were recovered from the
 * armeabi-v7a libnative.so by disassembling the GetMethodID sites and resolving
 * their PC-relative name/signature literal pairs (ANDROID_PORT.md §7.8); the
 * return types cross-check against the engine's own numeric method table.
 *
 * Methods the v7a binary never resolves are included anyway (harmless extra
 * methods), because the arm64 build resolves a superset and the same source is
 * compiled for both ABIs.
 */
class MainActivity : Activity() {

    /**
     * The game this activity is rehosting, chosen by the launcher and passed as
     * an intent extra. It decides whose libnative.so is loaded, which asset
     * archive the engine reads, and what the engine is told its own package and
     * version are.
     */
    private val game: com.nkhook.android.Constants.Game by lazy {
        val id = intent?.getIntExtra(EXTRA_GAME_ID, 0) ?: 0
        com.nkhook.android.Constants.GameId.fromId(id).let {
            com.nkhook.android.Constants.gameById(it)
        }
    }

    private var surfaceView: SurfaceView? = null
    private var surfaceReady = false

    /**
     * True once `nativeLoad` has run for this activity instance.
     *
     * `nativeLoad` is the one-time engine/data initialisation (it takes the
     * activity and the AssetManager, not a surface). It must not run again when
     * the surface is recreated, which is what happens every time the user
     * leaves the app and comes back.
     */
    private var engineLoaded = false

    @Volatile private var stopFrameLoop = false
    @Volatile private var frameLoopActive = false
    private var frameCount = 0L

    companion object {
        /**
         * The engine reads these two fields off the activity class. They are
         * `Context` constants in the original shell; a missing field is a
         * `NoSuchFieldError`, which aborts exactly like a missing method.
         */
        const val WINDOW_SERVICE: String = "window"
        const val SDK_INT: Int = 19
        private const val TAG = "NKHook5"

        /** Intent extra naming the game to rehost (a [Constants.GameId] id). */
        const val EXTRA_GAME_ID = "nkhook5_game_id"
    }

    // ---- native callbacks (RegisterNatives, 24 entries) -------------------
    // A method the game registers that this class does not declare makes
    // RegisterNatives fail for the whole class, so every entry is declared
    // even when nothing calls it.

    private external fun useImmersiveMode(a: Float, b: Float): Boolean
    private external fun nativeBackPressed()
    private external fun nativeLoad(activity: MainActivity, obj: Any?)
    private external fun nativeLowMemory(index: Int)
    private external fun nativeOrientationChanged(orientation: Int)
    private external fun nativePause()
    private external fun nativeResume()
    private external fun nativeResize(width: Int, height: Int)
    private external fun nativeSurfaceCreated(surface: Surface, width: Int, height: Int)
    private external fun nativeSurfaceDestroyed()
    private external fun nativeTick()
    private external fun nativeTouchEnded(x: Float, y: Float, pointerId: Int)
    private external fun nativeTouchCancelled(x: Float, y: Float, pointerId: Int)
    private external fun nativeTouchHeld(x: Float, y: Float, pointerId: Int, moved: Boolean)
    private external fun nativeTouchStarted(x: Float, y: Float, pointerId: Int)
    private external fun nativeUnload()
    private external fun nativeGainedAudioFocus()
    private external fun nativeLostAudioFocus(focusGained: Boolean)
    private external fun nativeGetPublicKey(): String
    private external fun nativeOnActivityResult(requestCode: Int, resultCode: Int, intent: Intent?)
    private external fun nativeNotificationReceived(flag: Boolean)
    private external fun nativeDeepLinkURI(uri: String?)
    private external fun nativeInputKeyDown(keyCode: Int, metaState: Int)
    private external fun nativeInputKeyUp(keyCode: Int, metaState: Int)

    // ---- software keyboard (CDroidKeyboard -> MainActivity) ----------------
    // Recovered from `CDroidKeyboard::CDroidKeyboard()`, which RegisterNatives
    // four methods. The Switch port documents the contract: the Java side
    // reports the field's WHOLE text, then "hidden".

    private external fun nativeKeyDown(keyCode: Int, metaState: Int)
    private external fun nativeBackSpace()
    private external fun nativeInputTextChanged(text: String?)
    private external fun nativeKeyboardHidden()

    // ---- Activity lifecycle ------------------------------------------------

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        com.nkhook.android.JavaTrace.start(this)
        com.nkhook.android.JavaTrace.log("game activity onCreate")
        com.nkhook.android.NKLog.i(
            "NKHook5", "game activity onCreate (package ${packageName})"
        )
        // The engine asks for its save path during nativeLoad, so record the
        // answer here: it is the one line that says where progress will go.
        com.nkhook.android.NKLog.i(
            "NKHook5",
            "save root: ${com.nkhook.android.Storage.saveRoot(this, game).absolutePath} " +
                "(shared storage: ${com.nkhook.android.Storage.usingPublicRoot()})"
        )

        // Load libnative and start the mod loader before any surface exists:
        // the engine starts reading assets during nativeLoad.
        try {
            val pkgInfo = packageManager.getPackageInfo(game.packageName, 0)
            val hookEnabled = com.nkhook.android.LauncherSettings.hookEnabled(this)
            com.nkhook.android.NKLog.i(
                "NKHook5", "rehosting ${game.title} (${game.packageName})"
            )
            if (!com.nkhook.android.GameLoader.prepare(
                    this, pkgInfo, hookEnabled, game
                )) {
                Log.e("NKHook5", "game/mod loader initialisation failed")
                // Do not just close: the log file says which step failed, and
                // without it the failure is indistinguishable from a crash.
                com.nkhook.android.LogViewer.show(
                    this, com.nkhook.android.GameLoader.logFile(this),
                    "NKHook5 could not start"
                )
                finish()
                return
            }
        } catch (e: Exception) {
            Log.e("NKHook5", "could not prepare the game", e)
            com.nkhook.android.LogViewer.show(
                this, com.nkhook.android.GameLoader.logFile(this),
                "NKHook5 could not start"
            )
            finish()
            return
        }

        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)

        val sv = SurfaceView(this)
        sv.holder.setFormat(PixelFormat.TRANSLUCENT)
        sv.holder.addCallback(object : SurfaceHolder.Callback {
            override fun surfaceCreated(holder: SurfaceHolder) {
                // The surface being (re)created is *not* the event that should
                // load the engine: nativeLoad does the whole data
                // initialisation, and running it again on every return from the
                // background left the engine holding a surface that no longer
                // existed -- a black screen with a live but blind frame loop.
                // The surface itself is handed over in surfaceChanged.
                if (!engineLoaded) {
                    // nativeLoad's second argument must be an AssetManager, not
                    // the activity: libnative feeds it straight to
                    // AAssetManager_fromJava, which reads AssetManager.mObject.
                    // It has to be the *game's* AssetManager (reflected by
                    // GameLoader), otherwise the engine cannot open BTD5.jet.
                    val am =
                        com.nkhook.android.GameLoader.gameAssetManager() ?: assets
                    com.nkhook.android.JavaTrace.log("surfaceCreated: nativeLoad")
                    nativeLoad(this@MainActivity, am)
                    engineLoaded = true
                } else {
                    com.nkhook.android.JavaTrace.log(
                        "surfaceCreated: reusing the loaded engine"
                    )
                }
            }

            override fun surfaceChanged(holder: SurfaceHolder, format: Int, w: Int, h: Int) {
                if (!surfaceReady) {
                    surfaceReady = true
                    nativeSurfaceCreated(holder.surface, w, h)
                    nativeResize(w, h)
                    nativeGainedAudioFocus()
                    nativeResume()
                    startFrameLoop()
                } else {
                    nativeResize(w, h)
                }
            }

            override fun surfaceDestroyed(holder: SurfaceHolder) {
                // Without clearing the flag the next surfaceChanged takes the
                // "already ready" branch and only resizes, so the engine keeps
                // presenting to the surface that was just destroyed -- the
                // screen stays black and touches go nowhere.
                surfaceReady = false
                haltFrameLoop()
                com.nkhook.android.JavaTrace.log("surfaceDestroyed")
                nativeSurfaceDestroyed()
            }
        })
        sv.setOnTouchListener { _, ev -> handleTouch(ev); true }
        surfaceView = sv
        setContentView(sv)
    }

    @SuppressLint("ClickableViewAccessibility")
    private fun handleTouch(ev: MotionEvent): Boolean {
        val pointer = ev.getPointerId(ev.actionIndex)
        val x = ev.getX(ev.actionIndex)
        val y = ev.getY(ev.actionIndex)
        when (ev.actionMasked) {
            MotionEvent.ACTION_DOWN -> nativeTouchStarted(x, y, pointer)
            MotionEvent.ACTION_POINTER_DOWN -> nativeTouchStarted(x, y, pointer)
            MotionEvent.ACTION_MOVE -> {
                for (i in 0 until ev.pointerCount)
                    nativeTouchHeld(ev.getX(i), ev.getY(i), ev.getPointerId(i), true)
            }
            MotionEvent.ACTION_UP -> nativeTouchEnded(x, y, pointer)
            MotionEvent.ACTION_POINTER_UP -> nativeTouchEnded(x, y, pointer)
            MotionEvent.ACTION_CANCEL -> nativeTouchCancelled(x, y, pointer)
        }
        return true
    }

    override fun onKeyDown(keyCode: Int, event: KeyEvent?): Boolean {
        nativeInputKeyDown(keyCode, event?.metaState ?: 0)
        return true
    }

    override fun onKeyUp(keyCode: Int, event: KeyEvent?): Boolean {
        nativeInputKeyUp(keyCode, event?.metaState ?: 0)
        return true
    }

    override fun onPause() {
        super.onPause()
        haltFrameLoop()
        nativePause()
    }

    /**
     * nativeTick() is the engine's per-frame entry point: it updates, renders
     * and presents in one call. The original activity scheduled it on
     * Choreographer; with no caller the engine never leaves its init path and
     * the window stays black.
     *
     * The callback is tracked so [haltFrameLoop] can cancel it. That matters:
     * Choreographer queues a callback, and `onPause` setting a flag alone left
     * a window where `onResume` arrived before the queued callback ran. It then
     * saw `frameLoopActive == true`, returned early without clearing the stop
     * flag, and the queued callback went on to kill the loop -- after which
     * nothing ever restarted it and the screen stayed black.
     */
    private var pendingFrameCallback: Choreographer.FrameCallback? = null

    private fun startFrameLoop() {
        // Clear any stale stop request first: a previous pause may have set it
        // after the last callback ran, and this resume must not inherit it.
        stopFrameLoop = false
        if (frameLoopActive) return
        frameLoopActive = true
        val cb = object : Choreographer.FrameCallback {
            override fun doFrame(frameTimeNanos: Long) {
                pendingFrameCallback = null
                if (!surfaceReady || stopFrameLoop) {
                    frameLoopActive = false
                    return
                }
                try {
                    nativeTick()
                } catch (t: Throwable) {
                    Log.e(TAG, "nativeTick failed", t)
                    stopFrameLoop = true
                    frameLoopActive = false
                    return
                }
                // One line a second: without it a black screen cannot be told
                // apart from a loop that is running but not drawing.
                if (++frameCount % 60L == 1L) {
                    com.nkhook.android.JavaTrace.log("tick frame $frameCount")
                }
                Choreographer.getInstance().postFrameCallback(this)
                pendingFrameCallback = this
            }
        }
        pendingFrameCallback = cb
        Choreographer.getInstance().postFrameCallback(cb)
    }

    private fun haltFrameLoop() {
        stopFrameLoop = true
        pendingFrameCallback?.let { Choreographer.getInstance().removeFrameCallback(it) }
        pendingFrameCallback = null
        frameLoopActive = false
    }

    override fun onResume() {
        super.onResume()
        startFrameLoop()
        nativeResume()
    }

    override fun onDestroy() {
        haltFrameLoop()
        nativeUnload()
        super.onDestroy()
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus) nativeGainedAudioFocus() else nativeLostAudioFocus(false)
    }

    /**
     * `(IILandroid/content/Intent;)V` — the engine resolves this by name too
     * (`PlayServicesInterface.cpp`), so the override must keep this exact
     * signature rather than narrow it.
     */
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        nativeOnActivityResult(requestCode, resultCode, data)
    }

    override fun onBackPressed() {
        nativeBackPressed()
    }

    // ---- storage paths -----------------------------------------------------

    /**
     * Where the engine writes its saves.
     *
     * This is the path behind `getInternalStoragePath`, `getStorageDirectory`,
     * `getSaveDirectory` and `getDataDirectory`, so it is the single switch that
     * moves the game's progress into shared storage (see
     * [com.nkhook.android.Storage]). It used to be `filesDir`, which is
     * unreachable from a file manager and dies with the app.
     */
    private fun internalPath(): String =
        com.nkhook.android.Storage.saveRoot(this, game).absolutePath

    private fun externalFilesPath(): String =
        getExternalFilesDir(null)?.absolutePath ?: filesDir.absolutePath

    // ---- up-calls the engine makes into com.ninjakiwi.MainActivity ---------
    // Signatures confirmed against the v7a libnative's GetMethodID sites.

    /** `()Ljava/lang/String;` — the package the engine thinks it is running in. */
    fun getBundleName(): String = game.packageName

    /** `()V` */
    fun quitApplication() {
        com.nkhook.android.NKLog.i("NKHook5", "up-call quitApplication")
        finish()
    }

    /** `(Ljava/lang/String;)I` — 1 if the URL was handed to the system. */
    fun openURL(url: String?): Int {
        if (url.isNullOrEmpty()) return 0
        return try {
            startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(url)))
            1
        } catch (e: Exception) {
            com.nkhook.android.NKLog.w("NKHook5", "openURL failed: ${e.message}")
            0
        }
    }

    /** `(Ljava/lang/String;)V` */
    fun copyToClipboard(text: String?) {
        if (text.isNullOrEmpty()) return
        try {
            val cm = getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
            cm.setPrimaryClip(ClipData.newPlainText("NKHook5", text))
        } catch (e: Exception) {
            com.nkhook.android.NKLog.w("NKHook5", "copyToClipboard failed", e)
        }
    }

    /** `()I` — 1 when the clipboard holds text. */
    fun hasClipboardTextEntry(): Int {
        return try {
            val cm = getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
            if (cm.hasPrimaryClip() && cm.primaryClip != null &&
                cm.primaryClip!!.itemCount > 0
            ) 1 else 0
        } catch (e: Exception) {
            0
        }
    }

    /** `()Ljava/lang/String;` */
    fun pasteFromClipboard(): String {
        return try {
            val cm = getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
            val item = cm.primaryClip?.getItemAt(0)
            item?.coerceToText(this)?.toString() ?: ""
        } catch (e: Exception) {
            ""
        }
    }

    /** `(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V` */
    fun startSendIntent(action: String?, type: String?, data: String?) {
        com.nkhook.android.NKLog.i(
            "NKHook5", "up-call startSendIntent($action, $type, $data)"
        )
    }

    /** `()J` — monotonic milliseconds. */
    fun getDeviceBootTime(): Long = SystemClock.elapsedRealtime()

    /** `(Ljava/lang/String;Ljava/lang/String;)V` */
    fun showMessageBox(title: String?, message: String?) {
        com.nkhook.android.NKLog.i("NKHook5", "message box [$title]: $message")
    }

    /** `()Ljava/lang/String;` */
    fun getUniqueID(): String = getUniqueDeviceID()

    /** `()Ljava/lang/String;` */
    fun getUniqueDeviceID(): String {
        return try {
            Settings.Secure.getString(contentResolver, Settings.Secure.ANDROID_ID)
                ?: "nkhook5"
        } catch (e: Exception) {
            "nkhook5"
        }
    }

    /** `()Ljava/lang/String;` */
    fun getDeviceID(): String = getUniqueDeviceID()

    /** `()Ljava/lang/String;` */
    fun getLanguageCode(): String = deviceLanguage()

    /** `()Ljava/lang/String;` */
    fun getDeviceLanguage(): String = deviceLanguage()

    /** `()Ljava/lang/String;` */
    fun getLanguage(): String = deviceLanguage()

    private fun deviceLanguage(): String =
        java.util.Locale.getDefault().language ?: "en"

    /** `(Z)V` */
    fun setScreenCanTimeout(can: Boolean) {
        if (can) window.clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        else window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
    }

    /** `()Ljava/lang/String;` */
    fun getInternalStoragePath(): String = internalPath()

    /** `()Ljava/lang/String;` */
    fun getExternalStoragePath(): String = externalFilesPath()

    /** `()Ljava/lang/String;` */
    fun getCacheStoragePath(): String = cacheDir.absolutePath

    // -- the engine's numeric method table (ANDROID_PORT.md §7.8) -----------
    // Return types are the engine's own (METHOD_TYPE_*); the v7a binary never
    // resolves most of these, so they are insurance for the arm64 build.

    fun getActivity(): MainActivity = this

    fun getAdID(): String = ""

    fun getCountryCode(): String = java.util.Locale.getDefault().country ?: "US"

    fun getCountry(): String = getCountryCode()

    fun getExecutablePath(): String =
        applicationInfo?.sourceDir ?: filesDir.absolutePath

    fun getExternalFilesPath(): String = externalFilesPath()

    fun getHttpProxyConfig(): String = ""

    fun getHttpProxyHostName(): String = ""

    fun getHttpProxyPort(): Int = 0

    /** `(Ljava/lang/String;)Lcom/ninjakiwi/CustomMediaPlayer;` — exact signature. */
    fun loadMusic(path: String?): CustomMediaPlayer = CustomMediaPlayer()

    fun getMemoryUsage(): Int {
        val rt = Runtime.getRuntime()
        return ((rt.totalMemory() - rt.freeMemory()) / (1024 * 1024)).toInt()
    }

    fun getNativeAudioFramesPerBuffer(): Int = 1024

    fun getNativeAudioSampleRate(): Int = 44100

    fun getNetworkType(): Int = 0

    /** `(Ljava/lang/String;Ljava/lang/String;I)I` */
    fun getValueFromKey(key: String?, fallback: String?, type: Int): Int {
        val def = fallback?.toIntOrNull() ?: 0
        return if (key.isNullOrEmpty()) def else prefs().getInt(key, def)
    }

    fun getVersionNumber(): Int = game.supportedVersionCode.toInt()

    fun getVersionName(): String = game.supportedVersionName

    /** `()I` — the engine's table types this as int. */
    fun isOnline(): Int = if (isNetworkAvailable()) 1 else 0

    fun getTotalSystemMemoryInBytes(): Long {
        return try {
            val mi = ActivityManager.MemoryInfo()
            (getSystemService(Context.ACTIVITY_SERVICE) as ActivityManager).getMemoryInfo(mi)
            mi.totalMem
        } catch (e: Exception) {
            2L * 1024 * 1024 * 1024
        }
    }

    fun getScreenSizeInches(): Double {
        return try {
            val dm = resources.displayMetrics
            val w = dm.widthPixels / dm.xdpi.toDouble()
            val h = dm.heightPixels / dm.ydpi.toDouble()
            Math.sqrt(w * w + h * h)
        } catch (e: Exception) {
            5.0
        }
    }

    fun getStoragePermissionGranted(): Boolean = true

    fun showStorageRequestExplanation(): Boolean = false

    fun GetIsSessionOpen(): Boolean = false

    fun SetKeyboardInputType(type: Int) { /* no soft keyboard in the rehost */ }

    fun SetKeyboardMaxCharacters(max: Int) { /* no-op */ }

    /** `(Z)V` */
    fun ShowKeyboard(show: Boolean) { /* no-op */ }

    fun addWindowFlags(flags: Int) {
        window.addFlags(flags)
    }

    fun clearWindowFlags(flags: Int) {
        window.clearFlags(flags)
    }

    fun performPermissionRequest(request: Int) { /* no-op */ }

    fun requestStoragePermission(request: Int) { /* no-op */ }

    fun runOnGameThread(runnable: Runnable) {
        runOnUiThread(runnable)
    }

    fun setAllowNativeKeyDown(allow: Boolean) { /* no-op */ }

    fun setInputDisabled(disabled: Boolean) { /* no-op */ }

    fun setNativeViewVisible(visible: Boolean) { /* no-op */ }

    fun showRatingPrompt() { /* no-op */ }

    /**
     * `(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V`
     * — the rating prompt the engine opens through `C_PlatformRatingInterface`.
     * The no-arg form above is what Bloons TD 5 resolves; Monkey City's engine
     * resolves this five-string overload instead, and a `GetMethodID` miss here
     * throws `NoSuchMethodError` that CheckJNI turns into a fatal abort.
     */
    fun showRatingPrompt(
        title: String?,
        message: String?,
        positive: String?,
        negative: String?,
        neutral: String?
    ) { /* no-op */ }

    /**
     * `(I)V` — registered natively by `C_PlatformRatingInterface` on the
     * cached `com/ninjakiwi/MainActivity` class (not on its own class). The
     * engine binds the name to its rating-result implementation, so the class
     * must declare it or `RegisterNatives` throws.
     */
    private external fun nativeRatingPromptResult(result: Int)

    /**
     * `(Landroid/content/Intent;I)V` — same signature as the framework method,
     * so this is an override; the engine resolves it by name on the activity
     * class and the lookup must still succeed.
     */
    override fun startActivityForResult(intent: Intent?, requestCode: Int) {
        try {
            super.startActivityForResult(intent, requestCode)
        } catch (e: Exception) {
            com.nkhook.android.NKLog.w("NKHook5", "startActivityForResult failed", e)
        }
    }

    /** `(Ljava/lang/String;Ljava/lang/String;I)V` */
    fun storeKeyValuePair(key: String?, value: String?, type: Int) {
        if (key == null) return
        prefs().edit().putString(key, value).apply()
    }

    // The engine resolves these on `com/ninjakiwi/MainActivity` with the
    // *exact* signatures below (recovered from the armeabi-v7a disassembly of
    // the music init at 0x50489c). `Any` would produce `Ljava/lang/Object;`
    // and `GetMethodID` would miss, so the parameter type is load-bearing.
    fun unloadMusic(player: CustomMediaPlayer?) { /* no-op */ }

    fun playMusic(player: CustomMediaPlayer?) { /* no-op */ }

    fun playMusicNoLoop(player: CustomMediaPlayer?) { /* no-op */ }

    fun pauseMusic(player: CustomMediaPlayer?) { /* no-op */ }

    fun setVolume(player: CustomMediaPlayer?, volume: Float) { /* no-op */ }

    /** `()V` — the engine's table lists `check` as void. */
    fun check() { /* licensed: the user owns the game */ }

    /** `(Ljava/lang/String;)V` — payload/OrderId check, also void. */
    fun check(payload: String?) { /* licensed */ }

    fun mkdirs(): Boolean = filesDir.mkdirs()

    fun mkdirs(path: String?): Boolean {
        if (path.isNullOrEmpty()) return false
        return java.io.File(path).mkdirs()
    }

    // -- name variants seen in the wild (other Ninja Kiwi shells) -----------

    fun getStorageDirectory(): String = internalPath()

    fun getSaveDirectory(): String = internalPath()

    fun getDataDirectory(): String = internalPath()

    fun isNetworkAvailable(): Boolean = com.nkhook.android.NetProbe.isOnline(this)

    fun hasNetworkConnection(): Boolean = isNetworkAvailable()

    fun getDeviceModel(): String = Build.MODEL ?: "Android"

    fun getModel(): String = getDeviceModel()

    fun getAndroidID(): String = getUniqueDeviceID()

    fun getInstallID(): String = getUniqueDeviceID()

    fun getBootTime(): Long = getDeviceBootTime()

    fun getElapsedRealtime(): Long = SystemClock.elapsedRealtime()

    fun showKeyboard(prompt: String?): Boolean = true

    fun showSoftKeyboard(prompt: String?): Boolean = true

    private fun prefs() = getSharedPreferences("nkhook5_store", Context.MODE_PRIVATE)
}
