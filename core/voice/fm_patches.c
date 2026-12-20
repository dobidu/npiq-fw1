/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the FM TRACK's factory patches (fm_patches.h). Operator fields in order: coarse, fine, detune, level,
 * vel_sens, sustain, attack, decay, release. The sounds come from the host demo (host/fm_demo.c), where each was
 * heard at the 04-02 checkpoint. */
#include "fm_patches.h"

/* pitch modulation off: the slowest DRIFT and vibrato rates at depth 0 (npiq_fm_patch_init's values) */
#define PMOD_OFF { NPIQ_PMOD_DRIFT_RATE_MIN, 0, NPIQ_PMOD_VIB_RATE_MIN, 0, 0, 0, { 0, 0 }, 0 }

const npiq_fm_patch npiq_fm_factory[NPIQ_FM_FACTORY] = {
    /* NPIQ_FM_P_OFF: the default, every operator silent */
    { { { 1, 0, 0, 0, 0, 0, 0, 0, 0 }, { 1, 0, 0, 0, 0, 0, 0, 0, 0 },
        { 1, 0, 0, 0, 0, 0, 0, 0, 0 }, { 1, 0, 0, 0, 0, 0, 0, 0, 0 } },
      0, 0, NPIQ_FM_POLY, 99, 0, 0, 1, 0, PMOD_OFF },
    /* NPIQ_FM_P_BASS: algorithm 0 with two operators at x0.5, the modulator decaying fast, velocity on its index */
    { { { 0, 0, 0, 99, 0, 70, 0, 900, 60 }, { 0, 0, 0, 86, 4, 45, 0, 250, 80 },
        { 1, 0, 0, 0, 0, 99, 0, 0, 80 }, { 1, 0, 0, 0, 0, 99, 0, 0, 80 } },
      0, 0, NPIQ_FM_POLY, 84, 0, 0, 1, 0, PMOD_OFF },
    /* NPIQ_FM_P_BELL: algorithm 4 (2 > 1, 4 > 3), inharmonic modulators (x4.5, x8.61: coarse x (1 + fine %)), long decays */
    { { { 1, 0, 0, 99, 0, 0, 0, 4000, 2500 }, { 3, 50, 0, 82, 0, 0, 0, 1800, 80 },
        { 2, 0, 0, 85, 0, 0, 0, 2500, 2000 }, { 7, 23, 0, 70, 0, 0, 0, 900, 80 } },
      4, 0, NPIQ_FM_POLY, 82, 0, 0, 1, 0, PMOD_OFF },
    /* NPIQ_FM_P_LEAD: mono-legato, algorithm 0 stack with feedback 5, 300 ms glide, delayed vibrato, a little DRIFT */
    { { { 1, 0, 0, 99, 0, 99, 15, 0, 200 }, { 1, 0, 0, 74, 0, 99, 0, 0, 80 },
        { 2, 0, 0, 62, 0, 99, 0, 0, 80 }, { 1, 0, 0, 58, 0, 99, 0, 0, 80 } },
      0, 5, NPIQ_FM_MONO, 80, 0, 0, 1, 0, { 30, 300, 550, 400, 5, 30, { 0, 0 }, 1 } },
    /* NPIQ_FM_P_KEYS: algorithm 5 (4 > 1, 2, 3), soft attack, DRIFT 15 cents (the chord demo, on the TRACK's table) */
    { { { 1, 0, 0, 99, 0, 99, 20, 0, 600 }, { 2, 0, 0, 70, 0, 99, 0, 0, 600 },
        { 1, 0, 4, 80, 0, 99, 0, 0, 600 }, { 1, 0, 0, 60, 0, 40, 0, 1200, 80 } },
      5, 0, NPIQ_FM_POLY, 77, 0, 0, 1, 0, { 30, 0, 550, 0, 15, 0, { 0, 0 }, 1 } },
};
