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
 * Every name *and* JNI signature below was recovered from the armeabi-v7a
 * libnative.so (see ANDROID_PORT.md §7.8). A `GetMethodID`/`GetFieldID` that
 * misses throws `NoSuchMethodError`/`NoSuchFieldError`, and the engine's next
 * JNI call then trips CheckJNI and aborts — so these are load-bearing, not
 * decoration.
 */

/**
 * Licensing. The engine's `GoogleLicensing.cpp` resolves
 * `check(Ljava/lang/String;)V` on this class.
 */
open class LicenseChecker {
    /**
     * `(II)V` — registered natively by `CGoogleLicensing::Init`. The engine
     * binds this name to its `ox94jnabared` implementation, so the class must
     * declare it or `RegisterNatives` throws `NoSuchMethodError` (which
     * CheckJNI then turns into a fatal abort on the next JNI call).
     *
     * `result` follows the Android LVL convention: 0 == licensed. The engine
     * maps 0 -> allow, 1 -> denied, -1 -> error.
     */
    external fun nativeLicenseResult(result: Int, reason: Int)

    /** `(Ljava/lang/String;)V` — payload / order id check. */
    fun check(payload: String?) {
        // The user owns the game; report the LVL "licensed" state.
        nativeLicenseResult(0, 0)
    }

    fun checkAccess(): Boolean = true

    fun isLicensed(): Boolean = true
}

/** The Google Play flavour; same answer as the base class. */
class GoogleLicenseChecker : LicenseChecker()

/**
 * Store / billing: nothing purchasable, so the engine stays on its offline
 * path. Method signatures are the ones `DroidStoreInterface.cpp` resolves.
 */
open class Store {
    // Callbacks the engine registers natively on this class. Declared so
    // RegisterNatives succeeds; nothing in the launcher calls them, because
    // billing is disabled.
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

    /** `(Z)V` — the store implementation the engine picked. */
    constructor(useGoogle: Boolean)

    constructor()

    /** Product record; all five fields are `Ljava/lang/String;`. */
    class Product {
        var ID: String = ""
        var Name: String = ""
        var Description: String = ""
        var Price: String = ""
        var CurrencyCode: String = ""
    }

    /** Order record; field names come from `DroidStoreInterface.cpp`. */
    class Order {
        var sProductID: String = ""
        var nPurchaseState: Int = 0
        var sPayload: String = ""
        var sSig: String = ""
        var sToken: String = ""
        var bIsAcknowledged: Boolean = false
    }

    // ---- store API the engine resolves by name+signature ------------------

    fun isBillingSupported(): Boolean = false

    fun queryProducts(): Array<Any> = emptyArray()

    fun getProducts(): Array<Any> = emptyArray()

    /** `([Ljava/lang/String;[Ljava/lang/String;)I` */
    fun requestProductInfo(products: Array<String>?, skus: Array<String>?): Int = 0

    /** `(Ljava/lang/String;Ljava/lang/String;ZZ)I` */
    fun requestPurchase(product: String?, orderId: String?, a: Boolean, b: Boolean): Int = 0

    /** `(Ljava/lang/String;Ljava/lang/String;I)V` */
    fun missingGoogleOrderId(orderId: String?, productId: String?, state: Int) { /* no-op */ }

    fun requestRestorePurchases(): Int = 0

    fun requestSubscriptions(): Int = 0

    fun refreshPurchases(): Int = 0

    /** `([Ljava/lang/String;)I` */
    fun consumeOrders(orders: Array<String>?): Int = 0

    /** `([Ljava/lang/String;)I` */
    fun acknowledgeOrders(orders: Array<String>?): Int = 0

    /** `(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)I` */
    fun verifyPayload(payload: String?, sig: String?, token: String?): Int = 1

    fun terminate() { /* no-op */ }

    // Convenience aliases other Ninja Kiwi shells use.
    fun purchase(product: String?): Boolean = false
    fun buy(product: String?): Boolean = false
    fun restorePurchases(): Boolean = false
    fun consume(product: String?): Boolean = false
    fun consumeOrders(): Boolean = false
}

