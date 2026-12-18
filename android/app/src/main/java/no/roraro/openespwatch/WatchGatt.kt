// SPDX-License-Identifier: AGPL-3.0-or-later
package no.roraro.openespwatch

import android.annotation.SuppressLint
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothProfile
import android.bluetooth.BluetoothStatusCodes
import android.content.Context
import android.os.Build
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.delay
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withTimeout
import java.io.Closeable
import java.time.Duration
import java.time.LocalDateTime
import java.util.UUID
import kotlin.math.abs

/**
 * Minimal coroutine wrapper around BluetoothGatt. Android allows only one
 * outstanding GATT operation, so every operation runs under a mutex.
 *
 * The Wi-Fi characteristics need an authenticated link; on first use
 * Android pairs automatically and the user confirms the code on both the
 * phone and the watch, hence the long operation timeout.
 */
@SuppressLint("MissingPermission")
class WatchGatt private constructor() : BluetoothGattCallback(), Closeable {

    private lateinit var gatt: BluetoothGatt
    /** The watch's MAC address, upper case. */
    val address: String get() = gatt.device.address.uppercase()
    private val ready = CompletableDeferred<Unit>()
    /** Completes when the link drops. */
    val disconnected = CompletableDeferred<Unit>()
    /** Called (on a binder thread) for every notification from the watch. */
    @Volatile var onNotify: ((UUID, ByteArray) -> Unit)? = null
    private val mutex = Mutex()
    @Volatile private var pending: CompletableDeferred<ByteArray>? = null

    companion object {
        private const val CONNECT_TIMEOUT_MS = 20_000L
        private const val OP_TIMEOUT_MS = 60_000L

        /**
         * Connects to the watch. With [background] the system connects
         * whenever the watch is in range (no timeout), for a long-lived link.
         */
        suspend fun connect(context: Context, device: BluetoothDevice, background: Boolean = false): WatchGatt {
            val w = WatchGatt()
            w.gatt = device.connectGatt(context, background, w, BluetoothDevice.TRANSPORT_LE)
            try {
                if (background) w.ready.await() else withTimeout(CONNECT_TIMEOUT_MS) { w.ready.await() }
            } catch (e: Exception) {
                w.close()
                throw e
            }
            return w
        }
    }

    override fun onConnectionStateChange(g: BluetoothGatt, status: Int, newState: Int) {
        if (newState == BluetoothProfile.STATE_CONNECTED && status == BluetoothGatt.GATT_SUCCESS) {
            // A larger MTU makes the long diagnostics/weather values fast;
            // discovery continues in onMtuChanged.
            if (!g.requestMtu(247)) startDiscovery(g)
        } else if (newState == BluetoothProfile.STATE_DISCONNECTED) {
            val err = WatchException(R.string.error_disconnected, status)
            ready.completeExceptionally(err)
            pending?.completeExceptionally(err)
            disconnected.complete(Unit)
            g.close()
        }
    }

    override fun onMtuChanged(g: BluetoothGatt, mtu: Int, status: Int) = startDiscovery(g)

    private fun startDiscovery(g: BluetoothGatt) {
        // Android caches a bonded device's services; after a firmware
        // update the cache lacks new characteristics, so drop it first.
        refreshCache(g)
        g.discoverServices()
    }

    private fun refreshCache(g: BluetoothGatt) {
        // Hidden but long-standing API (greylisted, allowed for apps).
        runCatching { g.javaClass.getMethod("refresh").invoke(g) }
    }

    override fun onServicesDiscovered(g: BluetoothGatt, status: Int) {
        if (status == BluetoothGatt.GATT_SUCCESS) ready.complete(Unit)
        else ready.completeExceptionally(WatchException(R.string.error_discovery, status))
    }

    override fun onCharacteristicRead(
        g: BluetoothGatt, c: BluetoothGattCharacteristic, value: ByteArray, status: Int,
    ) = finish(status, value)

    @Deprecated("Used on API 31-32")
    @Suppress("DEPRECATION")
    override fun onCharacteristicRead(g: BluetoothGatt, c: BluetoothGattCharacteristic, status: Int) =
        finish(status, c.value ?: ByteArray(0))

    override fun onCharacteristicWrite(g: BluetoothGatt, c: BluetoothGattCharacteristic, status: Int) =
        finish(status, ByteArray(0))

