/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - build helper, not part of core/: a symbol whose size is sizeof(npiq_engine), read with nm -S
 * on the target object (make target). Input for the RAM budget of plan 02-02. */
#include "../core/npiq.h"

const unsigned char npiq_engine_size_probe[sizeof(npiq_engine)] = { 0 };
