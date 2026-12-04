// SPDX-License-Identifier: AGPL-3.0-or-later
package no.roraro.openespwatch

import android.content.Context
import android.util.Xml
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.async
import kotlinx.coroutines.awaitAll
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.withContext
import org.xmlpull.v1.XmlPullParser
import java.io.StringReader
import java.net.URL
import java.text.SimpleDateFormat
import java.time.OffsetDateTime
import java.util.Calendar
import java.util.Locale

/**
 * RSS and Atom feeds for the watch's Reader app. The list of feeds lives
 * here (edited in the app); the watch asks for the list, a feed's items
 * and an item, which becomes a WebReader document whose first link is the
 * full article. A site's address works too: its advertised feed is used.
 */
object Feeds {
    private const val PREFS = "feeds"
    const val DEFAULT = "https://www.nrk.no/toppsaker.rss\nhttps://www.nrk.no/nyheter/siste.rss\nhttps://news.ycombinator.com/rss"
    private const val ANSWER_MAX = 500
    private const val PER_ANSWER = 8
    private const val MAX_ITEMS = 60
    private const val FRESH_MS = 10 * 60 * 1000L

    data class Item(val title: String, val link: String, val date: Long?, val html: String)
    data class Feed(val title: String, val items: List<Item>, val fetched: Long)

    private val cache = HashMap<String, Feed>()

