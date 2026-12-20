/*
 * BLE GATT service for Wi-Fi setup from the phone (Web Bluetooth page).
 *
 * Service 7a3f0001-5c1e-4b6e-9d2a-726f7261726f. The Wi-Fi characteristics
 * require an authenticated (paired, numeric comparison) link:
 *
 *   ...0002 credentials  write   ssid \0 password (UTF-8)
 *   ...0003 scan         write   any value starts a scan
 *                        read    1 byte state (0 idle, 1 busy, 2 done,
 *                                3 failed) + lines "rssi\topen\tssid\n"
 *   ...0004 control      write   1 byte: 0 Wi-Fi off, 1 on, 2 forget network,
 *                                3 periodic (persisted, restored at boot)
 *   ...0005 status       read    "state\tntp\tssid\tip\tmode", state as in
 *                                wifi_mgr_state_t, ntp 0/1, mode as in
 *                                wifi_mgr_mode_t
 *   ...0006 settings     read    "face=<id>\nlang=<code>\nfaces=..\nlangs=.."
 *                        write   "face=<id>", "palette=<id>", "lang=<code>",
 *                                "units=<id>" or "wx_place=<lat>|<lon>|<name>"
 *                                ("" = follow the phone) (no pairing)
 *   ...0007 diagnostics  read    "key=value" lines, see diag.c
 *   ...0008 weather      write   forecast from the phone, see weather.c
 *   ...0009 notification write   "app\tsender\ttext" from the phone, see notify.c
 *   ...000a phone request notify requests to the phone app, see phone_link.h
 *   ...000b phone answer  write   answers from the phone app (places, messages.h,
 *                                apps/app_reader.h), at most 512 bytes
 *
 * Wi-Fi start/stop can block for a while, so writes are handed to a worker
 * task instead of running on the NimBLE host task.
 */

#include "ble_wifi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "host/ble_hs.h"

#include "build_info.h"
#include "diag.h"
#include "i18n.h"
#include "weather.h"
#include "settings.h"
#include "units.h"
#include "watch_face.h"
#include "faces/face.h"
#include "notify.h"
#include "phone_link.h"
#include "wx_fetch.h"
#include "messages.h"
#include "battstats.h"
#include "logsink.h"
#include "screen_power.h"
#include "apps/app_reader.h"
#include "wifi_mgr.h"

static const char *TAG = "ble_wifi";

#define WATCH_UUID(x) BLE_UUID128_INIT(0x6f, 0x72, 0x61, 0x72, 0x6f, 0x72, 0x2a, 0x9d, \
                                       0x6e, 0x4b, 0x1e, 0x5c, (x), 0x00, 0x3f, 0x7a)

static const ble_uuid128_t s_svc_uuid   = WATCH_UUID(0x01);
static const ble_uuid128_t s_creds_uuid = WATCH_UUID(0x02);
static const ble_uuid128_t s_scan_uuid  = WATCH_UUID(0x03);
static const ble_uuid128_t s_ctrl_uuid  = WATCH_UUID(0x04);
static const ble_uuid128_t s_stat_uuid  = WATCH_UUID(0x05);
static const ble_uuid128_t s_set_uuid   = WATCH_UUID(0x06);
static const ble_uuid128_t s_diag_uuid  = WATCH_UUID(0x07);
static const ble_uuid128_t s_wx_uuid    = WATCH_UUID(0x08);
static const ble_uuid128_t s_note_uuid  = WATCH_UUID(0x09);
static const ble_uuid128_t s_req_uuid   = WATCH_UUID(0x0a);
static const ble_uuid128_t s_ans_uuid   = WATCH_UUID(0x0b);
static const ble_uuid128_t s_bat_uuid   = WATCH_UUID(0x0c);
static unsigned s_bat_start;   /* written by the app before each read */
static uint16_t s_req_handle;

/* Writes are handled one at a time on the NimBLE host task, so the larger
 * ones share one receive buffer. */
static char s_rx[600];
static volatile uint16_t s_link_conn = BLE_HS_CONN_HANDLE_NONE;   /* subscribed connection */

typedef enum {
    CMD_CREDS,
    CMD_SCAN,
    CMD_OFF,
    CMD_ON,
    CMD_FORGET,
    CMD_PERIODIC,
} cmd_type_t;

