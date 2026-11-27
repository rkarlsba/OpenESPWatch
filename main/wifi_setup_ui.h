#pragma once

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Open the full-screen Wi-Fi setup (scan list + password keyboard).
 * on_close is called when it closes (saved or cancelled). LVGL task only. */
void wifi_setup_ui_open(void (*on_close)(void));

/* Close the setup screen if open (calls the on_close callback). */
void wifi_setup_ui_close(void);

/* True while the setup screen is shown. */
bool wifi_setup_ui_is_open(void);

#ifdef __cplusplus
}
#endif