/**
 * The store backends the engine picks between. They exist because the engine
 * resolves their class by name; every method they answer is inherited from
 * [Store], so `GetMethodID` finds it through the superclass.
 *
 * The engine also resolves `<init> (Z)V` on the *chosen* class (not on
 * [Store]), and constructors are not inherited — so each backend declares its
 * own `(Z)V` constructor or `GetMethodID` misses and `NewObject` fails.
 */
class GoogleStore : Store {
    constructor() : super(true)
    constructor(useGoogle: Boolean) : super(useGoogle)
}

class AmazonStore : Store {
    constructor() : super(false)
    constructor(useGoogle: Boolean) : super(useGoogle)
}

class NoStore : Store {
    constructor() : super(false)
    constructor(useGoogle: Boolean) : super(useGoogle)
}

/** Ads (IronSource): never available, and every callback is a no-op. */
class IronSourceInterface {
    // RegisterNatives table (11 entries) — the engine binds these as native
    // methods, so the class must declare them or the whole registration fails.
    private external fun nativeOnRewardedVideoAdOpened()
    private external fun nativeOnRewardedVideoAdClosed()
    private external fun nativeOnRewardedVideoAvailabilityChanged(available: Boolean)
    private external fun nativeOnRewardedVideoAdShowFailed()
    private external fun nativeOnRewardedVideoAdRewarded(unit: String?, amount: Int)
    private external fun nativeOnInterstitialAdReady()
    private external fun nativeOnInterstitialAdLoadFailed()
    private external fun nativeOnInterstitialAdOpened()
    private external fun nativeOnInterstitialAdClosed()
    private external fun nativeOnInterstitialAdShowSucceeded()
    private external fun nativeOnInterstitialAdShowFailed()

    /** `(Ljava/lang/String;)V` */
    fun showRewardedVideo(unit: String?) { /* no ads */ }

    /** `(Ljava/lang/String;)Z` */
    fun isRewardedVideoAvailable(unit: String?): Boolean = false

    /** `(Ljava/lang/String;Ljava/lang/String;Z)V` */
    fun initAdQuality(appId: String?, key: String?, flag: Boolean) { /* no-op */ }

    fun showInterstitial(unit: String?) { /* no-op */ }

    fun loadInterstitial(unit: String?) { /* no-op */ }

    fun showOfferwall(unit: String?) { /* no-op */ }

    fun isReady(): Boolean = false
    fun isAvailable(): Boolean = false
    fun init() { /* no-op */ }
    fun show() { /* no-op */ }
    fun load() { /* no-op */ }
}

/** Play services: offline, not signed in, empty-but-valid data. */
class PlayServicesInterface {
    /**
     * The two methods the engine binds natively on this class
     * (`CPlayServicesInterface::Init`). Both must exist or `RegisterNatives`
     * throws `NoSuchMethodError`.
     */
    external fun PlayServices_LoginCompleted(result: Int, message: String?)

    /**
     * `(Ljava/lang/String;Ljava/lang/String;)V` — Bloons TD 5's second entry.
     * Monkey City registers a different second entry (see below) but keeps the
     * class name, so both are declared.
     */
    external fun PlayServices_GotPlayerDetails(playerId: String?, displayName: String?)

    // ---- Monkey City additions -------------------------------------------
    // Bloons Monkey City 1.13 registers four methods on this class (arm64
    // `0x153b318`). A name the engine binds that is not declared here makes the
    // whole RegisterNatives call throw `NoSuchMethodError`.

    /** `([Lcom/ninjakiwi/PlayServicesInterface$PlayerDetails;)V` */
    external fun PlayServices_FriendsCompleted(friends: Array<PlayerDetails>)

    /** `(Ljava/util/ArrayList;)V` */
    external fun PlayServices_SendInvitesCompleted(invites: java.util.ArrayList<Any>?)

    /** `(Ljava/lang/String;Ljava/lang/String;)V` */
    external fun PlayServices_ReceivedInvite(playerId: String?, displayName: String?)

    /**
     * Up-calls the engine resolves on this class, recovered from the armeabi-v7a
     * `CJavaClass::Call` sites (`0x527550`). Each is `(name, signature)`:
     * `Init (ZILjava/lang/String;)V` @`0x57708e`, `Connect (Z)V` @`0x5772f8`,
     * `GetPlayerDetails ()V` @`0x576cd4`, `GetFriendDetails ()V` @`0x576db6`,
     * `OpenAchievementView ()V` @`0x577566`.
     */
    fun Init(flag: Boolean, value: Int, message: String?) { /* no-op */ }