typedef struct {
    cmd_type_t type;
    char ssid[33];
    char pass[65];
} cmd_t;

static QueueHandle_t s_queue;

static void worker(void *arg)
{
    (void)arg;
    cmd_t cmd;
    while (xQueueReceive(s_queue, &cmd, portMAX_DELAY)) {
        switch (cmd.type) {
        case CMD_CREDS:  wifi_mgr_set_credentials(cmd.ssid, cmd.pass); break;
        case CMD_SCAN:   wifi_mgr_scan_start(); break;
        case CMD_OFF:    wifi_mgr_set_enabled(false); break;
        case CMD_ON:     wifi_mgr_set_enabled(true); break;
        case CMD_FORGET: wifi_mgr_forget(); break;
        case CMD_PERIODIC: wifi_mgr_set_mode(WIFI_MGR_MODE_PERIODIC); break;
        }
        memset(&cmd, 0, sizeof(cmd));
    }
}

static int post(const cmd_t *cmd)
{
    return xQueueSend(s_queue, cmd, 0) == pdTRUE ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}

static int write_creds(struct os_mbuf *om)
{
    uint8_t buf[33 + 1 + 64];
    uint16_t len = 0;
    if (OS_MBUF_PKTLEN(om) > sizeof(buf) ||
        ble_hs_mbuf_to_flat(om, buf, sizeof(buf), &len) != 0) {
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    }
    uint8_t *sep = memchr(buf, 0, len);
    if (!sep) {
        return BLE_ATT_ERR_VALUE_NOT_ALLOWED;
    }
    size_t ssid_len = sep - buf;
    size_t pass_len = len - ssid_len - 1;
    cmd_t cmd = { .type = CMD_CREDS };
    if (ssid_len == 0 || ssid_len >= sizeof(cmd.ssid) || pass_len >= sizeof(cmd.pass)) {
        return BLE_ATT_ERR_VALUE_NOT_ALLOWED;
    }
    memcpy(cmd.ssid, buf, ssid_len);
    memcpy(cmd.pass, sep + 1, pass_len);
    memset(buf, 0, sizeof(buf));
    ESP_LOGI(TAG, "new network \"%s\" from phone", cmd.ssid);
    int rc = post(&cmd);
    memset(&cmd, 0, sizeof(cmd));
    return rc;
}

/* Settings: read "face=..\nlang=..\nfaces=a,b\nlangs=x,y"; write one
 * "key=value". Harmless values, so no pairing is required. */
