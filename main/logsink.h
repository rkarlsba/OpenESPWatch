/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stddef.h>

/*
 * Where ESP log output goes: the serial console (USB), a syslog server
 * (UDP, RFC 3164), both or nowhere. Syslog lines are queued in a 4 KB
 * buffer and sent through the phone app over the BLE link (phone_link.h:
 * "log"), which sends them on, or straight to the server over Wi-Fi when
 * the phone is not linked; with neither they wait (the oldest is dropped when the
 * buffer is full). Settings in NVS: "log_to", "syslog" ("host[:port]").
 */

enum { LOG_TO_SERIAL = 1, LOG_TO_SYSLOG = 2 };
#define LOG_TO_COUNT 4          /* 0 off, 1 serial, 2 syslog, 3 both */

void logsink_init(void);
int logsink_mode(void);
void logsink_set_mode(int mode);
const char *logsink_server(void);      /* "" if not set */
void logsink_set_server(const char *host_port);
