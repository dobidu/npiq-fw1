/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the CPU and RAM budgets: the one source of these numbers (docs/BUDGETS.md explains them, and
 * tools/cost/check_budget_doc.py fails `make test` when its tables differ from this file).
 *
 * CPU: cycles per stereo frame on one core at 360 MHz. Allocations, not measurements: each phase measures
 * its part (make cost; on the device after M0) against its line here. */
#ifndef NPIQ_BUDGET_H
#define NPIQ_BUDGET_H

#include "npiq.h"

/* ---- CPU ------------------------------------------------------------------------------------------- */
#define NPIQ_CPU_HZ            360000000u   /* stock clock (HANDOFF section 3; 396 MHz not used) */
#define NPIQ_BLOCK_FRAMES      256u         /* fm1-base's render block: 5.8 ms */
/* 360 MHz / (24 MHz / 544) = 8160 cycles a frame, exactly; computed in 32 bits */
#define NPIQ_CYCLES_PER_FRAME  ((NPIQ_CPU_HZ / 1000u) * NPIQ_FS_DEN / (NPIQ_FS_NUM / 1000u))
#define NPIQ_CPU_CEILING_PCT   60u          /* AC-09's ceiling (Carlos, 2026-12-12), with FELUCCA_UAC_DEEP */
#define NPIQ_CYC_CEILING       (NPIQ_CYCLES_PER_FRAME * NPIQ_CPU_CEILING_PCT / 100u)   /* 4896 */
#define NPIQ_COST_UNCERTAINTY  2u           /* an uncalibrated estimate counts this many times over */

/* the split of NPIQ_CYC_CEILING (docs/BUDGETS.md, "CPU split") */
#define NPIQ_CYC_PLATFORM      400u   /* platform time inside the render window (DMA IRQ, nested uac_service) */
#define NPIQ_CYC_RESERVE       405u   /* general reserve, >= 8.2 % of the ceiling (03-05: - 63 to the KIT; 03-06: - 20 to
                                       * the sequencer; 07-04: - 2 to the sequencer; Carlos) */
#define NPIQ_CYC_SEQ           248u   /* clock, sequencer, DRAG/JITTER/RICOCHET scheduling (03-02: estimate 109;
                                       * 03-06: 115.1 with the instruments' chance and JITTER, + 20; 07-04: + 8 for
                                       * the start at a tick, 6 unallocated and 2 of the reserve; Carlos) */
#define NPIQ_CYC_KIT           2703u  /* 8 mono instruments, their hits and cuts (03-03: + 180; 03-05: + 63 for
                                       * live notes; Carlos's decisions) */
#define NPIQ_CYC_FM            230u   /* voice count set in phase 4 (03-02 cut it from 800; 03-03 from 320) */
#define NPIQ_CYC_CLOUD         170u   /* voice count set in phase 4 (03-02 cut it from 520; 03-03 from 260) */
#define NPIQ_CYC_TAPE          100u   /* record + varispeed playback, 1 mono */
#define NPIQ_CYC_MIX            60u   /* track gains, pan, sends */
#define NPIQ_CYC_PUMP           30u
#define NPIQ_CYC_WEAR          230u   /* the whole chain on the master, stereo */
#define NPIQ_CYC_ECHO          120u
#define NPIQ_CYC_REVERB        140u
#define NPIQ_CYC_LIMITER        60u
#define NPIQ_CYC_ALLOCATED (NPIQ_CYC_PLATFORM + NPIQ_CYC_RESERVE + NPIQ_CYC_SEQ + NPIQ_CYC_KIT + NPIQ_CYC_FM + \
                            NPIQ_CYC_CLOUD + NPIQ_CYC_TAPE + NPIQ_CYC_MIX + NPIQ_CYC_PUMP + NPIQ_CYC_WEAR + \
                            NPIQ_CYC_ECHO + NPIQ_CYC_REVERB + NPIQ_CYC_LIMITER)          /* 4896 */
