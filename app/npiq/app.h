/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the app's half of the contract with fm1-base (plat.h; device/unity.c, host/plat_host.c), and its
 * configuration (docs/APP.md). */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "NPIQ"
#define APP_SPLASH_RGB RGB(255, 122, 0)
#define APP_BLOCK 256u                   /* frames per audio block (docs/BUDGETS.md: NPIQ_BLOCK_FRAMES) */
#define APP_CANVAS_PX (240u * 48u)       /* the canvas: one 240 x 40 STAGE band fits (docs/UI.md) */
#define FM1B_UAC_DEEP 1                  /* USB audio keeps a half more in hand: the render may take 60 % */

/* the store (docs/FLASH-MAP.md, checked by tools/cost/check_store_map.py; the order is the offsets') */
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_TUNING, OBJ_NOBJ };
#define APP_STORE_MAP {0x97000u, 0x99000u, 0x9B000u}

/* the objects a computer may keep as files (companion): the settings */
#define APP_FILE_OBJS {{OBJ_SETTINGS, PLAT_FK_SETTINGS, PLAT_FF_READ | PLAT_FF_WRITE, "settings"}}
int app_file_busy(void);
void app_file_changed(uint32_t obj);
/* the 8 projects (plan 07-02, docs/FLASH-MAP.md PROJ0..PROJ7, docs/PROJECT-FORMAT.md): fm1-base A/B files, copy A at
 * APP_PROJ_A(k), copy B APP_PROJ_N after it. The companion lists them after the settings, read only (decision 6) */
#define APP_PROJECTS 8u
#define APP_PROJ_N 0x3000u
#define APP_PROJ_A(k) (0xA0000u + 2u * APP_PROJ_N * (uint32_t)(k))
#define APP_FILES
int app_file(uint32_t i, plat_file_info_t *f);
int app_file_read(uint32_t i, uint32_t off, uint8_t *dst, uint32_t n);
int app_file_begin(uint32_t i, uint32_t size);
int app_file_write(uint32_t i, uint32_t off, const uint8_t *src, uint32_t n);
int app_file_commit(uint32_t i, uint32_t size, uint32_t crc);
int app_file_delete(uint32_t i);

/* the contract: the platform calls these */
void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
#define APP_USB_ROUTE                    /* the TAPE's source usb (plan 07-04): plat_usb_audio_route / _in */
#define APP_TICK_FAST                    /* MIDI out (plan 07-03): the due packets, 10 kHz, by plat_midi_rt */
#define APP_DIM_LEVELS                   /* the dim layer breathes (plan 07-05): plat_dim_ns from the main loop */
#define APP_SPLASH                       /* the opening's frame 0 at boot (plan 07-06), not the name screen */
void app_splash(void);
void app_tick_fast(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

/* MTS SysEx from USB (plan 04-09, docs/MIDI.md): 1 = an MTS frame, taken or refused; 0 = not the app's */
#define APP_SYSEX
int app_sysex(const uint8_t *p, uint32_t n);
/* the measuring readout (plan 08-01, docs/APP.md "Measuring build"): fm1-base's LG asks, the app's lines answer */
#define APP_LOG
void app_log(void (*line)(const char *t));
#define APP_CPU_KHZ                      /* plat_cpu_khz: cycles from the 24 MHz timer */

/* the host simulator's checks (expect WHAT VALUE): docs/APP.md */
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
/* the app's own simulator commands (docs/APP.md): "clean 0|1" (CLEAN SCREEN, plan 05-06) */
#define APP_HOST_CMD
int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d);
/* "reboot" / "power" in the simulator: the app's RAM as a power-on finds it (zero), the flash kept */
#define APP_HOST_REBOOT
void app_host_reboot(void);
