/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - ui/ as one unit of the app (fm1.toml o2, -Os on the device), with live.c: the LANES from the pattern
 * (host/ui_render --demo draws the boot screen the same way), and steps.c: STEPS mode (the keyboard writes the pattern), keys.c: KEYS mode and real-time recording. */
#include "plat.h"
/* live.c's calls into core/'s RAM code (npiq_tuning_get, plan 04-07) go through PLAT_FAR: this unit is XIP code */
#define NPIQ_FAR(fn) PLAT_FAR(fn)
#include "../../../ui/strings.c"
#include "../../../ui/draw.c"
#include "../../../ui/font.c"
#include "../../../ui/stage.c"
#include "../../../ui/wear.c"
#include "../../../ui/opening.c"        /* the opening (plan 07-06): const tables, XIP */
#include "../live.c"
#include "../steps.c"
#include "../keys.c"
#include "../layers.c"           /* the LAYERS' legends and the help (plan 07-05): const tables, XIP */
#include "../strobe.c"
#include "../project.c"           /* the project format (plan 07-02, docs/PROJECT-FORMAT.md): XIP */
