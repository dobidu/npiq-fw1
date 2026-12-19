/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - core/ as one -O2 unit of the app (fm1.toml o2). The audio path runs from RAM on the FM-1: NPIQ_HOT is
 * fm1-base's PLAT_RAM_CODE here (empty on the host), and core/ itself still includes no platform header. */
#include "plat.h"
#define NPIQ_HOT PLAT_RAM_CODE
#define NPIQ_FAR(fn) PLAT_FAR(fn)
#include "../../../core/engine.c"
#include "../../../core/voice/probe.c"
#include "../../../core/mix/out.c"
#include "../../../core/util/fixed.c"
#include "../../../core/clock/clock.c"
#include "../../../core/seq/seq.c"
#include "../../../core/seq/demo.c"
#include "../../../core/voice/kit.c"
/* the FM TRACK (plan 04-03); fm.c and pmod.c define FS, TICK and TICK_INV for themselves, as kit.c defines FS */
#undef FS
#include "../../../core/pitch/tuning.c"
#include "../../../core/pitch/pmod.c"
#undef FS
#undef TICK
#undef TICK_INV
#include "../../../core/voice/fm.c"
#include "../../../core/voice/fm_sine.c"
#include "../../../core/voice/fm_patches.c"
