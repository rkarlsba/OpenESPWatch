// SPDX-License-Identifier: AGPL-3.0-or-later
package no.roraro.openespwatch

import android.text.Html
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.net.HttpURLConnection
import java.net.URL

/**
 * Documents for the watch's Reader app, phone side: a feed item (see
 * Feeds) or an article page, as readable text plus links. The watch gets
 * the text a piece at a time (BLE answers are limited to 512 bytes), shows
 * the pieces as one scrolling text and asks for the next as the reader
 * nears the end. One document stack, as there is only one watch.
 */
object WebReader {
    /** Text per piece, in UTF-8 bytes; the first piece's header also has the title and URL. */
    private const val FIRST_BYTES = 330
    private const val PAGE_BYTES = 480
    private const val MAX_HTML = 3 * 1024 * 1024
    private const val MAX_LINKS = 300
    private const val UA = "Mozilla/5.0 (Linux; Android 14; Mobile) openespwatch-reader"

    data class Doc(val url: String, val title: String, val pages: List<String>, val links: List<Pair<String, String>>)

    private val stack = ArrayDeque<Doc>()

    val current: Doc? get() = stack.lastOrNull()

    suspend fun open(url: String): Doc {
        val u = if (url.contains("://")) url else "https://$url"
        return push(withContext(Dispatchers.IO) { parsePage(u, fetch(u)) })
    }

    suspend fun link(i: Int): Doc? = current?.links?.getOrNull(i)?.let { open(it.second) }

    fun back(): Doc? {
        if (stack.size > 1) stack.removeLast()
        return current
    }

    /** Starts a fresh stack with [d] (a feed item). */
    fun start(d: Doc): Doc {
        stack.clear()
        return push(d)
    }

    private fun push(d: Doc): Doc {
        stack.addLast(d)
        while (stack.size > 10) stack.removeFirst()
        return d
    }

    /** Final URL and HTML; follows redirects, including http <-> https. */
    internal fun fetch(start: String): Pair<String, String> {
        var url = start
        repeat(6) {
            val c = URL(url).openConnection() as HttpURLConnection
            c.instanceFollowRedirects = false
            c.setRequestProperty("User-Agent", UA)
            c.setRequestProperty("Accept-Language", java.util.Locale.getDefault().toLanguageTag() + ",en;q=0.5")
            c.connectTimeout = 15_000
            c.readTimeout = 20_000
            val code = c.responseCode
            if (code in 300..399) {
                url = URL(URL(url), c.getHeaderField("Location") ?: return@repeat).toString()
                c.disconnect()
                return@repeat
            }
            if (code >= 400) throw java.io.IOException("HTTP $code")
            val bytes = c.inputStream.use { s ->
                val out = java.io.ByteArrayOutputStream()
                val buf = ByteArray(16 * 1024)
                while (out.size() < MAX_HTML) {
                    val n = s.read(buf)
                    if (n < 0) break
                    out.write(buf, 0, n)
                }
                out.toByteArray()
            }
            val head = String(bytes, 0, minOf(bytes.size, 4096), Charsets.ISO_8859_1)
            val cs = Regex("charset=[\"']?([\\w-]+)", RegexOption.IGNORE_CASE)
                .find(c.contentType.orEmpty())?.groupValues?.get(1)
                ?: Regex("<\\?xml[^>]+encoding=[\"']([\\w-]+)").find(head)?.groupValues?.get(1)
                ?: Regex("<meta[^>]+charset=[\"']?([\\w-]+)", RegexOption.IGNORE_CASE).find(head)?.groupValues?.get(1)
            val charset = runCatching { charset(cs ?: "UTF-8") }.getOrDefault(Charsets.UTF_8)
            return url to String(bytes, charset)
        }
        throw java.io.IOException("too many redirects")
    }

    private val DROP = listOf("script", "style", "noscript", "svg", "template", "iframe", "nav", "footer",
        "form", "aside", "button", "select", "figure", "picture", "video", "audio", "table", "sup")

    private fun parsePage(start: String, fetched: Pair<String, String>): Doc {
        val (url, raw) = fetched
        var html = raw.replace(Regex("<!--.*?-->", RegexOption.DOT_MATCHES_ALL), "")
        for (tag in DROP) {
            html = html.replace(Regex("<$tag\\b.*?</$tag>", setOf(RegexOption.IGNORE_CASE, RegexOption.DOT_MATCHES_ALL)), " ")
        }
        val title = Regex("<title[^>]*>(.*?)</title>", setOf(RegexOption.IGNORE_CASE, RegexOption.DOT_MATCHES_ALL))
            .find(html)?.groupValues?.get(1)?.let { plain(it) }.orEmpty().ifBlank { URL(url).host }
        // The article if the page marks one, else the main part, else the body.
        val main = listOf("article", "main", "body").firstNotNullOfOrNull { tag ->
            Regex("<$tag\\b[^>]*>(.*)</$tag>", setOf(RegexOption.IGNORE_CASE, RegexOption.DOT_MATCHES_ALL))
                .find(html)?.groupValues?.get(1)?.takeIf { plain(it).length > 200 }
        } ?: html
        val links = LinkedHashMap<String, String>()
        Regex("<a\\s[^>]*href\\s*=\\s*[\"']([^\"']+)[\"'][^>]*>(.*?)</a>", setOf(RegexOption.IGNORE_CASE, RegexOption.DOT_MATCHES_ALL))
            .findAll(main).forEach { m ->
                val href = Html.fromHtml(m.groupValues[1], Html.FROM_HTML_MODE_LEGACY).toString()
                val text = plain(m.groupValues[2])
                if (text.length < 2 || href.startsWith("#") || href.startsWith("javascript:") || href.startsWith("mailto:")) return@forEach
                val abs = runCatching { URL(URL(url), href).toString() }.getOrNull() ?: return@forEach
                if (abs != url && abs !in links && links.size < MAX_LINKS) links[abs] = text
            }
        return Doc(url, watchText(title), paginate(text(main)), links.map { watchText(it.value) to it.key })
    }

