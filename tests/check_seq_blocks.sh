#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - the "beat" scenario's event log must not depend on block size (plan 03-01).
#
#   tests/check_seq_blocks.sh SEQ_RENDER OUTDIR
set -u
R=$1
D=$2
"$R" --scenario beat --seconds 20 --csv "$D/beat.csv" || exit 1
for b in 1 7 1000 4096; do
    "$R" --scenario beat --seconds 20 --block "$b" --csv "$D/beat_b.csv" || exit 1
    cmp -s "$D/beat_b.csv" "$D/beat.csv" || { echo "FAIL seq_render beat --block $b differs"; exit 1; }
done
"$R" --scenario beat --seconds 20 --random-blocks --csv "$D/beat_b.csv" || exit 1
cmp -s "$D/beat_b.csv" "$D/beat.csv" || { echo "FAIL seq_render beat --random-blocks differs"; exit 1; }
n=$(($(wc -l < "$D/beat.csv") - 1))
echo "seq_render block independence ok: $n events, blocks 1 7 256 1000 4096 random"
