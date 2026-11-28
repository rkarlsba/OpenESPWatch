/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stddef.h>

/*
 * Text reader: web pages fetched and turned into plain text by the phone
 * app, a page at a time (the watch has neither the memory nor the network
 * stack for a real browser). Requests (phone_link.h):
 *
 *   "web\turl\t<url>"  "web\tsearch\t<query>"  "web\tpage\t<n>"
 *   "web\tlinks\t<from>"  "web\tlink\t<i>"  "web\tback"
 *
 * Answers:
 *   "page\n<n>\t<pages>\t<title>\t<url>\n<text>"
 *   "links\n<from>\t<total>\n<i>\t<title>\n..."
 *   "weberr\n<message>"
 */
void reader_from_phone(const char *payload, size_t len);