    override fun onDescriptorWrite(g: BluetoothGatt, d: android.bluetooth.BluetoothGattDescriptor, status: Int) =
        finish(status, ByteArray(0))

    override fun onCharacteristicChanged(g: BluetoothGatt, c: BluetoothGattCharacteristic, value: ByteArray) {
        onNotify?.invoke(c.uuid, value)
    }

    @Deprecated("Used on API 31-32")
    @Suppress("DEPRECATION")
    override fun onCharacteristicChanged(g: BluetoothGatt, c: BluetoothGattCharacteristic) {
        if (Build.VERSION.SDK_INT < 33) onNotify?.invoke(c.uuid, c.value ?: ByteArray(0))
    }

    private fun finish(status: Int, value: ByteArray) {
        val p = pending ?: return
        if (status == BluetoothGatt.GATT_SUCCESS) p.complete(value)
        else p.completeExceptionally(GattStatusException(status))
    }

    private fun characteristic(service: UUID, chr: UUID): BluetoothGattCharacteristic =
        gatt.getService(service)?.getCharacteristic(chr)
            ?: throw WatchException(R.string.error_missing_characteristic, chr.toString())

    private suspend fun op(start: () -> Boolean): ByteArray = mutex.withLock {
        val d = CompletableDeferred<ByteArray>()
        pending = d
        try {
            if (!start()) throw WatchException(R.string.error_gatt_start)
            withTimeout(OP_TIMEOUT_MS) { d.await() }
        } finally {
            pending = null
        }
    }

    suspend fun read(service: UUID, chr: UUID): ByteArray {
        val c = characteristic(service, chr)
        return op { gatt.readCharacteristic(c) }
    }

    @Suppress("DEPRECATION")
    suspend fun write(service: UUID, chr: UUID, value: ByteArray) {
        val c = characteristic(service, chr)
        val type = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
        op {
            if (Build.VERSION.SDK_INT >= 33) {
                gatt.writeCharacteristic(c, value, type) == BluetoothStatusCodes.SUCCESS
            } else {
                c.writeType = type
                c.value = value
                gatt.writeCharacteristic(c)
            }
        }
    }

    /** Turns on notifications for a characteristic (writes its CCCD). */
    @Suppress("DEPRECATION")
    suspend fun subscribe(service: UUID, chr: UUID) {
        val c = characteristic(service, chr)
        gatt.setCharacteristicNotification(c, true)
        val cccd = c.getDescriptor(UUID.fromString("00002902-0000-1000-8000-00805f9b34fb"))
            ?: throw WatchException(R.string.error_missing_characteristic, chr.toString())
        val v = android.bluetooth.BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE
        op {
            if (Build.VERSION.SDK_INT >= 33) {
                gatt.writeDescriptor(cccd, v) == BluetoothStatusCodes.SUCCESS
            } else {
                cccd.value = v
                gatt.writeDescriptor(cccd)
            }
        }
    }

    /** Asks for a slow connection interval: cheap for a link kept open. */
    fun lowPower() {
        runCatching { gatt.requestConnectionPriority(BluetoothGatt.CONNECTION_PRIORITY_LOW_POWER) }
    }

    override fun close() {
        runCatching { gatt.disconnect() }
        runCatching { gatt.close() }
        disconnected.complete(Unit)
    }

    // --- Watch operations ---

    /** Reads the watch clock and corrects it if it is off. Returns the offset before sync. */
    suspend fun syncTime(force: Boolean = false, toleranceS: Long = 2): Duration? {
        val now = LocalDateTime.now()
        val watch = WatchProtocol.parseCts(read(WatchProtocol.CTS_SERVICE, WatchProtocol.CTS_TIME))
        val offset = watch?.let { Duration.between(now, it) }
        if (force || offset == null || abs(offset.seconds) > toleranceS) {
            write(WatchProtocol.CTS_SERVICE, WatchProtocol.CTS_TIME,
                WatchProtocol.ctsPayload(LocalDateTime.now()))
        }
        return offset
    }

    suspend fun wifiStatus(): WatchProtocol.WifiStatus =
        WatchProtocol.parseStatus(read(WatchProtocol.WIFI_SERVICE, WatchProtocol.WIFI_STATUS))