static int settings_access(struct ble_gatt_access_ctxt *ctxt)
{
    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        static char out[512];
        int n = snprintf(out, sizeof(out), "face=%s\nlang=%s\nfaces=", settings_face(), settings_lang());
        for (int i = 0; i < watch_face_count() && n < (int)sizeof(out); i++) {
            n += snprintf(out + n, sizeof(out) - n, "%s%s", i ? "," : "", watch_face_id(i));
        }
        if (n < (int)sizeof(out)) {
            n += snprintf(out + n, sizeof(out) - n, "\npalette=%s\npalettes=", settings_palette());
        }
        for (int i = 0; i < face_palette_count() && n < (int)sizeof(out); i++) {
            n += snprintf(out + n, sizeof(out) - n, "%s%s", i ? "," : "", face_palette_id(i));
        }
        if (n < (int)sizeof(out)) {
            n += snprintf(out + n, sizeof(out) - n, "\nlangs=");
        }
        for (int i = 0; i < i18n_lang_count() && n < (int)sizeof(out); i++) {
            n += snprintf(out + n, sizeof(out) - n, "%s%s", i ? "," : "", i18n_lang_code(i));
        }
        if (n < (int)sizeof(out)) {
            n += snprintf(out + n, sizeof(out) - n, "\nunits=%s\nunits_list=auto,metric,uk,us\nfw=%s",
                          units_id(units_setting()), WATCH_VERSION_FULL);
        }
        char pname[40];
        float plat, plon;
        bool fixed = weather_fixed_place(pname, sizeof(pname), &plat, &plon);
        if (n < (int)sizeof(out)) {
            /* Always present, so the phone can tell "follow the phone" from old firmware. */
            n += fixed ? snprintf(out + n, sizeof(out) - n, "\nwx_place=%.4f|%.4f|%s", plat, plon, pname)
                       : snprintf(out + n, sizeof(out) - n, "\nwx_place=");
        }
        if (n < (int)sizeof(out)) {
            n += snprintf(out + n, sizeof(out) - n, "\nlog=%d\nsyslog=%s\nbrightness=%d", logsink_mode(),
                          logsink_server(), screen_power_brightness());
        }
        if (n >= (int)sizeof(out)) {
            return BLE_ATT_ERR_INSUFFICIENT_RES;
        }
        return os_mbuf_append(ctxt->om, out, n) == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }

    char buf[200];
    uint16_t len = 0;
    if (OS_MBUF_PKTLEN(ctxt->om) >= sizeof(buf) ||
        ble_hs_mbuf_to_flat(ctxt->om, buf, sizeof(buf) - 1, &len) != 0) {
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    }
    buf[len] = '\0';
    char *eq = strchr(buf, '=');
    if (!eq) {
        return BLE_ATT_ERR_VALUE_NOT_ALLOWED;
    }
    *eq = '\0';
    const char *val = eq + 1;
    bool ok = false;
    if (strcmp(buf, "face") == 0) {
        ok = settings_set_face(val);
    } else if (strcmp(buf, "palette") == 0) {
        ok = settings_set_palette(val);
    } else if (strcmp(buf, "lang") == 0) {
        ok = settings_set_lang(val);
    } else if (strcmp(buf, "wx_place") == 0) {
        char *a = strchr(val, '|'), *b = a ? strchr(a + 1, '|') : NULL;
        if (!val[0]) {
            weather_set_place(NULL, 0, 0);
            ok = true;
        } else if (b && b[1]) {
            weather_set_place(b + 1, strtof(val, NULL), strtof(a + 1, NULL));
            ok = true;
        }
    } else if (strcmp(buf, "replies") == 0) {
        messages_set_replies(val);
        ok = true;
    } else if (strcmp(buf, "phone_loc") == 0) {
        /* "lat|lon|name": where the phone is, for "use the phone's position". */
        char *a = strchr(val, '|'), *b = a ? strchr(a + 1, '|') : NULL;
        if (b) {
            weather_set_phone_location(strtof(val, NULL), strtof(a + 1, NULL), b + 1);
            ok = true;
        }
    } else if (strcmp(buf, "log") == 0) {
        int m = atoi(val);
        if (val[0] >= '0' && val[0] <= '3' && !val[1]) {
            logsink_set_mode(m);
            ok = true;
        }
    } else if (strcmp(buf, "brightness") == 0) {
        int b = atoi(val);
        if (b >= 5 && b <= 100) {
            uint8_t v = (uint8_t)b;
            screen_power_set_brightness(b);   /* the LVGL timer applies it next wake if dark */
            settings_set_blob(SCREEN_BRIGHTNESS_KEY, &v, 1);
            ok = true;
        }
    } else if (strcmp(buf, "syslog") == 0) {
        logsink_set_server(val);
        ok = true;
    } else if (strcmp(buf, "units") == 0) {
        int u = units_find(val);
        if (u >= 0) {
            units_set((units_t)u);
            ok = true;
        }
    }
    /* Something you can see changed: light the screen briefly to show it. */
    if (ok && (strcmp(buf, "face") == 0 || strcmp(buf, "palette") == 0 || strcmp(buf, "lang") == 0 ||
               strcmp(buf, "units") == 0 || strcmp(buf, "brightness") == 0)) {
        screen_power_glance(SCREEN_WHY_PHONE);
    }
    return ok ? 0 : BLE_ATT_ERR_VALUE_NOT_ALLOWED;
}

