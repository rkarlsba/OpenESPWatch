// SPDX-License-Identifier: AGPL-3.0-or-later
package no.roraro.openespwatch

import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.InetAddress
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/**
 * Sends the watch's log lines on to its syslog server (the watch prefers
 * this to its own Wi-Fi): the watch sends "log\t<host[:port]>\n<line>\n..." over the
 * request channel; each line goes out as an RFC 3164 UDP datagram.
 */
object SyslogRelay {
    private var socket: DatagramSocket? = null
    private val stamp = SimpleDateFormat("MMM dd HH:mm:ss", Locale.US)

    /** ESP log levels (first character) to syslog severities. */
    private fun severity(level: Char) = when (level) {
        'E' -> 3
        'W' -> 4
        'I' -> 6
        else -> 7
    }

    suspend fun relay(request: String) = withContext(Dispatchers.IO) {
        val lines = request.removePrefix("log\t").split('\n')
        val server = lines.first().trim()
        if (server.isEmpty()) return@withContext
        val host = server.substringBeforeLast(':', server)
        val port = server.substringAfterLast(':', "").toIntOrNull() ?: 514
        val addr = runCatching { InetAddress.getByName(host) }.getOrNull() ?: return@withContext
        val sock = socket ?: DatagramSocket().also { socket = it }
        // "I (1234) tag: text": drop the uptime, as on the watch's own path.
        val uptime = Regex("^[EWIDV] \\(\\d+\\) ")
        for (line in lines.drop(1)) {
            if (line.isBlank()) continue
            val msg = line.replaceFirst(uptime, "")
            // A lone space pads single-digit days in RFC 3164 ("Nov  9").
            val head = "<${8 + severity(line[0])}>${stamp.format(Date()).replace(Regex(" 0(\\d) "), "  $1 ")} openespwatch "
            val data = (head + msg).toByteArray(Charsets.UTF_8)
            runCatching { sock.send(DatagramPacket(data, data.size, addr, port)) }
        }
    }
}
