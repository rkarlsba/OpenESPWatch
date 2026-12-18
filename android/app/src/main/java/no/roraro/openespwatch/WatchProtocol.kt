// SPDX-License-Identifier: AGPL-3.0-or-later
package no.roraro.openespwatch

import android.content.Context
import androidx.annotation.StringRes
import kotlinx.coroutines.TimeoutCancellationException
import java.io.IOException
import java.time.LocalDateTime
import java.util.Locale
import java.util.UUID

/** The watch's GATT protocol, mirrors main/ble_time.c and main/ble_wifi.c. */
object WatchProtocol {
    const val NAME_PREFIX = "OpenESPWatch"

    val CTS_SERVICE: UUID = UUID.fromString("00001805-0000-1000-8000-00805f9b34fb")
    val CTS_TIME: UUID = UUID.fromString("00002a2b-0000-1000-8000-00805f9b34fb")

    val WIFI_SERVICE: UUID = watchUuid(1)
    val WIFI_CREDS: UUID = watchUuid(2)
    val WIFI_SCAN: UUID = watchUuid(3)
    val WIFI_CTRL: UUID = watchUuid(4)
    val WIFI_STATUS: UUID = watchUuid(5)
    /** Watch settings (face, language); lives in the Wi-Fi service but needs no pairing. */
    val SETTINGS: UUID = watchUuid(6)
    /** Diagnostics ("key=value" lines, see diag.c in the firmware); needs pairing. */
    val DIAG: UUID = watchUuid(7)
    /** Weather forecast pushed to the watch (see Weather.kt); needs pairing. */
    val WEATHER: UUID = watchUuid(8)
    /** Phone notification shown on the watch (see notify.c); needs pairing. */
    val NOTIFICATION: UUID = watchUuid(9)
    /** Requests from the watch to the app (notify), see phone_link.h. */
    val PHONE_REQUEST: UUID = watchUuid(10)
    /** The app's answers to those requests. */
    val PHONE_ANSWER: UUID = watchUuid(11)
    /** Battery statistics: write the first sample (u16), read a page (BattStats). */
    val BATTSTATS: UUID = watchUuid(12)

    private fun watchUuid(n: Int): UUID =
        UUID.fromString("7a3f%04x-5c1e-4b6e-9d2a-726f7261726f".format(n))

    /** Current Time characteristic: local wall-clock time, 10 bytes. */
    fun ctsPayload(t: LocalDateTime): ByteArray = byteArrayOf(
        (t.year and 0xFF).toByte(),
        (t.year shr 8).toByte(),
        t.monthValue.toByte(),
        t.dayOfMonth.toByte(),
        t.hour.toByte(),
        t.minute.toByte(),
        t.second.toByte(),
        t.dayOfWeek.value.toByte(), // Monday = 1 ... Sunday = 7, as CTS
        0,
        1, // adjust reason: manual time update
    )

    /** Parses a CTS read; null if the watch has no valid time. */
    fun parseCts(b: ByteArray): LocalDateTime? {
        if (b.size < 7) return null
        val year = (b[0].toInt() and 0xFF) or ((b[1].toInt() and 0xFF) shl 8)
        if (year == 0) return null
        return runCatching {
            LocalDateTime.of(year, b[2].toInt(), b[3].toInt(), b[4].toInt(), b[5].toInt(), b[6].toInt())
        }.getOrNull()
    }

    fun credentialsPayload(ssid: String, password: String): ByteArray {
        val s = ssid.toByteArray(Charsets.UTF_8)
        val p = password.toByteArray(Charsets.UTF_8)
        if (s.size !in 1..32) throw WatchException(R.string.error_ssid_length)
        if (p.size > 64) throw WatchException(R.string.error_password_length)
        return s + byteArrayOf(0) + p
    }

    data class Network(val ssid: String, val rssi: Int, val open: Boolean)

    enum class ScanState { IDLE, BUSY, DONE, FAILED }

    fun parseScan(b: ByteArray): Pair<ScanState, List<Network>> {
        if (b.isEmpty()) return ScanState.IDLE to emptyList()
        val state = ScanState.entries.getOrElse(b[0].toInt()) { ScanState.FAILED }
        val nets = String(b, 1, b.size - 1, Charsets.UTF_8).lines().mapNotNull { line ->
            val parts = line.split('\t', limit = 3)
            if (parts.size < 3) null
            else Network(parts[2], parts[0].toIntOrNull() ?: -100, parts[1] == "1")
        }.sortedByDescending { it.rssi }
        return state to nets
    }

