// SPDX-License-Identifier: AGPL-3.0-or-later
package no.roraro.openespwatch

import android.Manifest
import android.annotation.SuppressLint
import android.content.Context
import android.content.pm.PackageManager
import android.location.Geocoder
import android.location.Location
import android.location.LocationManager
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.suspendCancellableCoroutine
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeoutOrNull
import kotlin.coroutines.resume
import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URL
import java.time.Instant
import java.time.ZoneId
import java.util.Locale
import kotlin.math.roundToInt

/**
 * Fetches the forecast from MET Norway (api.met.no, the data behind yr.no)
 * for the phone's approximate position and turns it into the compact text
 * the watch understands (see main/weather.c in the firmware).
 *
 * MET's terms: identify the app in User-Agent, don't hammer the API
 * (we fetch at most every 30 minutes) and credit "MET Norway".
 */
object Weather {
    private const val USER_AGENT = "openespwatch/0.1 https://github.com/rkarlsba/OpenESPWatch"
    private const val MIN_FETCH_MS = 30 * 60 * 1000L
    private const val PREFS = "weather"
    private const val MAX_PAYLOAD = 512

    data class Forecast(val place: String, val payload: ByteArray, val tempNow: Int, val fetched: Long)

    /** A place from yr's location search. */
    data class Place(val name: String, val detail: String, val lat: Double, val lon: Double, val region: String = "")

    /** The place chosen by the user, or null for "use the phone's position". */
    fun fixedPlace(ctx: Context): Place? {
        val p = ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        val name = p.getString("fixed_name", null) ?: return null
        return Place(name, p.getString("fixed_detail", "").orEmpty(),
            p.getFloat("fixed_lat", 0f).toDouble(), p.getFloat("fixed_lon", 0f).toDouble())
    }

    /**
     * Sets (or clears, with null) the fixed place; forces a new fetch.
     * [byUser] marks a choice made in the app, which is then sent to the
     * watch; otherwise the place was adopted from the watch.
     */
    fun setFixedPlace(ctx: Context, place: Place?, byUser: Boolean = true) {
        val e = ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit()
        e.putBoolean("place_dirty", byUser)
        if (place == null) {
            e.remove("fixed_name").remove("fixed_detail").remove("fixed_lat").remove("fixed_lon")
        } else {
            e.putString("fixed_name", place.name).putString("fixed_detail", place.detail)
                .putFloat("fixed_lat", place.lat.toFloat()).putFloat("fixed_lon", place.lon.toFloat())
        }
        e.putLong("fetched", 0).apply()
    }

    /**
     * Searches places with the location search yr.no itself uses
     * (www.yr.no/api/v0/locations/search; not an official, documented API).
     */
    /**
     * Like [searchPlaces], nearest to ([lat], [lon]) first, with repeats of
     * the same name and region close together dropped. yr's search ranks
     * worldwide and ignores the query when given a position, so this sorts
     * its (at most 20) matches itself.
     */
    suspend fun searchNear(query: String, lat: Double, lon: Double, language: String? = null): List<Place> {
        fun d2(p: Place): Double {
            val dy = p.lat - lat
            val dx = (p.lon - lon) * kotlin.math.cos(Math.toRadians(lat))
            return dx * dx + dy * dy
        }
        val out = mutableListOf<Place>()
        for (p in searchPlaces(query, language).sortedBy(::d2)) {
            if (out.none { it.name == p.name && it.region == p.region &&
                    (it.lat - p.lat) * (it.lat - p.lat) + (it.lon - p.lon) * (it.lon - p.lon) < 0.0004 }) out += p
        }
        return out
    }

    suspend fun searchPlaces(query: String, language: String? = null): List<Place> = withContext(Dispatchers.IO) {
        val lang = language ?: if (Locale.getDefault().language in listOf("nb", "nn", "no")) "nb" else "en"
        val url = URL("https://www.yr.no/api/v0/locations/search?language=$lang&q=" +
            java.net.URLEncoder.encode(query, "UTF-8"))
        val conn = url.openConnection() as HttpURLConnection
        conn.setRequestProperty("User-Agent", USER_AGENT)
        conn.connectTimeout = 15_000
        conn.readTimeout = 15_000
        val root = JSONObject(conn.inputStream.bufferedReader().use { it.readText() })
        val arr = root.optJSONObject("_embedded")?.optJSONArray("location") ?: return@withContext emptyList()
        (0 until arr.length()).mapNotNull { i ->
            val l = arr.getJSONObject(i)
            val pos = l.optJSONObject("position") ?: return@mapNotNull null
            val detail = listOfNotNull(l.optJSONObject("category")?.optString("name"),
                l.optJSONObject("region")?.optString("name"), l.optJSONObject("country")?.optString("name"))
                .filter { it.isNotBlank() }.joinToString(", ")
            val region = l.optJSONObject("region")?.optString("name").orEmpty()
                .ifBlank { l.optJSONObject("country")?.optString("name").orEmpty() }
            Place(l.optString("name"), detail, pos.getDouble("lat"), pos.getDouble("lon"), region)
        }
    }

