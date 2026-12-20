// SPDX-License-Identifier: AGPL-3.0-or-later
package no.roraro.openespwatch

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
import kotlinx.coroutines.async
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.isActive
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
    /** What to write to the watch, and where (notification card or answer channel). */
    private val queue = Channel<Pair<java.util.UUID, ByteArray>>(capacity = 32)
    /** Conversations the watch knows, by their short id. */
    private val convs = java.util.concurrent.ConcurrentHashMap<String, StatusBarNotification>()
    /** Last text sent per notification key; apps re-post on every update. */
    private val lastText = LinkedHashMap<String, String>()

    companion object {
        private const val TAG = "NotificationRelay"
        private const val PREFS = "notify"
        const val SIGNAL = "org.thoughtcrime.securesms"
        const val MESSENGER = "com.facebook.orca"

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
            ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).getStringSet("apps", null) ?: setOf(SIGNAL, MESSENGER)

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

        /** Open links per watch address; other code may write over them. */
        val links = java.util.concurrent.ConcurrentHashMap<String, WatchGatt>()

        private const val ANSWER_MAX = 500
        private const val DEFAULT_REPLIES = "Ok 👍|Kommer snart|Kan ikke nå|Ring deg senere|Ja|Nei"

        fun replies(ctx: Context): String =
            ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).getString("replies", null) ?: DEFAULT_REPLIES

        fun setReplies(ctx: Context, v: String) {
            ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putString("replies", v).apply()
            for (g in links.values) {
                kotlinx.coroutines.GlobalScope.launch { runCatching { g.writeSetting("replies", v.take(180)) } }
            }
        }
        private const val REFRESH_MS = 30 * 60 * 1000L
        private const val BATT_REFRESH_MS = 5 * 60 * 1000L
    }

    override fun onListenerConnected() {
        Log.i(TAG, "listener connected")
        scope.launch { sender() }
        scope.launch { superviseLinks() }
    }

    /** One held link per associated watch; follows watches added or removed. */
    private suspend fun superviseLinks() {
        val jobs = mutableMapOf<String, kotlinx.coroutines.Job>()
        while (true) {
            val all = WatchStore.addresses(this)
            for (a in all) if (jobs[a]?.isActive != true) jobs[a] = scope.launch { holdLink(a) }
            for (a in jobs.keys - all.toSet()) jobs.remove(a)?.cancel()
            delay(30_000)
        }
    }

    /** Keeps a watch connected while allowed; reconnects when it comes back. */
    private suspend fun holdLink(address: String) {
        while (true) {
            keepLinked(this)
            keepLinked.first { it == true }
            val device = WatchStore.device(this, address)
            if (!WatchStore.hasBtPermission(this)) {
                delay(60_000)
                continue
            }
            // Bluetooth off: wait here. (A `continue` inside the try below
            // skipped the delay at the end and spun the main thread.)
            if (!bluetoothOn()) {
                delay(5_000)
                continue
            }
            var g: WatchGatt? = null
            try {
                Log.i(TAG, "waiting for $address")
                // A background connect started while Bluetooth goes off never
                // completes: give it up then, and start over once it's back.
                val gatt = coroutineScope {
                    val conn = async { WatchGatt.connect(this@NotificationRelay, device, background = true) }
                    launch {
                        while (conn.isActive && bluetoothOn()) delay(3_000)
                        conn.cancel()
                    }
                    try {
                        conn.await()
                    } catch (e: kotlinx.coroutines.CancellationException) {
                        if (!currentCoroutineContext().isActive) throw e
                        null
                    }
                }
                if (gatt != null) {
                    g = gatt
                    Log.i(TAG, "linked to $address")
                    links[address] = gatt
                    val requests = Channel<String>(capacity = 8)
                    gatt.onNotify = { uuid, v -> if (uuid == WatchProtocol.PHONE_REQUEST) requests.trySend(String(v, Charsets.UTF_8)) }
                    coroutineScope {
                        launch { keepLinked.first { it == false }; gatt.close() }
                        launch { gatt.disconnected.await(); requests.close() }
                        gatt.lowPower()
                        runCatching { gatt.subscribe(WatchProtocol.WIFI_SERVICE, WatchProtocol.PHONE_REQUEST) }
                            .onFailure { Log.w(TAG, "watch firmware has no request channel", it) }
                        runCatching { gatt.pushWeather(this@NotificationRelay) }
                        runCatching { gatt.writeSetting("replies", replies(this@NotificationRelay).take(180)) }
                        runCatching { syncConversations(gatt) }
                        WatchStore.rememberName(this@NotificationRelay, gatt)
                        runCatching { BattStats.update(this@NotificationRelay, gatt) }
                        // Battery samples as often as the watch takes them,
                        // the forecast every half hour.
                        val refresh = launch {
                            var n = 0
                            while (true) {
                                delay(BATT_REFRESH_MS)
                                if (++n % (REFRESH_MS / BATT_REFRESH_MS).toInt() == 0) {
                                    runCatching { gatt.pushWeather(this@NotificationRelay) }
                                }
                                runCatching { BattStats.update(this@NotificationRelay, gatt) }
                            }
                        }
                        for (r in requests) runCatching { answer(gatt, r) }.onFailure { Log.w(TAG, "request $r failed", it) }
                        refresh.cancel()
                        coroutineContext.cancelChildren()
                    }
                }
            } catch (e: kotlinx.coroutines.CancellationException) {
                throw e
            } catch (e: Exception) {
                Log.w(TAG, "link failed", e)
            } finally {
                // Also when cancelled, or the old client keeps the link busy.
                if (g != null) {
                    links.remove(address, g)
                    g.close()
                    Log.i(TAG, "link to $address closed")
                }
            }
            delay(5_000)
        }
    }

    private fun bluetoothOn(): Boolean =
        getSystemService(android.bluetooth.BluetoothManager::class.java)?.adapter?.isEnabled == true

    private suspend fun answer(g: WatchGatt, request: String) {
        if (request.startsWith("log\t")) {
            SyslogRelay.relay(request)
            return
        }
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
            "msg" -> when (p.getOrNull(1)) {
                "reply" -> if (p.size >= 4) reply(p[2], p.subList(3, p.size).joinToString("\t"))
                "read" -> if (p.size >= 3) markRead(p[2])
                "sync" -> syncConversations(g)
            }
            "web", "feed" -> {
                val out = try {
                    if (p[0] == "feed") when (p.getOrNull(1)) {
                        "list" -> Feeds.listAnswer(this)
                        "items" -> Feeds.itemsAnswer(this, p[2].toInt(), p.getOrNull(3)?.toInt() ?: 0)
                        "item" -> Feeds.itemAnswer(this, p[2].toInt(), p[3].toInt())
                        else -> null
                    } else when (p.getOrNull(1)) {
                        "page" -> WebReader.pageAnswer(p[2].toInt())
                        "links" -> WebReader.linksAnswer(p[2].toInt())
                        "link" -> { WebReader.link(p[2].toInt()); WebReader.pageAnswer(0) }
                        "back" -> { WebReader.back(); WebReader.pageAnswer(0) }
                        else -> null
                    }
                } catch (e: kotlinx.coroutines.CancellationException) {
                    throw e
                } catch (e: Exception) {
                    "weberr\n" + WebReader.fit(getString(R.string.error_prefix, e.describe(this)), 200)
                }
                out?.let { g.write(WatchProtocol.WIFI_SERVICE, WatchProtocol.PHONE_ANSWER, it.toByteArray(Charsets.UTF_8)) }
            }
        }
    }

    /* ---------- Conversations (the watch's Messages app) ---------- */

    private fun convId(sbn: StatusBarNotification) = Integer.toHexString(sbn.key.hashCode())

    private fun appLabel(pkg: String) = runCatching {
        packageManager.getApplicationLabel(packageManager.getApplicationInfo(pkg, 0)).toString()
    }.getOrDefault(pkg)

    private fun replyAction(n: Notification) =
        n.actions?.firstOrNull { a -> a.remoteInputs?.any { it.allowFreeFormInput } == true }

    /** "conv" answer for a notification, newest lines kept within the size limit. */
    private fun convPayload(id: String, sbn: StatusBarNotification): ByteArray {
        val n = sbn.notification
        val style = androidx.core.app.NotificationCompat.MessagingStyle.extractMessagingStyleFromNotification(n)
        val app = appLabel(sbn.packageName)
        val title = style?.conversationTitle?.toString()
            ?: n.extras.getCharSequence(Notification.EXTRA_TITLE)?.toString() ?: app
        data class Line(val sender: String, val me: Boolean, val text: String)
        val lines = style?.messages?.takeLast(8)?.map { m ->
            val me = m.person == null || m.person?.key?.let { it == style.user.key } == true ||
                m.person?.name?.toString() == style.user.name?.toString()
            Line(if (me) "" else m.person?.name?.toString().orEmpty(), me, m.text?.toString().orEmpty())
        } ?: listOf(Line(title, false, n.extras.getCharSequence(Notification.EXTRA_TEXT)?.toString().orEmpty()))
        val flags = (if (replyAction(n) != null) "r" else "") + (if (lines.lastOrNull()?.me != true) "u" else "")
        val head = "conv\n$id\t${WebReader.fit(app, 15)}\t${WebReader.fit(title, 39)}\t$flags\n"
        var size = head.toByteArray(Charsets.UTF_8).size
        val kept = ArrayDeque<String>()
        for (l in lines.asReversed()) {
            if (kept.size == 5) break
            val s = "${WebReader.fit(l.sender, 23)}\t${if (l.me) 1 else 0}\t${WebReader.fit(l.text, 100)}\n"
            val b = s.toByteArray(Charsets.UTF_8).size
            if (size + b > ANSWER_MAX) break
            kept.addFirst(s)
            size += b
        }
        return (head + kept.joinToString("")).toByteArray(Charsets.UTF_8)
    }

    private fun watched(sbn: StatusBarNotification) =
        enabled(this) && sbn.packageName in apps(this) && !sbn.isOngoing &&
            sbn.notification.flags and Notification.FLAG_GROUP_SUMMARY == 0

    /** Everything the watch should know, after (re)connecting. */
    private suspend fun syncConversations(g: WatchGatt) {
        g.write(WatchProtocol.WIFI_SERVICE, WatchProtocol.PHONE_ANSWER, "convs\n".toByteArray())
        convs.clear()
        val active = runCatching { activeNotifications }.getOrNull().orEmpty().filter(::watched)
        for (sbn in active.sortedBy { it.postTime }) {
            val id = convId(sbn)
            convs[id] = sbn
            g.write(WatchProtocol.WIFI_SERVICE, WatchProtocol.PHONE_ANSWER, convPayload(id, sbn))
        }
    }

    private fun reply(id: String, text: String) {
        val sbn = convs[id] ?: return
        val action = replyAction(sbn.notification) ?: return
        val inputs = action.remoteInputs
        val results = android.os.Bundle().apply { inputs.forEach { putCharSequence(it.resultKey, text) } }
        val intent = android.content.Intent()
        android.app.RemoteInput.addResultsToIntent(inputs, intent, results)
        action.actionIntent.send(this, 0, intent)
    }

    private fun markRead(id: String) {
        val sbn = convs[id] ?: return
        val read = sbn.notification.actions?.firstOrNull {
            it.semanticAction == Notification.Action.SEMANTIC_ACTION_MARK_AS_READ
        }
        if (read != null) read.actionIntent.send() else cancelNotification(sbn.key)
    }

    override fun onNotificationPosted(sbn: StatusBarNotification) {
        if (!watched(sbn)) return
        val n = sbn.notification
        val id = convId(sbn)
        convs[id] = sbn
        queue.trySend(WatchProtocol.PHONE_ANSWER to convPayload(id, sbn))
        // The user's own reply updates the notification too; no card for that.
        val style = androidx.core.app.NotificationCompat.MessagingStyle.extractMessagingStyleFromNotification(n)
        val last = style?.messages?.lastOrNull()
        if (style != null && last != null && (last.person == null ||
                last.person?.name?.toString() == style.user.name?.toString())) return
        val title = n.extras.getCharSequence(Notification.EXTRA_TITLE)?.toString().orEmpty()
        val text = lastMessage(n) ?: n.extras.getCharSequence(Notification.EXTRA_TEXT)?.toString().orEmpty()
        if (title.isEmpty() && text.isEmpty()) return
        if (lastText[sbn.key] == text) return
        lastText[sbn.key] = text
        if (lastText.size > 50) lastText.remove(lastText.keys.first())
        queue.trySend(WatchProtocol.NOTIFICATION to WatchProtocol.notificationPayload(appLabel(sbn.packageName), title, text))
    }

    override fun onNotificationRemoved(sbn: StatusBarNotification) {
        lastText.remove(sbn.key)
        val id = convId(sbn)
        if (convs.remove(id) != null) queue.trySend(WatchProtocol.PHONE_ANSWER to "convdel\n$id".toByteArray())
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

    /** Forwards to every watch: over its held link, else a short connection. */
    private suspend fun sender() {
        while (true) {
            val (chr, value) = queue.receive()
            if (!WatchStore.hasBtPermission(this)) continue
            for (address in WatchStore.addresses(this)) {
                val open = links[address]
                if (open != null && runCatching { open.write(WatchProtocol.WIFI_SERVICE, chr, value) }.isSuccess) continue
                try {
                    WatchGatt.connect(this@NotificationRelay, WatchStore.device(this@NotificationRelay, address)).use { g ->
                        g.write(WatchProtocol.WIFI_SERVICE, chr, value)
                    }
                } catch (e: kotlinx.coroutines.CancellationException) {
                    throw e
                } catch (e: Exception) {
                    Log.w(TAG, "forwarding to $address failed", e)
                }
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
