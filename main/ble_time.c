/*
 * NimBLE peripheral for the watch, using the standard Bluetooth SIG
 * Current Time Service (CTS), UUID 0x1805.
 *
 * Current Time characteristic: 0x2A2B, 10 bytes:
 *   year (2, LE), month, day, hour, minute, second, weekday,
 *   fractions256, adjust_reason
 *
 * Write is used to set the time; read returns the last value.
 * Any standard CTS client can set the clock.
 *
 * Device name: OpenESPWatch-<chip>-XXXX (e.g. OpenESPWatch-S3-4732), XXXX
 * from the low bytes of the BT MAC.
 */

#include "ble_time.h"
#include "build_info.h"
#include "settings.h"

#include <string.h>
#include <time.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "esp_mac.h"
#include "esp_system.h"

#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "host/ble_store.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

/* Not exported by a public NimBLE header. */
void ble_store_config_init(void);

#include "clock.h"
#include "ble_pair.h"
#include "ble_wifi.h"
#include "phone_link.h"

static const char *TAG = "ble_time";

static uint8_t s_own_addr_type;
static uint16_t s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
static int64_t s_last_contact_us = 0;   /* esp_timer time of last (dis)connect */
static uint32_t s_conn_count = 0;
static char s_name[24];
static volatile bool s_enabled = true;
static bool s_started;

/* Scratch buffer for incoming CTS writes. */
static uint8_t s_cts[10] = {0};

/* Current local time in CTS format; year 0 means "unknown" (never set). */
static void cts_now(uint8_t out[10])
{
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    memset(out, 0, 10);
    if (tm.tm_year + 1900 < 2024) {
        return;
    }
    int year = tm.tm_year + 1900;
    out[0] = year & 0xFF;
    out[1] = year >> 8;
    out[2] = tm.tm_mon + 1;
    out[3] = tm.tm_mday;
    out[4] = tm.tm_hour;
    out[5] = tm.tm_min;
    out[6] = tm.tm_sec;
    out[7] = tm.tm_wday == 0 ? 7 : tm.tm_wday;
}

static const ble_uuid16_t s_cts_svc_uuid = BLE_UUID16_INIT(0x1805);
static const ble_uuid16_t s_cts_time_uuid = BLE_UUID16_INIT(0x2A2B);

static int gap_event(struct ble_gap_event *event, void *arg);

static void advertise(void)
{
    if (!s_enabled) {
        return;
    }
    struct ble_hs_adv_fields fields;
    memset(&fields, 0, sizeof(fields));
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.name = (uint8_t *)s_name;
    fields.name_len = strlen(s_name);
    fields.name_is_complete = 1;

    int rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        ESP_LOGE(TAG, "adv_set_fields rc=%d", rc);
        return;
    }

    struct ble_gap_adv_params params;
    memset(&params, 0, sizeof(params));
    params.conn_mode = BLE_GAP_CONN_MODE_UND;
    params.disc_mode = BLE_GAP_DISC_MODE_GEN;

    rc = ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER,
                           &params, gap_event, NULL);
    if (rc != 0 && rc != BLE_HS_EALREADY) {
        ESP_LOGE(TAG, "adv_start rc=%d", rc);
    }
}

static int gap_event(struct ble_gap_event *event, void *arg)
{
    (void)arg;
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status == 0) {
            s_conn_handle = event->connect.conn_handle;
            s_last_contact_us = esp_timer_get_time();
            s_conn_count++;
            ESP_LOGI(TAG, "connected");
        } else {
            advertise();
        }
        break;
    case BLE_GAP_EVENT_SUBSCRIBE:
        phone_link_subscribe_event(event->subscribe.conn_handle, event->subscribe.attr_handle,
                                   event->subscribe.cur_notify);
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
        phone_link_disconnected();
        s_last_contact_us = esp_timer_get_time();
        ESP_LOGI(TAG, "disconnected");
        advertise();
        break;
    case BLE_GAP_EVENT_ADV_COMPLETE:
        advertise();
        break;
    case BLE_GAP_EVENT_PASSKEY_ACTION:
        ble_pair_passkey_event(event);
        break;
    case BLE_GAP_EVENT_ENC_CHANGE:
        ESP_LOGI(TAG, "encryption change status=%d", event->enc_change.status);
        break;
    case BLE_GAP_EVENT_REPEAT_PAIRING: {
        /* Peer lost its bond (e.g. phone forgot the watch): drop ours and
         * let it pair again instead of silently failing. */
        struct ble_gap_conn_desc desc;
        if (ble_gap_conn_find(event->repeat_pairing.conn_handle, &desc) == 0) {
            ble_store_util_delete_peer(&desc.peer_id_addr);
        }
        return BLE_GAP_REPEAT_PAIRING_RETRY;
    }
    default:
        break;
    }
    return 0;
}

