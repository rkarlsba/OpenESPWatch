// SPDX-License-Identifier: AGPL-3.0-or-later
package no.roraro.openespwatch

import android.Manifest
import android.bluetooth.BluetoothManager
import android.companion.CompanionDeviceManager
import android.content.Context
import android.content.pm.PackageManager
import android.os.Build

/** Shared state: which watch is associated, and when it was last synced. */
object WatchStore {
    private const val PREFS = "watch"

    fun hasBtPermission(ctx: Context): Boolean =
        ctx.checkSelfPermission(Manifest.permission.BLUETOOTH_CONNECT) == PackageManager.PERMISSION_GRANTED

    /** MAC address of the associated watch, upper case, or null. */
    @Suppress("DEPRECATION")
    fun address(ctx: Context): String? {
        val cdm = ctx.getSystemService(CompanionDeviceManager::class.java)
        val addr = if (Build.VERSION.SDK_INT >= 33) {
            cdm.myAssociations.firstNotNullOfOrNull { it.deviceMacAddress?.toString() }
        } else {
            cdm.associations.firstOrNull()
        }
        return addr?.uppercase()
    }

    fun device(ctx: Context) = address(ctx)?.let {
        ctx.getSystemService(BluetoothManager::class.java).adapter.getRemoteDevice(it)
    }

    var Context.lastSyncMillis: Long
        get() = getSharedPreferences(PREFS, Context.MODE_PRIVATE).getLong("last_sync", 0)
        set(v) = getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putLong("last_sync", v).apply()

    var Context.lastSyncText: String
        get() = getSharedPreferences(PREFS, Context.MODE_PRIVATE).getString("last_sync_text", "").orEmpty()
        set(v) = getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putString("last_sync_text", v).apply()
}
