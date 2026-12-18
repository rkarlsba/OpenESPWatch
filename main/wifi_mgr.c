/*
 * Wi-Fi manager: station mode with credentials stored in NVS, network scan,
 * and NTP time sync once connected. Off by default.
 *
 * Called from the LVGL task (menu) and the NimBLE host task (BLE config),
 * so the public API is serialised with a mutex. Wi-Fi events arrive on the
 * default event task and only touch atomics and the scan buffer.
 */

#include "wifi_mgr.h"

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_wifi.h"
#include "nvs.h"

#include "clock.h"
#include "flight_mode.h"
#include "settings.h"
#include "wx_fetch.h"

static const char *TAG = "wifi_mgr";

#define NVS_NS        "wifi"
#define MAX_SCAN_APS  16
#define MAX_RETRIES   5

static SemaphoreHandle_t s_lock;
static esp_netif_t *s_netif = NULL;
static bool s_driver_up = false;     /* esp_wifi_init + start done */
static bool s_enabled = false;       /* user wants to be connected */
static bool s_scan_only = false;     /* driver up only for a scan */
static bool s_auto = false;          /* on only for a background NTP sync */
static wifi_mgr_mode_t s_mode = WIFI_MGR_MODE_OFF;   /* persisted user choice */
static TaskHandle_t s_sync_task = NULL;

static atomic_int s_state = WIFI_MGR_OFF;
static atomic_bool s_ntp_synced = false;
static atomic_int s_scan_state = WIFI_MGR_SCAN_IDLE;
static atomic_int s_retries = 0;

static char s_ssid[33];
static char s_pass[65];
static char s_ip[16];
static char s_scan_text[WIFI_MGR_SCAN_TEXT_MAX];
static SemaphoreHandle_t s_scan_lock;

static void load_credentials(void)
{
    nvs_handle_t h;
    s_ssid[0] = s_pass[0] = '\0';
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) {
        return;
    }
    size_t len = sizeof(s_ssid);
    if (nvs_get_str(h, "ssid", s_ssid, &len) != ESP_OK) {
        s_ssid[0] = '\0';
    }
    len = sizeof(s_pass);
    if (nvs_get_str(h, "pass", s_pass, &len) != ESP_OK) {
        s_pass[0] = '\0';
    }
    nvs_close(h);
}

static void ntp_sync_cb(struct timeval *tv)
{
    (void)tv;
    clock_rtc_store_now();
    atomic_store(&s_ntp_synced, true);
    ESP_LOGI(TAG, "NTP time sync done");
    wx_fetch_kick();
}

static void collect_scan(void)
{
    uint16_t n = MAX_SCAN_APS;
    wifi_ap_record_t *aps = calloc(n, sizeof(*aps));
    if (!aps) {
        esp_wifi_clear_ap_list();
        atomic_store(&s_scan_state, WIFI_MGR_SCAN_FAILED);
        return;
    }
    if (esp_wifi_scan_get_ap_records(&n, aps) != ESP_OK) {
        n = 0;
    }
    xSemaphoreTake(s_scan_lock, portMAX_DELAY);
    size_t pos = 0;
    s_scan_text[0] = '\0';
    for (uint16_t i = 0; i < n; i++) {
        const char *ssid = (const char *)aps[i].ssid;
        if (ssid[0] == '\0') {
            continue;   /* hidden network */
        }
        bool dup = false;
        for (uint16_t j = 0; j < i; j++) {
            if (strcmp(ssid, (const char *)aps[j].ssid) == 0) {
                dup = true;
                break;
            }
        }
        if (dup) {
            continue;
        }
        ESP_LOGI(TAG, "  \"%s\" ch %d rssi %d auth %d", ssid, aps[i].primary,
                 aps[i].rssi, aps[i].authmode);
        /* One line per network: rssi<TAB>open(0/1)<TAB>ssid */
        int w = snprintf(s_scan_text + pos, sizeof(s_scan_text) - pos, "%d\t%d\t%s\n",
                         aps[i].rssi, aps[i].authmode == WIFI_AUTH_OPEN, ssid);
        if (w < 0 || (size_t)w >= sizeof(s_scan_text) - pos) {
            s_scan_text[pos] = '\0';
            break;
        }
        pos += w;
    }
    xSemaphoreGive(s_scan_lock);
    free(aps);
    atomic_store(&s_scan_state, WIFI_MGR_SCAN_DONE);
    ESP_LOGI(TAG, "scan done, %u networks", n);
}

