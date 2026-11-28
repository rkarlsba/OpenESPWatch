/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

/*
 * Beeps through the ES8311 codec and the small speaker, like a digital
 * watch's piezo: a sine near 4 kHz. The codec is set up on first use and
 * powered (amplifier on) only while sounding. Safe from any task.
 */

/* Two short beeps: the hourly chime. */
void beeper_chime(void);

/* The alarm pattern (four quick beeps, a pause, again) until
 * beeper_stop() or a minute has passed. */
void beeper_alarm(void);

void beeper_stop(void);