    fun Connect(flag: Boolean) { /* no-op */ }

    fun GetPlayerDetails() { /* no-op */ }

    fun GetFriendDetails() { /* no-op */ }

    // Monkey City's engine resolves these two *names* with an object-returning
    // signature (`()Lcom/ninjakiwi/PlayServicesInterface$PlayerDetails;`),
    // while Bloons TD 5 resolves the same names as `()V`. The JVM keeps them
    // apart by descriptor, so both are emitted: the functions above are `()V`
    // and these getters carry the object descriptor under the same name.
    // A `GetMethodID` miss throws `NoSuchMethodError`, which CheckJNI turns
    // into a fatal abort on the engine's next JNI call, so both are needed.
    @get:JvmName("GetPlayerDetails")
    val localPlayerDetails: PlayerDetails
        get() = PlayerDetails()

    @get:JvmName("GetFriendDetails")
    val localFriendDetails: PlayerDetails
        get() = PlayerDetails()

    fun OpenAchievementView() { /* no-op */ }

    /** `(Ljava/lang/String;F)V` — achievement id + progress. */
    fun SubmitAchievement(id: String?, progress: Float) { /* no-op */ }

    /** `(IILandroid/content/Intent;)V` */
    fun onActivityResult(requestCode: Int, resultCode: Int, data: android.content.Intent?) { /* no-op */ }

    /** `(Ljava/lang/String;Ljava/lang/String;)V` */
    fun SubmitScore(leaderboard: String?, score: String?) { /* no-op */ }

    fun isSignedIn(): Boolean = false
    fun isConnected(): Boolean = false
    fun isAvailable(): Boolean = false
    fun isSupported(): Boolean = false
    fun isEnabled(): Boolean = false

    // Object-returning getters must be non-NULL or the engine dereferences
    // NULL and dies; empty strings are the safe answer.
    fun getPlayerId(): String = ""
    fun getPlayerID(): String = ""
    fun getAccountId(): String = ""
    fun getPlayerName(): String = "Player"
    fun getDisplayName(): String = "Player"
    fun getNickname(): String = "Player"
    fun getToken(): String = ""
    fun getAuthCode(): String = ""
    fun getFriends(): Array<Any> = emptyArray()
    fun getInvites(): Array<Any> = emptyArray()
    fun getPlayers(): Array<Any> = emptyArray()
    fun getPlayerDetails(): PlayerDetails = PlayerDetails()

    fun login() { /* no-op */ }
    fun logout() { /* no-op */ }
    fun unlock() { /* no-op */ }
    fun submit() { /* no-op */ }
    fun load() { /* no-op */ }

    /** Player record; both fields are `Ljava/lang/String;`. */
    class PlayerDetails {
        var playerID: String = ""
        var displayName: String = ""
    }
}

/**
 * Login web view (`C_NKLoginWebView_android`).
 *
 * Bloons Monkey City's engine resolves `com/ninjakiwi/NKLoginWebView`, constructs
 * it with `<init> ()V`, then calls `showWithQuery`, `injectJavascript`, `show`
 * and `hide` by name+signature. The four `RegisterNatives` entries
 * (`ManualClose`, `DidHide`, `LoginFailed`, `UrlRequested`) are bound as native
 * methods, so all of them must be declared or registration throws.
 *
 * Nothing here talks to a server: the launcher has no Ninja Kiwi account
 * backend, so the view is inert.
 */
class NKLoginWebView {
    /** `()V` */
    constructor()

    // RegisterNatives table (4 entries), arm64 `0x1539ee0`.
    private external fun ManualClose()
    private external fun DidHide()
    private external fun LoginFailed()

    /** `(Ljava/lang/String;)Z` */
    private external fun UrlRequested(url: String?): Boolean

    /** `(Ljava/lang/String;IIII)V` — query + four int parameters. */
    fun showWithQuery(
        query: String?, a: Int, b: Int, c: Int, d: Int
    ) { /* no login backend */ }

    /** `(Ljava/lang/String;)V` */
    fun injectJavascript(script: String?) { /* no-op */ }

    /** `()V` */
    fun show() { /* no-op */ }

    /** `()V` */
    fun hide() { /* no-op */ }