static int access_cb(uint16_t conn_handle, uint16_t attr_handle,
                     struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle; (void)attr_handle; (void)arg;
    const ble_uuid_t *uuid = ctxt->chr->uuid;

    if (ble_uuid_cmp(uuid, &s_creds_uuid.u) == 0) {
        return write_creds(ctxt->om);
    }

    if (ble_uuid_cmp(uuid, &s_bat_uuid.u) == 0) {
        if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
            uint8_t v[2] = {0};
            uint16_t n = 0;
            if (OS_MBUF_PKTLEN(ctxt->om) != 2 || ble_hs_mbuf_to_flat(ctxt->om, v, 2, &n) != 0) {
                return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
            }
            s_bat_start = v[0] | (v[1] << 8);
            return 0;
        }
        uint8_t buf[4 + 23 * 10];
        size_t n = battstats_export(s_bat_start, 23, buf, sizeof(buf));
        return os_mbuf_append(ctxt->om, buf, n) == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }

    if (ble_uuid_cmp(uuid, &s_scan_uuid.u) == 0) {
        if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
            cmd_t cmd = { .type = CMD_SCAN };
            return post(&cmd);
        }
        static char text[WIFI_MGR_SCAN_TEXT_MAX];
        uint8_t st = (uint8_t)wifi_mgr_scan_result(text, sizeof(text));
        if (os_mbuf_append(ctxt->om, &st, 1) != 0 ||
            os_mbuf_append(ctxt->om, text, strlen(text)) != 0) {
            return BLE_ATT_ERR_INSUFFICIENT_RES;
        }
        return 0;
    }

    if (ble_uuid_cmp(uuid, &s_ctrl_uuid.u) == 0) {
        uint8_t v = 0;
        uint16_t len = 0;
        if (ble_hs_mbuf_to_flat(ctxt->om, &v, 1, &len) != 0 || len != 1) {
            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        }
        cmd_t cmd = { 0 };
        switch (v) {
        case 0: cmd.type = CMD_OFF; break;
        case 1: cmd.type = CMD_ON; break;
        case 2: cmd.type = CMD_FORGET; break;
        case 3: cmd.type = CMD_PERIODIC; break;
        default: return BLE_ATT_ERR_VALUE_NOT_ALLOWED;
        }
        return post(&cmd);
    }

    if (ble_uuid_cmp(uuid, &s_stat_uuid.u) == 0) {
        char ssid[33], ip[16], out[72];
        wifi_mgr_status(ssid, sizeof(ssid), ip, sizeof(ip));
        int n = snprintf(out, sizeof(out), "%d\t%d\t%s\t%s\t%d", (int)wifi_mgr_state(),
                         wifi_mgr_ntp_synced() ? 1 : 0, ssid, ip, (int)wifi_mgr_mode());
        if (n < 0) {
            return BLE_ATT_ERR_UNLIKELY;
        }
        return os_mbuf_append(ctxt->om, out, strnlen(out, sizeof(out))) == 0 ?
               0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }

    if (ble_uuid_cmp(uuid, &s_set_uuid.u) == 0) {
        return settings_access(ctxt);
    }

    if (ble_uuid_cmp(uuid, &s_diag_uuid.u) == 0) {
        /* Long values are read in chunks (read blob); reuse the text for a
         * second so all chunks of one read come from the same snapshot. */
        static diag_t d;
        static char out[800];
        static size_t n = 0;
        static int64_t made_us = 0;
        int64_t now_us = esp_timer_get_time();
        if (n == 0 || now_us - made_us > 1000000) {
            diag_collect(&d);
            n = diag_format(&d, out, sizeof(out));
            made_us = now_us;
        }
        return os_mbuf_append(ctxt->om, out, n) == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }

    if (ble_uuid_cmp(uuid, &s_wx_uuid.u) == 0) {
        char *buf = s_rx;
        uint16_t len = 0;
        if (OS_MBUF_PKTLEN(ctxt->om) > sizeof(s_rx) ||
            ble_hs_mbuf_to_flat(ctxt->om, buf, sizeof(s_rx), &len) != 0) {
            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        }
        return weather_set(buf, len) ? 0 : BLE_ATT_ERR_VALUE_NOT_ALLOWED;
    }

    if (ble_uuid_cmp(uuid, &s_req_uuid.u) == 0) {
        return 0;   /* nothing to read; requests come as notifications */
    }

    if (ble_uuid_cmp(uuid, &s_ans_uuid.u) == 0) {
        char *buf = s_rx;
        uint16_t len = 0;
        if (OS_MBUF_PKTLEN(ctxt->om) > sizeof(s_rx) ||
            ble_hs_mbuf_to_flat(ctxt->om, buf, sizeof(s_rx), &len) != 0) {
            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        }
        if (len > 7 && memcmp(buf, "places\n", 7) == 0) {
            wx_search_phone_result(buf + 7, len - 7);
        } else if (len >= 5 && memcmp(buf, "conv", 4) == 0) {
            messages_from_phone(buf, len);
        } else {
            reader_from_phone(buf, len);
        }
        return 0;
    }

    if (ble_uuid_cmp(uuid, &s_note_uuid.u) == 0) {
        char *buf = s_rx;
        uint16_t len = 0;
        if (OS_MBUF_PKTLEN(ctxt->om) > sizeof(s_rx) ||
            ble_hs_mbuf_to_flat(ctxt->om, buf, sizeof(s_rx), &len) != 0) {
            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        }
        bool ok = notify_post(buf, len);
        memset(buf, 0, len);
        return ok ? 0 : BLE_ATT_ERR_VALUE_NOT_ALLOWED;
    }

    return BLE_ATT_ERR_UNLIKELY;
}

