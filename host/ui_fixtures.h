/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the STAGE fixture scenes rendered to reference PNGs (docs/UI.md). */
#ifndef NPIQ_HOST_UI_FIXTURES_H
#define NPIQ_HOST_UI_FIXTURES_H

#include "../ui/stage.h"

/* basic, drag20, states, editing, rec */
#define UI_FIXTURES 5
extern const char *const ui_fixture_name[UI_FIXTURES];

/* Fill m with scene i; returns 0, or -1 for an unknown index. */
int ui_fixture(int i, ui_stage *m);
int ui_fixture_find(const char *name);

#endif
