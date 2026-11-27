/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * On-watch translations. The table (i18n_table.c) is generated from
 * i18n/<lang>.json by tools/gen_i18n.py; the font (tools/gen_fonts.py) holds the
 * characters used there, so rerun both after changing translations.
 */

#include "i18n.h"

#include <string.h>

#define NLANG I18N_NLANG

static int s_cur = 0;

int i18n_lang_count(void) { return NLANG; }

const char *i18n_lang_code(int idx)
{
    return (idx >= 0 && idx < (int)NLANG) ? i18n_langs[idx].code : i18n_langs[0].code;
}

const char *i18n_lang_native_name(int idx)
{
    return (idx >= 0 && idx < (int)NLANG) ? i18n_langs[idx].native : i18n_langs[0].native;
}

int i18n_lang_find(const char *code)
{
    for (int i = 0; code && i < (int)NLANG; i++) {
        if (strcmp(code, i18n_langs[i].code) == 0) {
            return i;
        }
    }
    return -1;
}

void i18n_set_lang(const char *code)
{
    int i = i18n_lang_find(code);
    s_cur = i < 0 ? 0 : i;
}

const char *tr(i18n_str_t s)
{
    if (s < 0 || s >= S_COUNT) {
        return "";
    }
    const char *t = i18n_strings[s][s_cur];
    return t ? t : i18n_strings[s][0];
}