#define F_W (BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC | BLE_GATT_CHR_F_WRITE_AUTHEN)
#define F_R (BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC | BLE_GATT_CHR_F_READ_AUTHEN)

const struct ble_gatt_svc_def ble_wifi_gatt_svcs[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &s_svc_uuid.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            { .uuid = &s_creds_uuid.u, .access_cb = access_cb, .flags = F_W },
            { .uuid = &s_scan_uuid.u,  .access_cb = access_cb, .flags = F_W | F_R },
            { .uuid = &s_ctrl_uuid.u,  .access_cb = access_cb, .flags = F_W },
            { .uuid = &s_stat_uuid.u,  .access_cb = access_cb, .flags = F_R },
            { .uuid = &s_set_uuid.u,   .access_cb = access_cb,
              .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE },
            { .uuid = &s_diag_uuid.u,  .access_cb = access_cb, .flags = F_R },
            { .uuid = &s_wx_uuid.u,    .access_cb = access_cb, .flags = F_W },
            { .uuid = &s_note_uuid.u,  .access_cb = access_cb, .flags = F_W },
            { .uuid = &s_req_uuid.u,   .access_cb = access_cb, .val_handle = &s_req_handle,
              .flags = F_R | BLE_GATT_CHR_F_NOTIFY },
            { .uuid = &s_ans_uuid.u,   .access_cb = access_cb, .flags = F_W },
            /* Battery statistics: write the first sample (u16), read up to
             * 23 of them (battstats.h), one packet at an MTU of 247. */
            { .uuid = &s_bat_uuid.u,   .access_cb = access_cb, .flags = F_W | F_R },
            { 0 }
        },
    },
    { 0 }
};

void ble_wifi_init(void)
{
    s_queue = xQueueCreate(4, sizeof(cmd_t));
    xTaskCreate(worker, "ble_wifi", 4096, NULL, 4, NULL);
}

/* ---------- Requests to the phone app (phone_link.h) ---------- */

void phone_link_subscribe_event(uint16_t conn_handle, uint16_t attr_handle, bool notify)
{
    ESP_LOGD(TAG, "subscribe attr=%u notify=%d (request handle %u)", attr_handle, notify, s_req_handle);
    if (attr_handle == s_req_handle) {
        s_link_conn = notify ? conn_handle : BLE_HS_CONN_HANDLE_NONE;
        ESP_LOGI(TAG, "phone link %s", notify ? "up" : "down");
    }
}

void phone_link_disconnected(void)
{
    s_link_conn = BLE_HS_CONN_HANDLE_NONE;
}

bool phone_link_up(void)
{
    return s_link_conn != BLE_HS_CONN_HANDLE_NONE;
}

bool phone_link_request(const char *text)
{
    uint16_t conn = s_link_conn;
    if (conn == BLE_HS_CONN_HANDLE_NONE) {
        return false;
    }
    struct os_mbuf *om = ble_hs_mbuf_from_flat(text, strlen(text));
    if (!om) {
        return false;
    }
    int rc = ble_gatts_notify_custom(conn, s_req_handle, om);
    if (rc != 0) {
        ESP_LOGW(TAG, "phone request failed rc=%d", rc);
    }
    return rc == 0;
}
