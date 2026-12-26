/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - a NOR flash model of the FM-1's data windows (plan 07-02 AC-3), behind fm1-base's plat_data,
 * plat_data_erase and plat_data_write (plat.h's contract: a write ANDs bits, only an erase sets them; 4 KiB sectors).
 *
 * Two parts, as HANDOFF §3 gives them: the Puya P25Q80 (JEDEC 0x856014) erases in windows, suspended between them
 * (fm1-base FL_ERASE_SLICED); the UC25HQ80 (0xB36014) the same plain SPI NOR commands, its erase waited out in one
 * window. And a power cut: after a budget of micro-operations nothing more reaches the flash. A micro-operation is a
 * 256-byte slice of an erase (Puya), a whole erase (UC25HQ80), or 16 bytes of a page program. A cut inside an erase may
 * leave the sector torn (NOR_TORN: each byte of the slice cut either erased or not, by a seeded draw). Host only. */
#ifndef NPIQ_FLASH_NOR_H
#define NPIQ_FLASH_NOR_H

#include <stdint.h>

#define NOR_BASE 0x93000u
#define NOR_END 0x100000u

enum { NOR_PUYA, NOR_UC25 };
#define NOR_TORN 1u

void nor_reset(uint32_t part, uint32_t flags, uint32_t seed);   /* all 0xFF, no cut */
uint32_t nor_jedec(void);
void nor_cut_after(int32_t ops);                  /* the power goes after ops more micro-operations; -1: never */
uint32_t nor_ops(void);                           /* micro-operations done since the reset */
int nor_cut(void);                                /* 1 once the power has gone */
void nor_save(uint8_t *to);                       /* the whole model, NOR_END - NOR_BASE bytes */
void nor_load(const uint8_t *from);               /* back to a saved state, the power on, no cut */

#endif
