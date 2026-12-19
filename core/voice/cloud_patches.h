/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the CLOUD TRACK's factory patches (plan 04-04): constant data a pool hands to npiq_cloud_set_patch.
 * Patch 0 is the silent default (npiq_cloud_patch_init's values with level 0), as the FM's, so a pattern whose CLOUD
 * steps are on sounds nothing until a patch is chosen (plan 04-05 wires them). The others are starting points from the
 * host demo (host/cloud_demo.c), heard at the 04-04 checkpoint; a SOUND screen will edit copies of them. */
#ifndef NPIQ_CLOUD_PATCHES_H
#define NPIQ_CLOUD_PATCHES_H

#include "cloud.h"

enum npiq_cloud_factory { NPIQ_CLOUD_P_OFF, NPIQ_CLOUD_P_WARM, NPIQ_CLOUD_P_GLASS, NPIQ_CLOUD_P_DARK,
                          NPIQ_CLOUD_P_BREATH, NPIQ_CLOUD_FACTORY };

extern const npiq_cloud_patch npiq_cloud_factory[NPIQ_CLOUD_FACTORY];

#endif
