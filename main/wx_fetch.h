/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Start a background forecast fetch over Wi-Fi unless the current one is
 * younger than 30 minutes or a fetch is already running. Any task. */
void wx_fetch_kick(void);

/* True while a fetch is in progress. */
bool wx_fetch_busy(void);

#ifdef __cplusplus
}
#endif
