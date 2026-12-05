/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Log output to serial and/or syslog (logsink.h). */

#include "logsink.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/ringbuf.h"
#include "freertos/task.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"

#include "phone_link.h"
#include "settings.h"
#include "wifi_mgr.h"

#define QUEUE_BYTES 4096
#define LOG_LINE_MAX 192

static volatile int s_mode = LOG_TO_SERIAL;
static char s_server[64];
static vprintf_like_t s_serial;
static RingbufHandle_t s_queue;
static TaskHandle_t s_task;
static volatile bool s_server_changed;

/* "I (1234) tag: text" -> severity for the PRI field. */
static int severity(char level)
{
    switch (level) {
    case 'E': return 3;
    case 'W': return 4;
    case 'I': return 6;
    default: return 7;
    }
}

/* Some libraries (Wi-Fi) write one line in several calls; pieces are
 * collected here until the newline. One line at a time, from any task. */
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static char s_line[LOG_LINE_MAX];
static size_t s_line_len;

static void queue_line(const char *line, size_t len)
{
    if (!len) return;
    if (xRingbufferSend(s_queue, line, len + 1, 0) != pdTRUE) {
        /* Full: make room by dropping the oldest line. */
        size_t sz;
        void *old = xRingbufferReceive(s_queue, &sz, 0);
        if (old) vRingbufferReturnItem(s_queue, old);
        xRingbufferSend(s_queue, line, len + 1, 0);
    }
}

static int hook(const char *fmt, va_list ap)
{
    int ret = 0;
    int mode = s_mode;
    if (mode & LOG_TO_SERIAL) {
        va_list ap2;
        va_copy(ap2, ap);
        ret = s_serial(fmt, ap2);
        va_end(ap2);
    }
    /* Not from the sender itself: its own socket errors would loop. */
    if ((mode & LOG_TO_SYSLOG) && s_queue && xTaskGetCurrentTaskHandle() != s_task) {
        char piece[LOG_LINE_MAX];
        int n = vsnprintf(piece, sizeof(piece), fmt, ap);
        if (n > (int)sizeof(piece) - 1) n = sizeof(piece) - 1;
        char done[LOG_LINE_MAX];
        size_t done_len = 0;
        taskENTER_CRITICAL(&s_mux);
        for (int i = 0; i < n; i++) {
            char c = piece[i];
            if (c == '\033') {             /* colour codes */
                while (i < n && piece[i] != 'm') i++;
                continue;
            }
            if (c == '\r') continue;
            if (c == '\n') {
                memcpy(done, s_line, s_line_len);
                done_len = s_line_len;
                done[done_len] = '\0';
                s_line_len = 0;
                continue;
            }
            if (s_line_len < sizeof(s_line) - 1) s_line[s_line_len++] = c;
        }
        taskEXIT_CRITICAL(&s_mux);
        queue_line(done, done_len);
    }
    return ret;
}

static int open_socket(struct sockaddr_in *to)
{
    char host[64];
    strlcpy(host, s_server, sizeof(host));
    int port = 514;
    char *colon = strrchr(host, ':');
    if (colon) {
        *colon = '\0';
        port = atoi(colon + 1);
    }
    struct addrinfo hints = { .ai_family = AF_INET, .ai_socktype = SOCK_DGRAM }, *res = NULL;
    if (!host[0] || getaddrinfo(host, NULL, &hints, &res) != 0 || !res) return -1;
    *to = *(struct sockaddr_in *)res->ai_addr;
    to->sin_port = htons(port);
    freeaddrinfo(res);
    return socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
}

