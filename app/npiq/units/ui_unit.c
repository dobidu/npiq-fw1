/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - ui/ as one unit of the app (fm1.toml o2, -Os on the device), with the STAGE fixtures the app boots on
 * (host/ui_fixtures.c: scene 0 is the boot screen, the same one host/ui_render draws). */
#include "../../../ui/strings.c"
#include "../../../ui/draw.c"
#include "../../../ui/font.c"
#include "../../../ui/stage.c"
#include "../../../host/ui_fixtures.c"