    enum class Control(val value: Byte) { OFF(0), ON(1), FORGET(2), PERIODIC(3) }

    /** mode: 0 off, 1 on, 2 periodic, -1 unknown (older firmware). */
    data class WifiStatus(val state: Int, val ntpSynced: Boolean, val ssid: String, val ip: String, val mode: Int = -1) {
        fun modeText(ctx: Context): String? = when (mode) {
            0 -> ctx.getString(R.string.wifi_off)
            1 -> ctx.getString(R.string.wifi_on)
            2 -> ctx.getString(R.string.wifi_periodic)
            else -> null
        }

        fun stateText(ctx: Context): String = when (state) {
            0 -> ctx.getString(R.string.wifi_state_off)
            1 -> ctx.getString(R.string.wifi_state_connecting)
            2 -> ctx.getString(R.string.wifi_state_connected)
            3 -> ctx.getString(R.string.wifi_state_not_configured)
            4 -> ctx.getString(R.string.wifi_state_failed)
            else -> ctx.getString(R.string.wifi_state_unknown, state)
        }
    }

    fun parseStatus(b: ByteArray): WifiStatus {
        val p = String(b, Charsets.UTF_8).split('\t')
        return WifiStatus(
            state = p.getOrNull(0)?.toIntOrNull() ?: -1,
            ntpSynced = p.getOrNull(1) == "1",
            ssid = p.getOrNull(2).orEmpty(),
            ip = p.getOrNull(3).orEmpty(),
            mode = p.getOrNull(4)?.toIntOrNull() ?: -1,
        )
    }

    /** Watch face ids and language codes the app knows names for. */
    const val FACE_CLASSIC = "classic"
    const val FACE_GUILLOCHE = "guilloche"
    const val FACE_SUNBURST = "sunburst"
    val LANGUAGES = Languages.CODES

    /** Translated name of a watch face, or null for unknown ids (show the raw id). */
    @StringRes
    fun faceName(id: String): Int? = when (id) {
        FACE_CLASSIC -> R.string.face_classic
        FACE_GUILLOCHE -> R.string.face_guilloche
        FACE_SUNBURST -> R.string.face_sunburst
        "diver" -> R.string.face_diver
        "pilot" -> R.string.face_pilot
        "bauhaus" -> R.string.face_bauhaus
        "modern" -> R.string.face_modern
        "nixie" -> R.string.face_nixie
        "lcd" -> R.string.face_lcd
        "led" -> R.string.face_led
        "pride" -> R.string.face_pride
        "pride_digital" -> R.string.face_pride_digital
        else -> null
    }

    /** Translated name of a dial colour, or null for unknown ids (show the raw id). */
    @StringRes
    fun paletteName(id: String): Int? = when (id) {
        "silver" -> R.string.palette_silver
        "rose" -> R.string.palette_rose
        "champagne" -> R.string.palette_champagne
        "blue" -> R.string.palette_blue
        "green" -> R.string.palette_green
        "anthracite" -> R.string.palette_anthracite
        else -> null
    }

    /** A language's name in that language, or null for unknown codes (show the raw code). */
    fun languageName(code: String): String? = Languages.NAMES[code]

    /** Translated name of a units id from the watch, or null if unknown. */
    @StringRes
    fun unitsName(id: String): Int? = when (id) {
        "auto" -> R.string.units_auto
        "metric" -> R.string.units_metric
        "uk" -> R.string.units_uk
        "us" -> R.string.units_us
        else -> null
    }

    /** Temperature in whole °C formatted the way the watch shows it ("-3°C" or "27°F"). */
    fun formatTemp(c: Int, units: String, lang: String): String {
        val us = units == "us" || (units == "auto" && lang == "en-US")
        return if (us) "${Math.round(c * 9.0 / 5.0 + 32)}°F" else "$c°C"
    }

    /** Unicode flag for a language, or "" if there is none. */
    fun languageFlag(code: String): String = Languages.FLAGS[code].orEmpty()

