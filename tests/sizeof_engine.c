/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - build helper, not part of core/: a symbol whose size is sizeof(npiq_engine), read with nm -S
 * on the target object (make target), and the budget checks compiled by the target compiler too. */
#include "../core/npiq.h"
#include "../core/budget.h"

/* C99 compile-time checks: a negative array size fails the build */
typedef char budget_cpu_fits[(NPIQ_CYC_ALLOCATED <= NPIQ_CYC_CEILING) ? 1 : -1];
typedef char budget_engine_fits[(sizeof(npiq_engine) <= NPIQ_RAM_ENGINE_MAX) ? 1 : -1];

const unsigned char npiq_engine_size_probe[sizeof(npiq_engine)] = { 0 };
