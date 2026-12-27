# SPDX-License-Identifier: GPL-3.0-only
"""npiq FW-1 - the lights over a host run (plan 07-05 AC-5, docs/UI.md "Lights").

Reads the simulator's LED log (app/npiq/tests/leds.txt, "ledlog 1": a line a frame
"led MS DIM_NS BUTTONS_LIT KEYS_BRIGHT KEYS_MID KEYS_DIM EVENT PLAYHEAD PENDING") and checks:

  - the breath: the dim pulse spans 800 .. 3 200 ns, a step at most one table step from frame to frame, its lows
    4 000 ms apart (a frame's slack);
  - three states: a key is off, dim, mid or bright, never two at once (mid and bright never ride the breath: they are
    not in the dim layer);
  - nothing blinks faster than 1 Hz: no LED changes three times within 900 ms except in a frame with an input
    (a button, a key, an encoder; audit M3), a beat (the focus playhead moved: the step cursor, the KEYS playhead),
    or a save that starts or stops waiting;
  - SAVE pending blinks at 1 Hz: its changes 500 ms apart (a frame's slack).

    python3 tests/check_leds.py LOG              the checks above (exit 1 on a failure)
    python3 tests/check_leds.py --negative LOG   the checks must fail on two altered copies of LOG: SAVE pending at
                                                 2 Hz, and a black key blinking at 2 Hz with no input (exit 1 if
                                                 either passes)
"""
import sys

B_SAVE = 7            # app.c's button order: FX SEL ENV LFO EDIT GLO HOME SAVE ...
NB = 12               # the buttons (plat.h NB)
KEYS = 27
STEP_MAX = 118        # the breath table's largest step (app/npiq/layers.c), ns
SLACK = 34            # two frames of the simulator's main loop (15.9 ms), ms


def load(path):
    rows = []
    for line in open(path):
        w = line.split()
        if w and w[0] == "led":
            rows.append([int(x) for x in w[1:10]])
    return rows


def check(rows, say=print):
    fails = []
    if len(rows) < 600:
        return [f"only {len(rows)} frames logged"]
    dims = [r[1] for r in rows]
    lo, hi = min(dims), max(dims)
    if lo != 800 or hi != 3200:
        fails.append(f"breath spans {lo} .. {hi} ns, not 800 .. 3200")
    step = max(abs(dims[i] - dims[i - 1]) for i in range(1, len(dims)))
    if step > STEP_MAX:
        fails.append(f"breath steps {step} ns in a frame (at most {STEP_MAX})")
    lows = [rows[i][0] for i in range(1, len(rows)) if dims[i] == 800 and dims[i - 1] != 800]
    gaps = [b - a for a, b in zip(lows, lows[1:])]
    if not gaps or any(abs(g - 4000) > SLACK for g in gaps):
        fails.append(f"breath lows {gaps} ms apart, not 4000")
    both = sum(1 for r in rows if (r[3] & r[4]) or (r[3] & r[5]) or (r[4] & r[5]))
    if both:
        fails.append(f"{both} frames with a key in two states")
    # levels: a button lit (2) or dim (1); a key bright (3), mid (2), dim (1), off (0)
    def level(r, j):
        if j < NB:
            return 2 if r[2] >> j & 1 else 1
        k = j - NB
        return 3 if r[3] >> k & 1 else 2 if r[4] >> k & 1 else 1 if r[5] >> k & 1 else 0
    blinks, exempt = [], 0
    for j in range(NB + KEYS):
        changes = []
        for i in range(1, len(rows)):
            if level(rows[i], j) == level(rows[i - 1], j):
                continue
            if rows[i][6] or rows[i][7] != rows[i - 1][7] or rows[i][8] != rows[i - 1][8]:
                exempt += 1
                continue
            changes.append(rows[i][0])
        for a, c in zip(changes, changes[2:]):
            if c - a < 900:
                blinks.append(f"{'button' if j < NB else 'key'} {j if j < NB else j - NB} at {a} ms")
                break
    if blinks:
        fails.append("faster than 1 Hz: " + ", ".join(blinks[:6]))
    save = []
    for i in range(1, len(rows)):
        if rows[i][8] and rows[i - 1][8] and (rows[i][2] ^ rows[i - 1][2]) >> B_SAVE & 1:
            save.append(rows[i][0])
    sgaps = [b - a for a, b in zip(save, save[1:])]
    if len(sgaps) < 2 or any(abs(g - 500) > SLACK for g in sgaps):
        fails.append(f"SAVE pending changes {sgaps} ms apart, not 500")
    say(f"leds: {len(rows)} frames, breath {lo}..{hi} ns, largest step {step} ns, lows {gaps} ms apart; "
        f"SAVE pending {len(save)} changes {min(sgaps) if sgaps else 0}..{max(sgaps) if sgaps else 0} ms apart; "
        f"{exempt} changes at an input, a beat or a save's start or end")
    return fails


def main():
    neg = sys.argv[1] == "--negative"
    rows = load(sys.argv[-1])
    if not neg:
        f = check(rows)
        for x in f:
            print("FAIL " + x)
        print("check_leds ok" if not f else "check_leds FAILED")
        sys.exit(1 if f else 0)
    quiet = lambda *a: None
    a = [list(r) for r in rows]           # SAVE pending at 2 Hz (as before plan 07-05)
    for r in a:
        if r[8]:
            r[2] = (r[2] & ~(1 << B_SAVE)) | ((r[0] // 250 & 1) << B_SAVE)
    b = [list(r) for r in rows]           # a black key (PIT: plat key 15) blinking at 2 Hz, no input
    for r in b[100:400]:
        r[5] = (r[5] & ~(1 << 15)) | ((r[0] // 250 & 1) << 15)
        r[3] &= ~(1 << 15)
        r[4] &= ~(1 << 15)
        r[6] = 0
    fa, fb = check(a, quiet), check(b, quiet)
    print(f"negative: SAVE at 2 Hz {'fails' if fa else 'PASSES'} ({fa[0] if fa else ''}); "
          f"a key at 2 Hz {'fails' if fb else 'PASSES'} ({fb[0] if fb else ''})")
    sys.exit(0 if fa and fb else 1)


if __name__ == "__main__":
    main()