static const char *const MON[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                   "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };

/* Straight to the server over Wi-Fi. */
static void send_udp(int sock, const struct sockaddr_in *to, const char *line)
{
    /* RFC 3164: "<PRI>Mmm dd hh:mm:ss host tag: msg", facility user. */
    char level = line[0];
    const char *msg = line;
    const char *paren = strstr(line, ") ");
    if (paren && line[1] == ' ' && line[2] == '(') msg = paren + 2;
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    char pkt[LOG_LINE_MAX + 48];
    int n = snprintf(pkt, sizeof(pkt), "<%d>%s %2d %02d:%02d:%02d openespwatch %s", 8 + severity(level),
                     MON[tm.tm_mon], tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec, msg);
    if (n > (int)sizeof(pkt)) n = sizeof(pkt);
    /* A backlog goes out after a connect: pace it so lwIP keeps up. */
    for (int tries = 0; tries < 4; tries++) {
        if (sendto(sock, pkt, n, 0, (const struct sockaddr *)to, sizeof(*to)) >= 0) break;
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    vTaskDelay(pdMS_TO_TICKS(5));
}

/* Through the phone app: "log\t<server>\n<line>\n<line>..." in one BLE
 * notification (MTU 247), gathered for up to BLE_GATHER_MS so the radio
 * wakes seldom. The app adds the syslog header and sends it on. */
#define BLE_PKT 236
#define BLE_GATHER_MS 3000

static void send_ble(void)
{
    char pkt[BLE_PKT + 1];
    int n = snprintf(pkt, sizeof(pkt), "log\t%s\n", s_server);
    int head = n;
    TickType_t until = xTaskGetTickCount() + pdMS_TO_TICKS(BLE_GATHER_MS);
    for (;;) {
        TickType_t now = xTaskGetTickCount();
        size_t sz;
        char *line = xRingbufferReceive(s_queue, &sz, until > now ? until - now : 0);
        if (!line) break;
        size_t len = strlen(line);
        if (n + (int)len + 1 > BLE_PKT) {
            if (n > head) {
                /* Full: send what we have, keep this line for the next. */
                pkt[n] = '\0';
                phone_link_request(pkt);
                n = head;
            }
            if (len > (size_t)(BLE_PKT - head - 1)) len = BLE_PKT - head - 1;
        }
        memcpy(pkt + n, line, len);
        n += len;
        pkt[n++] = '\n';
        vRingbufferReturnItem(s_queue, line);
    }
    if (n > head) {
        pkt[n] = '\0';
        phone_link_request(pkt);
    }
}

static void sender(void *arg)
{
    (void)arg;
    int sock = -1;
    struct sockaddr_in to;
    for (;;) {
        /* Through the phone when it is linked (the radio is on for it
         * anyway); Wi-Fi only without it. */
        bool phone = phone_link_up();
        bool wifi = !phone && wifi_mgr_state() == WIFI_MGR_CONNECTED;
        if (!wifi && sock >= 0) {
            close(sock);
            sock = -1;
        }
        if (!(s_mode & LOG_TO_SYSLOG) || !s_server[0] || (!wifi && !phone)) {
            vTaskDelay(pdMS_TO_TICKS(2000));
            continue;
        }
        if (phone) {
            send_ble();
            continue;
        }
        if (s_server_changed && sock >= 0) {
            close(sock);
            sock = -1;
        }
        s_server_changed = false;
        if (sock < 0 && (sock = open_socket(&to)) < 0) {
            vTaskDelay(pdMS_TO_TICKS(10000));
            continue;
        }
        size_t sz;
        char *line = xRingbufferReceive(s_queue, &sz, pdMS_TO_TICKS(1000));
        if (!line) continue;
        send_udp(sock, &to, line);
        vRingbufferReturnItem(s_queue, line);
    }
}

static void start_syslog(void)
{
    if (s_queue) return;
    s_queue = xRingbufferCreate(QUEUE_BYTES, RINGBUF_TYPE_NOSPLIT);
    if (!s_queue || xTaskCreate(sender, "syslog", 3584, NULL, 2, &s_task) != pdPASS) {
        ESP_LOGE("logsink", "no memory for syslog");
    }
}

void logsink_init(void)
{
    uint8_t m = LOG_TO_SERIAL;
    size_t len = 1;
    if (settings_get_blob("log_to", &m, &len) && m < LOG_TO_COUNT) s_mode = m;
    len = sizeof(s_server) - 1;
    if (settings_get_blob("syslog", s_server, &len)) s_server[len] = '\0';
    s_serial = esp_log_set_vprintf(hook);
    if (s_mode & LOG_TO_SYSLOG) start_syslog();
}

int logsink_mode(void) { return s_mode; }

void logsink_set_mode(int mode)
{
    if (mode < 0 || mode >= LOG_TO_COUNT) return;
    if (mode & LOG_TO_SYSLOG) start_syslog();
    s_mode = mode;
    uint8_t m = (uint8_t)mode;
    settings_set_blob("log_to", &m, 1);
}

const char *logsink_server(void) { return s_server; }

void logsink_set_server(const char *host_port)
{
    strlcpy(s_server, host_port ? host_port : "", sizeof(s_server));
    settings_set_blob("syslog", s_server, strlen(s_server));
    s_server_changed = true;
}