static int cts_access(uint16_t conn_handle, uint16_t attr_handle,
                      struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle; (void)arg;

    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        uint8_t cur[10];
        cts_now(cur);
        int rc = os_mbuf_append(ctxt->om, cur, sizeof(cur));
        return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }

    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR) {
        return BLE_ATT_ERR_UNLIKELY;
    }
    if (OS_MBUF_PKTLEN(ctxt->om) < sizeof(s_cts)) {
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    }
    uint16_t len = 0;
    int rc = ble_hs_mbuf_to_flat(ctxt->om, s_cts, sizeof(s_cts), &len);
    if (rc != 0 || len < sizeof(s_cts)) {
        return BLE_ATT_ERR_UNLIKELY;
    }

    int year   = s_cts[0] | (s_cts[1] << 8);
    int month  = s_cts[2];
    int day    = s_cts[3];
    int hour   = s_cts[4];
    int minute = s_cts[5];
    int second = s_cts[6];

    ESP_LOGI(TAG, "CTS time %04d-%02d-%02d %02d:%02d:%02d",
             year, month, day, hour, minute, second);

    if (year < 2000 || month < 1 || month > 12 || day < 1 || day > 31 ||
        hour > 23 || minute > 59 || second > 59) {
        return BLE_ATT_ERR_VALUE_NOT_ALLOWED;
    }
    clock_set_local(year, month, day, hour, minute, second);

    ble_gatts_chr_updated(attr_handle);
    return 0;
}

static const struct ble_gatt_svc_def s_gatt_svcs[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &s_cts_svc_uuid.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = &s_cts_time_uuid.u,
                .access_cb = cts_access,
                .flags = BLE_GATT_CHR_F_READ |
                         BLE_GATT_CHR_F_WRITE |
                         BLE_GATT_CHR_F_NOTIFY,
            },
            { 0 }
        },
    },
    { 0 }
};

static void on_sync(void)
{
    int rc = ble_hs_util_ensure_addr(0);
    if (rc != 0) {
        ESP_LOGE(TAG, "ensure_addr rc=%d", rc);
        return;
    }
    rc = ble_hs_id_infer_auto(0, &s_own_addr_type);
    if (rc != 0) {
        ESP_LOGE(TAG, "infer_auto rc=%d", rc);
        return;
    }
    uint8_t addr[6]; int is_nrpa = 0;
    if (ble_hs_id_copy_addr(s_own_addr_type, addr, &is_nrpa) == 0) {
        ESP_LOGI(TAG, "addr nrpa=%d %02x:%02x:%02x:%02x:%02x:%02x",
                 is_nrpa, addr[5], addr[4], addr[3], addr[2], addr[1], addr[0]);
    }
    advertise();
}

static void on_reset(int reason)
{
    ESP_LOGW(TAG, "host reset, reason=%d", reason);
}

static void host_task(void *param)
{
    (void)param;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

void ble_time_set_enabled(bool on)
{
    uint8_t v = on;
    settings_set_blob("ble_on", &v, 1);
    s_enabled = on;
    ESP_LOGI(TAG, "Bluetooth %s", on ? "on" : "off");
    if (!ble_hs_synced()) {
        return;
    }
    if (on) {
        advertise();
        return;
    }
    ble_gap_adv_stop();
    uint16_t conn = s_conn_handle;
    if (conn != BLE_HS_CONN_HANDLE_NONE) {
        ble_gap_terminate(conn, BLE_ERR_REM_USER_CONN_TERM);
    }
}

bool ble_time_enabled(void)
{
    return s_enabled;
}

void ble_time_start(void)
{
    if (s_started) {
        return;
    }
    s_started = true;
    uint8_t on = 1;
    size_t len = 1;
    if (settings_get_blob("ble_on", &on, &len) && len == 1) {
        s_enabled = on != 0;
    }
    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_BT);
    snprintf(s_name, sizeof(s_name), "OpenESPWatch-" WATCH_CHIP "-%02x%02x", mac[4], mac[5]);

    esp_err_t err = nimble_port_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nimble_port_init failed: %s", esp_err_to_name(err));
        return;
    }

    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.reset_cb = on_reset;
    ble_pair_init();
    ble_store_config_init();

    int rc = ble_gatts_count_cfg(s_gatt_svcs);
    if (rc != 0) { ESP_LOGE(TAG, "count_cfg rc=%d", rc); return; }
    rc = ble_gatts_add_svcs(s_gatt_svcs);
    if (rc != 0) { ESP_LOGE(TAG, "add_svcs rc=%d", rc); return; }
    rc = ble_gatts_count_cfg(ble_wifi_gatt_svcs);
    if (rc != 0) { ESP_LOGE(TAG, "wifi count_cfg rc=%d", rc); return; }
    rc = ble_gatts_add_svcs(ble_wifi_gatt_svcs);
    if (rc != 0) { ESP_LOGE(TAG, "wifi add_svcs rc=%d", rc); return; }

    ble_svc_gap_init();
    ble_svc_gatt_init();
    ble_svc_gap_device_name_set(s_name);

    nimble_port_freertos_init(host_task);
    if (s_enabled) {
        ESP_LOGI(TAG, "advertising as %s (CTS 0x1805)", s_name);
    } else {
        ESP_LOGI(TAG, "%s: Bluetooth is off", s_name);
    }
}

bool ble_time_connected(void)
{
    return s_conn_handle != BLE_HS_CONN_HANDLE_NONE;
}

void ble_time_stats(ble_stats_t *out)
{
    out->connected = ble_time_connected();
    out->connections = s_conn_count;
    out->last_contact_s = s_last_contact_us
        ? (int32_t)((esp_timer_get_time() - s_last_contact_us) / 1000000) : -1;
    int n = 0;
    if (s_started) {
        ble_store_util_count(BLE_STORE_OBJ_TYPE_OUR_SEC, &n);
    }
    out->bonds = n;
    strlcpy(out->name, s_name, sizeof(out->name));
}
