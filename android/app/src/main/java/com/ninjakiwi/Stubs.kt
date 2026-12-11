package com.ninjakiwi

/**
 * Java shell stubs for the classes libnative up-calls into.
 *
 * The engine was written against Ninja Kiwi's original Java shell (store,
 * licensing, ads, play services, notifications). This launcher rehosts the
 * native library only, so those Java classes have to be provided here. They
 * behave the way the Switch port's offline shell does: the user owns the game,
 * nothing is purchasable, no ads, no network.
 *
 * Method signatures follow the up-call table recovered from libnative's
 * RegisterNatives data (see ANDROID_PORT.md). Anything not listed here will
 * fail to resolve; the engine is generally tolerant of a missing store/ads
 * backend but not of a missing class.
 */

/** Licensing: always report the user owns the game. */
class LicenseChecker {
    fun checkAccess(): Boolean = true
    fun check(): Boolean = true
    fun isLicensed(): Boolean = true
}

/** Store / billing: nothing purchasable. */
open class Store {
    // Callbacks the engine registers natively on this class (see
    // ANDROID_PORT.md §7.8). Declared so RegisterNatives succeeds; nothing in
    // the launcher calls them, because billing is disabled.
    private external fun _native_updateTransactionCallback(
        orders: Array<Order>, index: Int, flag: Boolean
    )
    private external fun _native_itemCallback(products: Array<Product>)
    private external fun _native_initCallback(flag: Boolean)
    private external fun _native_updateSubscriptionCallback(
        orders: Array<Order>, index: Int
    )
    private external fun _native_cancelTransactionCallback(flag: Boolean)
    private external fun _native_completeRestoreCallback()

    class Order
    class Product

    fun isBillingSupported(): Boolean = false
    fun queryProducts(): List<Any> = emptyList()
    fun getProducts(): List<Any> = emptyList()
    fun requestProductInfo(): List<Any> = emptyList()
    fun requestPurchase(product: String?): Boolean = false
    fun purchase(product: String?): Boolean = false
    fun buy(product: String?): Boolean = false
    fun restorePurchases(): Boolean = false
    fun consume(product: String?): Boolean = false
    fun consumeOrders(): Boolean = false
    fun verifyPayload(payload: String?): Boolean = true
    fun terminate() { /* no-op */ }
}

/** Ads (IronSource): never available. */
class IronSourceInterface {
    fun isReady(): Boolean = false
    fun isAvailable(): Boolean = false
    fun init() { /* no-op */ }
    fun show() { /* no-op */ }
    fun load() { /* no-op */ }
}

/** Play services: offline, not signed in, empty data. */
class PlayServicesInterface {
    fun isSignedIn(): Boolean = false
    fun isConnected(): Boolean = false
    fun isAvailable(): Boolean = false
    fun isSupported(): Boolean = false
    fun isEnabled(): Boolean = false
    fun getPlayerId(): String = ""
    fun getPlayerID(): String = ""
    fun getAccountId(): String = ""
    fun getPlayerName(): String = "Player"
    fun getDisplayName(): String = "Player"
    fun getNickname(): String = "Player"
    fun getToken(): String = ""
    fun getAuthCode(): String = ""
    fun getFriends(): List<Any> = emptyList()
    fun getInvites(): List<Any> = emptyList()
    fun getPlayers(): List<Any> = emptyList()
    fun login() { /* no-op */ }
    fun logout() { /* no-op */ }
    fun unlock() { /* no-op */ }
    fun submit() { /* no-op */ }
    fun load() { /* no-op */ }
}

/** Attribution / notifications: no-ops. */
class NKAttribution {
    fun start() { /* no-op */ }
    fun stop() { /* no-op */ }
}

class Notifications {
    fun schedule() { /* no-op */ }
    fun cancel() { /* no-op */ }
}

/**
 * Static ad/store callbacks the engine fires into Java. The original shell
 * declared these as native methods; here they are plain no-ops so the class
 * resolves and the calls land somewhere harmless.
 */
object JniToCpp {
    @JvmStatic fun didCacheInterstitial(str: String?) {}
    @JvmStatic fun didClickInterstitial() {}
    @JvmStatic fun didCloseInterstitial() {}
    @JvmStatic fun didDismissInterstitial() {}
    @JvmStatic fun everyplayRecordingStopped() {}
    @JvmStatic fun googlePlaySignedIn() {}
    @JvmStatic fun hideLoadingCircle() {}
    @JvmStatic fun itemPurchased(str: String) {}
    @JvmStatic fun itemRefunded(str: String) {}
    @JvmStatic fun promoImageDownloaded() {}
    @JvmStatic fun resumeSound() {}
    @JvmStatic fun rewardedVideoAdFinished(i: Int) {}
    @JvmStatic fun rewardedVideoAdHidden() {}
    @JvmStatic fun setupHSSAssets(str: String?, str2: String?) {}
    @JvmStatic fun showInterstitialFailed() {}
    @JvmStatic fun userDidAttemptToRateApp() {}
    @JvmStatic fun videoAdHidden() {}
    @JvmStatic fun videoAdShowed() {}
    @JvmStatic fun filesPicked(files: Array<String>) {}
    @JvmStatic fun fileShareFinished(success: Boolean) {}
    @JvmStatic fun textInputCaretToEnd() {}
    @JvmStatic fun textInputDone() {}
}

/**
 * Music player handle. The engine passes the returned object back to
 * playMusic/pauseMusic/...; we hand back a fresh handle each time.
 */
class CustomMediaPlayer {
    private var playing = false
    fun play(loop: Boolean) { playing = true }
    fun pause() { playing = false }
    fun stop() { playing = false }
    fun setVolume(volume: Float) { /* no-op */ }
}
