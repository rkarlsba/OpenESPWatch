// SPDX-License-Identifier: AGPL-3.0-or-later
package no.roraro.openespwatch

import android.content.Context
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.withContext
import java.io.File

/**
 * Battery statistics from the watches. Each watch samples every 5 minutes
 * and keeps the last 36 hours (battstats.c in the firmware); the app reads
 * them over BLE, merges them per watch and keeps 30 days, so the watches
 * (and their radio states) can be compared.
 */
object BattStats {
    private val _updates = MutableStateFlow(0)
    /** Counts up whenever new samples have been saved, from any watch. */
    val updates: StateFlow<Int> = _updates

    const val F_USB = 1
    const val F_CHARGING = 2
    const val F_FLIGHT = 4
    const val F_BLE_ON = 8
    const val F_LINKED = 16
    const val F_WIFI = 32

    private const val SAMPLE_S = 300L
    // Up to 10 minutes and a bit: samples from before 0.4.7 came every 10.
    private const val MAX_GAP_S = 1300L
    private const val KEEP_S = 30 * 86400L
    private const val VALID_FROM = 1_600_000_000L   /* before this, the watch had no time */

    data class Sample(val t: Long, val mv: Int, val pct: Int, val flags: Int, val screenS: Int)

    enum class Radio { OFF, BLUETOOTH, WIFI }

    data class Use(val hours: Double, val percentPerHour: Double) {
        /** Average current, from the battery's nominal capacity. */
        val milliamps get() = percentPerHour / 100 * CAPACITY_MAH
    }

    /** Both watch kits come with a 400 mAh cell. */
    const val CAPACITY_MAH = 400

    /**
     * Where a watch stands now: its last level, whether it is on USB, how
     * long it has run on battery since it last was, and the hours left at
     * the use measured for its current radio state (or overall).
     */
    data class Status(val pct: Int, val onUsb: Boolean, val batteryHours: Double, val hoursLeft: Double?)

    fun status(samples: List<Sample>): Status? {
        val last = samples.lastOrNull() ?: return null
        val usb = last.flags and (F_USB or F_CHARGING) != 0
        var start = last
        for (s in samples.asReversed()) {
            if (s.flags and (F_USB or F_CHARGING) != 0) break
            start = s
        }
        val use = summary(samples).filter { it.value.hours >= 1.0 && it.value.percentPerHour > 0 }
        val rate = use[radioOf(last.flags)]?.percentPerHour
            ?: use.values.takeIf { it.isNotEmpty() }?.let { u -> u.sumOf { it.percentPerHour * it.hours } / u.sumOf { it.hours } }
        return Status(last.pct, usb, if (usb) 0.0 else (last.t - start.t) / 3600.0,
            if (usb || rate == null) null else last.pct / rate)
    }

    fun radioOf(flags: Int) = when {
        flags and F_WIFI != 0 -> Radio.WIFI
        flags and F_BLE_ON != 0 -> Radio.BLUETOOTH
        else -> Radio.OFF
    }

    /** All samples on the watch (pages of up to 23, see the firmware). */
    suspend fun fetch(g: WatchGatt): List<Sample> {
        val out = mutableListOf<Sample>()
        var start = 0
        while (true) {
            g.write(WatchProtocol.WIFI_SERVICE, WatchProtocol.BATTSTATS,
                byteArrayOf((start and 0xFF).toByte(), (start shr 8).toByte()))
            val b = g.read(WatchProtocol.WIFI_SERVICE, WatchProtocol.BATTSTATS)
            if (b.size < 4) break
            val count = u16(b, 0)
            val n = (b.size - 4) / 10
            for (i in 0 until n) {
                val o = 4 + i * 10
                out += Sample(u32(b, o), u16(b, o + 4), b[o + 6].toInt() and 0xFF,
                    b[o + 7].toInt() and 0xFF, u16(b, o + 8))
            }
            start = u16(b, 2) + n
            if (n == 0 || start >= count) break
        }
        return out
    }

    /** Reads the watch's samples and adds them to what the app keeps. */
    suspend fun update(ctx: Context, g: WatchGatt) {
        val fresh = fetch(g)
        withContext(Dispatchers.IO) { save(ctx, g.address, merge(load(ctx, g.address), fresh)) }
        _updates.update { it + 1 }
    }

    fun load(ctx: Context, address: String): List<Sample> {
        val f = file(ctx, address)
        if (!f.exists()) return emptyList()
        return f.readLines().mapNotNull { line ->
            val p = line.split(',')
            if (p.size != 5) null
            else runCatching { Sample(p[0].toLong(), p[1].toInt(), p[2].toInt(), p[3].toInt(), p[4].toInt()) }.getOrNull()
        }
    }

    /** Use per radio state, from intervals on battery (as on the watch). */
    fun summary(samples: List<Sample>): Map<Radio, Use> {
        val hours = DoubleArray(Radio.entries.size)
        val drop = DoubleArray(Radio.entries.size)
        for ((a, b) in samples.zipWithNext()) {
            val dt = b.t - a.t
            if (dt < SAMPLE_S / 2 || dt > MAX_GAP_S) continue
            if ((a.flags or b.flags) and (F_USB or F_CHARGING) != 0) continue
            if (b.pct > a.pct) continue
            val r = radioOf(b.flags).ordinal
            hours[r] += dt / 3600.0
            drop[r] += (a.pct - b.pct).toDouble()
        }
        return Radio.entries.associateWith {
            val h = hours[it.ordinal]
            Use(h, if (h > 0) drop[it.ordinal] / h else 0.0)
        }
    }

    private fun merge(old: List<Sample>, fresh: List<Sample>): List<Sample> {
        val now = System.currentTimeMillis() / 1000
        return (old + fresh).filter { it.t >= VALID_FROM && it.t >= now - KEEP_S && it.t <= now + 3600 }
            .associateBy { it.t }.values.sortedBy { it.t }
    }

    private fun save(ctx: Context, address: String, list: List<Sample>) {
        val f = file(ctx, address)
        f.parentFile?.mkdirs()
        f.writeText(list.joinToString("") { "${it.t},${it.mv},${it.pct},${it.flags},${it.screenS}\n" })
    }

    private fun file(ctx: Context, address: String) =
        File(ctx.filesDir, "battstats/" + address.replace(":", "") + ".csv")

    private fun u16(b: ByteArray, o: Int) = (b[o].toInt() and 0xFF) or ((b[o + 1].toInt() and 0xFF) shl 8)
    private fun u32(b: ByteArray, o: Int) = u16(b, o).toLong() or (u16(b, o + 2).toLong() shl 16)
}
