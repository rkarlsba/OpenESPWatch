#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Start the NimBLE peripheral (once; not in flight mode). Advertises as OpenESPWatch-<chip>-XXXX where
 * XXXX is derived from the last MAC bytes. Provides a GATT service for time sync. */
void ble_time_start(void);

/* Bluetooth on or off (Settings on the watch; kept in NVS). Off: no
 * advertising and no connection; the pairing is kept, so the phone
 * reconnects on its own once it is back on. Any task. */
void ble_time_set_enabled(bool on);
bool ble_time_enabled(void);

/* True while a central is connected. */
bool ble_time_connected(void);

typedef struct {
    bool connected;
    uint32_t connections;     /* since boot */
    int32_t last_contact_s;   /* seconds since last connect/disconnect, -1 = never */
    int bonds;                /* paired (bonded) devices */
    char name[24];            /* advertised name */
} ble_stats_t;

void ble_time_stats(ble_stats_t *out);

#ifdef __cplusplus
}
#endif
