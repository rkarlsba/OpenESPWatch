#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    WIFI_MGR_OFF = 0,
    WIFI_MGR_CONNECTING,
    WIFI_MGR_CONNECTED,
    WIFI_MGR_NO_CONFIG,
    WIFI_MGR_FAILED,
} wifi_mgr_state_t;

typedef enum {
    WIFI_MGR_SCAN_IDLE = 0,
    WIFI_MGR_SCAN_BUSY,
    WIFI_MGR_SCAN_DONE,
    WIFI_MGR_SCAN_FAILED,
} wifi_mgr_scan_state_t;

/* Fits in one ATT attribute (512 bytes). */
#define WIFI_MGR_SCAN_TEXT_MAX 500

/* Set up netif/event handlers and load saved credentials. Wi-Fi stays off. */
void wifi_mgr_init(void);

typedef enum {
    WIFI_MGR_MODE_OFF = 0,     /* radio off */
    WIFI_MGR_MODE_ON,          /* stay connected */
    WIFI_MGR_MODE_PERIODIC,    /* connect briefly every few hours for time + weather */
    WIFI_MGR_MODE_COUNT
} wifi_mgr_mode_t;

/* Set and persist the mode; it is restored at boot. */
void wifi_mgr_set_mode(wifi_mgr_mode_t mode);
wifi_mgr_mode_t wifi_mgr_mode(void);

/* Shorthand for mode on/off. */
void wifi_mgr_set_enabled(bool on);
bool wifi_mgr_enabled(void);

/* Save network credentials to NVS and connect with them. */
esp_err_t wifi_mgr_set_credentials(const char *ssid, const char *pass);

/* Turn Wi-Fi off and erase saved credentials. */
void wifi_mgr_forget(void);

/* Start an asynchronous scan. Powers the radio temporarily if Wi-Fi is off. */
esp_err_t wifi_mgr_scan_start(void);

/* Scan state; when DONE, buf receives lines "rssi\topen\tssid\n". */
wifi_mgr_scan_state_t wifi_mgr_scan_result(char *buf, size_t len);

/* Restore the saved mode at boot and start the periodic-sync task. In
 * periodic mode the watch joins the saved network shortly after boot and
 * then every CONFIG_WATCH_AUTO_SYNC_HOURS, syncs time/weather, and turns
 * Wi-Fi off again. */
void wifi_mgr_auto_sync_start(void);

/* Join the saved network for a moment (e.g. a place search) unless Wi-Fi
 * is already on. False if no network is saved. wifi_mgr_temp_off() turns
 * it off again only if this (or a periodic sync) turned it on. */
bool wifi_mgr_temp_on(void);
void wifi_mgr_temp_off(void);

wifi_mgr_state_t wifi_mgr_state(void);
bool wifi_mgr_ntp_synced(void);

/* Saved SSID and current IP (empty when not connected). */
void wifi_mgr_status(char *ssid, size_t ssid_len, char *ip, size_t ip_len);

#ifdef __cplusplus
}
#endif
