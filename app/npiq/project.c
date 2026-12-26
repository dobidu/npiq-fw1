/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - a project in a file (see project.h, docs/PROJECT-FORMAT.md). Little-endian on both ends (the FM-1 and the
 * hosts it is tested on); the pattern and SCENE sections are their structs' bytes, pinned by the layout word. */
#include "project.h"
#include "project_layout.h"
#include "../../core/seq/sanitize.h"
#include "../../core/clock/clock.h"

/* every field where project_layout.h says it is, or no build */
static void pl_checks(void)
{
#define X(e, v) { typedef char pl_ok[(e) == (v) ? 1 : -1]; (void)sizeof(pl_ok); }
    NPIQ_PROJECT_LAYOUT_LIST(X)
#undef X
}

static const uint32_t pl_values[] = {
#define X(e, v) v,
    NPIQ_PROJECT_LAYOUT_LIST(X)
#undef X
};

uint32_t npiq_project_layout(void)
{
    uint32_t h = 2166136261u, i, k;
    (void)pl_checks;
    for (i = 0; i < (uint32_t)(sizeof pl_values / sizeof pl_values[0]); i++)
        for (k = 0; k < 4u; k++) {
            h ^= (pl_values[i] >> (8u * k)) & 0xFFu;
            h *= 16777619u;
        }
    return h;
}