static void stop_driver_locked(void)
{
    if (!s_driver_up) {
        return;
    }
    esp_netif_sntp_deinit();
    esp_wifi_disconnect();
    esp_wifi_stop();
    esp_wifi_deinit();
    s_driver_up = false;
    s_ip[0] = '\0';
}

static void event_cb(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        if (s_enabled && s_ssid[0]) {
            esp_wifi_connect();
        }
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        s_ip[0] = '\0';
        if (s_enabled && s_ssid[0]) {
            const wifi_event_sta_disconnected_t *d = data;
            int n = atomic_fetch_add(&s_retries, 1) + 1;
            if (n > MAX_RETRIES) {
                ESP_LOGW(TAG, "giving up after %d attempts, reason %d", MAX_RETRIES, d ? d->reason : -1);
                atomic_store(&s_state, WIFI_MGR_FAILED);
                if (d && d->reason == WIFI_REASON_NO_AP_FOUND) {
                    /* Log what is visible, to tell a typo from a range problem. */
                    ESP_LOGW(TAG, "\"%s\" not found; scanning to list visible networks", s_ssid);
                    atomic_store(&s_scan_state, WIFI_MGR_SCAN_BUSY);
                    esp_wifi_scan_start(NULL, false);
                }
                return;
            }
            ESP_LOGW(TAG, "disconnected, reason %d; retry %d", d ? d->reason : -1, n);
            atomic_store(&s_state, WIFI_MGR_CONNECTING);
            esp_wifi_connect();
        }
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_SCAN_DONE) {
        collect_scan();
        if (s_scan_only && !s_enabled) {
            xSemaphoreTake(s_lock, portMAX_DELAY);
            if (s_scan_only && !s_enabled) {
                stop_driver_locked();
                s_scan_only = false;
            }
            xSemaphoreGive(s_lock);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *ev = data;
        snprintf(s_ip, sizeof(s_ip), IPSTR, IP2STR(&ev->ip_info.ip));
        atomic_store(&s_state, WIFI_MGR_CONNECTED);
        atomic_store(&s_retries, 0);
        ESP_LOGI(TAG, "got IP %s, starting SNTP", s_ip);
        esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG(CONFIG_WATCH_NTP_SERVER);
        cfg.sync_cb = ntp_sync_cb;
        esp_netif_sntp_deinit();
        esp_netif_sntp_init(&cfg);
        /* With a valid clock (RTC/phone) the forecast can be fetched now. */
        if (time(NULL) > 1700000000) {
            wx_fetch_kick();
        }
    }
}

static esp_err_t start_driver_locked(void)
{
    if (s_driver_up) {
        return ESP_OK;
    }
    ESP_LOGI(TAG, "free heap before Wi-Fi: %u",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_err_t err = esp_wifi_init(&cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_wifi_init: %s", esp_err_to_name(err));
        return err;
    }
    esp_wifi_set_storage(WIFI_STORAGE_RAM);
    esp_wifi_set_mode(WIFI_MODE_STA);
    wifi_config_t wc = { 0 };
    strlcpy((char *)wc.sta.ssid, s_ssid, sizeof(wc.sta.ssid));
    strlcpy((char *)wc.sta.password, s_pass, sizeof(wc.sta.password));
    /* Check every channel and pick the strongest AP with this SSID. */
    wc.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    wc.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    esp_wifi_set_config(WIFI_IF_STA, &wc);
    err = esp_wifi_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_wifi_start: %s", esp_err_to_name(err));
        esp_wifi_deinit();
        return err;
    }
    s_driver_up = true;
    return ESP_OK;
}

void wifi_mgr_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    s_scan_lock = xSemaphoreCreateMutex();
    load_credentials();

    ESP_ERROR_CHECK(esp_netif_init());
    esp_err_t err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_ERROR_CHECK(err);
    }
    s_netif = esp_netif_create_default_wifi_sta();
    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, event_cb, NULL);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, event_cb, NULL);
    ESP_LOGI(TAG, "ready, saved network: %s", s_ssid[0] ? s_ssid : "(none)");
}

