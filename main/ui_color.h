/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* Colours: first the dial or the hands, then one of the palettes or
 * "Custom colour…", a grid of colours to pick any of (hands also
 * "Standard": the face's own). Display lock held. */
void ui_color_choose(void);

#ifdef __cplusplus
}
#endif
