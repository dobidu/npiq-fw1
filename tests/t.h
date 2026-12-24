/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - a minimal test runner: no dependency, plain C99. */
#ifndef NPIQ_T_H
#define NPIQ_T_H

#include <stdio.h>

static int t_failures;
static int t_checks;

#define T_CHECK(cond, ...)                                                   \
    do {                                                                     \
        t_checks++;                                                          \
        if (!(cond)) {                                                       \
            t_failures++;                                                    \
            fprintf(stderr, "FAIL %s:%d: %s: ", __FILE__, __LINE__, #cond);  \
            fprintf(stderr, __VA_ARGS__);                                    \
            fputc('\n', stderr);                                             \
        }                                                                    \
    } while (0)

#define T_RUN(fn)                                                            \
    do {                                                                     \
        int before_ = t_failures;                                            \
        fn();                                                                \
        printf("%s %s\n", t_failures == before_ ? "ok  " : "FAIL", #fn);     \
    } while (0)

/* The engine's size on this host may pass NPIQ_RAM_ENGINE_MAX by this much (plan 06-01): its pointers are 8 bytes on a
 * 64-bit host, 4 on the FM-1, with their alignment holes (24 648 B here against 24 532 B on the target). The line is
 * the target's: tests/sizeof_engine.c, compiled by the target compiler in make target, holds it there exactly. */
#define T_ENGINE_HOST_SLACK (sizeof(void *) > 4u ? 128u : 0u)

#define T_EXIT()                                                             \
    (printf("%d checks, %d failed\n", t_checks, t_failures), t_failures ? 1 : 0)

#endif
