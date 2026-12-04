// SPDX-License-Identifier: AGPL-3.0-or-later
package no.roraro.openespwatch

import android.content.Context
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.clickable
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Switch
import androidx.compose.material3.TextButton
import androidx.compose.runtime.rememberCoroutineScope
import kotlinx.coroutines.launch
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.delay
import java.time.Instant
import java.time.ZoneId
import java.time.format.DateTimeFormatter

/** Turns the watch's raw diagnostics into translated label/value rows. */
fun formatDiag(ctx: Context, d: Map<String, String>): List<Pair<String, String>> {
    val rows = mutableListOf<Pair<String, String>>()
    fun row(label: Int, value: String) { rows += ctx.getString(label) to value }
    fun ints(key: String) = d[key]?.split(',')?.map { it.trim().toLongOrNull() ?: 0L }.orEmpty()

    d["time"]?.toLongOrNull()?.let {
        row(R.string.diag_time, Instant.ofEpochSecond(it).atZone(ZoneId.systemDefault())
            .format(DateTimeFormatter.ofPattern("yyyy-MM-dd HH:mm:ss")))
    }
    row(R.string.diag_rtc, d["rtc"] ?: "–")
    d["uptime"]?.toLongOrNull()?.let {
        row(R.string.diag_uptime, "%dd %02d:%02d:%02d".format(it / 86400, it / 3600 % 24, it / 60 % 60, it % 60))
    }
    when (d["bat"]) {
        "0" -> row(R.string.diag_battery, ctx.getString(R.string.diag_no_battery))
        "1" -> {
            val charge = when (d["charge"]) {
                "charging" -> ctx.getString(R.string.diag_charging)
                "discharging" -> ctx.getString(R.string.diag_discharging)
                else -> ctx.getString(R.string.diag_idle)
            }
            row(R.string.diag_battery, "${d["bat_pct"]} % · ${d["bat_mv"]} mV · $charge")
        }
    }
    if (d.containsKey("usb")) row(R.string.diag_usb, (if (d["usb"] == "1") "✓ " else "– ") + "${d["usb_mv"]} mV")
    d["temp"]?.let { row(R.string.diag_temp, "$it °C") }
    d["accel"]?.split(',')?.let { a ->
        if (a.size == 3) row(R.string.diag_accel, "x ${a[0]}  y ${a[1]}  z ${a[2]} g")
    }
    d["raises"]?.let { row(R.string.diag_raises, it) }
    ints("heap").takeIf { it.size == 4 }?.let { h ->
        row(R.string.diag_memory, ctx.getString(R.string.diag_memory_value,
            (h[0] / 1024).toInt(), (h[3] / 1024).toInt(), (h[1] / 1024).toInt()))
    }
    d["wifi"]?.toIntOrNull()?.let { st ->
        val w = WatchProtocol.WifiStatus(st, d["ntp"] == "1", d["ssid"].orEmpty(), d["ip"].orEmpty())
        val parts = mutableListOf(w.stateText(ctx))
        if (w.ssid.isNotEmpty()) parts += w.ssid
        if (w.ip.isNotEmpty()) parts += w.ip
        ints("rssi").takeIf { it.size == 2 }?.let { parts += "${it[0]} dBm · ch ${it[1]}" }
        row(R.string.diag_wifi, parts.joinToString(" · "))
    }
    ints("ble").takeIf { it.size == 4 }?.let { b ->
        row(R.string.diag_ble, ctx.getString(R.string.diag_ble_value, b[1].toInt(), b[3].toInt()))
    }
    d["fw"]?.let { row(R.string.diag_firmware, "$it\n${d["built"].orEmpty()}\nIDF ${d["idf"].orEmpty()}") }
    return rows
}

