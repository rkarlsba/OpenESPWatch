// SPDX-License-Identifier: AGPL-3.0-or-later
package no.roraro.openespwatch

import android.Manifest
import android.annotation.SuppressLint
import android.bluetooth.BluetoothManager
import android.companion.CompanionDeviceManager
import android.content.Context
import android.content.pm.PackageManager
import android.os.Build

/**
 * Shared state: the associated watches (one or more, e.g. an ESP32-S3 and
 * an ESP32-C6 watch), which one the app's screen works on, and when each
 * was last synced.
 */
object WatchStore {
    private const val PREFS = "watch"

    fun hasBtPermission(ctx: Context): Boolean =
        ctx.checkSelfPermission(Manifest.permission.BLUETOOTH_CONNECT) == PackageManager.PERMISSION_GRANTED

    /** MAC addresses of all associated watches, upper case. */
    @Suppress("DEPRECATION")
    fun addresses(ctx: Context): List<String> {
        val cdm = ctx.getSystemService(CompanionDeviceManager::class.java)
        val all = if (Build.VERSION.SDK_INT >= 33) {
            cdm.myAssociations.mapNotNull { it.deviceMacAddress?.toString() }
        } else {
            cdm.associations
        }
        return all.map { it.uppercase() }.distinct()
    }

    /** The watch the app's screen works on: the chosen one, else the first. */
    fun address(ctx: Context): String? {
        val all = addresses(ctx)
        val chosen = ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).getString("selected", null)
        return chosen?.takeIf { it in all } ?: all.firstOrNull()
    }

    fun select(ctx: Context, address: String) =
        ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putString("selected", address).apply()

    fun device(ctx: Context) = address(ctx)?.let { device(ctx, it) }

    fun device(ctx: Context, address: String) =
        ctx.getSystemService(BluetoothManager::class.java).adapter.getRemoteDevice(address)

    /**
     * The watch's name (OpenESPWatch-S3-4732): as it last said itself (Android
     * keeps the name from the pairing), else Android's, else the address.
     */
    @SuppressLint("MissingPermission")
    fun name(ctx: Context, address: String): String =
        ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).getString("name_$address", null)
            ?: (if (hasBtPermission(ctx)) runCatching { device(ctx, address).name }.getOrNull() else null)
                ?.takeIf { it.isNotBlank() } ?: address

    /** Reads the name from a connected watch and remembers it. */
    suspend fun rememberName(ctx: Context, g: WatchGatt) {
        val n = g.readName() ?: return
        ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putString("name_${g.address}", n).apply()
    }

    /** Last sync of the chosen watch (the screen shows it). */
    var Context.lastSyncMillis: Long
        get() = lastSyncMillis(this, address(this) ?: "")
        set(v) = setLastSyncMillis(this, address(this) ?: "", v)

    fun lastSyncMillis(ctx: Context, address: String): Long =
        ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).getLong("last_sync_$address", 0)

    fun setLastSyncMillis(ctx: Context, address: String, v: Long) =
        ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putLong("last_sync_$address", v).apply()

    var Context.lastSyncText: String
        get() = getSharedPreferences(PREFS, Context.MODE_PRIVATE).getString("last_sync_text_${address(this)}", "").orEmpty()
        set(v) = setLastSyncText(this, address(this) ?: "", v)

    fun setLastSyncText(ctx: Context, address: String, v: String) =
        ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putString("last_sync_text_$address", v).apply()
}
