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

/* the objects a computer may keep as files (companion): the settings only, for now */
#define APP_FILE_OBJS {{OBJ_SETTINGS, PLAT_FK_SETTINGS, PLAT_FF_READ | PLAT_FF_WRITE, "settings"}}
int app_file_busy(void);
void app_file_changed(uint32_t obj);

/* the contract: the platform calls these */
void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

/* MTS SysEx from USB (plan 04-09, docs/MIDI.md): 1 = an MTS frame, taken or refused; 0 = not the app's */
#define APP_SYSEX
int app_sysex(const uint8_t *p, uint32_t n);

/* the host simulator's checks (expect WHAT VALUE): docs/APP.md */
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
/* the app's own simulator commands (docs/APP.md): "clean 0|1" (CLEAN SCREEN, plan 05-06) */
#define APP_HOST_CMD
int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d);