/** Live diagnostics: holds one connection and reads once a second while on. */
@Composable
fun DiagnosticsSection(ctx: Context, enabled: Boolean, onError: (String) -> Unit) {
    var live by remember { mutableStateOf(false) }
    var rows by remember { mutableStateOf<List<Pair<String, String>>>(emptyList()) }

    LaunchedEffect(live) {
        if (!live) return@LaunchedEffect
        val device = WatchStore.device(ctx) ?: return@LaunchedEffect
        try {
            WatchGatt.connect(ctx, device).use { g ->
                while (true) {
                    rows = formatDiag(ctx, g.readDiag())
                    delay(1000)
                }
            }
        } catch (e: kotlinx.coroutines.CancellationException) {
            throw e
        } catch (e: Exception) {
            live = false
            onError(ctx.getString(R.string.error_prefix, e.describe(ctx)))
        }
    }

    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
        Text(stringResource(R.string.section_diag), style = MaterialTheme.typography.titleLarge,
            modifier = Modifier.weight(1f))
        Text(stringResource(R.string.diag_live))
        Switch(live, { live = it }, Modifier.padding(start = 8.dp), enabled = enabled || live)
    }
    Text(stringResource(R.string.diag_hint), style = MaterialTheme.typography.bodySmall)
    if (live || rows.isNotEmpty()) {
        Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
            rows.forEach { (label, value) ->
                Row {
                    Text(label, Modifier.width(130.dp), style = MaterialTheme.typography.bodyMedium,
                        color = MaterialTheme.colorScheme.primary)
                    Text(value, style = MaterialTheme.typography.bodyMedium)
                }
            }
        }
    }
}

/**
 * Where the forecast is for: the phone's position, or a place picked with
 * yr's location search. [onChanged] is called after a change so the caller
 * can fetch and push a new forecast.
 */
@Composable
fun PlacePicker(ctx: Context, enabled: Boolean, onChanged: () -> Unit, onError: (String) -> Unit) {
    val scope = rememberCoroutineScope()
    var fixed by remember { mutableStateOf(Weather.fixedPlace(ctx)) }
    var query by remember { mutableStateOf("") }
    var results by remember { mutableStateOf<List<Weather.Place>?>(null) }
    var searching by remember { mutableStateOf(false) }

    Text(fixed?.let { stringResource(R.string.weather_place_fixed, it.name) }
        ?: stringResource(R.string.weather_place_auto))
    Row(verticalAlignment = Alignment.CenterVertically) {
        OutlinedTextField(query, { query = it }, Modifier.weight(1f), singleLine = true,
            label = { Text(stringResource(R.string.weather_place_search)) })
        OutlinedButton({
            searching = true
            scope.launch {
                results = try {
                    val here = Weather.location(ctx)
                    if (here != null) Weather.searchNear(query.trim(), here.latitude, here.longitude)
                    else Weather.searchPlaces(query.trim())
                } catch (e: Exception) {
                    onError(ctx.getString(R.string.error_prefix, e.describe(ctx)))
                    null
                }
                searching = false
            }
        }, Modifier.padding(start = 8.dp), enabled = enabled && !searching && query.isNotBlank()) {
            Text(stringResource(R.string.weather_search_button))
        }
    }
    results?.let { list ->
        if (list.isEmpty()) Text(stringResource(R.string.weather_no_results))
        list.take(8).forEach { p ->
            Column(Modifier.fillMaxWidth().clickable {
                Weather.setFixedPlace(ctx, p)
                fixed = p
                results = null
                query = ""
                onChanged()
            }.padding(vertical = 8.dp)) {
                Text(p.name, style = MaterialTheme.typography.bodyLarge)
                if (p.detail.isNotEmpty()) Text(p.detail, style = MaterialTheme.typography.bodySmall)
            }
        }
    }
    if (fixed != null) {
        TextButton({
            Weather.setFixedPlace(ctx, null)
            fixed = null
            onChanged()
        }, enabled = enabled) { Text(stringResource(R.string.weather_use_phone)) }
    }
}

/**
 * Notifications forwarded to the watch: on/off, the system's notification
 * access, and which apps (Signal by default).
 */