static void set_enabled(bool on, bool automatic)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_auto = on && automatic;
    if (on && flight_mode_on()) {
        /* Flight mode: the radio stays off whatever the mode says. */
        xSemaphoreGive(s_lock);
        return;
    }
    if (on) {
        if (!s_ssid[0]) {
            atomic_store(&s_state, WIFI_MGR_NO_CONFIG);
        } else {
            s_enabled = true;
            s_scan_only = false;
            atomic_store(&s_state, WIFI_MGR_CONNECTING);
            atomic_store(&s_ntp_synced, false);
            atomic_store(&s_retries, 0);
            if (s_driver_up) {
                esp_wifi_connect();
            } else if (start_driver_locked() != ESP_OK) {
                s_enabled = false;
                atomic_store(&s_state, WIFI_MGR_FAILED);
            }
        }
    } else {
        s_enabled = false;
        s_scan_only = false;
        stop_driver_locked();
        atomic_store(&s_state, WIFI_MGR_OFF);
        ESP_LOGI(TAG, "Wi-Fi off");
    }
    xSemaphoreGive(s_lock);
}

void wifi_mgr_set_mode(wifi_mgr_mode_t mode)
{
    if (mode >= WIFI_MGR_MODE_COUNT) {
        return;
    }
    s_mode = mode;
    uint8_t b = mode;
    settings_set_blob("wifi_mode", &b, 1);
    ESP_LOGI(TAG, "mode %s", mode == WIFI_MGR_MODE_ON ? "on" : mode == WIFI_MGR_MODE_PERIODIC ? "periodic" : "off");
    set_enabled(mode == WIFI_MGR_MODE_ON, false);
    if (s_sync_task) {
        xTaskNotifyGive(s_sync_task);   /* re-plan the periodic sync */
    }
}

wifi_mgr_mode_t wifi_mgr_mode(void)
{
    return s_mode;
}

void wifi_mgr_set_enabled(bool on)
{
    wifi_mgr_set_mode(on ? WIFI_MGR_MODE_ON : WIFI_MGR_MODE_OFF);
}

/* Periodic mode: briefly join the saved network, sync time (NTP) and
 * weather, then turn Wi-Fi off again. Does nothing in the other modes: with
 * "off" the radio stays off, with "on" SNTP refreshes by itself. A mode
 * change wakes the task so it re-plans. */
static void auto_sync_task(void *arg)
{
    (void)arg;
    const uint32_t interval_s = CONFIG_WATCH_AUTO_SYNC_HOURS * 3600U;
    const uint32_t retry_s = 15 * 60;
    uint32_t wait_ms = 5000;

    while (1) {
        ulTaskNotifyTake(pdTRUE, wait_ms == UINT32_MAX ? portMAX_DELAY : pdMS_TO_TICKS(wait_ms));
        if (s_mode != WIFI_MGR_MODE_PERIODIC) {
            wait_ms = UINT32_MAX;   /* sleep until the mode changes */
            continue;
        }
        uint32_t next_s = retry_s;
        xSemaphoreTake(s_lock, portMAX_DELAY);
        bool have_ssid = s_ssid[0] != '\0';
        bool busy = s_enabled || s_scan_only;
        xSemaphoreGive(s_lock);

        if (have_ssid && !busy) {
            ESP_LOGI(TAG, "auto sync: joining saved network");
            set_enabled(true, true);
            for (int i = 0; i < 60 && !atomic_load(&s_ntp_synced); i++) {
                vTaskDelay(pdMS_TO_TICKS(1000));
            }
            bool ok = atomic_load(&s_ntp_synced);
            /* Let a running weather fetch finish before turning Wi-Fi off. */
            for (int i = 0; i < 45 && wx_fetch_busy(); i++) {
                vTaskDelay(pdMS_TO_TICKS(1000));
            }
            xSemaphoreTake(s_lock, portMAX_DELAY);
            bool still_auto = s_auto;
            xSemaphoreGive(s_lock);
            if (still_auto) {
                set_enabled(false, true);
            }
            ESP_LOGI(TAG, "auto sync %s", ok ? "done" : "failed, retrying later");
            if (ok) {
                next_s = interval_s;
            }
        } else if (busy) {
            next_s = interval_s;
        }
        wait_ms = next_s * 1000U;
    }
}

void wifi_mgr_auto_sync_start(void)
{
    /* Restore the user's choice; Wi-Fi only comes on if they asked for it. */
    uint8_t m = WIFI_MGR_MODE_OFF;
    size_t len = 1;
    if (settings_get_blob("wifi_mode", &m, &len) && m < WIFI_MGR_MODE_COUNT) {
        s_mode = m;
    }
    if (s_mode == WIFI_MGR_MODE_ON) {
        set_enabled(true, false);
    }
#if CONFIG_WATCH_AUTO_SYNC_HOURS > 0
    xTaskCreate(auto_sync_task, "wifi_sync", 3072, NULL, 2, &s_sync_task);
#endif
}

