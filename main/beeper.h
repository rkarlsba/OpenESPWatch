/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

/*
 * Sounds through the ES8311 codec and the small speaker: soft bell notes.
 * The codec is set up on first use and powered (amplifier on) only while
 * sounding. Safe from any task.
 */

/* Ding-dong: the hourly chime. */
void beeper_chime(void);

/* The alarm: a rising four-note arpeggio, repeated and growing louder
 * over 20 s, until beeper_stop() or 90 s have passed. Used for the timer. */
void beeper_alarm(void);

/* The wake-up alarm: Grieg's Morning Mood (a public-domain recording, from
 * the asset partition), repeated until beeper_stop() or 90 s; the
 * arpeggio if the recording is missing. */
void beeper_wake(void);

void beeper_stop(void);
