/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stddef.h>

/*
 * Reader: RSS/Atom feeds through the phone app, which keeps the list of
 * feeds, fetches and parses them, and turns items and articles into plain
 * text (the watch has neither the memory nor the network stack for that).
 * Requests (phone_link.h):
 *
 *   "feed\tlist"  "feed\titems\t<feed>\t<from>"  "feed\titem\t<feed>\t<j>"
 *   "web\tpage\t<n>"  "web\tlinks\t<from>"  "web\tlink\t<i>"  "web\tback"
 *
 * An item opens as a document whose link 0 is the full article.
 * Answers:
 *   "feeds\n<i>\t<title>\n..."
 *   "items\n<feed>\t<from>\t<total>\t<feed title>\n<j>\t<when>\t<title>\n..."
 *   "page\n<n>\t<pages>\t<title>\t<url>\n<text>"   (title, url only for n = 0)
 *   "links\n<from>\t<total>\n<i>\t<title>\n..."
 *   "weberr\n<message>"
 */
void reader_from_phone(const char *payload, size_t len);
