/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the string table (the texts themselves live in strings.h). Fixed-size char arrays, not
 * pointers, so the table is read-only data on every toolchain (a pointer table is relocated data under PIE). */
#include "strings.h"

#define UI_STR_TEXT_(id, text) text,
static const char ui_strings[UI_S_COUNT][UI_STR_MAX + 1] = { UI_STRING_TABLE(UI_STR_TEXT_) };
#undef UI_STR_TEXT_

const char *ui_str(enum ui_str_id id)
{
    return ((unsigned)id < (unsigned)UI_S_COUNT) ? ui_strings[id] : ui_strings[0];
}