    suspend fun scanWifi(): List<WatchProtocol.Network> {
        write(WatchProtocol.WIFI_SERVICE, WatchProtocol.WIFI_SCAN, byteArrayOf(1))
        repeat(30) {
            delay(500)
            val (state, nets) = WatchProtocol.parseScan(
                read(WatchProtocol.WIFI_SERVICE, WatchProtocol.WIFI_SCAN))
            when (state) {
                WatchProtocol.ScanState.DONE -> return nets
                WatchProtocol.ScanState.FAILED -> throw WatchException(R.string.error_scan_failed)
                else -> Unit
            }
        }
        throw WatchException(R.string.error_scan_timeout)
    }

    suspend fun setWifi(ssid: String, password: String) =
        write(WatchProtocol.WIFI_SERVICE, WatchProtocol.WIFI_CREDS,
            WatchProtocol.credentialsPayload(ssid, password))

    suspend fun wifiControl(c: WatchProtocol.Control) =
        write(WatchProtocol.WIFI_SERVICE, WatchProtocol.WIFI_CTRL, byteArrayOf(c.value))

    /** The watch's own Bluetooth name (GAP Device Name), e.g. OpenESPWatch-S3-4732. */
    suspend fun readName(): String? = runCatching {
        String(read(UUID.fromString("00001800-0000-1000-8000-00805f9b34fb"),
            UUID.fromString("00002a00-0000-1000-8000-00805f9b34fb")), Charsets.UTF_8).trim()
    }.getOrNull()?.takeIf { it.isNotEmpty() }

    suspend fun readDiag(): Map<String, String> =
        WatchProtocol.parseDiag(read(WatchProtocol.WIFI_SERVICE, WatchProtocol.DIAG))

    suspend fun writeWeather(payload: ByteArray) =
        write(WatchProtocol.WIFI_SERVICE, WatchProtocol.WEATHER, payload)

    /**
     * Agrees on the weather place with the watch, then fetches (or reuses)
     * the forecast and sends it. A place picked in the app goes to the
     * watch; otherwise the watch's choice is adopted, so the last choice on
     * either side wins.
     */
    suspend fun pushWeather(ctx: Context, force: Boolean = false): Weather.Forecast? {
        val s = runCatching { readSettings() }.getOrNull()
        var refetch = force
        if (s != null && s.hasWxPlace) {
            val mine = Weather.fixedPlace(ctx)
            val addr = gatt.device.address
            // The app's place wins when it was changed in the app, or when
            // this watch hasn't had the place from this phone yet (newly
            // paired, or reset), so a fresh watch can't clear it.
            if (Weather.placeDirty(ctx) || !Weather.placeSyncedWith(ctx, addr)) {
                writeSetting("wx_place", WatchProtocol.placeSetting(mine))
                Weather.clearPlaceDirty(ctx)
                Weather.setPlaceSyncedWith(ctx, addr)
            } else if (!samePlace(mine, s.wxPlace)) {
                Weather.setFixedPlace(ctx, s.wxPlace, byUser = false)
                refetch = true
            }
        }
        if (s?.hasWxPlace == true) writePhoneLocation(ctx)
        val f = Weather.forecast(ctx, refetch) ?: return null
        writeWeather(f.payload)
        return f
    }

    private fun samePlace(a: Weather.Place?, b: Weather.Place?) =
        if (a == null || b == null) a == b
        else abs(a.lat - b.lat) < 0.01 && abs(a.lon - b.lon) < 0.01

    /** Tells the watch where the phone is, for "use the phone's position". */
    suspend fun writePhoneLocation(ctx: Context) {
        val loc = Weather.location(ctx) ?: return
        val name = kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.IO) { Weather.placeName(ctx, loc) }
        runCatching {
            writeSetting("phone_loc", WatchProtocol.placeSetting(Weather.Place(name, "", loc.latitude, loc.longitude)))
        }
    }

    suspend fun writeNotification(payload: ByteArray) =
        write(WatchProtocol.WIFI_SERVICE, WatchProtocol.NOTIFICATION, payload)

    suspend fun readSettings(): WatchProtocol.WatchSettings =
        WatchProtocol.parseSettings(read(WatchProtocol.WIFI_SERVICE, WatchProtocol.SETTINGS))

    /** Writes one setting, e.g. ("face", "classic"); the watch rejects unknown values. */
    suspend fun writeSetting(key: String, value: String) {
        try {
            write(WatchProtocol.WIFI_SERVICE, WatchProtocol.SETTINGS, WatchProtocol.settingPayload(key, value))
        } catch (e: GattStatusException) {
            throw WatchException(R.string.error_setting_rejected, value)
        }
    }
}
