/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Conversations from phone notifications (Signal etc.), kept in RAM only.
 * The phone app sends them over the request channel's answer side:
 *
 *   "conv\n<id>\t<app>\t<title>\t<flags>\n<sender>\t<me>\t<text>\n..."
 *        flags: 'r' can reply, 'u' unread; me: 1 for the user's own lines
 *   "convdel\n<id>"     the conversation was read or dismissed on the phone
 *   "convs\n"           forget all (the phone sends the current ones next)
 *
 * Replies and "mark as read" go back as requests (phone_link.h):
 *   "msg\treply\t<id>\t<text>", "msg\tread\t<id>"
 */

#define MSG_MAX_CONVS 8
#define MSG_MAX_LINES 5

typedef struct {
    char sender[24];
    char text[104];
    bool me;
} msg_line_t;

typedef struct {
    char id[12];
    char app[16];
    char title[40];
    bool unread, can_reply;
    int nlines;
    msg_line_t lines[MSG_MAX_LINES];
} msg_conv_t;

/* From the BLE task: one of the payloads above. */
void messages_from_phone(const char *payload, size_t len);

/* Newest first. Copies conversation idx; false if out of range. */
int messages_count(void);
bool messages_get(int idx, msg_conv_t *out);
int messages_find(const char *id);

/* Messages not read yet: the other side's lines in unread conversations.
 * -1 until the phone has sent its list of conversations (it does on every
 * connection when the app keeps the watch linked). */
int messages_unread(void);

/* Increments on every change. */
uint32_t messages_generation(void);

/* Ask the phone to reply / mark read. False if the phone isn't connected. */
bool messages_reply(const char *id, const char *text);
bool messages_mark_read(const char *id);

/* Canned replies, '|'-separated (setting "replies" from the phone app). */
void messages_set_replies(const char *list);
int messages_replies(char out[][48], int max);

/* Replace a few common emoji with symbols the watch font has. */
void messages_display_text(char *dst, size_t len, const char *src);

#ifdef __cplusplus
}
#endif
