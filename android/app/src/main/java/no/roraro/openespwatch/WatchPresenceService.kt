// SPDX-License-Identifier: AGPL-3.0-or-later
package no.roraro.openespwatch

import android.companion.CompanionDeviceService
import android.util.Log
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.launch
import java.time.LocalDateTime
import java.time.format.DateTimeFormatter

/**
 * The system binds this service when an associated watch comes into
 * Bluetooth range (CompanionDeviceManager presence observation), even when
 * the app is not running. We then check that watch's clock and fix it,
 * send it the forecast and read its battery statistics.
 */
class WatchPresenceService : CompanionDeviceService() {

    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main)

    companion object {
        private const val TAG = "WatchPresence"
        /** Don't reconnect more often than this when the watch flaps in and out of range. */
        private const val MIN_INTERVAL_MS = 10 * 60 * 1000L
    }

    // On API 33+ the AssociationInfo overload calls this one by default.
    @Deprecated("Replaced by onDeviceAppeared(AssociationInfo) on API 33")
    override fun onDeviceAppeared(address: String) {
        Log.i(TAG, "watch appeared: $address")
        if (!WatchStore.hasBtPermission(this)) return
        val addr = address.uppercase()
        if (System.currentTimeMillis() - WatchStore.lastSyncMillis(this, addr) < MIN_INTERVAL_MS) return
        val device = WatchStore.device(this, addr)

        scope.launch {
            try {
                WatchGatt.connect(this@WatchPresenceService, device).use { g ->
                    val offset = g.syncTime()
                    // Refresh the forecast too (cached for 30 min; uses the
                    // last known position when running in the background).
                    val wx = runCatching { g.pushWeather(this@WatchPresenceService) }
                        .onFailure { Log.w(TAG, "weather push failed", it) }
                    WatchStore.rememberName(this@WatchPresenceService, g)
                    runCatching { BattStats.update(this@WatchPresenceService, g) }
                        .onFailure { Log.w(TAG, "battery statistics failed", it) }
                    // Without the forecast, try again the next time it appears.
                    if (wx.isSuccess) WatchStore.setLastSyncMillis(this@WatchPresenceService, addr, System.currentTimeMillis())
                    val time = LocalDateTime.now().format(DateTimeFormatter.ofPattern("dd.MM HH:mm"))
                    WatchStore.setLastSyncText(this@WatchPresenceService, addr,
                        offset?.let { getString(R.string.presence_synced_offset, time, it.seconds) }
                            ?: getString(R.string.presence_synced_no_time, time))
                    Log.i(TAG, "synced, offset was $offset")
                }
            } catch (e: Exception) {
                Log.w(TAG, "sync failed", e)
            }
        }
    }

    @Deprecated("Replaced by onDeviceDisappeared(AssociationInfo) on API 33")
    override fun onDeviceDisappeared(address: String) {
        Log.i(TAG, "watch gone: $address")
    }

    override fun onDestroy() {
        scope.cancel()
        super.onDestroy()
    }
}
