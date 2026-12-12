/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the engine's state. Exposed so the caller can place it in static memory (no allocation
 * anywhere in core/); its fields are core/'s business, not the caller's. */
#ifndef NPIQ_ENGINE_H
#define NPIQ_ENGINE_H

#include <stdint.h>
#include "voice/probe.h"

typedef struct npiq_engine {
    npiq_probe probe;
} npiq_engine;

#endif
