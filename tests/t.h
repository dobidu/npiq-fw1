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

#define T_EXIT()                                                             \
    (printf("%d checks, %d failed\n", t_checks, t_failures), t_failures ? 1 : 0)

#endif
