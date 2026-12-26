/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - a project saved through fm1-base's own A/B files (device/companion.c's plat_file_*, compiled here as it
 * is) on the NOR model of both flash parts (tests/flash_nor.c), with the power cut after every micro-operation of a
 * save (plan 07-02 AC-3): what reads back after the cut is the previous project, whole, or the new one, whole; never a
 * mix, never nothing where a previous copy was. Also: both parts' JEDEC IDs are ones fm1-base's storage takes; the
 * app's CRC equals fm1-base's (cp_crc). Host only. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* fm1-base's companion, files only (APP_FILES): the A/B file code under test, unchanged */
#define APP_FILES
#define APP_VERSION "test"
#include "app.h"
/* the APP_FILES contract (platform/fm1-base/tests/companion_app/app.h): npiq's app.h declares it from Task 2 on */
int app_file(uint32_t i, plat_file_info_t *f);
int app_file_read(uint32_t i, uint32_t off, uint8_t *dst, uint32_t n);
int app_file_begin(uint32_t i, uint32_t size);
int app_file_write(uint32_t i, uint32_t off, const uint8_t *src, uint32_t n);
int app_file_commit(uint32_t i, uint32_t size, uint32_t crc);
int app_file_delete(uint32_t i);
#include "companion.c"
#include "fm1_flash_ok.h"

#include "t.h"
#include "flash_nor.h"
#include "../core/seq/demo.h"
#include "../core/seq/sanitize.h"
#include "../app/npiq/project.h"

/* what companion.c needs from the rest of the platform and the app, stubbed: nothing of it runs here */
int app_file(uint32_t i, plat_file_info_t *f) { (void)i, (void)f; return -1; }
int app_file_read(uint32_t i, uint32_t off, uint8_t *dst, uint32_t n) { (void)i, (void)off, (void)dst, (void)n; return -1; }
int app_file_begin(uint32_t i, uint32_t size) { (void)i, (void)size; return -1; }
int app_file_write(uint32_t i, uint32_t off, const uint8_t *src, uint32_t n) { (void)i, (void)off, (void)src, (void)n; return -1; }
int app_file_commit(uint32_t i, uint32_t size, uint32_t crc) { (void)i, (void)size, (void)crc; return -1; }
int app_file_delete(uint32_t i) { (void)i; return -1; }
int app_file_busy(void) { return 0; }
void app_file_changed(uint32_t obj) { (void)obj; }
static int cp_send(const uint8_t *p, uint32_t n) { (void)p, (void)n; return -1; }
static int cp_held(void) { return 0; }
static int cp_obj_read(uint32_t obj, uint32_t off, uint8_t *dst, uint32_t n) { (void)obj, (void)off, (void)dst, (void)n; return -1; }
int plat_store_save(uint32_t obj, const void *src, uint32_t len) { (void)obj, (void)src, (void)len; return -1; }
int plat_store_size(uint32_t obj) { (void)obj; return -1; }

/* slot 0 as docs/FLASH-MAP.md maps it */
static const plat_file_t SLOT = { 0xA0000u, 0xA3000u, 0x3000u };

static npiq_pattern P[3], Q;
static npiq_scene SA[3], SB[3], A2, B2;
static uint32_t MORPH[3] = { 10u, 55u, 90u }, BPM[3];
static uint8_t state[NOR_END - NOR_BASE], expect[3][4096];
static int expect_n[3];

static int put_file(void *ctx, uint32_t off, const void *src, uint32_t n)
{
    (void)ctx;
    return plat_file_write(&SLOT, off, src, n);
}

static int put_mem(void *ctx, uint32_t off, const void *src, uint32_t n)
{
    memcpy((uint8_t *)ctx + off, src, n);
    return 0;
}

static npiq_project proj(uint32_t k)
{
    npiq_project p;
    p.pat = &P[k], p.a = &SA[k], p.b = &SB[k], p.morph = MORPH[k], p.bpm100 = BPM[k];
    return p;
}

/* the app's save: begin, the encode streamed into the file, commit with its CRC. 0 = saved */
static int save(uint32_t k)
{
    npiq_project p = proj(k);
    uint32_t crc;
    int n;
    if (plat_file_begin(&SLOT, NPIQ_PROJECT_BYTES) != 0)
        return -1;
    n = npiq_project_encode(&p, put_file, 0, &crc);
    if (n < 0)
        return -2;
    return plat_file_commit(&SLOT, (uint32_t)n, crc) != 0 ? -3 : 0;
}

/* what the slot holds now: -1 nothing, k the project k whole, 9 anything else */
static int holds(void)
{
    int n = plat_file_size(&SLOT), k;
    const uint8_t *d = plat_file_data(&SLOT);
    npiq_project o;
    uint32_t m;
    if (n < 0 || !d)
        return -1;
    o.pat = &Q, o.a = &A2, o.b = &B2, o.morph = 0, o.bpm100 = 0;
    if (npiq_project_decode(d, (uint32_t)n, &o) != 0)
        return 9;
    for (k = 0; k < 3; k++) {
        m = (uint32_t)expect_n[k];
        if ((uint32_t)n == m && memcmp(d, expect[k], m) == 0 && memcmp(&Q, &P[k], sizeof Q) == 0 &&
            memcmp(&A2, &SA[k], sizeof A2) == 0 && memcmp(&B2, &SB[k], sizeof B2) == 0 && o.morph == MORPH[k] &&
            o.bpm100 == BPM[k])
            return k;
    }
    return 9;
}

