/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - NPIQ_HOT marks every function on the audio path (npiq_render and what it reaches).
 *
 * Empty by default: core/ includes no platform header. The app's wrapper unit (app/npiq/units/core_unit.c) defines
 * it as fm1-base's PLAT_RAM_CODE before including core/, so on the FM-1 the audio path runs from RAM, clear of the
 * XIP cache's misses; fm1-base's tools/ramcode.py then checks that it calls only RAM code (docs/APP.md). */
#ifndef NPIQ_HOT
#define NPIQ_HOT
#endif

/* NPIQ_FAR(fn): set-up code (not RAM code) calling RAM code through a pointer the compiler cannot turn back into a
 * direct call: on the FM-1 RAM and the flash are farther apart than a direct call reaches (fm1-base plat.h,
 * PLAT_FAR). Plain on the host; the app's wrapper unit defines it as PLAT_FAR. */
#ifndef NPIQ_FAR
#define NPIQ_FAR(fn) (&(fn))
#endif

/* NPIQ_CLOUD_FAR(fn): the audio path's calls into the CLOUD pool. A plain call by default. The app's wrapper unit
 * makes it PLAT_FAR while the CLOUD pool is built in XIP (plan 04-06: where its code runs waits for the checkpoint),
 * so no direct call joins RAM code and XIP. */
#ifndef NPIQ_CLOUD_FAR
#define NPIQ_CLOUD_FAR(fn) fn
#endif

/* Small helpers that both the audio path and set-up code call are not RAM code: they are always inlined into their
 * caller, wherever that lives (fm1-base plat.h, PLAT_RAM_CODE: "a helper RAM code uses is always_inline"). */
#define NPIQ_INLINE static inline __attribute__((always_inline))

/* Kept out of line: each kind of KIT voice is one function the cost tool estimates on its own (plan 03-03). */
#define NPIQ_NOINLINE __attribute__((noinline))

/* A compiler barrier: no load or store moves across it. The pattern handover (docs/CORE.md) needs it so the UI's
 * plain stores into a pattern are done before the one volatile word that publishes it: volatile orders volatile
 * accesses only. One core, the render in an interrupt: no hardware barrier is needed (docs/CORE.md). */
#if defined(__GNUC__) || defined(__clang__)
#define NPIQ_BARRIER() __asm__ __volatile__("" ::: "memory")
#else
#error "NPIQ_BARRIER needs a compiler barrier for this compiler"
#endif
