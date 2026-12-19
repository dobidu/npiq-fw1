#!/usr/bin/env bash
# fm1emu.sh: fetch, build and run fm1-emu's fm1-live (https://github.com/joakimeriksson/fm1-emu, MIT)
# outside this repository, pinned to one commit. A hint only: nothing here gates a build or a
# plan, and nothing here touches the FM-1 (docs/EMULATOR.md).
#
#   tools/emu/fm1emu.sh fetch                    clone at the pin, cargo fetch --locked (network)
#   tools/emu/fm1emu.sh build                    cargo build --release --locked --offline, no network
#   tools/emu/fm1emu.sh run PACKAGE OUTDIR MS [KEYS]
#                                                run PACKAGE headless for MS ms of firmware time,
#                                                no network; frames, audio.raw, panel, flash and
#                                                run.txt into OUTDIR
#   tools/emu/fm1emu.sh bin                      print the fm1-live path (exit 2 if not built)
#
# Never used here: --usb (a virtual MIDI device on this machine), --remote (a socket), the live
# window, --fw (the firmware catalog) and tools/fetch_firmwares.mjs.
set -euo pipefail

FM1EMU_URL=https://github.com/joakimeriksson/fm1-emu
FM1EMU_COMMIT=6aa022580b3f264b58ff60a73896436c0775c5e8   # tag v0.6.0 (lightweight)
FM1EMU_LOCK_SHA256=6801cd6fb5561c58886657f3de101ab544efb3aaf816f98b1431ce8ac872e4a3   # its Cargo.lock
FM1EMU_DIR=${FM1EMU_DIR:-$HOME/npiq-private/tools/fm1-emu}
FM1EMU_TIMEOUT=${FM1EMU_TIMEOUT:-600}   # wall seconds for one run
BIN=$FM1EMU_DIR/target/release/fm1-live

die() { echo "fm1emu: $1" >&2; exit "${2:-1}"; }

check_tree() {
    [ -d "$FM1EMU_DIR/.git" ] || die "no checkout at $FM1EMU_DIR: run tools/emu/fm1emu.sh fetch" 2
    local head; head=$(git -C "$FM1EMU_DIR" rev-parse HEAD)
    [ "$head" = "$FM1EMU_COMMIT" ] || die "HEAD is $head, not the pin $FM1EMU_COMMIT: refusing"
    local lock; lock=$(sha256sum "$FM1EMU_DIR/Cargo.lock" | cut -d' ' -f1)
    [ "$lock" = "$FM1EMU_LOCK_SHA256" ] || die "Cargo.lock is $lock, not $FM1EMU_LOCK_SHA256: refusing"
    [ -z "$(git -C "$FM1EMU_DIR" status --porcelain --untracked-files=no)" ] || die "checkout has local changes: refusing"
}

# no network: a new user and network namespace with nothing but loopback
nonet() { unshare -rn "$@"; }

case "${1:-}" in
fetch)
    if [ ! -d "$FM1EMU_DIR/.git" ]; then
        mkdir -p "$(dirname "$FM1EMU_DIR")"
        git clone -q "$FM1EMU_URL" "$FM1EMU_DIR"
    fi
    git -C "$FM1EMU_DIR" -c advice.detachedHead=false checkout -q "$FM1EMU_COMMIT"
    check_tree
    (cd "$FM1EMU_DIR" && cargo fetch --locked)
    echo "fm1emu: $FM1EMU_DIR at $FM1EMU_COMMIT, dependencies fetched"
    ;;
build)
    check_tree
    (cd "$FM1EMU_DIR" && nonet cargo build --release --locked --offline -p fm1-live)
    echo "fm1emu: $BIN"
    sha256sum "$BIN"
    ;;
bin)
    [ -x "$BIN" ] || die "fm1-live not built: run tools/emu/fm1emu.sh fetch, then tools/emu/fm1emu.sh build" 2
    echo "$BIN"
    ;;
run)
    [ $# -ge 4 ] || die "usage: fm1emu.sh run PACKAGE OUTDIR MS [KEYS]" 2
    pkg=$(realpath "$2"); out=$3; ms=$4; keys=${5:-}
    [ -x "$BIN" ] || die "fm1-live not built: run tools/emu/fm1emu.sh build" 2
    [ -f "$pkg" ] || die "no package $pkg" 2
    check_tree
    rm -rf "$out"; mkdir -p "$out/work"; out=$(realpath "$out")
    # fm1-live writes work/panel.ppm under its working directory: run it in OUTDIR
    {
        echo "date: $(date -Iseconds)"
        echo "npiq HEAD: $(git rev-parse HEAD 2>/dev/null || echo unknown)$(git diff --quiet 2>/dev/null || echo ' (dirty)')"
        echo "package: $pkg"
        echo "package sha256: $(sha256sum "$pkg" | cut -d' ' -f1)"
        echo "fm1-live: $FM1EMU_COMMIT, sha256 $(sha256sum "$BIN" | cut -d' ' -f1)"
        echo "command: unshare -rn timeout $FM1EMU_TIMEOUT fm1-live --fwsc PACKAGE --shot $ms --record frames --lcd-only --flash flash.bin"
        echo "env: FM1_BENCH_KEYS=${keys:-<unset>} FM1_STRICT=${FM1_STRICT:-<unset>}"
        echo "timeout: $FM1EMU_TIMEOUT s"
    } > "$out/run.txt"
    t0=$(date +%s.%N)
    set +e
    (cd "$out" && env ${keys:+FM1_BENCH_KEYS="$keys"} unshare -rn timeout "$FM1EMU_TIMEOUT" \
        "$BIN" --fwsc "$pkg" --shot "$ms" --record frames --lcd-only --flash flash.bin) > "$out/log.txt" 2>&1
    rc=$?
    set -e
    t1=$(date +%s.%N)
    echo "exit: $rc" >> "$out/run.txt"
    echo "wall: $(echo "$t1 - $t0" | bc) s for $ms ms of firmware time" >> "$out/run.txt"
    cat "$out/run.txt"
    exit $rc
    ;;
*)
    sed -n '2,15p' "$0"; exit 2 ;;
esac
