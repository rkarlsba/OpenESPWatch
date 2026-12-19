// SPDX-License-Identifier: AGPL-3.0-or-later
package no.roraro.openespwatch

import android.Manifest
import android.companion.AssociationInfo
import android.companion.AssociationRequest
import android.companion.BluetoothLeDeviceFilter
import android.companion.CompanionDeviceManager
import android.content.IntentSender
import android.os.Build
import android.os.Bundle
import android.util.Log
import androidx.activity.ComponentActivity
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.compose.setContent
import androidx.activity.result.IntentSenderRequest
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.ExposedDropdownMenuBox
import androidx.compose.material3.ExposedDropdownMenuDefaults
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.MenuAnchorType
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.RadioButton
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.input.PasswordVisualTransformation
import androidx.compose.ui.text.input.VisualTransformation
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import no.roraro.openespwatch.WatchStore.lastSyncMillis
import no.roraro.openespwatch.WatchStore.lastSyncText
import java.time.LocalDateTime
import java.time.format.DateTimeFormatter
import java.util.regex.Pattern

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContent {
            MaterialTheme(colorScheme = darkColorScheme()) {
                Surface(Modifier.fillMaxSize()) { WatchScreen(this) }
            }
        }
    }
}

/** Signal strength as 1–4 bars. */
private fun bars(rssi: Int) = when {
    rssi >= -55 -> "▂▄▆█"
    rssi >= -67 -> "▂▄▆"
    rssi >= -78 -> "▂▄"
    else -> "▂"
}

