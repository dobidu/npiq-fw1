/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - ui/ as one unit of the app (fm1.toml o2, -Os on the device), with live.c: the LANES from the pattern
 * (host/ui_render --demo draws the boot screen the same way), and steps.c: STEPS mode (the keyboard writes the pattern), keys.c: KEYS mode and real-time recording. */
#include "../../../ui/strings.c"
#include "../../../ui/draw.c"
#include "../../../ui/font.c"
#include "../../../ui/stage.c"
#include "../live.c"
#include "../steps.c"
#include "../keys.c"