static void projects(void)
{
    uint32_t k;
    BPM[0] = npiq_pattern_demo_beat(&P[0]);
    npiq_scene_take(&SA[0], &P[0]);
    npiq_scene_take(&SB[0], &P[0]);
    BPM[1] = npiq_pattern_scene_demo(&P[1], &SA[1], &SB[1]);
    BPM[2] = npiq_pattern_pump_demo(&P[2]) + 700u;
    npiq_pattern_sound_edit(&P[2]);
    npiq_scene_take(&SA[2], &P[2]);
    npiq_scene_take(&SB[2], &P[2]);
    SB[2].wear = 80;
    for (k = 0; k < 3u; k++) {
        npiq_project p = proj(k);
        expect_n[k] = npiq_project_encode(&p, put_mem, expect[k], 0);
    }
}

/* one part, one tear mode: a first save cut everywhere (nothing before), then saves 1 and 2 over it, cut everywhere */
static void run(uint32_t part, uint32_t tear, const char *name)
{
    uint32_t total, cut, k, bad = 0, olds = 0, news = 0;
    int h;
    for (k = 0; k < 3u; k++) {
        /* the state before save k: nothing (k = 0), else saves 0 .. k-1 done */
        uint32_t j;
        nor_reset(part, tear, 0xC0FFEEu + k);
        for (j = 0; j < k; j++)
            T_CHECK(save(j) == 0, "%s: save %u", name, j);
        nor_save(state);
        nor_load(state);
        (void)nor_ops();
        {
            uint32_t before = nor_ops();
            T_CHECK(save(k) == 0 && holds() == (int)k, "%s: save %u whole", name, k);
            total = nor_ops() - before;
        }
        for (cut = 0; cut <= total; cut++) {
            nor_load(state);
            nor_cut_after((int32_t)cut);
            (void)save(k);                      /* (after the cut nothing it does reaches the flash) */
            nor_cut_after(-1);                  /* power on: read */
            h = holds();
            if (k == 0u)
                bad += !(h == -1 || h == 0);
            else
                bad += !(h == (int)k - 1 || h == (int)k);
            olds += h == (int)k - 1 || (k == 0u && h == -1);
            news += h == (int)k;
            if (cut == total)
                bad += h != (int)k;             /* every micro-operation done: the new one */
        }
        printf("  %s, save %u: %u micro-operations, cut after each: old %u, new %u\n", name, k, total, olds, news);
        olds = news = 0;
    }
    T_CHECK(bad == 0, "%s: every cut leaves the old project whole or the new one whole (%u bad)", name, bad);
}

static void test_parts(void)
{
    T_CHECK(FM1B_FLASH_JEDEC_OK(0x856014u) && FM1B_FLASH_JEDEC_OK(0xB36014u), "both parts taken by the storage");
    T_CHECK(!FM1B_FLASH_JEDEC_OK(0xEF4016u) && !FM1B_FLASH_JEDEC_OK(0u), "another part refused (RAM only)");
    nor_reset(NOR_PUYA, 0u, 1u);
    T_CHECK(nor_jedec() == 0x856014u, "model: Puya P25Q80");
    nor_reset(NOR_UC25, 0u, 1u);
    T_CHECK(nor_jedec() == 0xB36014u, "model: UC25HQ80");
}

static void test_crc(void)
{
    uint32_t k, bad = 0;
    static uint8_t v[3000];
    for (k = 0; k < sizeof v; k++)
        v[k] = (uint8_t)(k * 37u + 11u);
    for (k = 0; k < sizeof v; k += 97u)
        bad += npiq_project_crc(0, v, k) != cp_crc(0, v, k);
    bad += npiq_project_crc(0, expect[1], (uint32_t)expect_n[1]) != cp_crc(0, expect[1], (uint32_t)expect_n[1]);
    T_CHECK(bad == 0, "the app's CRC-32 is fm1-base's cp_crc");
}

static void test_cuts(void)
{
    run(NOR_PUYA, 0u, "Puya P25Q80");
    run(NOR_UC25, 0u, "UC25HQ80");
    run(NOR_PUYA, NOR_TORN, "Puya P25Q80, torn");
    run(NOR_UC25, NOR_TORN, "UC25HQ80, torn");
}

/* power-off and on with nothing cut: what is saved reads back (AC-11's host part) */
static void test_power(void)
{
    uint32_t part;
    for (part = NOR_PUYA; part <= NOR_UC25; part++) {
        nor_reset(part, 0u, 7u);
        T_CHECK(save(0) == 0 && save(1) == 0 && save(2) == 0, "three saves");
        nor_save(state);
        nor_reset(part, 0u, 8u);                /* the "power-off": RAM gone; the flash as it was */
        nor_load(state);
        T_CHECK(holds() == 2, "part %u: the last project after a power cycle", part);
    }
}

int main(void)
{
    projects();
    T_RUN(test_parts);
    T_RUN(test_crc);
    T_RUN(test_power);
    T_RUN(test_cuts);
    return T_EXIT();
}
