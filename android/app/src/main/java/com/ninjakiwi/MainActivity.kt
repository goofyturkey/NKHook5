package com.ninjakiwi

import android.annotation.SuppressLint
import android.app.Activity
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.PixelFormat
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.util.Log
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.Surface
import android.view.SurfaceHolder
import android.view.SurfaceView
import android.view.WindowManager
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10

/**
 * The rehosted Bloons TD 5 activity.
 *
 * This class deliberately keeps the original package and class name: libnative
 * registers its callbacks with RegisterNatives on "com/ninjakiwi/MainActivity",
 * so the launcher must present a class with that exact name and these exact
 * native method signatures.
 *
 * The class is a from-scratch reimplementation of the small Java shell the
 * engine expects (GLSurfaceView + JNI callbacks + storage/device getters). It is
 * not the game's original code.
 */
class MainActivity : Activity() {

    private var surfaceView: SurfaceView? = null
    private var surfaceReady = false

    // ---- native callbacks (registered by libnative's JNI_OnLoad) ----------

    // The set below is the RegisterNatives table recovered from the game's own
    // libnative.so (24 entries for this class; see ANDROID_PORT.md). A method
    // the game registers that is missing here makes RegisterNatives fail for
    // the whole class, so every entry is declared even when nothing calls it.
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
    private external fun nativeLicenseResult(result: Int, reason: Int)
    private external fun nativeRVAvailability(available: Boolean)

    // ---- Activity lifecycle ------------------------------------------------

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        com.nkhook.android.JavaTrace.start(this)
        com.nkhook.android.JavaTrace.log("game activity onCreate")
        com.nkhook.android.NKLog.i(
            "NKHook5", "game activity onCreate (package ${packageName})"
        )

        // Load libnative and start the mod loader before any surface exists:
        // the engine starts reading assets during nativeLoad.
        try {
            val pkgInfo = packageManager.getPackageInfo(
                com.nkhook.android.Constants.GAME_PACKAGE, 0
            )
            val hookEnabled = com.nkhook.android.LauncherSettings.hookEnabled(this)
            if (!com.nkhook.android.GameLoader.prepare(this, pkgInfo, hookEnabled)) {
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
        requestWindowFeature(android.view.Window.FEATURE_NO_TITLE)

        val sv = SurfaceView(this)
        sv.holder.setFormat(PixelFormat.TRANSLUCENT)
        sv.holder.addCallback(object : SurfaceHolder.Callback {
            override fun surfaceCreated(holder: SurfaceHolder) {
                // nativeLoad's second argument must be an AssetManager, not the
                // activity: libnative feeds it straight to
                // AAssetManager_fromJava, which reads AssetManager.mObject. It
                // has to be the *game's* AssetManager (reflected by GameLoader),
                // otherwise the engine cannot open Assets/BTD5.jet.
                val am = com.nkhook.android.GameLoader.gameAssetManager() ?: assets
                com.nkhook.android.JavaTrace.log("surfaceCreated: nativeLoad")
                nativeLoad(this@MainActivity, am)
            }

            override fun surfaceChanged(holder: SurfaceHolder, format: Int, w: Int, h: Int) {
                if (!surfaceReady) {
                    surfaceReady = true
                    nativeSurfaceCreated(holder.surface, w, h)
                    nativeResume()
                } else {
                    nativeResize(w, h)
                }
            }

            override fun surfaceDestroyed(holder: SurfaceHolder) {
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

    override fun onResume() {
        super.onResume()
        nativeResume()
    }

    override fun onPause() {
        super.onPause()
        nativePause()
    }

    override fun onDestroy() {
        nativeUnload()
        super.onDestroy()
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus) nativeGainedAudioFocus() else nativeLostAudioFocus(false)
    }

    // ---- up-calls the engine makes into com.ninjakiwi.MainActivity ---------

    fun getBundleName(): String = packageName

    fun getDeviceLanguage(): String = "en"

    fun getDeviceModel(): String = Build.MODEL ?: "Android"

    fun getCountryCode(): String = "US"

    fun getUniqueDeviceID(): String = "nkhook5-android"

    fun getDeviceID(): String = getUniqueDeviceID()

    fun getStorageDirectory(): String = filesDir.absolutePath

    fun getExternalFilesDir(): String = getExternalFilesDir(null)?.absolutePath ?: filesDir.absolutePath

    fun getSaveDirectory(): String = filesDir.absolutePath

    fun getCacheStoragePath(): String = cacheDir.absolutePath

    fun isNetworkAvailable(): Boolean = false

    fun hasNetworkConnection(): Boolean = false

    fun hasClipboardTextEntry(): Int = 0

    fun openURL(url: String?): Int = 0

    fun copyToClipboard(text: String?) { /* no-op */ }

    fun setScreenCanTimeout(can: Boolean) { /* no-op */ }

    fun showMessageBox(title: String?, message: String?) { /* no-op */ }

    fun startSendIntent(data: Intent?) { /* no-op */ }

    fun showKeyboard(prompt: String?): Boolean = true

    fun showSoftKeyboard(prompt: String?): Boolean = true

    fun ShowKeyboard(show: Boolean) { /* no-op */ }

    fun SetKeyboardInputType(type: Int) { /* no-op */ }

    fun SetKeyboardMaxCharacters(max: Int) { /* no-op */ }
}
