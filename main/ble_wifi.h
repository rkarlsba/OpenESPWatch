#pragma once

#include "host/ble_gatt.h"

#ifdef __cplusplus
extern "C" {
#endif

/* GATT service for Wi-Fi setup; registered by ble_time_start(). */
extern const struct ble_gatt_svc_def ble_wifi_gatt_svcs[];

/* Start the worker task. Call before ble_time_start(). */
void ble_wifi_init(void);

#ifdef __cplusplus
}
#endif
