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

/* The wake-up alarm, recordings from the asset partition (main/sounds):
 * Grieg's Morning Mood growing from piano to forte over 45 s, then In the
 * Hall of the Mountain King at fortissimo and Bruderovet at full blast,
 * those two again and again, until beeper_stop() or 4 minutes; the
 * arpeggio if the recordings are missing. */
void beeper_wake(void);

void beeper_stop(void);
