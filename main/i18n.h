/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#include "i18n_strings.h"

/* Number of supported languages; index 0 is English (UK), the default. */
int i18n_lang_count(void);
const char *i18n_lang_code(int idx);
const char *i18n_lang_native_name(int idx);
/* Index for a language code, or -1. */
int i18n_lang_find(const char *code);

/* Set the active language (from settings). Unknown codes fall back to English. */
void i18n_set_lang(const char *code);

/* Translated UTF-8 string in the active language. */
const char *tr(i18n_str_t s);

#ifdef __cplusplus
}
#endif