@Suppress("DEPRECATION")
@Composable
private fun WatchScreen(activity: ComponentActivity) {
    val scope = rememberCoroutineScope()
    val cdm = remember { activity.getSystemService(CompanionDeviceManager::class.java) }
    val locale = LocalConfiguration.current.locales[0]

    var address by remember { mutableStateOf(WatchStore.address(activity)) }
    var watches by remember { mutableStateOf(WatchStore.addresses(activity)) }
    var battRefresh by remember { mutableStateOf(0) }
    var forgetting by remember { mutableStateOf<String?>(null) }
    var hasPerm by remember { mutableStateOf(WatchStore.hasBtPermission(activity)) }
    var busy by remember { mutableStateOf(false) }
    var status by remember { mutableStateOf("") }
    var wifi by remember { mutableStateOf<WatchProtocol.WifiStatus?>(null) }
    var nets by remember { mutableStateOf<List<WatchProtocol.Network>?>(null) }
    var selected by remember { mutableStateOf<WatchProtocol.Network?>(null) }
    var manual by remember { mutableStateOf(false) }
    var manualSsid by remember { mutableStateOf("") }
    var pass by remember { mutableStateOf("") }
    var showPass by remember { mutableStateOf(false) }
    var settings by remember { mutableStateOf<WatchProtocol.WatchSettings?>(null) }
    var hasLocation by remember { mutableStateOf(Weather.hasLocationPermission(activity)) }
    var forecast by remember { mutableStateOf(Weather.cached(activity)) }

    val permLauncher = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) {
        hasPerm = it
    }
    LaunchedEffect(Unit) {
        if (!hasPerm) permLauncher.launch(Manifest.permission.BLUETOOTH_CONNECT)
    }
    val locLauncher = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) {
        hasLocation = it
    }

    /** Connects, runs [block], disconnects; shows progress and errors. */
    fun withWatch(what: String, block: suspend (WatchGatt) -> String) {
        val device = WatchStore.device(activity) ?: return
        scope.launch {
            busy = true
            status = what
            status = try {
                WatchGatt.connect(activity, device).use { block(it) }
            } catch (e: Exception) {
                activity.getString(R.string.error_prefix, e.describe(activity))
            }
            busy = false
        }
    }

    suspend fun loadSettings(g: WatchGatt) {
        settings = runCatching { g.readSettings() }.getOrNull()
    }

    fun syncNow(force: Boolean, setLanguage: Boolean = false) =
        withWatch(activity.getString(R.string.status_syncing)) { g ->
            val offset = g.syncTime(force = force)
            activity.lastSyncMillis = System.currentTimeMillis()
            activity.lastSyncText = LocalDateTime.now().format(DateTimeFormatter.ofPattern("dd.MM HH:mm"))
            if (setLanguage) {
                // Older firmware lacks the settings characteristic; that's fine.
                WatchProtocol.watchLanguageFor(locale)?.let { runCatching { g.writeSetting("lang", it) } }
            }
            wifi = runCatching { g.wifiStatus() }.getOrNull()
            loadSettings(g)
            // Push the (cached or fresh) forecast along with the time. Right
            // after pairing the first attempt can fail; try once more.
            WatchStore.rememberName(activity, g)
            runCatching { BattStats.update(activity, g) }.onSuccess { battRefresh++ }
            runCatching { g.pushWeather(activity) }
                .recoverCatching { e ->
                    Log.w("MainActivity", "weather push failed, retrying", e)
                    delay(2000)
                    g.pushWeather(activity)
                }
                .onSuccess { f -> f?.let { forecast = it } }
                .onFailure { Log.w("MainActivity", "weather push failed", it) }
            if (offset == null) activity.getString(R.string.status_time_set_no_time)
            else activity.getString(R.string.status_time_ok, offset.seconds)
        }

    val assocLauncher = rememberLauncherForActivityResult(
        ActivityResultContracts.StartIntentSenderForResult(),
    ) {
        val before = watches
        watches = WatchStore.addresses(activity)
        // A newly added watch becomes the one the screen works on.
        (watches - before.toSet()).firstOrNull()?.let { WatchStore.select(activity, it) }
        address = WatchStore.address(activity)
        settings = null
        wifi = null
        nets = null
        address?.let {
            // Wake WatchPresenceService whenever the watch comes into range.
            cdm.startObservingDevicePresence(it)
            syncNow(force = true, setLanguage = true)
        }
    }

    fun associate() {
        val filter = BluetoothLeDeviceFilter.Builder()
            .setNamePattern(Pattern.compile(Pattern.quote(WatchProtocol.NAME_PREFIX) + ".*", Pattern.CASE_INSENSITIVE))
            .build()
        val request = AssociationRequest.Builder()
            .addDeviceFilter(filter)
            .setSingleDevice(false)
            .build()
        cdm.associate(request, object : CompanionDeviceManager.Callback() {
            override fun onAssociationPending(intentSender: IntentSender) {
                assocLauncher.launch(IntentSenderRequest.Builder(intentSender).build())
            }

            @Deprecated("API 31-32")
            override fun onDeviceFound(intentSender: IntentSender) {
                assocLauncher.launch(IntentSenderRequest.Builder(intentSender).build())
            }

            override fun onAssociationCreated(associationInfo: AssociationInfo) {}

            override fun onFailure(error: CharSequence?) {
                status = activity.getString(R.string.status_watch_not_found,
                    error ?: activity.getString(R.string.error_unknown))
            }
        }, null)
    }

    /** Forgets one watch; the others stay. */
    fun forgetWatch(addr: String) {
        runCatching { cdm.stopObservingDevicePresence(addr) }
        if (Build.VERSION.SDK_INT >= 33) {
            cdm.myAssociations.filter { it.deviceMacAddress?.toString()?.uppercase() == addr }
                .forEach { cdm.disassociate(it.id) }
        } else {
            cdm.disassociate(addr)
        }
        watches = WatchStore.addresses(activity)
        address = WatchStore.address(activity)
        wifi = null
        nets = null
        settings = null
        battRefresh++
        status = activity.getString(R.string.status_watch_forgotten)
    }

    fun choose(addr: String) {
        if (addr == address) return
        WatchStore.select(activity, addr)
        address = addr
        wifi = null
        nets = null
        settings = null
        status = ""
    }

    // Load watch settings, Wi-Fi status and battery statistics once when the screen opens.
    LaunchedEffect(address, hasPerm) {
        if (address != null && hasPerm && settings == null) {
            withWatch(activity.getString(R.string.status_reading)) { g ->
                loadSettings(g)
                wifi = runCatching { g.wifiStatus() }.getOrNull()
                runCatching { BattStats.update(activity, g) }.onSuccess { battRefresh++ }
                activity.getString(R.string.status_ready)
            }
        }
    }

    Column(
        Modifier.fillMaxSize().safeDrawingPadding().padding(20.dp).verticalScroll(rememberScrollState()),
        verticalArrangement = Arrangement.spacedBy(10.dp),
    ) {
        Text(stringResource(R.string.app_name), style = MaterialTheme.typography.headlineMedium)

        if (!hasPerm) {
            Text(stringResource(R.string.need_bt_permission))
            Button({ permLauncher.launch(Manifest.permission.BLUETOOTH_CONNECT) }) {
                Text(stringResource(R.string.grant_permission))
            }
            return@Column
        }

        if (address == null) {
            Text(stringResource(R.string.no_watch_yet))
            Button(::associate, Modifier.fillMaxWidth()) { Text(stringResource(R.string.find_watch)) }
            if (status.isNotEmpty()) Text(status)
            return@Column
        }

        // --- Watches: tap one to set it up, ✕ to forget it ---
        for (w in watches) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                val name = WatchStore.name(activity, w)
                if (w == address) Button({}, Modifier.weight(1f), enabled = !busy) { Text(name) }
                else OutlinedButton({ choose(w) }, Modifier.weight(1f), enabled = !busy) { Text(name) }
                TextButton({ forgetting = w }, enabled = !busy) { Text("✕") }
            }
        }
        OutlinedButton(::associate, Modifier.fillMaxWidth(), enabled = !busy) { Text(stringResource(R.string.add_watch)) }
        forgetting?.let { w ->
            androidx.compose.material3.AlertDialog(
                onDismissRequest = { forgetting = null },
                title = { Text(stringResource(R.string.disconnect_watch)) },
                text = { Text(WatchStore.name(activity, w)) },
                confirmButton = { TextButton({ forgetting = null; forgetWatch(w) }) { Text(stringResource(android.R.string.ok)) } },
                dismissButton = { TextButton({ forgetting = null }) { Text(stringResource(android.R.string.cancel)) } },
            )
        }

        // --- Time ---
        Text(stringResource(R.string.watch_address, WatchStore.name(activity, address!!)))
        val last = activity.lastSyncText
        Text(if (last.isEmpty()) stringResource(R.string.not_synced_yet) else stringResource(R.string.last_synced, last),
            style = MaterialTheme.typography.bodySmall)
        Text(stringResource(R.string.auto_sync_hint), style = MaterialTheme.typography.bodySmall)
        Button({ syncNow(force = true) }, Modifier.fillMaxWidth(), enabled = !busy) {
            Text(stringResource(R.string.sync_now))
        }

        // --- Watch settings ---
        settings?.let { s ->
            HorizontalDivider(Modifier.padding(vertical = 8.dp))
            Text(stringResource(R.string.section_watch), style = MaterialTheme.typography.titleLarge)
            SettingPicker(
                label = stringResource(R.string.watch_face),
                current = s.face,
                options = s.faces,
                name = { id -> WatchProtocol.faceName(id)?.let { stringResource(it) } ?: id },
                enabled = !busy,
            ) { id ->
                withWatch(activity.getString(R.string.status_saving)) { g ->
                    g.writeSetting("face", id); loadSettings(g)
                    activity.getString(R.string.status_saved)
                }
            }
            if (s.palettes.isNotEmpty()) {
                SettingPicker(
                    label = stringResource(R.string.watch_palette),
                    current = s.palette,
                    options = s.palettes,
                    name = { id -> WatchProtocol.paletteName(id)?.let { stringResource(it) } ?: id },
                    enabled = !busy,
                ) { id ->
                    withWatch(activity.getString(R.string.status_saving)) { g ->
                        g.writeSetting("palette", id); loadSettings(g)
                        activity.getString(R.string.status_saved)
                    }
                }
            }
            SettingPicker(
                label = stringResource(R.string.watch_language),
                current = s.lang,
                options = s.langs,
                name = { code ->
                    val n = WatchProtocol.languageName(code) ?: code
                    val flag = WatchProtocol.languageFlag(code)
                    if (flag.isEmpty()) n else "$flag  $n"
                },
                enabled = !busy,
            ) { code ->
                withWatch(activity.getString(R.string.status_saving)) { g ->
                    g.writeSetting("lang", code); loadSettings(g)
                    activity.getString(R.string.status_saved)
                }
            }
        }

        settings?.let { s ->
            if (s.units.isNotEmpty()) {
                SettingPicker(
                    label = stringResource(R.string.watch_units),
                    current = s.units,
                    options = s.unitsList,
                    name = { id -> WatchProtocol.unitsName(id)?.let { stringResource(it) } ?: id },
                    enabled = !busy,
                ) { id ->
                    withWatch(activity.getString(R.string.status_saving)) { g ->
                        g.writeSetting("units", id); loadSettings(g)
                        activity.getString(R.string.status_saved)
                    }
                }
            }
            s.brightness?.let { b ->
                SettingPicker(
                    label = stringResource(R.string.watch_brightness),
                    current = b,
                    options = listOf("10", "20", "30", "40", "60", "80", "100"),
                    name = { "$it %" },
                    enabled = !busy,
                ) { v ->
                    withWatch(activity.getString(R.string.status_saving)) { g ->
                        g.writeSetting("brightness", v); loadSettings(g)
                        activity.getString(R.string.status_saved)
                    }
                }
            }
            s.log?.let { log ->
                val logNames = listOf(R.string.log_off, R.string.log_serial, R.string.log_syslog, R.string.log_both)
                SettingPicker(
                    label = stringResource(R.string.watch_log),
                    current = log,
                    options = listOf("0", "1", "2", "3"),
                    name = { id -> id.toIntOrNull()?.let { logNames.getOrNull(it) }?.let { stringResource(it) } ?: id },
                    enabled = !busy,
                ) { id ->
                    withWatch(activity.getString(R.string.status_saving)) { g ->
                        g.writeSetting("log", id); loadSettings(g)
                        activity.getString(R.string.status_saved)
                    }
                }
                var server by remember(s.syslog) { mutableStateOf(s.syslog) }
                Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                    OutlinedTextField(server, { server = it.trim() }, Modifier.weight(1f), singleLine = true,
                        label = { Text(stringResource(R.string.log_server)) },
                        placeholder = { Text("192.168.1.10:514") })
                    TextButton({
                        withWatch(activity.getString(R.string.status_saving)) { g ->
                            g.writeSetting("syslog", server); loadSettings(g)
                            activity.getString(R.string.status_saved)
                        }
                    }, enabled = !busy && server != s.syslog) { Text("OK") }
                }
            }
        }

        // --- Weather ---
        HorizontalDivider(Modifier.padding(vertical = 8.dp))
        Text(stringResource(R.string.section_weather), style = MaterialTheme.typography.titleLarge)
        if (!hasLocation) {
            Text(stringResource(R.string.weather_need_location), style = MaterialTheme.typography.bodySmall)
            OutlinedButton({ locLauncher.launch(Manifest.permission.ACCESS_COARSE_LOCATION) }) {
                Text(stringResource(R.string.weather_grant_location))
            }
        }
        Text(forecast?.let {
            val time = java.time.Instant.ofEpochMilli(it.fetched).atZone(java.time.ZoneId.systemDefault())
                .format(DateTimeFormatter.ofPattern("dd.MM HH:mm"))
            stringResource(R.string.weather_last,
                it.place + " " + WatchProtocol.formatTemp(it.tempNow, settings?.units.orEmpty(), settings?.lang.orEmpty()), time)
        } ?: stringResource(R.string.weather_none))
        Button({
            withWatch(activity.getString(R.string.status_weather_fetching)) { g ->
                val f = g.pushWeather(activity, force = true) ?: throw WatchException(R.string.error_no_location)
                forecast = f
                activity.getString(R.string.status_weather_sent, f.place)
            }
        }, Modifier.fillMaxWidth(), enabled = !busy) { Text(stringResource(R.string.weather_update)) }
        PlacePicker(activity, enabled = !busy, onChanged = {
            withWatch(activity.getString(R.string.status_weather_fetching)) { g ->
                val f = g.pushWeather(activity, force = true) ?: throw WatchException(R.string.error_no_location)
                forecast = f
                activity.getString(R.string.status_weather_sent, f.place)
            }
        }) { status = it }
        Text(stringResource(R.string.weather_source), style = MaterialTheme.typography.bodySmall)

        // --- Notifications ---
        HorizontalDivider(Modifier.padding(vertical = 8.dp))
        NotificationsSection(activity)

        // --- Battery ---
        HorizontalDivider(Modifier.padding(vertical = 8.dp))
        Text(stringResource(R.string.section_battery), style = MaterialTheme.typography.titleLarge)
        BatterySection(activity, battRefresh)

        // --- Diagnostics ---
        HorizontalDivider(Modifier.padding(vertical = 8.dp))
        DiagnosticsSection(activity, enabled = !busy) { status = it }

        // --- Wi-Fi ---
        HorizontalDivider(Modifier.padding(vertical = 8.dp))
        Text(stringResource(R.string.section_wifi), style = MaterialTheme.typography.titleLarge)
        Text(stringResource(R.string.pairing_hint), style = MaterialTheme.typography.bodySmall)
        wifi?.let { w ->
            Text(buildString {
                append(stringResource(R.string.wifi_status, w.stateText(activity)))
                w.modeText(activity)?.let { append("\n").append(stringResource(R.string.wifi_mode_now, it)) }
                if (w.ssid.isNotEmpty()) append("\n").append(stringResource(R.string.wifi_network, w.ssid))
                if (w.ip.isNotEmpty()) append("\n").append(stringResource(R.string.wifi_ip, w.ip))
                if (w.ntpSynced) append("\n").append(stringResource(R.string.wifi_ntp_synced))
            })
        }

        Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            Button({
                withWatch(activity.getString(R.string.status_scanning)) { g ->
                    val found = g.scanWifi()
                    nets = found
                    selected = null
                    manual = false
                    activity.resources.getQuantityString(R.plurals.status_found_networks, found.size, found.size)
                }
            }, Modifier.weight(1f), enabled = !busy) { Text(stringResource(R.string.scan)) }
            OutlinedButton({
                withWatch(activity.getString(R.string.status_reading)) { g ->
                    wifi = g.wifiStatus(); activity.getString(R.string.status_updated)
                }
            }, Modifier.weight(1f), enabled = !busy) { Text(stringResource(R.string.refresh_status)) }
        }

        nets?.let { list ->
            if (list.isEmpty()) Text(stringResource(R.string.no_networks))
            list.forEach { n ->
                val isSel = !manual && selected == n
                Card(
                    Modifier.fillMaxWidth().clickable { selected = n; manual = false; pass = "" },
                    border = if (isSel) BorderStroke(2.dp, MaterialTheme.colorScheme.primary) else null,
                    colors = CardDefaults.cardColors(),
                ) {
                    Row(Modifier.padding(horizontal = 8.dp, vertical = 6.dp), verticalAlignment = Alignment.CenterVertically) {
                        RadioButton(selected = isSel, onClick = { selected = n; manual = false; pass = "" })
                        Column(Modifier.weight(1f)) {
                            Text(n.ssid, style = MaterialTheme.typography.bodyLarge)
                            Text(stringResource(if (n.open) R.string.net_open else R.string.net_secured),
                                style = MaterialTheme.typography.bodySmall)
                        }
                        Text(if (n.open) "" else "🔒")
                        Spacer(Modifier.width(8.dp))
                        Text(bars(n.rssi))
                    }
                }
            }
            TextButton({ manual = true; selected = null; pass = "" }) {
                Text(stringResource(R.string.other_network))
            }
        }

        val ssid = if (manual) manualSsid else selected?.ssid.orEmpty()
        val needsPassword = manual || selected?.open == false
        if (manual) {
            OutlinedTextField(manualSsid, { manualSsid = it }, Modifier.fillMaxWidth(),
                label = { Text(stringResource(R.string.hidden_ssid)) }, singleLine = true)
        }
        if (ssid.isNotEmpty() || manual) {
            if (needsPassword) {
                OutlinedTextField(pass, { pass = it }, Modifier.fillMaxWidth(),
                    label = { Text(stringResource(R.string.password_for, ssid.ifEmpty { "…" })) },
                    singleLine = true,
                    visualTransformation = if (showPass) VisualTransformation.None else PasswordVisualTransformation(),
                    keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Password),
                    trailingIcon = {
                        Text(stringResource(if (showPass) R.string.hide else R.string.show),
                            Modifier.clickable { showPass = !showPass }.padding(8.dp))
                    })
            }
            Button({
                val s = ssid; val p = if (needsPassword) pass else ""
                withWatch(activity.getString(R.string.status_saving_network)) { g ->
                    g.setWifi(s, p)
                    pass = ""
                    delay(8000)
                    val w = g.wifiStatus()
                    wifi = w
                    activity.getString(R.string.status_network_saved, w.stateText(activity))
                }
            }, Modifier.fillMaxWidth(), enabled = !busy && ssid.isNotBlank()) {
                Text(stringResource(R.string.save_and_connect))
            }
        }

        Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            OutlinedButton({
                withWatch(activity.getString(R.string.status_working)) { g ->
                    g.wifiControl(WatchProtocol.Control.ON); activity.getString(R.string.status_wifi_on)
                }
            }, Modifier.weight(1f), enabled = !busy) { Text(stringResource(R.string.wifi_on)) }
            OutlinedButton({
                withWatch(activity.getString(R.string.status_working)) { g ->
                    g.wifiControl(WatchProtocol.Control.OFF); activity.getString(R.string.status_wifi_off)
                }
            }, Modifier.weight(1f), enabled = !busy) { Text(stringResource(R.string.wifi_off)) }
        }
        Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            OutlinedButton({
                withWatch(activity.getString(R.string.status_working)) { g ->
                    g.wifiControl(WatchProtocol.Control.PERIODIC)
                    wifi = g.wifiStatus()
                    activity.getString(R.string.status_wifi_periodic)
                }
            }, Modifier.weight(1f), enabled = !busy) { Text(stringResource(R.string.wifi_periodic)) }
            OutlinedButton({
                withWatch(activity.getString(R.string.status_working)) { g ->
                    g.wifiControl(WatchProtocol.Control.FORGET); activity.getString(R.string.status_wifi_forgotten)
                }
            }, Modifier.weight(1f), enabled = !busy) { Text(stringResource(R.string.wifi_forget)) }
        }

        if (status.isNotEmpty()) {
            HorizontalDivider(Modifier.padding(vertical = 8.dp))
            Text(status)
        }

        Spacer(Modifier.height(24.dp))
        Text(stringResource(R.string.versions, "${BuildConfig.VERSION_NAME} (${BuildConfig.BUILD_TIME})",
            settings?.firmware?.ifEmpty { null } ?: "–"), style = MaterialTheme.typography.bodySmall)
        OutlinedButton({ address?.let { forgetting = it } }, Modifier.fillMaxWidth(), enabled = !busy) {
            Text(stringResource(R.string.disconnect_watch))
        }
    }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun SettingPicker(
    label: String,
    current: String,
    options: List<String>,
    name: @Composable (String) -> String,
    enabled: Boolean,
    onPick: (String) -> Unit,
) {
    var open by remember { mutableStateOf(false) }
    ExposedDropdownMenuBox(open, { if (enabled) open = it }) {
        OutlinedTextField(
            value = name(current),
            onValueChange = {},
            readOnly = true,
            enabled = enabled,
            label = { Text(label) },
            trailingIcon = { ExposedDropdownMenuDefaults.TrailingIcon(open) },
            modifier = Modifier.fillMaxWidth().menuAnchor(MenuAnchorType.PrimaryNotEditable),
        )
        ExposedDropdownMenu(open, { open = false }) {
            options.forEach { opt ->
                DropdownMenuItem(
                    text = { Text(name(opt)) },
                    onClick = {
                        open = false
                        if (opt != current) onPick(opt)
                    },
                )
            }
        }
    }
}