bool wifi_mgr_temp_on(void)
{
    if (flight_mode_on()) {
        return false;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool have_ssid = s_ssid[0] != '\0';
    bool already = s_enabled;
    xSemaphoreGive(s_lock);
    if (!have_ssid) {
        return false;
    }
    if (!already) {
        ESP_LOGI(TAG, "temporary connection");
        set_enabled(true, true);
    }
    return true;
}

void wifi_mgr_temp_off(void)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool temp = s_auto;
    xSemaphoreGive(s_lock);
    if (temp) {
        set_enabled(false, true);
    }
}

bool wifi_mgr_enabled(void)
{
    return s_enabled;
}

esp_err_t wifi_mgr_set_credentials(const char *ssid, const char *pass)
{
    if (!ssid || strlen(ssid) == 0 || strlen(ssid) >= sizeof(s_ssid) ||
        !pass || strlen(pass) >= sizeof(s_pass)) {
        return ESP_ERR_INVALID_ARG;
    }
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_set_str(h, "ssid", ssid);
    if (err == ESP_OK) err = nvs_set_str(h, "pass", pass);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    if (err != ESP_OK) {
        return err;
    }

    xSemaphoreTake(s_lock, portMAX_DELAY);
    strlcpy(s_ssid, ssid, sizeof(s_ssid));
    strlcpy(s_pass, pass, sizeof(s_pass));
    if (s_driver_up) {
        stop_driver_locked();
    }
    xSemaphoreGive(s_lock);
    ESP_LOGI(TAG, "saved network \"%s\"", ssid);

    /* New credentials are applied right away and Wi-Fi is turned on, so
     * the user sees immediately whether they work. */
    wifi_mgr_set_enabled(true);
    return ESP_OK;
}

void wifi_mgr_forget(void)
{
    wifi_mgr_set_enabled(false);
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        nvs_erase_all(h);
        nvs_commit(h);
        nvs_close(h);
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_ssid[0] = s_pass[0] = '\0';
    xSemaphoreGive(s_lock);
    ESP_LOGI(TAG, "credentials forgotten");
}

esp_err_t wifi_mgr_scan_start(void)
{
    if (flight_mode_on()) {
        return ESP_ERR_INVALID_STATE;
    }
    if (atomic_load(&s_scan_state) == WIFI_MGR_SCAN_BUSY) {
        return ESP_OK;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    esp_err_t err = ESP_OK;
    if (!s_driver_up) {
        err = start_driver_locked();
        if (err == ESP_OK) {
            s_scan_only = true;
        }
    }
    if (err == ESP_OK) {
        atomic_store(&s_scan_state, WIFI_MGR_SCAN_BUSY);
        err = esp_wifi_scan_start(NULL, false);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "scan_start: %s", esp_err_to_name(err));
            if (s_scan_only) {
                stop_driver_locked();
                s_scan_only = false;
            }
        }
    }
    if (err != ESP_OK) {
        atomic_store(&s_scan_state, WIFI_MGR_SCAN_FAILED);
    }
    xSemaphoreGive(s_lock);
    return err;
}

wifi_mgr_scan_state_t wifi_mgr_scan_result(char *buf, size_t len)
{
    wifi_mgr_scan_state_t st = atomic_load(&s_scan_state);
    if (buf && len) {
        buf[0] = '\0';
        if (st == WIFI_MGR_SCAN_DONE) {
            xSemaphoreTake(s_scan_lock, portMAX_DELAY);
            strlcpy(buf, s_scan_text, len);
            xSemaphoreGive(s_scan_lock);
        }
    }
    return st;
}

wifi_mgr_state_t wifi_mgr_state(void)
{
    return atomic_load(&s_state);
}

bool wifi_mgr_ntp_synced(void)
{
    return atomic_load(&s_ntp_synced);
}

void wifi_mgr_status(char *ssid, size_t ssid_len, char *ip, size_t ip_len)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (ssid && ssid_len) strlcpy(ssid, s_ssid, ssid_len);
    if (ip && ip_len) strlcpy(ip, s_ip, ip_len);
    xSemaphoreGive(s_lock);
}
