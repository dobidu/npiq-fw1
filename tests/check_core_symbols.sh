#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - core/'s audio-path rules, checked on the object files (docs/CORE.md, plan 02-01 AC-4).
#
#   tests/check_core_symbols.sh NM OBJECT...
#
# Fails if any object refers to an allocator, I/O, threads, libm, the C library's mem* (core/ links no libc; a large
# struct copy or a clearing loop can turn into a memcpy/memset call), or double-precision soft-float helpers,
# or defines a writable global (nm types B b D d: core/ keeps all state in npiq_engine).
set -u

if [ $# -lt 2 ]; then
    echo "usage: $0 NM OBJECT..." >&2
    exit 2
fi
NM=$1
shift

# Undefined references that must never appear (whole names, anchored).
DENY='^(memcpy|memset|memmove|malloc|calloc|realloc|free|aligned_alloc|posix_memalign|printf|fprintf|sprintf|snprintf|puts|putchar|fputs|fputc|fopen|fclose|fread|fwrite|write|read|open|close|abort|exit|pthread_[A-Za-z0-9_]*|sinf|cosf|tanf|expf|exp2f|powf|logf|log2f|log10f|tanhf|sqrtf|sin|cos|tan|exp|exp2|pow|log|log2|log10|tanh|sqrt|__[a-z]*df[0-9]|__[a-z]*sfdf[0-9]|__[a-z]*dfsf[0-9])$'

status=0
for obj in "$@"; do
    syms=$("$NM" "$obj") || { echo "FAIL $obj: $NM failed"; status=1; continue; }
    bad_u=$(printf '%s\n' "$syms" | awk '$1 == "U" { print $2 }' | sed 's/^_\{0,1\}//' | grep -E "$DENY" || true)
    # also catch the leading-underscore spelling used by some toolchains
    bad_u2=$(printf '%s\n' "$syms" | awk '$1 == "U" { print $2 }' | grep -E "$DENY" || true)
    bad_d=$(printf '%s\n' "$syms" | awk 'NF >= 3 && ($2 == "B" || $2 == "b" || $2 == "D" || $2 == "d") { print $2 " " $3 }')
    if [ -n "$bad_u$bad_u2" ]; then
        echo "FAIL $obj: forbidden references:"; printf '%s\n%s\n' "$bad_u" "$bad_u2" | sort -u | sed '/^$/d; s/^/    /'
        status=1
    fi
    if [ -n "$bad_d" ]; then
        echo "FAIL $obj: writable globals:"; printf '%s\n' "$bad_d" | sed 's/^/    /'
        status=1
    fi
done
[ $status -eq 0 ] && echo "core symbols ok ($# objects, $NM)"
exit $status
