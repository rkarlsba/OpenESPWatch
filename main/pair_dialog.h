#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Show a blocking-style pairing prompt. The callback receives true for
 * accept, false for reject. Called from the LVGL task context. */
/* Reject and close an open prompt (on BOOT). Call with the display lock
 * held. */
void pair_dialog_cancel(void);

void pair_dialog_show(const char *peer_name,
                      void (*on_answer)(bool accept, void *arg),
                      void *arg);

#ifdef __cplusplus
}
#endif
