/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - NPIQ_HOT marks every function on the audio path (npiq_render and what it reaches).
 *
 * Empty by default: core/ includes no platform header. The app's wrapper unit (app/npiq/units/core_unit.c) defines
 * it as fm1-base's PLAT_RAM_CODE before including core/, so on the FM-1 the audio path runs from RAM, clear of the
 * XIP cache's misses; fm1-base's tools/ramcode.py then checks that it calls only RAM code (docs/APP.md). */
#ifndef NPIQ_HOT
#define NPIQ_HOT
#endif

/* Small helpers that both the audio path and set-up code call are not RAM code: they are always inlined into their
 * caller, wherever that lives (fm1-base plat.h, PLAT_RAM_CODE: "a helper RAM code uses is always_inline"). */
#define NPIQ_INLINE static inline __attribute__((always_inline))
