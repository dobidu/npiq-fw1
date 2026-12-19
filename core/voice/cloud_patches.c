/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the CLOUD TRACK's factory patches (cloud_patches.h). Fields in order: amplitude envelope and filter
 * envelope { attack, decay, release, sustain }, tune, wave, width, osc, spread, cutoff, reso, fenv, key, level,
 * vel_sens, table, ref, phase_reset, pad, pmod { drift_rate, glide_ms, vib_rate, vib_delay_ms, drift_depth,
 * vib_depth, pad, seed }. */
#include "cloud_patches.h"

/* At most 2 oscillators (NPIQ_CLOUD_OSC_MAX, the 04-04 checkpoint: WARM had 3, DARK 4). */
const npiq_cloud_patch npiq_cloud_factory[NPIQ_CLOUD_FACTORY] = {
    /* NPIQ_CLOUD_P_OFF: the default, silent (level 0) */
    { { 0, 0, 300, 99, 0 }, { 0, 0, 0, 99, 0 }, 0, NPIQ_CLOUD_SAW, 50, 1, 0, 127, 0, 0, 0, 0, 0, 0, 0, 0, 0,
      { NPIQ_PMOD_DRIFT_RATE_MIN, 0, NPIQ_PMOD_VIB_RATE_MIN, 0, 0, 0, { 0, 0 }, 0 } },
    /* NPIQ_CLOUD_P_WARM: two saws 18 cents wide, DRIFT 8 cents at 0.3 Hz, slow attack and release, the filter opening
     * with the note */
    { { 1200, 0, 3000, 99, 0 }, { 2000, 3000, 2500, 40, 0 }, 0, NPIQ_CLOUD_SAW, 50, 2, 18, 72, 15, 24, 50, 92, 2,
      0, 0, 0, 0, { 30, 0, 450, 0, 8, 0, { 0, 0 }, 1 } },
    /* NPIQ_CLOUD_P_GLASS: two pulses at 30 %, narrow spread, a resonant filter high up */
    { { 400, 0, 2500, 99, 0 }, { 0, 2500, 2000, 30, 0 }, 0, NPIQ_CLOUD_PULSE, 30, 2, 8, 88, 55, 18, 70, 84, 3,
      0, 0, 0, 0, { 20, 0, 450, 0, 4, 0, { 0, 0 }, 2 } },
    /* NPIQ_CLOUD_P_DARK: two saws 40 cents wide an octave down, DRIFT 25 cents, the filter low */
    { { 2500, 0, 5000, 99, 0 }, { 4000, 0, 4000, 99, 0 }, -1200, NPIQ_CLOUD_SAW, 50, 2, 40, 58, 10, 12, 30, 95, 1,
      0, 0, 0, 0, { 15, 0, 450, 0, 25, 0, { 0, 0 }, 3 } },
    /* NPIQ_CLOUD_P_BREATH: two pulses at 50 %, a slow glide per voice (600 ms), filter envelope swelling */
    { { 800, 0, 4000, 99, 0 }, { 3000, 0, 3000, 99, 0 }, 0, NPIQ_CLOUD_PULSE, 50, 2, 12, 60, 25, 30, 40, 86, 2,
      0, 0, 0, 0, { 40, 600, 450, 0, 10, 0, { 0, 0 }, 4 } },
};
