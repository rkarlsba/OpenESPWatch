/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* Dial colour: the palettes, then "Custom colour…", which opens a grid of
 * colours to pick any of. Saved as the palette setting. Display lock held. */
void ui_color_choose(void);

#ifdef __cplusplus
}
#endif