uint32_t npiq_project_crc(uint32_t crc, const uint8_t *p, uint32_t n)
{
    uint32_t i, k;
    crc = ~crc;
    for (i = 0; i < n; i++) {
        crc ^= p[i];
        for (k = 0; k < 8u; k++)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

static void put16(uint8_t *b, uint32_t v)
{
    b[0] = (uint8_t)v;
    b[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *b, uint32_t v)
{
    put16(b, v);
    put16(b + 2, v >> 16);
}

static uint32_t get16(const uint8_t *b)
{
    return (uint32_t)b[0] | (uint32_t)b[1] << 8;
}

static uint32_t get32(const uint8_t *b)
{
    return get16(b) | get16(b + 2) << 16;
}

/* the writer: a running offset and CRC */
typedef struct {
    npiq_project_put put;
    void *ctx;
    uint32_t off, crc;
    int bad;
} pw_t;

static void pw(pw_t *w, const void *src, uint32_t n)
{
    if (w->bad)
        return;
    if (w->put(w->ctx, w->off, src, n) != 0) {
        w->bad = 1;
        return;
    }
    w->crc = npiq_project_crc(w->crc, (const uint8_t *)src, n);
    w->off += n;
}

static void pw_sect(pw_t *w, uint32_t tag, const void *src, uint32_t n)
{
    uint8_t h[NPIQ_PROJECT_SECT];
    put16(h, tag);
    put16(h + 2, 0u);
    put32(h + 4, n);
    pw(w, h, sizeof h);
    pw(w, src, n);
}

int npiq_project_encode(const npiq_project *in, npiq_project_put put, void *ctx, uint32_t *crc)
{
    pw_t w;
    uint8_t h[NPIQ_PROJECT_HEAD], m[NPIQ_PROJECT_MORPH_BYTES];
    w.put = put, w.ctx = ctx, w.off = 0, w.crc = 0, w.bad = 0;
    put32(h, NPIQ_PROJECT_MAGIC);
    put16(h + 4, NPIQ_PROJECT_MAJOR);
    put16(h + 6, NPIQ_PROJECT_MINOR);
    put16(h + 8, 4u);
    put16(h + 10, NPIQ_PROJECT_HEAD);
    put32(h + 12, npiq_project_layout());
    pw(&w, h, sizeof h);
    pw_sect(&w, NPIQ_PT_PATTERN, in->pat, (uint32_t)sizeof *in->pat);
    pw_sect(&w, NPIQ_PT_SCENE_A, in->a, (uint32_t)sizeof *in->a);
    pw_sect(&w, NPIQ_PT_SCENE_B, in->b, (uint32_t)sizeof *in->b);
    m[0] = (uint8_t)(in->morph > NPIQ_SCENE_MORPH_MAX ? NPIQ_SCENE_MORPH_MAX : in->morph);
    m[1] = m[2] = m[3] = 0;
    put32(m + 4, in->bpm100);
    pw_sect(&w, NPIQ_PT_MORPH, m, sizeof m);
    if (w.bad)
        return NPIQ_PE_WRITE;
    if (crc)
        *crc = w.crc;
    return (int)w.off;
}

uint32_t npiq_project_major(const uint8_t *p, uint32_t n)
{
    if (!p || n < NPIQ_PROJECT_HEAD || get32(p) != NPIQ_PROJECT_MAGIC)
        return 0;
    return get16(p + 4);
}

/* the sections found in one pass: each one's payload, or 0 */
typedef struct {
    const uint8_t *pat, *a, *b, *m;
    uint32_t na, nb, nm;
} found_t;

static int scan(const uint8_t *p, uint32_t n, found_t *f)
{
    uint32_t at, k, cnt, hb;
    const uint8_t *pat = 0;
    uint32_t npat = 0;
    f->pat = f->a = f->b = f->m = 0;
    f->na = f->nb = f->nm = 0;
    if (!p || n < NPIQ_PROJECT_HEAD)
        return NPIQ_PE_SHORT;
    if (get32(p) != NPIQ_PROJECT_MAGIC)
        return NPIQ_PE_MAGIC;
    if (get16(p + 4) > NPIQ_PROJECT_MAJOR)
        return NPIQ_PE_NEWER;
    if (get16(p + 4) != NPIQ_PROJECT_MAJOR)
        return NPIQ_PE_HEAD;                   /* (major 0: never written) */
    if (get32(p + 12) != npiq_project_layout())
        return NPIQ_PE_LAYOUT;
    cnt = get16(p + 8);
    hb = get16(p + 10);
    if (hb < NPIQ_PROJECT_HEAD || hb > n)
        return hb > n ? NPIQ_PE_SHORT : NPIQ_PE_HEAD;
    for (at = hb, k = 0; k < cnt; k++) {
        uint32_t tag, len;
        if (n - at < NPIQ_PROJECT_SECT)
            return NPIQ_PE_SHORT;
        tag = get16(p + at);
        len = get32(p + at + 4);
        at += NPIQ_PROJECT_SECT;
        if (len > n - at)
            return NPIQ_PE_SHORT;
        if (tag == NPIQ_PT_PATTERN && !pat)
            pat = p + at, npat = len;
        else if (tag == NPIQ_PT_SCENE_A && !f->a)
            f->a = p + at, f->na = len;
        else if (tag == NPIQ_PT_SCENE_B && !f->b)
            f->b = p + at, f->nb = len;
        else if (tag == NPIQ_PT_MORPH && !f->m)
            f->m = p + at, f->nm = len;
        at += len;                             /* unknown and repeated sections: skipped */
    }
    if (!pat || npat != (uint32_t)sizeof(npiq_pattern))
        return NPIQ_PE_PATTERN;
    f->pat = pat;
    return NPIQ_PE_OK;
}

static void copy_in(volatile void *dst, const uint8_t *src, uint32_t n)
{
    volatile uint8_t *d = dst;                 /* volatile: no memcpy call (the app links no libc of its own) */
    uint32_t i;
    for (i = 0; i < n; i++)
        d[i] = src[i];
}

static int scene_in(npiq_scene *s, const uint8_t *src, uint32_t n, const npiq_pattern *pat)
{
    if (!src || n != (uint32_t)sizeof *s) {
        npiq_scene_take(s, pat);               /* missing or another size: as at boot */
        return 0;
    }
    copy_in(s, src, n);
    return npiq_scene_sanitize(s);
}

int npiq_project_check(const uint8_t *p, uint32_t n)
{
    found_t f;
    return scan(p, n, &f);
}

int npiq_project_decode(const uint8_t *p, uint32_t n, npiq_project *out)
{
    found_t f;
    int rc = scan(p, n, &f), fixed;
    if (rc != NPIQ_PE_OK)
        return rc;
    copy_in(out->pat, f.pat, (uint32_t)sizeof *out->pat);
    fixed = npiq_pattern_sanitize(out->pat);
    fixed += scene_in(out->a, f.a, f.na, out->pat);
    fixed += scene_in(out->b, f.b, f.nb, out->pat);
    out->morph = 0;
    if (f.m && f.nm >= NPIQ_PROJECT_MORPH_BYTES) {
        uint32_t m = f.m[0], t = get32(f.m + 4);
        fixed += m > NPIQ_SCENE_MORPH_MAX;
        out->morph = m > NPIQ_SCENE_MORPH_MAX ? NPIQ_SCENE_MORPH_MAX : m;
        fixed += t < NPIQ_BPM100_MIN || t > NPIQ_BPM100_MAX;
        out->bpm100 = t < NPIQ_BPM100_MIN ? NPIQ_BPM100_MIN : (t > NPIQ_BPM100_MAX ? NPIQ_BPM100_MAX : t);
    }
    return fixed;
}
