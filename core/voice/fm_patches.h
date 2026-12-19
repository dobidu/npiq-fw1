/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the FM TRACK's factory patches (plan 04-03): constant data the engine hands to npiq_fm_set_patch.
 * Patch 0 is the silent default (npiq_fm_patch_init's values: a test checks they are equal), so a pattern whose FM
 * steps are on sounds nothing until a patch is chosen. The others are starting points, tuned by ear at the 04-03
 * checkpoint (voice levels set so the FM sits a little over the demo KIT in RMS); a SOUND screen will edit copies of
 * them. */
#ifndef NPIQ_FM_PATCHES_H
#define NPIQ_FM_PATCHES_H

#include "fm.h"

enum npiq_fm_factory { NPIQ_FM_P_OFF, NPIQ_FM_P_BASS, NPIQ_FM_P_BELL, NPIQ_FM_P_LEAD, NPIQ_FM_P_KEYS,
                       NPIQ_FM_FACTORY };

extern const npiq_fm_patch npiq_fm_factory[NPIQ_FM_FACTORY];

#endif
