/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Requests from the watch to the phone app, over the paired link while
 * the app keeps a connection open and listens (characteristic ...000a,
 * notify). The app answers on ...000b. Implemented in ble_wifi.c.
 *
 *   "search\t<lang>\t<query>[\t<lat>|<lon>]"
 *                              -> "places\n<query>\n<name>|<region>|<lat>|<lon>\n...",
 *                                 nearest to <lat>|<lon> first
 *   "weather"                  -> the app pushes a fresh forecast (...0008)
 *   "log\t<host[:port]>\n<log line>\n..."
 *                              no answer; the app sends each line to the
 *                              syslog server (UDP, RFC 3164)
 */

/* True while the phone app is connected and listening. Any task. */
bool phone_link_up(void);

/* Send a request; false if the link is down. Any task. */
bool phone_link_request(const char *text);

/* From the GAP handler (ble_time.c). */
void phone_link_subscribe_event(uint16_t conn_handle, uint16_t attr_handle, bool notify);
void phone_link_disconnected(void);

#ifdef __cplusplus
}
#endif