    fun urls(ctx: Context): List<String> =
        (ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).getString("urls", null) ?: DEFAULT)
            .lines().map { it.trim() }.filter { it.isNotEmpty() }

    fun text(ctx: Context): String = urls(ctx).joinToString("\n")

    fun setText(ctx: Context, v: String) {
        ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putString("urls", v).apply()
    }

    private suspend fun load(url: String, force: Boolean = false): Feed {
        cache[url]?.let { if (!force && System.currentTimeMillis() - it.fetched < FRESH_MS) return it }
        val f = withContext(Dispatchers.IO) {
            val u = if (url.contains("://")) url else "https://$url"
            var (final, body) = WebReader.fetch(u)
            if (!isFeed(body)) {
                // A web page: follow its <link rel="alternate" type="application/rss+xml">.
                val href = Regex("<link\\b[^>]*type=[\"']application/(?:rss|atom)\\+xml[\"'][^>]*>", RegexOption.IGNORE_CASE)
                    .find(body)?.value?.let { Regex("href=[\"']([^\"']+)").find(it)?.groupValues?.get(1) }
                    ?: throw java.io.IOException("no feed")
                val next = URL(URL(final), android.text.Html.fromHtml(href, 0).toString()).toString()
                WebReader.fetch(next).also { final = it.first; body = it.second }
            }
            parse(body, URL(final).host)
        }
        cache[url] = f
        return f
    }

    private fun isFeed(s: String): Boolean {
        val head = s.take(2000)
        return head.contains("<rss") || head.contains("<feed") || head.contains("<rdf:RDF")
    }

    private fun parse(xml: String, host: String): Feed {
        val p = Xml.newPullParser()
        p.setFeature(XmlPullParser.FEATURE_PROCESS_NAMESPACES, false)
        p.setInput(StringReader(xml.substring(xml.indexOf('<').coerceAtLeast(0))))
        var feedTitle = ""
        val items = mutableListOf<Item>()
        var inItem = false
        var title = ""; var link = ""; var date: Long? = null; var summary = ""; var content = ""
        while (p.next() != XmlPullParser.END_DOCUMENT) {
            if (p.eventType == XmlPullParser.END_TAG && (p.name == "item" || p.name == "entry")) {
                if (inItem && items.size < MAX_ITEMS) {
                    items += Item(WebReader.watchText(WebReader.plain(title)), link, date, content.ifBlank { summary })
                }
                inItem = false
                continue
            }
            if (p.eventType != XmlPullParser.START_TAG) continue
            when (p.name) {
                "item", "entry" -> {
                    inItem = true
                    title = ""; link = ""; date = null; summary = ""; content = ""
                }
                "title" -> if (inItem) title = text(p) else if (feedTitle.isEmpty()) feedTitle = text(p)
                "link" -> if (inItem) {
                    val href = p.getAttributeValue(null, "href")
                    val rel = p.getAttributeValue(null, "rel")
                    if (href != null) {
                        if ((rel == null || rel == "alternate") && link.isEmpty()) link = href
                    } else link = text(p).trim()
                }
                "description", "summary" -> if (inItem) summary = text(p)
                "content:encoded", "content" -> if (inItem) content = text(p)
                "pubDate", "published", "updated", "dc:date" -> if (inItem && date == null) date = parseDate(text(p).trim())
                "guid" -> if (inItem && link.isEmpty() && p.getAttributeValue(null, "isPermaLink") != "false") {
                    link = text(p).trim().takeIf { it.startsWith("http") }.orEmpty()
                }
            }
        }
        val name = WebReader.watchText(WebReader.plain(feedTitle)).ifBlank { host }
        return Feed(name, items, System.currentTimeMillis())
    }

    /** The text of the current element; XHTML content is skipped. */
    private fun text(p: XmlPullParser): String = try {
        p.nextText()
    } catch (e: org.xmlpull.v1.XmlPullParserException) {
        var depth = 1
        while (depth > 0 && p.next() != XmlPullParser.END_DOCUMENT) {
            if (p.eventType == XmlPullParser.START_TAG) depth++
            if (p.eventType == XmlPullParser.END_TAG) depth--
        }
        ""
    }

    private fun parseDate(s: String): Long? =
        runCatching { OffsetDateTime.parse(s).toInstant().toEpochMilli() }.getOrNull()
            ?: listOf("EEE, d MMM yyyy HH:mm:ss Z", "EEE, d MMM yyyy HH:mm:ss zzz", "EEE, d MMM yyyy HH:mm Z", "d MMM yyyy HH:mm:ss Z")
                .firstNotNullOfOrNull { f -> runCatching { SimpleDateFormat(f, Locale.US).parse(s)?.time }.getOrNull() }

    /** "14:05" today, "27.11." this year, else "27.11.25". */
    private fun short(t: Long?): String {
        if (t == null) return ""
        val c = Calendar.getInstance().apply { timeInMillis = t }
        val now = Calendar.getInstance()
        val f = when {
            c.get(Calendar.YEAR) == now.get(Calendar.YEAR) && c.get(Calendar.DAY_OF_YEAR) == now.get(Calendar.DAY_OF_YEAR) -> "HH:mm"
            c.get(Calendar.YEAR) == now.get(Calendar.YEAR) -> "d.M."
            else -> "d.M.yy"
        }
        return SimpleDateFormat(f, Locale.getDefault()).format(c.time)
    }

    /** "feeds\n<i>\t<title>…": every feed's title (fetched in parallel). */
    suspend fun listAnswer(ctx: Context): String {
        val list = urls(ctx)
        if (list.isEmpty()) return "weberr\n–"
        val titles = coroutineScope {
            list.map { u -> async { runCatching { load(u).title }.getOrElse { WebReader.fit(u.substringAfter("://"), 40) } } }.awaitAll()
        }
        val sb = StringBuilder("feeds\n")
        titles.forEachIndexed { i, t ->
            val line = "$i\t${WebReader.fit(t, 50)}\n"
            if ((sb.toString() + line).toByteArray(Charsets.UTF_8).size <= ANSWER_MAX) sb.append(line)
        }
        return sb.toString()
    }

    /** "items\n<feed>\t<from>\t<total>\t<title>\n<j>\t<when>\t<title>…" */
    suspend fun itemsAnswer(ctx: Context, feed: Int, from: Int): String {
        val url = urls(ctx).getOrNull(feed) ?: return "weberr\n–"
        val f = load(url, force = from == 0 && (System.currentTimeMillis() - (cache[url]?.fetched ?: 0)) > 60_000)
        val sb = StringBuilder("items\n$feed\t$from\t${f.items.size}\t${WebReader.fit(f.title, 50)}\n")
        for (j in from until minOf(from + PER_ANSWER, f.items.size)) {
            val it = f.items[j]
            val line = "$j\t${short(it.date)}\t${WebReader.fit(it.title, 90)}\n"
            if ((sb.toString() + line).toByteArray(Charsets.UTF_8).size > ANSWER_MAX) break
            sb.append(line)
        }
        return sb.toString()
    }

    /** Opens item [j] of [feed] as the reader's document; answers its first piece. */
    suspend fun itemAnswer(ctx: Context, feed: Int, j: Int): String {
        val url = urls(ctx).getOrNull(feed) ?: return "weberr\n–"
        val f = load(url)
        val it = f.items.getOrNull(j) ?: return "weberr\n–"
        val date = it.date?.let { d ->
            java.text.DateFormat.getDateTimeInstance(java.text.DateFormat.MEDIUM, java.text.DateFormat.SHORT).format(d)
        }
        val body = WebReader.text(it.html)
        val text = listOfNotNull(date, f.title, body.ifBlank { null }).joinToString("\n")
        val links = mutableListOf<Pair<String, String>>()
        if (it.link.isNotEmpty()) links += it.title to it.link
        Regex("<a\\s[^>]*href\\s*=\\s*[\"'](https?://[^\"']+)[\"'][^>]*>(.*?)</a>", setOf(RegexOption.IGNORE_CASE, RegexOption.DOT_MATCHES_ALL))
            .findAll(it.html).forEach { m ->
                val t = WebReader.watchText(WebReader.plain(m.groupValues[2]))
                if (t.length > 1 && links.none { l -> l.second == m.groupValues[1] }) links += t to m.groupValues[1]
            }
        WebReader.start(WebReader.Doc(it.link, it.title, WebReader.paginate(text), links))
        return WebReader.pageAnswer(0)
    }
}