    /** `()V` — also resolved by the engine. */
    fun setImmersiveFlags() { /* no-op */ }
}

/**
 * Consent / TCF string collector (`NK_Usercentrics`).
 *
 * Constructed with `<init> ()V`, then the engine calls `configureOptions` and
 * `showConsentUI`. The five `RegisterNatives` entries are bound as native
 * methods and must be declared.
 */
class NKUserCentrics {
    /** `()V` */
    constructor()

    // RegisterNatives table (5 entries), arm64 `0x153ad68`.
    private external fun nativeConsentCollectedSuccess()
    private external fun nativeConsentReadySuccess()
    private external fun nativeConsentReadyFailure()

    /** `(Ljava/lang/String;ZLjava/lang/String;Ljava/lang/String;)V` */
    private external fun nativeServiceConsent(
        service: String?, consent: Boolean, a: String?, b: String?
    )

    /** `(Ljava/lang/String;)V` */
    private external fun nativeTCFString(tcf: String?)

    /** `(Ljava/lang/String;Z)V` */
    fun configureOptions(options: String?, flag: Boolean) { /* no-op */ }

    /** `(Z)V` */
    fun showConsentUI(flag: Boolean) { /* no-op */ }
}

/**
 * Attribution / install tracking.
 *
 * The engine's `NKAttribution` wrapper (`nk_udid.cpp`) resolves three methods
 * on this class by name+signature and calls them during start-up. A miss throws
 * `NoSuchMethodError`, and because the wrapper never clears it the engine's next
 * JNI call trips CheckJNI — on device this surfaced as a flood of
 * `NoSuchMethodError: no non-static method
 * "Lcom/ninjakiwi/NKAttribution;.hasInfo()Z"` immediately before a SIGSEGV in
 * `libnative.so`. All three are load-bearing.
 */
class NKAttribution {
    /**
     * `()Z` — recovered up-call: v7a `0x5d0a76`, arm64 `0x8a209c`. The engine
     * asks whether the attribution object has data before requesting the id.
     */
    fun hasInfo(): Boolean = false

    /** `()Ljava/lang/String;` — recovered up-call: v7a `0x5d0b04`, arm64 `0x8a2138`. */
    fun getAppSetId(): String = ""

    /** `()V` — recovered up-call: v7a `0x5d09fe`, arm64 `0x8a2008`. */
    fun requestAppSetID() { /* no-op */ }

    fun start() { /* no-op */ }
    fun stop() { /* no-op */ }
}

/**
 * Push notifications. `C_NotificationsAndroid::Init()` resolves six methods on
 * this class and logs (but survives) a failure, so a wrong signature here is
 * not fatal — still, they are declared to the recovered signatures.
 */
class Notifications {
    /**
     * `(Ljava/lang/String;)V` — the one method the engine binds natively on
     * this class (`C_NotificationsAndroid::Init`). Undeclared, the
     * `RegisterNatives` call throws and CheckJNI aborts.
     */
    external fun Notifications_PushNotesRegistrationSuccessful(token: String?)

    /** `(JLjava/lang/String;Ljava/lang/String;I)V` */
    fun ScheduleNotifications(
        whenMs: Long, title: String?, body: String?, kind: Int
    ) { /* no-op */ }

    /** `()V` — recovered signature. */
    fun CancelNotifications() { /* no-op */ }

    /** `(ILjava/lang/String;)V` — older shells pass an id and a tag. */
    fun CancelNotifications(id: Int, tag: String?) { /* no-op */ }

    /** `()V` */
    fun Init() { /* no-op */ }

    /** `(ILjava/lang/String;)V` */
    fun setGroupSummaryText(id: Int, text: String?) { /* no-op */ }

    /** `()V` */
    fun RegisterForPushNotifications() { /* no-op */ }

    /** `()Ljava/lang/String;` */
    fun GetFirebaseToken(): String = ""
}

/**
 * Music player handle. The engine passes the object returned by
 * `MainActivity.loadMusic` back to playMusic/pauseMusic/..., so it only needs
 * to be a stable non-NULL reference.
 */
class CustomMediaPlayer {
    private var playing = false
    fun play(loop: Boolean) { playing = true }
    fun pause() { playing = false }
    fun stop() { playing = false }
    fun setVolume(volume: Float) { /* no-op */ }
}