    /** Readable text of an HTML fragment: paragraphs on their own lines. */
    internal fun text(html: String): String =
        watchText(Html.fromHtml(html, Html.FROM_HTML_MODE_COMPACT).toString())
            .lines().map { it.replace(Regex("\\s+"), " ").trim() }
            .filter { it.isNotEmpty() }
            .joinToString("\n")

    private val glyphs = WatchGlyphs.EXTRA.toSet()
    private val SUBST = mapOf('\u00A0' to " ", '\u2002' to " ", '\u2003' to " ", '\u2009' to " ", '\u202F' to " ",
        '\u2010' to "-", '\u2011' to "-", '\u2012' to "-", '\u2212' to "-", '\u2015' to "—",
        '\u2032' to "'", '\u2033' to "\"", '\u201B' to "'", '\u201F' to "\"", '\u2039' to "‹", '\u2026' to "…",
        '\u2192' to "→", '\u21D2' to "→", '\u25B6' to ">", '\u25BA' to ">", '\u2713' to "v", '\u2714' to "v")

    /** [s] with only what the watch's font can draw: accents dropped where
     *  needed (NFKD), a few look-alikes, the rest (emoji, other scripts) left out. */
    fun watchText(s: String): String {
        val sb = StringBuilder(s.length)
        var i = 0
        while (i < s.length) {
            val cp = s.codePointAt(i)
            i += Character.charCount(cp)
            val c = cp.toChar()
            when {
                cp == '\n'.code || cp in 0x20..0x7E -> sb.append(c)
                cp < 0x10000 && c in glyphs -> sb.append(c)
                cp < 0x10000 && c in SUBST -> sb.append(SUBST[c])
                Character.isWhitespace(cp) -> sb.append(' ')
                else -> java.text.Normalizer.normalize(String(Character.toChars(cp)), java.text.Normalizer.Form.NFKD)
                    .filter { it.code in 0x20..0x7E || it in glyphs }.let(sb::append)
            }
        }
        return sb.toString()
    }

    internal fun plain(html: String): String =
        Html.fromHtml(html, Html.FROM_HTML_MODE_LEGACY).toString().replace('\uFFFC', ' ')
            .replace(Regex("\\s+"), " ").trim()

    /** Splits text into pieces of at most FIRST_BYTES / PAGE_BYTES, at line or word breaks. */
    internal fun paginate(text: String): List<String> {
        val pages = mutableListOf<String>()
        var rest = text
        while (rest.isNotEmpty()) {
            val max = if (pages.isEmpty()) FIRST_BYTES else PAGE_BYTES
            var cut = minOf(rest.length, max)
            while (rest.substring(0, cut).toByteArray(Charsets.UTF_8).size > max) {
                cut = (cut * 3 / 4).coerceAtLeast(1)
            }
            // Grow back as far as it fits, then step back to a break.
            while (cut < rest.length && rest.substring(0, cut + 1).toByteArray(Charsets.UTF_8).size <= max) cut++
            if (cut < rest.length) {
                val nl = rest.lastIndexOf('\n', cut)
                val sp = rest.lastIndexOf(' ', cut)
                val at = if (nl > cut / 2) nl else sp
                if (at > 0) cut = at
            }
            pages += rest.substring(0, cut).trim()
            rest = rest.substring(cut).trimStart()
        }
        return pages.ifEmpty { listOf("") }
    }

    /** The watch's answer for page [n] of the current document. */
    fun pageAnswer(n: Int): String {
        val d = current ?: return "weberr\n–"
        val i = n.coerceIn(0, d.pages.size - 1)
        val head = if (i == 0) "$i\t${d.pages.size}\t${fit(d.title, 60)}\t${fit(d.url, 80)}" else "$i\t${d.pages.size}\t\t"
        return "page\n$head\n${d.pages[i]}"
    }

    /** Up to 8 links from [from], within the 500-byte answer limit. */
    fun linksAnswer(from: Int): String {
        val d = current ?: return "weberr\n–"
        val sb = StringBuilder("links\n$from\t${d.links.size}\n")
        for (i in from until minOf(from + 8, d.links.size)) {
            val line = "$i\t${fit(d.links[i].first, 60)}\n"
            if ((sb.toString() + line).toByteArray(Charsets.UTF_8).size > 500) break
            sb.append(line)
        }
        return sb.toString()
    }

    /** [s] without tabs/newlines, cut to [max] UTF-8 bytes at a character boundary. */
    fun fit(s: String, max: Int): String {
        var t = s.replace('\t', ' ').replace('\n', ' ').trim()
        while (t.toByteArray(Charsets.UTF_8).size > max) t = t.substring(0, t.offsetByCodePoints(t.length, -1))
        return t
    }
}
