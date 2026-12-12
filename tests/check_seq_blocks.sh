#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - the "beat" and "rico" event logs, and the KIT audio of "beat", must not depend on block size
# (plans 03-01, 03-02).
#
#   tests/check_seq_blocks.sh SEQ_RENDER OUTDIR
set -u
R=$1
D=$2
for s in beat rico; do
    "$R" --scenario $s --seconds 20 --csv "$D/$s.csv" 2>/dev/null || exit 1
    for b in 1 7 1000 4096; do
        "$R" --scenario $s --seconds 20 --block "$b" --csv "$D/${s}_b.csv" 2>/dev/null || exit 1
        cmp -s "$D/${s}_b.csv" "$D/$s.csv" || { echo "FAIL seq_render $s --block $b differs"; exit 1; }
    done
    "$R" --scenario $s --seconds 20 --random-blocks --csv "$D/${s}_b.csv" 2>/dev/null || exit 1
    cmp -s "$D/${s}_b.csv" "$D/$s.csv" || { echo "FAIL seq_render $s --random-blocks differs"; exit 1; }
    n=$(($(wc -l < "$D/$s.csv") - 1))
    echo "seq_render block independence ok: $s, $n events, blocks 1 7 256 1000 4096 random"
done
# the KIT's audio for "beat" (plan 03-02): bit-identical whatever the block size
"$R" --scenario beat --seconds 10 --audio "$D/kit_a.wav" 2>/dev/null || exit 1
for b in 1 7 1000 4096; do
    "$R" --scenario beat --seconds 10 --block "$b" --audio "$D/kit_b.wav" 2>/dev/null || exit 1
    cmp -s "$D/kit_b.wav" "$D/kit_a.wav" || { echo "FAIL seq_render beat --audio --block $b differs"; exit 1; }
done
"$R" --scenario beat --seconds 10 --random-blocks --audio "$D/kit_b.wav" 2>/dev/null || exit 1
cmp -s "$D/kit_b.wav" "$D/kit_a.wav" || { echo "FAIL seq_render beat --audio --random-blocks differs"; exit 1; }
echo "kit audio block independence ok: beat, 10 s, blocks 1 7 256 1000 4096 random"