    data class WatchSettings(
        val face: String,
        val lang: String,
        val faces: List<String>,
        val langs: List<String>,
        val firmware: String = "",
        val units: String = "",
        val palette: String = "",
        val palettes: List<String> = emptyList(),
        /** Firmware reports the weather place (null field = no support). */
        val hasWxPlace: Boolean = false,
        /** Place fixed on the watch, or null when it follows the phone. */
        val wxPlace: Weather.Place? = null,
        val unitsList: List<String> = emptyList(),
        /** Log output 0 off, 1 serial, 2 syslog, 3 both; null if the firmware can't. */
        val log: String? = null,
        val syslog: String = "",
        /** Display brightness in percent; null if the firmware can't. */
        val brightness: String? = null,
    )

    /** Parses the settings characteristic: "key=value" lines, unknown keys ignored. */
    fun parseSettings(b: ByteArray): WatchSettings {
        val kv = String(b, Charsets.UTF_8).lines().mapNotNull { line ->
            val i = line.indexOf('=')
            if (i <= 0) null else line.substring(0, i).trim() to line.substring(i + 1).trim()
        }.toMap()
        fun list(key: String) = kv[key].orEmpty().split(',').map { it.trim() }.filter { it.isNotEmpty() }
        val face = kv["face"].orEmpty()
        val lang = kv["lang"].orEmpty()
        return WatchSettings(
            face = face,
            lang = lang,
            faces = list("faces").ifEmpty { listOfNotNull(face.ifEmpty { null }) },
            langs = list("langs").ifEmpty { listOfNotNull(lang.ifEmpty { null }) },
            firmware = kv["fw"].orEmpty(),
            units = kv["units"].orEmpty(),
            unitsList = list("units_list"),
            palette = kv["palette"].orEmpty(),
            palettes = list("palettes"),
            log = kv["log"],
            syslog = kv["syslog"].orEmpty(),
            brightness = kv["brightness"],
            hasWxPlace = kv.containsKey("wx_place"),
            wxPlace = kv["wx_place"]?.split('|', limit = 3)?.takeIf { it.size == 3 }?.let { (lat, lon, name) ->
                val la = lat.toDoubleOrNull()
                val lo = lon.toDoubleOrNull()
                if (la == null || lo == null || name.isBlank()) null else Weather.Place(name, "", la, lo)
            },
        )
    }

    /** Parses diagnostics into an ordered key -> value map. */
    fun parseDiag(b: ByteArray): Map<String, String> =
        String(b, Charsets.UTF_8).lines().mapNotNull { line ->
            val i = line.indexOf('=')
            if (i <= 0) null else line.substring(0, i) to line.substring(i + 1)
        }.toMap(LinkedHashMap())

    /** "app\tsender\ttext", trimmed so it fits the watch's 512-byte buffer. */
    fun notificationPayload(app: String, sender: String, text: String): ByteArray {
        fun clean(s: String, max: Int): String {
            val t = s.replace('\t', ' ').trim()
            var out = t
            while (out.toByteArray(Charsets.UTF_8).size > max) {
                out = out.substring(0, out.offsetByCodePoints(out.length, -1))
            }
            return if (out.length < t.length) out.trimEnd() + "…" else out
        }
        return (clean(app, 28) + "\t" + clean(sender, 90) + "\t" + clean(text, 380)).toByteArray(Charsets.UTF_8)
    }

    /** Value of the "wx_place" setting: "lat|lon|name", or "" to follow the phone. */
    fun placeSetting(p: Weather.Place?): String =
        p?.let { "%.4f|%.4f|%s".format(Locale.ROOT, it.lat, it.lon, it.name.replace('|', ' ').take(40)) } ?: ""

    fun settingPayload(key: String, value: String): ByteArray = "$key=$value".toByteArray(Charsets.UTF_8)

    /** The watch language code matching [locale], or null if the watch doesn't support it. */
    fun watchLanguageFor(locale: Locale): String? =
        when (val l = locale.language) {
            "en" -> if (locale.country == "US") "en-US" else "en"
            "no", "nb" -> "nb"
            "nn" -> "nn"
            else -> l.takeIf { it in LANGUAGES }
        }
}

/** An error with a translatable message for the user. */
open class WatchException(@StringRes val messageRes: Int, vararg val args: Any) : IOException()

class GattStatusException(val status: Int) : WatchException(R.string.error_gatt, status)

/** A user-facing, localized description of [this] error. */
fun Throwable.describe(ctx: Context): String = when (this) {
    is WatchException -> ctx.getString(messageRes, *args)
    is TimeoutCancellationException -> ctx.getString(R.string.error_timeout)
    else -> localizedMessage ?: javaClass.simpleName
}
