/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - core/ as one -O2 unit of the app (fm1.toml o2). The audio path runs from RAM on the FM-1: NPIQ_HOT is
 * fm1-base's PLAT_RAM_CODE here (empty on the host), and core/ itself still includes no platform header. */
#include "plat.h"
#define NPIQ_HOT PLAT_RAM_CODE
#define NPIQ_FAR(fn) PLAT_FAR(fn)
/* Where the CLOUD pool's code runs (plan 04-06): NPIQ_CLOUD_RAM 0 builds it in XIP, and the audio path calls it
 * through PLAT_FAR; 1 makes it RAM code like the KIT and the FM. The 04-06 checkpoint chose XIP until M0 (docs/BUDGETS.md). */
#ifndef NPIQ_CLOUD_RAM
#define NPIQ_CLOUD_RAM 0
#endif
#if !NPIQ_CLOUD_RAM
#define NPIQ_CLOUD_FAR(fn) PLAT_FAR(fn)
#endif
#include "../../../core/engine.c"
#include "../../../core/voice/probe.c"
#include "../../../core/mix/out.c"
#include "../../../core/mix/mix.c"
#include "../../../core/mix/limiter.c"
#include "../../../core/wear/wear.c"
#include "../../../core/fx/fx.c"      /* the echo and the reverb (plan 05-03) */
#include "../../../core/fx/echo.c"
#include "../../../core/fx/reverb.c"
#include "../../../core/pump/pump.c"   /* PUMP (plan 05-04) */
#include "../../../core/util/fixed.c"
#include "../../../core/clock/clock.c"
#include "../../../core/seq/seq.c"
#include "../../../core/seq/demo.c"
#include "../../../core/voice/kit.c"
/* the FM TRACK (plan 04-03); fm.c and pmod.c define FS, TICK and TICK_INV for themselves, as kit.c defines FS */
#undef FS
#include "../../../core/pitch/tuning.c"
#include "../../../core/pitch/mts.c"   /* MTS SysEx (plan 04-09): UI side, XIP (not NPIQ_HOT) */
#include "../../../core/pitch/pmod.c"
#undef FS
#undef TICK
#undef TICK_INV
#include "../../../core/voice/fm.c"
#include "../../../core/voice/fm_sine.c"
#include "../../../core/voice/fm_patches.c"
/* the CLOUD TRACK (plan 04-06); cloud.c defines the same file-local names as fm.c */
#undef FS
#undef TICK
#undef TICK_INV
#undef LOG2_M60
#undef FLOOR_M60
#undef XF_STEP
#undef FLUSH
#undef HI
#undef LO
#if !NPIQ_CLOUD_RAM
#undef NPIQ_HOT
#define NPIQ_HOT
#endif
#include "../../../core/voice/cloud.c"
#include "../../../core/voice/cloud_saw.c"
#include "../../../core/voice/cloud_patches.c"
#include "../../../core/tape/tape.c"   /* the TAPE (plan 06-01): XIP (no NPIQ_HOT), reached through PLAT_FAR */
#include "../../../core/seq/scene.c"   /* SCENES (plan 07-01): UI side, XIP (no NPIQ_HOT) */
#include "../../../core/seq/sanitize.c"   /* a loaded pattern made safe (plan 07-02): UI side, XIP */
#include "../midi.c"           /* MIDI out and in (plan 07-03): app side, XIP, -O2 (tools/cost/midi_cost.py) */
#include "../clockin.c"        /* the MIDI clock in (plan 07-04): app side, XIP, -O2; the main loop and app_render */
