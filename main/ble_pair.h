#pragma once

#ifdef __cplusplus
extern "C" {
#endif

struct ble_gap_event;

/* Configure NimBLE security (LE Secure Connections, MITM, display yes/no).
 * Call once before ble_time_start(). */
void ble_pair_init(void);

/* Handle BLE_GAP_EVENT_PASSKEY_ACTION from the GAP event callback. */
void ble_pair_passkey_event(struct ble_gap_event *event);

#ifdef __cplusplus
}
#endif