    /** True if the user changed the place in the app since the watch last heard. */
    fun placeDirty(ctx: Context) =
        ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).getBoolean("place_dirty", false)

    /** True if the place was last agreed with the watch at [address]. */
    fun placeSyncedWith(ctx: Context, address: String) =
        ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
            .getString("place_watch", null).equals(address, ignoreCase = true)

    fun setPlaceSyncedWith(ctx: Context, address: String) =
        ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putString("place_watch", address).apply()

    fun clearPlaceDirty(ctx: Context) =
        ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putBoolean("place_dirty", false).apply()

    fun hasLocationPermission(ctx: Context) =
        ctx.checkSelfPermission(Manifest.permission.ACCESS_COARSE_LOCATION) == PackageManager.PERMISSION_GRANTED

    /** Current position, or the last one we saw (kept for background use). */
    @SuppressLint("MissingPermission")
    suspend fun location(ctx: Context): Location? {
        val prefs = ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        if (hasLocationPermission(ctx)) {
            val lm = ctx.getSystemService(LocationManager::class.java)
            val last = listOf(LocationManager.NETWORK_PROVIDER, LocationManager.PASSIVE_PROVIDER,
                LocationManager.GPS_PROVIDER)
                .mapNotNull { p -> runCatching { lm.getLastKnownLocation(p) }.getOrNull() }
                .maxByOrNull { it.time }
            val loc = if (last != null && System.currentTimeMillis() - last.time < 3 * 3600_000L) last
            else currentLocation(lm) ?: last
            if (loc != null) {
                prefs.edit().putFloat("lat", loc.latitude.toFloat()).putFloat("lon", loc.longitude.toFloat()).apply()
                return loc
            }
        }
        if (!prefs.contains("lat")) return null
        return Location("saved").apply {
            latitude = prefs.getFloat("lat", 0f).toDouble()
            longitude = prefs.getFloat("lon", 0f).toDouble()
        }
    }

    @SuppressLint("MissingPermission")
    private suspend fun currentLocation(lm: LocationManager): Location? = withTimeoutOrNull(15_000) {
        val provider = if (lm.isProviderEnabled(LocationManager.NETWORK_PROVIDER)) LocationManager.NETWORK_PROVIDER
        else LocationManager.GPS_PROVIDER
        suspendCancellableCoroutine { cont ->
            runCatching {
                lm.getCurrentLocation(provider, null, { it.run() }) { if (cont.isActive) cont.resume(it) }
            }.onFailure { if (cont.isActive) cont.resume(null) }
        }
    }

    @Suppress("DEPRECATION")
    fun placeName(ctx: Context, loc: Location): String = runCatching {
        Geocoder(ctx, Locale.getDefault()).getFromLocation(loc.latitude, loc.longitude, 1)
            ?.firstOrNull()?.let { it.locality ?: it.subAdminArea ?: it.adminArea }
    }.getOrNull() ?: "%.2f, %.2f".format(Locale.ROOT, loc.latitude, loc.longitude)

    /** Last forecast fetched, if any. */
    fun cached(ctx: Context): Forecast? {
        val p = ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        val payload = p.getString("payload", null) ?: return null
        return Forecast(p.getString("place", "").orEmpty(), payload.toByteArray(Charsets.UTF_8),
            p.getInt("temp", 0), p.getLong("fetched", 0))
    }

    /** Fetches a new forecast unless the cached one is recent enough. */
    suspend fun forecast(ctx: Context, force: Boolean = false): Forecast? {
        cached(ctx)?.let { if (!force && System.currentTimeMillis() - it.fetched < MIN_FETCH_MS) return it }
        val fixed = fixedPlace(ctx)
        val loc = if (fixed != null) Location("fixed").apply { latitude = fixed.lat; longitude = fixed.lon }
        else location(ctx) ?: throw WatchException(R.string.error_no_location)
        return withContext(Dispatchers.IO) {
            val place = fixed?.name ?: placeName(ctx, loc)
            // MET asks for at most 4 decimals in coordinates.
            val url = URL("https://api.met.no/weatherapi/locationforecast/2.0/compact?lat=%.4f&lon=%.4f"
                .format(Locale.ROOT, loc.latitude, loc.longitude))
            val conn = url.openConnection() as HttpURLConnection
            conn.setRequestProperty("User-Agent", USER_AGENT)
            conn.connectTimeout = 15_000
            conn.readTimeout = 15_000
            val json = conn.inputStream.bufferedReader().use { it.readText() }
            val (payload, tempNow) = toPayload(JSONObject(json), place, loc.latitude, loc.longitude)
            val now = System.currentTimeMillis()
            ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit()
                .putString("payload", String(payload, Charsets.UTF_8)).putString("place", place)
                .putInt("temp", tempNow).putLong("fetched", now).apply()
            Forecast(place, payload, tempNow, now)
        }
    }

    private fun x10(v: Double) = (v * 10).roundToInt()

    /** Converts MET's compact JSON into the watch's text format. */
    private fun toPayload(root: JSONObject, place: String, lat: Double, lon: Double): Pair<ByteArray, Int> {
        val series = root.getJSONObject("properties").getJSONArray("timeseries")
        val zone = ZoneId.systemDefault()
        data class Entry(val t: Instant, val temp: Double, val wind: Double, val sym: String?,
                         val precip1: Double?, val sym6: String?, val precip6: Double?)
        val entries = (0 until series.length()).map { i ->
            val e = series.getJSONObject(i)
            val data = e.getJSONObject("data")
            val det = data.getJSONObject("instant").getJSONObject("details")
            val n1 = data.optJSONObject("next_1_hours")
            val n6 = data.optJSONObject("next_6_hours")
            Entry(Instant.parse(e.getString("time")), det.optDouble("air_temperature"),
                det.optDouble("wind_speed", 0.0),
                n1?.getJSONObject("summary")?.optString("symbol_code"),
                n1?.optJSONObject("details")?.optDouble("precipitation_amount"),
                n6?.getJSONObject("summary")?.optString("symbol_code"),
                n6?.optJSONObject("details")?.optDouble("precipitation_amount"))
        }
        val now = entries.first()
        val lines = mutableListOf(
            "place=${place.take(30)}",
            // Lets the watch fetch this place itself when it is on Wi-Fi.
            "loc=%.4f|%.4f".format(Locale.ROOT, lat, lon),
            "updated=${System.currentTimeMillis() / 1000}",
            "now=${x10(now.temp)}|${now.sym ?: now.sym6 ?: "cloudy"}|${x10(now.wind)}|${x10(now.precip1 ?: 0.0)}",
        )
        // Next hours, every 2 hours.
        entries.drop(1).filter { it.sym != null }.filterIndexed { i, _ -> i % 2 == 1 }.take(8).forEach {
            lines += "h=${it.t.epochSecond}|${x10(it.temp)}|${it.sym}|${x10(it.precip1 ?: 0.0)}"
        }
        // Next days: min/max temperature, precipitation and the midday symbol.
        val byDay = entries.groupBy { it.t.atZone(zone).toLocalDate() }
        byDay.keys.sorted().take(5).forEach { day ->
            val es = byDay.getValue(day)
            val midday = es.minByOrNull { kotlin.math.abs(it.t.atZone(zone).hour - 12) }
            val sym = midday?.sym6 ?: midday?.sym ?: es.firstNotNullOfOrNull { it.sym6 ?: it.sym } ?: "cloudy"
            // Prefer 6-hour sums at 00/06/12/18, otherwise hourly values.
            val six = es.filter { it.precip6 != null && it.t.atZone(zone).hour % 6 == 0 }
            val precip = if (six.isNotEmpty()) six.sumOf { it.precip6!! } else es.sumOf { it.precip1 ?: 0.0 }
            lines += "d=${day.atStartOfDay(zone).toEpochSecond()}|${x10(es.minOf { it.temp })}|" +
                "${x10(es.maxOf { it.temp })}|$sym|${x10(precip)}"
        }
        // Drop trailing entries until it fits in one BLE attribute.
        while (lines.joinToString("\n").toByteArray(Charsets.UTF_8).size > MAX_PAYLOAD) lines.removeAt(lines.size - 1)
        return lines.joinToString("\n").toByteArray(Charsets.UTF_8) to now.temp.roundToInt()
    }
}
