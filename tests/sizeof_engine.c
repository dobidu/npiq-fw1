/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - build helper, not part of core/: a symbol whose size is sizeof(npiq_engine), read with nm -S
 * on the target object (make target), and the budget checks compiled by the target compiler too. */
#include "../core/npiq.h"
#include "../core/budget.h"

/* C99 compile-time checks: a negative array size fails the build */
typedef char budget_cpu_fits[(NPIQ_CYC_ALLOCATED <= NPIQ_CYC_CEILING) ? 1 : -1];
typedef char budget_engine_fits[(sizeof(npiq_engine) <= NPIQ_RAM_ENGINE_MAX) ? 1 : -1];

const unsigned char npiq_engine_size_probe[sizeof(npiq_engine)] = { 0 };

/* the sequencer's event is copied by value on the audio path: at 16 bytes clang 4.0.1 copies it inline (larger, it
 * calls memcpy, which core/ cannot link) */
#include "../core/seq/seq.h"
typedef char seq_event_16[(sizeof(npiq_event) == 16u) ? 1 : -1];

/* plan 04-01: the pitch core's RAM, per voice and for the user tunings (docs/BUDGETS.md) */
#include "../core/pitch/pmod.h"
#include "../core/pitch/tuning.h"
const unsigned char npiq_pmod_size_probe[sizeof(npiq_pmod)] = { 0 };
const unsigned char npiq_tuning_bank_size_probe[sizeof(npiq_tuning_bank)] = { 0 };

/* plan 04-02: the FM voice and its pool; the pool with 6 voices and its scratch stays <= 4 096 B (AC-7) */
#include "../core/voice/fm.h"
typedef char fm_pool_fits[(sizeof(npiq_fm) <= 4096u) ? 1 : -1];
const unsigned char npiq_fm_voice_size_probe[sizeof(npiq_fm_voice)] = { 0 };
const unsigned char npiq_fm_size_probe[sizeof(npiq_fm)] = { 0 };

/* plan 04-04: the CLOUD voice and its pool; the pool fits the engine's room left after 04-03 (24 576 - 17 600 B) */
#include "../core/voice/cloud.h"
typedef char cloud_pool_fits[(sizeof(npiq_cloud) <= 6976u) ? 1 : -1];
const unsigned char npiq_cloud_voice_size_probe[sizeof(npiq_cloud_voice)] = { 0 };
const unsigned char npiq_cloud_size_probe[sizeof(npiq_cloud)] = { 0 };

/* plan 04-07: the pattern with the PITCH blocks (4 x 16 B); a project file is 12 KiB (docs/FLASH-MAP.md) */
typedef char pattern_fits_project[(sizeof(npiq_pattern) <= 12288u) ? 1 : -1];
const unsigned char npiq_pattern_size_probe[sizeof(npiq_pattern)] = { 0 };

/* plan 05-02: WEAR's state (the chain and its 512 B ring) stays within 900 B (also asserted in core/wear/wear.h) */
#include "../core/wear/wear.h"
typedef char wear_fits[(sizeof(npiq_wear) <= 900u) ? 1 : -1];
const unsigned char npiq_wear_size_probe[sizeof(npiq_wear)] = { 0 };

/* plan 05-03: the FX's state (echo, reverb, converters; not their lines) and its block within 360 B (audit S2) */
#include "../core/fx/fx.h"
typedef char fx_fits[(sizeof(npiq_fx) + sizeof(npiq_fx_signal) <= 360u) ? 1 : -1];
const unsigned char npiq_fx_size_probe[sizeof(npiq_fx)] = { 0 };

/* plan 05-04: PUMP's state (envelope, ramps, the chunk's 256-bit key mask) and its block within 128 B (AC-4) */
#include "../core/pump/pump.h"
typedef char pump_fits[(sizeof(npiq_pump) + sizeof(npiq_pump_signal) <= 128u) ? 1 : -1];
const unsigned char npiq_pump_size_probe[sizeof(npiq_pump)] = { 0 };

/* plan 05-05: the SIGNAL screen's scope in the engine is one pointer (the npiq_scope is the app's): 4 B of the 124 left
 * after 05-04 (24 452 of 24 576) */
/* plan 05-07: + 8 B, the limiter's hold count and the echo clip's ADAA history (24 464 of 24 576: 112 left) */
/* plan 06-01: the TAPE's pointer (4), its mix channel (52), the PUMP's fourth amount (4) and the sequencer's TRACK 4
 * loop word (8): 24 532 of 24 576, 44 left. The TAPE's state and line are the app's */
/* plan 07-01: + 32 B, the pitch offset (a float) in each of the 8 voices' npiq_pmod (FM 6 slots, CLOUD 2): 24 564 of
 * 24 576, 12 left */
/* plan 07-03: + 4 B, the MIDI tap's pointer (the tap and its entries are the app's): 24 568 of 24 576, 8 left */
/* plan 07-04: + 4 B, the start's tick (npiq_render_start_at; the TAPE's source lives in npiq_tape, the app's):
 * 24 572 of 24 576, 4 left */
typedef char tape_fits[(sizeof(npiq_engine) <= 24464u + 4u + 52u + 4u + 8u + 32u + 4u + 4u) ? 1 : -1];
const unsigned char npiq_tape_size_probe[sizeof(npiq_tape)] = { 0 };
const unsigned char npiq_scope_size_probe[sizeof(npiq_scope)] = { 0 };

/* plan 07-02 (audit M1): the project file's layout, as the major version froze it (app/npiq/project_layout.h), held by
 * the target compiler too: every size and offset the same as on the hosts, or the target does not build */
#include "../app/npiq/project_layout.h"
void npiq_project_layout_check(void);
void npiq_project_layout_check(void)
{
#define X(e, v) { typedef char layout_ok[(e) == (v) ? 1 : -1]; (void)sizeof(layout_ok); }
    NPIQ_PROJECT_LAYOUT_LIST(X)
#undef X
}
