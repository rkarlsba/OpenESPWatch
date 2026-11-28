// SPDX-License-Identifier: AGPL-3.0-or-later
package no.roraro.watch

import android.app.Notification
import android.content.ComponentName
import android.content.Context
import android.provider.Settings
import android.service.notification.NotificationListenerService
import android.service.notification.StatusBarNotification
import android.util.Log
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.channels.Channel
import kotlinx.coroutines.launch
import kotlinx.coroutines.withTimeoutOrNull
import kotlinx.coroutines.cancelChildren
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.first

/**
 * Forwards notifications from the chosen apps (Signal by default) to the
 * watch over the paired BLE link.
 *
 * Unless turned off ("keep connected"), the service also holds a
 * low-power connection to the watch whenever it is in range and answers
 * its requests (phone_link.h in the firmware): place searches through the
 * phone's internet, and fresh forecasts. It also keeps the watch told
 * where the phone is. Without that link, each message opens a connection
 * of its own, kept for a little while so a burst goes out quickly.
 */
class NotificationRelay : NotificationListenerService() {

    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main)
    private val queue = Channel<ByteArray>(capacity = 16)
    /** Last text sent per notification key; apps re-post on every update. */
    private val lastText = LinkedHashMap<String, String>()

    companion object {
        private const val TAG = "NotificationRelay"
        private const val IDLE_MS = 30_000L
        private const val PREFS = "notify"
        const val SIGNAL = "org.thoughtcrime.securesms"

        fun accessGranted(ctx: Context): Boolean {
            val me = ComponentName(ctx, NotificationRelay::class.java).flattenToString()
            return Settings.Secure.getString(ctx.contentResolver, "enabled_notification_listeners")
                ?.split(':')?.contains(me) == true
        }

        fun enabled(ctx: Context): Boolean =
            ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).getBoolean("enabled", true)

        fun setEnabled(ctx: Context, v: Boolean) =
            ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putBoolean("enabled", v).apply()

        fun apps(ctx: Context): Set<String> =
            ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).getStringSet("apps", null) ?: setOf(SIGNAL)

        fun setApps(ctx: Context, v: Set<String>) =
            ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putStringSet("apps", v).apply()

        /** Keep a connection to the watch open (process-wide, watched by the service). */
        val keepLinked = MutableStateFlow<Boolean?>(null)

        fun keepLinked(ctx: Context): Boolean =
            keepLinked.value ?: ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).getBoolean("keep_link", true)
                .also { keepLinked.value = it }

        fun setKeepLinked(ctx: Context, v: Boolean) {
            ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putBoolean("keep_link", v).apply()
            keepLinked.value = v
        }

        /** The open link, if any; other code may write over it. */
        @Volatile var link: WatchGatt? = null
            private set

        private const val ANSWER_MAX = 600
        private const val REFRESH_MS = 30 * 60 * 1000L
    }

    override fun onListenerConnected() {
        Log.i(TAG, "listener connected")
        scope.launch { sender() }
        scope.launch { holdLink() }
    }

    /** Keeps the watch connected while allowed; reconnects when it comes back. */
    private suspend fun holdLink() {
        while (true) {
            keepLinked(this)
            keepLinked.first { it == true }
            val device = WatchStore.device(this)
            if (device == null || !WatchStore.hasBtPermission(this)) {
                delay(60_000)
                continue
            }
            var g: WatchGatt? = null
            try {
                Log.i(TAG, "waiting for the watch")
                val gatt = WatchGatt.connect(this, device, background = true)
                g = gatt
                Log.i(TAG, "linked")
                link = gatt
                val requests = Channel<String>(capacity = 8)
                gatt.onNotify = { uuid, v -> if (uuid == WatchProtocol.PHONE_REQUEST) requests.trySend(String(v, Charsets.UTF_8)) }
                coroutineScope {
                    launch { keepLinked.first { it == false }; gatt.close() }
                    launch { gatt.disconnected.await(); requests.close() }
                    gatt.lowPower()
                    runCatching { gatt.subscribe(WatchProtocol.WIFI_SERVICE, WatchProtocol.PHONE_REQUEST) }
                        .onFailure { Log.w(TAG, "watch firmware has no request channel", it) }
                    runCatching { gatt.pushWeather(this@NotificationRelay) }
                    val refresh = launch {
                        while (true) {
                            delay(REFRESH_MS)
                            runCatching { gatt.pushWeather(this@NotificationRelay) }
                        }
                    }
                    for (r in requests) runCatching { answer(gatt, r) }.onFailure { Log.w(TAG, "request $r failed", it) }
                    refresh.cancel()
                    coroutineContext.cancelChildren()
                }
            } catch (e: kotlinx.coroutines.CancellationException) {
                throw e
            } catch (e: Exception) {
                Log.w(TAG, "link failed", e)
            } finally {
                // Also when cancelled, or the old client keeps the link busy.
                g?.close()
                link = null
                Log.i(TAG, "link closed")
            }
            delay(5_000)
        }
    }

    private suspend fun answer(g: WatchGatt, request: String) {
        val p = request.split('\t')
        when (p[0]) {
            "search" -> if (p.size >= 3) {
                val query = p[2]
                val lang = p[1].ifBlank { null }
                val near = p.getOrNull(3)?.split('|')?.mapNotNull { it.toDoubleOrNull() }?.takeIf { it.size == 2 }
                    ?: Weather.location(this)?.let { listOf(it.latitude, it.longitude) }
                val places = if (near != null) Weather.searchNear(query, near[0], near[1], lang)
                    else Weather.searchPlaces(query, lang)
                val sb = StringBuilder("places\n").append(query).append('\n')
                for (pl in places.take(8)) {
                    val line = "%s|%s|%.4f|%.4f\n".format(java.util.Locale.ROOT,
                        pl.name.replace('|', ' '), pl.region.replace('|', ' '), pl.lat, pl.lon)
                    if ((sb.toString() + line).toByteArray(Charsets.UTF_8).size > ANSWER_MAX) break
                    sb.append(line)
                }
                g.write(WatchProtocol.WIFI_SERVICE, WatchProtocol.PHONE_ANSWER, sb.toString().toByteArray(Charsets.UTF_8))
            }
            "weather" -> g.pushWeather(this, force = true)
        }
    }

    override fun onNotificationPosted(sbn: StatusBarNotification) {
        if (!enabled(this) || sbn.packageName !in apps(this)) return
        val n = sbn.notification
        if (sbn.isOngoing || n.flags and Notification.FLAG_GROUP_SUMMARY != 0) return
        val title = n.extras.getCharSequence(Notification.EXTRA_TITLE)?.toString().orEmpty()
        val text = lastMessage(n) ?: n.extras.getCharSequence(Notification.EXTRA_TEXT)?.toString().orEmpty()
        if (title.isEmpty() && text.isEmpty()) return
        if (lastText[sbn.key] == text) return
        lastText[sbn.key] = text
        if (lastText.size > 50) lastText.remove(lastText.keys.first())
        val app = runCatching {
            packageManager.getApplicationLabel(packageManager.getApplicationInfo(sbn.packageName, 0)).toString()
        }.getOrDefault(sbn.packageName)
        queue.trySend(WatchProtocol.notificationPayload(app, title, text))
    }

    override fun onNotificationRemoved(sbn: StatusBarNotification) {
        lastText.remove(sbn.key)
    }

    /** The newest message of a MessagingStyle notification, with its sender in group chats. */
    private fun lastMessage(n: Notification): String? {
        @Suppress("DEPRECATION")  // the typed overload needs API 33
        val msgs = n.extras.getParcelableArray(Notification.EXTRA_MESSAGES) ?: return null
        val last = msgs.lastOrNull() as? android.os.Bundle ?: return null
        val text = last.getCharSequence("text")?.toString() ?: return null
        val group = n.extras.getBoolean(Notification.EXTRA_IS_GROUP_CONVERSATION)
        val who = last.getCharSequence("sender")?.toString()
        return if (group && !who.isNullOrEmpty()) "$who: $text" else text
    }

    private suspend fun sender() {
        while (true) {
            val first = queue.receive()
            // Over the open link; on failure fall through to a connection of our own.
            val open = link
            if (open != null && runCatching { open.writeNotification(first) }.isSuccess) continue
            val device = WatchStore.device(this) ?: continue
            if (!WatchStore.hasBtPermission(this)) continue
            try {
                WatchGatt.connect(this, device).use { g ->
                    g.writeNotification(first)
                    while (true) {
                        val next = withTimeoutOrNull(IDLE_MS) { queue.receive() } ?: break
                        g.writeNotification(next)
                    }
                }
            } catch (e: kotlinx.coroutines.CancellationException) {
                throw e
            } catch (e: Exception) {
                Log.w(TAG, "forwarding failed", e)
            }
        }
    }

    override fun onListenerDisconnected() {
        scope.coroutineContext[kotlinx.coroutines.Job]?.children?.forEach { it.cancel() }
    }

    override fun onDestroy() {
        scope.cancel()
        super.onDestroy()
    }
}
