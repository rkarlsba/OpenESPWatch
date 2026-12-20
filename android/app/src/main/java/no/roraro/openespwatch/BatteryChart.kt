// SPDX-License-Identifier: AGPL-3.0-or-later
package no.roraro.openespwatch

import android.content.Context
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.nativeCanvas
import androidx.compose.ui.graphics.toArgb
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import java.time.Instant
import java.time.ZoneId
import java.time.format.DateTimeFormatter
import kotlin.math.roundToInt

private val WATCH_COLORS = listOf(Color(0xFFFFB74D), Color(0xFF4FC3F7), Color(0xFFE57373), Color(0xFFBA68C8))
private val RADIO_COLORS = mapOf(
    BattStats.Radio.OFF to Color(0xFF6E6E78),
    BattStats.Radio.BLUETOOTH to Color(0xFF4A90E2),
    BattStats.Radio.WIFI to Color(0xFF4CD964),
)
private const val WINDOW_S = 7 * 86400L
private const val GAP_S = 1800L   /* no line across a gap in the samples */

/**
 * Battery level of every watch over the last week, each with a strip of
 * its radio state (flight mode, Bluetooth, Wi-Fi) underneath, and the use
 * per radio state in %/h with the battery time that gives.
 */
@Composable
fun BatterySection(ctx: Context, refresh: Int) {
    // Reload whenever samples come in, also from the background link.
    val fetched by BattStats.updates.collectAsState()
    val watches = remember(refresh, fetched) {
        WatchStore.addresses(ctx).map { WatchStore.name(ctx, it) to BattStats.load(ctx, it) }
    }
    if (watches.all { it.second.isEmpty() }) {
        Text(stringResource(R.string.battery_none), style = MaterialTheme.typography.bodySmall)
        return
    }
    val now = System.currentTimeMillis() / 1000
    val from = minOf(now - 86400, watches.flatMap { it.second }.minOfOrNull { it.t } ?: now).coerceAtLeast(now - WINDOW_S)
    val label = remember { android.graphics.Paint().apply { color = Color(0xFF9090A0).toArgb(); textSize = 28f; isAntiAlias = true } }
    val dayFmt = remember { DateTimeFormatter.ofPattern("dd.MM").withZone(ZoneId.systemDefault()) }

    Canvas(Modifier.fillMaxWidth().height(200.dp)) {
        val bottom = size.height - 36f
        fun x(t: Long) = ((t - from).toFloat() / (now - from).coerceAtLeast(1)) * size.width
        fun y(pct: Int) = bottom - pct / 100f * bottom
        for (p in listOf(0, 50, 100)) {
            drawLine(Color(0x33FFFFFF), Offset(0f, y(p)), Offset(size.width, y(p)), 1f)
        }
        // Midnights, with the date.
        var day = Instant.ofEpochSecond(from).atZone(ZoneId.systemDefault()).toLocalDate().plusDays(1)
        while (true) {
            val t = day.atStartOfDay(ZoneId.systemDefault()).toEpochSecond()
            if (t > now) break
            drawLine(Color(0x22FFFFFF), Offset(x(t), 0f), Offset(x(t), bottom), 1f)
            drawContext.canvas.nativeCanvas.drawText(dayFmt.format(Instant.ofEpochSecond(t)), x(t) + 4f, size.height - 6f, label)
            day = day.plusDays(1)
        }
        watches.forEachIndexed { i, (_, samples) ->
            val path = Path()
            var prev: BattStats.Sample? = null
            for (s in samples.filter { it.t >= from }) {
                if (prev == null || s.t - prev.t > GAP_S) path.moveTo(x(s.t), y(s.pct)) else path.lineTo(x(s.t), y(s.pct))
                prev = s
            }
            drawPath(path, WATCH_COLORS[i % WATCH_COLORS.size], style = Stroke(width = 4f))
        }
    }
    // Radio state per watch, on the same time axis.
    watches.forEachIndexed { i, (name, samples) ->
        Row(verticalAlignment = Alignment.CenterVertically) {
            Canvas(Modifier.size(10.dp)) { drawCircle(WATCH_COLORS[i % WATCH_COLORS.size]) }
            Spacer(Modifier.width(6.dp))
            Text(name, style = MaterialTheme.typography.bodySmall)
        }
        Canvas(Modifier.fillMaxWidth().height(8.dp)) {
            fun x(t: Long) = ((t - from).toFloat() / (now - from).coerceAtLeast(1)) * size.width
            for ((a, b) in samples.filter { it.t >= from }.zipWithNext()) {
                if (b.t - a.t > GAP_S) continue
                drawRect(RADIO_COLORS.getValue(BattStats.radioOf(b.flags)), Offset(x(a.t), 0f),
                    Size((x(b.t) - x(a.t)).coerceAtLeast(1f), size.height))
            }
        }
    }
    Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
        for ((radio, c) in RADIO_COLORS) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Canvas(Modifier.size(10.dp)) { drawRect(c) }
                Spacer(Modifier.width(4.dp))
                Text(radioName(radio), style = MaterialTheme.typography.bodySmall)
            }
        }
    }
    // Per watch: level and time on battery, the use per radio state once
    // there is an hour of it (%/h, mA, a full charge), and the time left.
    Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
        for ((name, samples) in watches) {
            val st = BattStats.status(samples) ?: continue
            val use = BattStats.summary(samples).filter { it.value.hours >= 1.0 && it.value.percentPerHour > 0 }
            Text(name, style = MaterialTheme.typography.bodyMedium)
            Text(if (st.onUsb) stringResource(R.string.battery_charging, st.pct)
                 else stringResource(R.string.battery_now, st.pct, st.batteryHours.roundToInt()),
                style = MaterialTheme.typography.bodySmall)
            for ((radio, u) in use) {
                Text(stringResource(R.string.battery_rate, radioName(radio),
                    "%.1f".format(u.percentPerHour), (100 / u.percentPerHour).roundToInt(), u.milliamps.roundToInt()),
                    style = MaterialTheme.typography.bodySmall)
            }
            st.hoursLeft?.let {
                Text(stringResource(R.string.battery_left, it.roundToInt()), style = MaterialTheme.typography.bodySmall)
            }
        }
    }
}

@Composable
private fun radioName(r: BattStats.Radio) = when (r) {
    BattStats.Radio.OFF -> stringResource(R.string.flight_mode)
    BattStats.Radio.BLUETOOTH -> "Bluetooth"
    BattStats.Radio.WIFI -> "Wi-Fi"
}
