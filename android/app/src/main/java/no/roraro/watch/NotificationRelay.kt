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

/**
 * Forwards notifications from the chosen apps (Signal by default) to the
 * watch over the paired BLE link. The connection stays open for a little
 * while after the last message so a burst goes out quickly.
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
    }

    override fun onListenerConnected() {
        scope.launch { sender() }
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