#define NPIQ_CYC_UNALLOCATED (NPIQ_CYC_CEILING - NPIQ_CYC_ALLOCATED)                      /* 0 */

/* ---- RAM (bytes) ----------------------------------------------------------------------------------- */
/* fm1-base areas (device/app_packed.ld, ram_layout = "packed": RAM code, .data/.bss and pool in one budget) */
#define NPIQ_RAM_PACKED_TOTAL  475136u   /* 464 KiB */
#define NPIQ_RAM_PACKED_SPARE    8192u   /* the build keeps 8 KiB spare */
/* the fixed layout (device/app.ld), for comparison: RAM code 32 KiB, .data/.bss 96 KiB, pool 336 KiB */
#define NPIQ_RAM_FIXED_DATA     98304u
#define NPIQ_RAM_FIXED_POOL    344064u

/* platform, from fm1-base README (template --no-ble, October 2026; KB read as KiB) */
#define NPIQ_RAM_PLATFORM_DATA  27648u   /* 27 KiB of .data/.bss */
#define NPIQ_RAM_PLATFORM_POOL    512u   /* the template's 68 KiB pool less its 240x144 canvas */
#define NPIQ_RAM_UAC_DEEP        4096u   /* FELUCCA_UAC_DEEP's 1024-frame ring */
#define NPIQ_RAM_USB_ROUTE       2048u   /* APP_USB_ROUTE's block, uac_in[2 x 256] in .pool (plan 07-04: the TAPE's
                                            * USB source; device/main_fm1.c) */

/* npiq's own */
#define NPIQ_RAM_RAMCODE        46080u   /* the audio path as PLAT_RAM_CODE (out of the XIP cache's way); 24 KiB
                                            * until 04-03, + 8 KiB for the FM TRACK (Carlos, 2026-12-18), + 4 KiB
                                            * for the mix bus and the limiter (Carlos, 2026-12-20), + 4 KiB for
                                            * WEAR (Carlos, 2026-12-20), + 4 KiB for the FX (Carlos, 2026-12-21),
                                            * + 512 B for the phase 5 close (Carlos, 2026-12-23), + 512 B for
                                            * the SCENES' mute and cents (Carlos, 2026-12-26, plan 07-01) */
#define NPIQ_RAM_ENGINE_MAX     24576u   /* npiq_engine: voices, sequencer, effects' state (not their lines) */
#define NPIQ_RAM_PROJECT        12288u   /* the working project in RAM (docs/FLASH-MAP.md, format estimate) */
#define NPIQ_RAM_CANVAS         23040u   /* APP_CANVAS_PX 240 x 48, RGB565: <= 24 KiB (HANDOFF 4.8) */
#define NPIQ_RAM_TAPE          253952u   /* 248 KiB: mono 16-bit at Fs/2 = 5.76 s (256 KiB until plan 07-04: 8 KiB
                                            * freed for the USB route and 07-05, Carlos, 2026-12-27, decision 7) */
#define NPIQ_RAM_ECHO           45056u   /* 44 KiB: mono 16-bit at Fs/2, 1.02 s */
#define NPIQ_RAM_REVERB         16384u   /* 16 KiB: small FDN lines, 16-bit at Fs/2 */

#define NPIQ_RAM_USED (NPIQ_RAM_PLATFORM_DATA + NPIQ_RAM_PLATFORM_POOL + NPIQ_RAM_UAC_DEEP + NPIQ_RAM_USB_ROUTE + \
                       NPIQ_RAM_RAMCODE + NPIQ_RAM_ENGINE_MAX + NPIQ_RAM_PROJECT + NPIQ_RAM_CANVAS + NPIQ_RAM_TAPE + \
                       NPIQ_RAM_ECHO + NPIQ_RAM_REVERB + NPIQ_RAM_PACKED_SPARE)       /* 463872 */
#define NPIQ_RAM_FREE (NPIQ_RAM_PACKED_TOTAL - NPIQ_RAM_USED)                             /* 11264 */

#endif