@Composable
fun NotificationsSection(ctx: Context) {
    var enabled by remember { mutableStateOf(NotificationRelay.enabled(ctx)) }
    var apps by remember { mutableStateOf(NotificationRelay.apps(ctx)) }
    var access by remember { mutableStateOf(NotificationRelay.accessGranted(ctx)) }
    var picking by remember { mutableStateOf(false) }
    val lifecycle = androidx.lifecycle.compose.LocalLifecycleOwner.current
    // Re-check access when returning from the system settings.
    androidx.compose.runtime.DisposableEffect(lifecycle) {
        val obs = androidx.lifecycle.LifecycleEventObserver { _, e ->
            if (e == androidx.lifecycle.Lifecycle.Event.ON_RESUME) access = NotificationRelay.accessGranted(ctx)
        }
        lifecycle.lifecycle.addObserver(obs)
        onDispose { lifecycle.lifecycle.removeObserver(obs) }
    }
    val pm = ctx.packageManager
    fun label(pkg: String) = runCatching {
        pm.getApplicationLabel(pm.getApplicationInfo(pkg, 0)).toString()
    }.getOrDefault(if (pkg == NotificationRelay.SIGNAL) "Signal" else pkg)

    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
        Text(stringResource(R.string.section_notifications), style = MaterialTheme.typography.titleLarge,
            modifier = Modifier.weight(1f))
        Switch(enabled, { enabled = it; NotificationRelay.setEnabled(ctx, it) })
    }
    Text(stringResource(R.string.notify_hint), style = MaterialTheme.typography.bodySmall)
    var linked by remember { mutableStateOf(NotificationRelay.keepLinked(ctx)) }
    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
        Text(stringResource(R.string.link_keep), Modifier.weight(1f), style = MaterialTheme.typography.bodyMedium)
        Switch(linked, { linked = it; NotificationRelay.setKeepLinked(ctx, it) })
    }
    Text(stringResource(R.string.link_hint), style = MaterialTheme.typography.bodySmall)
    if (!enabled) return
    if (!access) {
        Text(stringResource(R.string.notify_need_access), style = MaterialTheme.typography.bodyMedium)
        OutlinedButton({
            ctx.startActivity(android.content.Intent(android.provider.Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS))
        }, Modifier.fillMaxWidth()) { Text(stringResource(R.string.notify_grant_access)) }
    }
    var replies by remember { mutableStateOf(NotificationRelay.replies(ctx)) }
    OutlinedTextField(replies, { replies = it; NotificationRelay.setReplies(ctx, it) }, Modifier.fillMaxWidth(),
        label = { Text(stringResource(R.string.notify_replies)) })
    var feeds by remember { mutableStateOf(Feeds.text(ctx)) }
    OutlinedTextField(feeds, { feeds = it; Feeds.setText(ctx, it) }, Modifier.fillMaxWidth(),
        label = { Text(stringResource(R.string.reader_feeds)) })
    val names = apps.map(::label).sorted().joinToString(", ").ifEmpty { "–" }
    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
        Text(stringResource(R.string.notify_apps, names), Modifier.weight(1f), style = MaterialTheme.typography.bodyMedium)
        TextButton({ picking = true }) { Text(stringResource(R.string.notify_choose_apps)) }
    }
    if (picking) {
        AppPicker(ctx, apps, onDone = { chosen ->
            picking = false
            if (chosen != null) { apps = chosen; NotificationRelay.setApps(ctx, chosen) }
        })
    }
}

@Composable
private fun AppPicker(ctx: Context, selected: Set<String>, onDone: (Set<String>?) -> Unit) {
    val pm = ctx.packageManager
    val all = remember {
        val launcher = android.content.Intent(android.content.Intent.ACTION_MAIN)
            .addCategory(android.content.Intent.CATEGORY_LAUNCHER)
        pm.queryIntentActivities(launcher, 0)
            .map { it.activityInfo.packageName to it.loadLabel(pm).toString() }
            .distinctBy { it.first }
            .filter { it.first != ctx.packageName }
            .sortedWith(compareBy({ it.first !in selected }, { it.second.lowercase() }))
    }
    var chosen by remember { mutableStateOf(selected) }
    androidx.compose.material3.AlertDialog(
        onDismissRequest = { onDone(null) },
        title = { Text(stringResource(R.string.notify_choose_apps)) },
        text = {
            androidx.compose.foundation.lazy.LazyColumn {
                items(all.size) { i ->
                    val (pkg, name) = all[i]
                    Row(Modifier.fillMaxWidth().clickable {
                        chosen = if (pkg in chosen) chosen - pkg else chosen + pkg
                    }, verticalAlignment = Alignment.CenterVertically) {
                        androidx.compose.material3.Checkbox(pkg in chosen, null)
                        Text(name)
                    }
                }
            }
        },
        confirmButton = { TextButton({ onDone(chosen) }) { Text(stringResource(android.R.string.ok)) } },
        dismissButton = { TextButton({ onDone(null) }) { Text(stringResource(android.R.string.cancel)) } },
    )
}
