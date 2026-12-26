/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - a pattern or a SCENE read from outside (a project file, plan 07-02) made safe: every field into the
 * range its setter keeps, every index and count inside its array. UI side only (XIP); the render never calls these.
 * C99, no libc, no struct copy. docs/PROJECT-FORMAT.md, "Trusting a file". */
#ifndef NPIQ_SANITIZE_H
#define NPIQ_SANITIZE_H

#include <stdint.h>
#include "pattern.h"
#include "scene.h"

/* Every field of p into its range, in place. Returns how many fields changed: 0 for a pattern the app and the setters
 * could have made (then p is byte-identical), so a second call returns 0 (idempotent). Unused bytes (pads, locks past
 * nlocks) are zeroed and not counted. Steps: on and live 0/1, note 0..127, velocity 1..127, chance 0..100, cond_a
 * 0..cond_b, flags FILL|RICOCHET only (the kit mask takes any byte). Locks: nlocks <= 16, a lock on a step >= 64, of an unknown parameter or
 * repeating an earlier (step, parameter) is dropped (the rest keep their order); velocity locks 1..127. TRACK:
 * length 1..64, div < NPIQ_DIVS, JITTER and drop 0..100. KIT per instrument: JITTER and drop 0..100, RICOCHET and the
 * sound settings by their setters. The PITCH block by its setter with own 1 (own 0: each field within 0..its maximum, the
 * table and reference inside their arrays; the KIT's cents 0); the sound blocks' own and factory index, and their patch by
 * the setter with own 1 only (own 0: the patch is not read, and a boot pattern's zeroed patch stays as it is); the TAPE,
 * SIGNAL, master, FX and PUMP blocks by their setters. DRAG,
 * time locks and seeds take any value (the render holds them). */
int npiq_pattern_sanitize(npiq_pattern *p);

/* A SCENE's fields into their ranges, in place (as npiq_scene_take and _apply clamp them; version set, pad zeroed).
 * Returns how many fields changed (the version and pad not counted). */
int npiq_scene_sanitize(npiq_scene *s);

#endif
