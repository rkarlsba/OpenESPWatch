/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Start polling the BOOT button (GPIO9) and the PWR key (via AXP2101). */
void buttons_start(void);

/* True once per press since the last call. Any task. */
bool buttons_take_boot(void);
bool buttons_take_power(void);

#ifdef __cplusplus
}
#endif
