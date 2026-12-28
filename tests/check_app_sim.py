#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - check the npiq app's runs in fm1-base's host simulator (plan 02-04, docs/APP.md).
#
#   check_app_sim.py png SIM.png REF.png      the simulator's screen equals host/ui_render's, pixel for pixel (RGB565)
#   check_app_sim.py audio SIM.wav CORE.wav   the simulator's 16-bit WAV equals core/'s 24-bit render converted the way
#                                             fm1-base's simulator converts it (host/plat_host.c: float l = s / 8388608.0f;
#                                             (int16_t)(l * 32767.0f)), for every frame both have
#   check_app_sim.py controls DIR             the shots of app/npiq/tests/controls.txt: what each step must show
#   check_app_sim.py signal DIR               the shots of app/npiq/tests/signal.txt (plan 05-05)
#   check_app_sim.py steps DIR                the shots and lights of app/npiq/tests/steps.txt (plan 03-04): red only while a
#                                             step that is on is held; the locked snare's dot; the "leds" lines
#
# Plan 03-03: the boot screen is host/ui_render --scene demo (the demo pattern through app/npiq/live.c); the audio is
# npiq_render --instrument (the demo beat), which starts with PLAY in the simulator.
import importlib.util
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location("check_stage_png", os.path.join(HERE, "check_stage_png.py"))
csp = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(csp)



def leds_line(l):
    """a "leds" line without the dim pulse's " dim N ns" (plan 07-05: the dim layer breathes, so the pulse depends on
    the time; tests/check_leds.py checks it)"""
    t = l.split("leds: ", 1)[1].strip()
    return re.sub(r" dim \d+ ns$", "", t)

def to565(c):
    """Back to RGB565 from either 8-bit expansion (bit replication here, x * 255 / 31 in fm1-base's simulator)."""
    return (round(c[0] * 31 / 255), round(c[1] * 63 / 255), round(c[2] * 31 / 255))


def png(sim, ref):
    a, b = csp.read_png(sim), csp.read_png(ref)
    diff = [(x, y) for y in range(240) for x in range(240) if to565(a[y][x]) != to565(b[y][x])]
    if diff:
        sys.exit(f"FAIL png: {len(diff)} pixels differ, first at {diff[:4]}")
    print(f"png ok: {sim} = {ref} (57600 pixels, RGB565)")


def read_wav(path):
    d = open(path, "rb").read()
    if d[:4] != b"RIFF" or d[8:12] != b"WAVE":
        sys.exit(f"{path}: not a WAV")
    pos, fmt, data = 12, None, None
    while pos + 8 <= len(d):
        cid, n = d[pos:pos + 4], struct.unpack("<I", d[pos + 4:pos + 8])[0]
        if cid == b"fmt ":
            fmt = struct.unpack("<HHIIHH", d[pos + 8:pos + 24])
        elif cid == b"data":
            data = d[pos + 8:pos + 8 + n]
        pos += 8 + n + (n & 1)
    ch, bits = fmt[1], fmt[5]
    w = bits // 8
    samples = []
    for i in range(0, len(data) - w + 1, w):
        samples.append(int.from_bytes(data[i:i + w] + (b"\xff" if w == 3 and data[i + 2] & 0x80 else b"\x00") * (4 - w)
                                      if w == 3 else data[i:i + w], "little", signed=True))
    return ch, bits, samples


def f32(x):
    return struct.unpack("<f", struct.pack("<f", x))[0]


def sim16(s24):
    """fm1-base's conversion, in float32: s24 / 2^23 is exact; the product is rounded once to float32, then truncated."""
    v = f32(f32(float(s24) / 8388608.0) * 32767.0)
    return int(v)   # C's (int16_t) cast truncates toward zero


def audio(sim, core):
    sch, sbits, s = read_wav(sim)
    cch, cbits, c = read_wav(core)
    if (sch, sbits, cch, cbits) != (2, 16, 2, 24):
        sys.exit(f"FAIL audio: formats {sch} ch {sbits} bit and {cch} ch {cbits} bit, expected 2/16 and 2/24")
    # The simulator renders from its boot on; the recording starts with the script's "wav", whole blocks later. Find
    # that offset (a whole number of 256-frame blocks, at most 2 s), then compare every frame both have.
    off = None
    for blocks in range(0, 345):
        k = 2 * 256 * blocks
        if all(s[i] == sim16(c[i + k]) for i in range(4096)):
            off = k
            break
    if off is None:
        sys.exit("FAIL audio: the simulator's first 2048 frames match core/'s render at no block offset up to 2 s")
    n = min(len(s), len(c) - off)
    bad = [i for i in range(n) if s[i] != sim16(c[i + off])]
    if n < 2 * 44100 * 9:
        sys.exit(f"FAIL audio: only {n // 2} frames compared")
    if bad:
        i = bad[0]
        sys.exit(f"FAIL audio: {len(bad)} samples differ; first at frame {i // 2}: simulator {s[i]}, core {c[i + off]}")
    nz = sum(1 for v in s[:n] if v)
    print(f"audio ok: {n // 2} frames ({n // 2 / 44100:.2f} s) of the simulator = core/'s render from block {off // 512} on "
          f"(the blocks rendered before the recording began), {nz} non-zero samples")


def controls(d):
    fails = []
    kit_orange = csp.KIT
    kit_dim = (98, 48, 0)        # ui_dim(UI_C_KIT) as the panel shows it (RGB565 expanded)

    def white_in(img, x0, x1, y0, y1):
        return sum(1 for y in range(y0, y1) for x in range(x0, x1) if to565(img[y][x]) == (31, 63, 31))

    def rows_with(img, y0, step, colour, n=3):
        xs = range(csp.LANE_X0 + step * csp.STEP_W, csp.LANE_X0 + (step + 1) * csp.STEP_W)
        return [y - y0 for y in range(y0, y0 + 40) if sum(1 for x in xs if img[y][x] == colour) >= n]

    def cursor_cols(img, y0, colour):
        """Columns with a 1 px line of the LANE's colour at a step's left edge + 1, most of the band's height."""
        return [s for s in range(16) if sum(1 for y in range(y0 + 2, y0 + 38)
                                            if img[y][csp.LANE_X0 + s * csp.STEP_W + 1] == colour) >= 30]

    playing = csp.read_png(os.path.join(d, "playing.png"))
    if len(cursor_cols(playing, 40, kit_orange)) != 1:
        fails.append(f"playing.png: KIT cursor columns {cursor_cols(playing, 40, kit_orange)}, expected one")

    # DRAG +20 ms on the KIT (JITTER 0), LENS 25: step 8 holds the kick (+20 ms: 14 px) and the hat (-8 + 20 = +12 ms:
    # 8.6 -> 9 px); their 7 px dots span rows z + 6 .. z + 17
    drag = csp.read_png(os.path.join(d, "drag.png"))
    z = csp.zero_row(drag, 40) - 40
    r = rows_with(drag, 40, 8, kit_orange)
    if not r or (r[0] - z, r[-1] - z) != (6, 17):
        fails.append(f"drag.png: step 8's dots span rows {None if not r else (r[0] - z, r[-1] - z)} from the ZERO-LINE, "
                     f"expected (6, 17): kick at +14 px, hat at +9 px")
    if white_in(drag, 1, 59, 2, 26) < 150:
        fails.append("drag.png: no big value in KNOB 1's column")
    labels = csp.read_png(os.path.join(d, "labels.png"))
    if white_in(labels, 1, 59, 2, 12) > 0 or white_in(labels, 4, 40, 14, 26) == 0:
        fails.append("labels.png: KNOB 1's column is not back to its label")
    focus = csp.read_png(os.path.join(d, "focus.png"))
    bar = lambda img, y0: sum(1 for y in range(y0 + 4, y0 + 36) for x in (0, 1) if to565(img[y][x]) != (0, 0, 0))
    if bar(focus, 80) != 64 or bar(focus, 40) != 0:
        fails.append(f"focus.png: the focus bar is not on the FM LANE alone (fm {bar(focus, 80)}, kit {bar(focus, 40)} px)")
    if not rows_with(focus, 40, 0, kit_dim) or rows_with(focus, 40, 0, kit_orange):
        fails.append("focus.png: the KIT LANE is still at full brightness")
    if csp.zero_row(focus, 40) != 60:
        fails.append(f"focus.png: KIT ZERO-LINE at row {csp.zero_row(focus, 40)}")
    stopped = csp.read_png(os.path.join(d, "stopped.png"))
    for t, y0, col in ((0, 40, kit_dim), (1, 80, csp.c565(0x00E5FF))):
        if cursor_cols(stopped, y0, col):
            fails.append(f"stopped.png: LANE {t} still shows a cursor")
    for f in fails:
        print("FAIL " + f)
    if fails:
        sys.exit(1)
    print("controls ok: PLAY shows a KIT cursor; DRAG +20 ms moves the kick 14 px (hat 9 px) and shows +20 ms; the "
          "column returns to its label; SEL+SELECT moves the focus to FM; stopped: no cursor")


RED = (31, 10, 5)            # UI_C_RED (0xFF, 0x2A, 0x2A) in RGB565


def reds(img):
    return sum(1 for y in range(240) for x in range(240) if to565(img[y][x]) == RED)


def steps(d):
    fails = []
    kit_orange = csp.KIT
    held = ["held.png", "held_lock.png", "held_full.png"]
    clear = ["locked.png", "heldoff.png", "rec.png", "page2.png", "stage.png", "playing.png", "drag.png", "labels.png",
             "focus.png", "stopped.png"]
    for n in held:
        r = reds(csp.read_png(os.path.join(d, n)))
        if r < 50:
            fails.append(f"{n}: a step is held, {r} red pixels (expected the padlock and KNOB 1-2's column)")
        img = csp.read_png(os.path.join(d, n))
        if sum(1 for y in range(0, 40) for x in range(120, 240) if to565(img[y][x]) == RED):
            fails.append(f"{n}: red in KNOB 3-4's columns")
    for n in clear:
        r = reds(csp.read_png(os.path.join(d, n)))
        if r:
            fails.append(f"{n}: {r} red pixels with no step held (AC-23: red is reserved)")

    # the snare on step 4 locked +15 ms on its DRAG +15 ms: 30 ms, past LENS 25's reach -> the full 18 px; the kick
    # on 4 at the lock alone (15 ms: 11 px), the hat at -8 + 15 = 7 ms (5 px). Step 12's snare: its DRAG alone (11 px);
    # step 8's kick on the ZERO-LINE. A 7 px dot spans its row +-3; at the full reach it is cut at the band's last row
    # (ZERO-LINE + 19).
    img = csp.read_png(os.path.join(d, "locked.png"))
    z = csp.zero_row(img, 40)
    xs = lambda s: range(csp.LANE_X0 + s * csp.STEP_W, csp.LANE_X0 + (s + 1) * csp.STEP_W)
    rows = lambda s: [y - z for y in range(40, 80) if sum(1 for x in xs(s) if img[y][x] == kit_orange) >= 3]
    for s, lo, hi in ((4, 2, 19), (12, -9, 14), (8, -9, 3)):
        r = rows(s)
        if not r or (r[0], r[-1]) != (lo, hi):
            fails.append(f"locked.png: step {s}'s dots span rows {None if not r else (r[0], r[-1])} from the ZERO-LINE, "
                         f"expected ({lo}, {hi})")

    # the "leds" lines, in the script's order (boot, KEYS, the snare's steps playing, the clap's ten steps stopped). KEYS
    # on the KIT, stopped: white keys 1-8 dim (plan 03-05, keys_leds; in 03-04 KEYS lit nothing)
    want = ["buttons SEQ | white +...+...+...+... black #+++....#.+",
            "buttons | white ++++++++........ black ...........",
            "buttons SEQ PLAY | white +...+#..+...+... black #+++....#.+",
            "buttons SEQ | white ++++++++++..+... black #+++....#.+"]
    got = [leds_line(l) for l in open(os.path.join(d, "steps.log")) if "leds: " in l]
    if got != want:
        fails.append(f"steps.log leds lines {got}, expected {want}")
    for f in fails:
        print("FAIL " + f)
    if fails:
        sys.exit(1)
    print("steps ok: red only in the held shots (padlock, KNOB 1-2); the locked snare on 4 at the reach, 12 at its "
          "DRAG, 8 on the ZERO-LINE; the leds lines match")


def keys(d):
    """KEYS (plan 03-05): red only in the rec pictogram's box (status band, x 70-82) while armed; none in the other
    shots; the clap recorded on step 6, 51.7 ms late (its lock), drawn at the LENS's reach below the ZERO-LINE with the
    step's hat (-8 + 51.7 ms, also past the reach); the "leds" lines"""
    fails = []
    for n, armed in (("keys_leds.png", 0), ("armed.png", 1), ("recorded.png", 1), ("disarmed.png", 0)):
        img = csp.read_png(os.path.join(d, n))
        box = sum(1 for y in range(200, 240) for x in range(70, 83) if to565(img[y][x]) == RED)
        rest = reds(img) - box
        if rest:
            fails.append(f"{n}: {rest} red pixels outside the rec pictogram")
        if armed and box < 40:
            fails.append(f"{n}: armed, {box} red pixels in the rec pictogram (expected the disc)")
        if not armed and box:
            fails.append(f"{n}: not armed, {box} red pixels in the rec pictogram")
    img = csp.read_png(os.path.join(d, "recorded.png"))
    z = csp.zero_row(img, 40)
    xs = lambda s: range(csp.LANE_X0 + s * csp.STEP_W, csp.LANE_X0 + (s + 1) * csp.STEP_W)
    rows = lambda s: [y - z for y in range(40, 80) if sum(1 for x in xs(s) if img[y][x] == csp.KIT) >= 3]
    for s, lo, hi in ((6, 15, 19), (5, -9, -3)):
        r = rows(s)
        if not r or (r[0], r[-1]) != (lo, hi):
            fails.append(f"recorded.png: step {s}'s dots span rows {None if not r else (r[0], r[-1])} from the "
                         f"ZERO-LINE, expected ({lo}, {hi})")
    # stopped, KIT focus: white keys 1-8 dim; playing and armed (REC lit), the same keys (the playhead's key mid, shown
    # as the dim keys' "+" when it is one of them)
    want = ["buttons | white ++++++++........ black ...........",
            "buttons PLAY REC | white ++++++++........ black ..........."]
    got = [leds_line(l) for l in open(os.path.join(d, "keys.log")) if "leds: " in l]
    if got != want:
        fails.append(f"keys.log leds lines {got}, expected {want}")
    for f in fails:
        print("FAIL " + f)
    if fails:
        sys.exit(1)
    print("keys ok: red only in the rec pictogram while armed; the recorded clap on step 6 at the reach; the leds lines "
          "match")


def time(d):
    """TIME (plan 03-06): no red in any shot; the STAGE after an ENV / HOME round trip equal to the one before, pixel
    for pixel; each TIME shot has a label in every band and the LENS text in the focus band only; FM's pages past its
    length show the ZERO-LINE only; the STAGE after the instrument edits differs in the KIT LANE only; ENV lit in TIME"""
    fails = []
    WHITE = (255, 255, 255)
    shots = ("t_stage0.png", "t_kit_stopped.png", "t_stage1.png", "t_kit_playing.png", "t_kit_edited.png",
             "t_stage_after.png", "t_fm.png")
    img = {n: csp.read_png(os.path.join(d, n)) for n in shots}
    for n in shots:
        if reds(img[n]):
            fails.append(f"{n}: {reds(img[n])} red pixels")
    if img["t_stage0.png"] != img["t_stage1.png"]:
        diff = sum(1 for y in range(240) for x in range(240) if img["t_stage0.png"][y][x] != img["t_stage1.png"][y][x])
        fails.append(f"t_stage1.png: the STAGE after ENV / HOME differs from before in {diff} pixels")

    def white(im, y0, y1):
        return sum(1 for y in range(y0, y1) for x in range(0, csp.LANE_X0 - 4) if im[y][x] == WHITE)
    for n, focus in (("t_kit_stopped.png", 0), ("t_kit_playing.png", 0), ("t_kit_edited.png", 2), ("t_fm.png", 1)):
        for b in range(4):
            y0 = 40 * (b + 1)
            if not white(img[n], y0 + 4, y0 + 16):
                fails.append(f"{n}: band {b + 1} has no label")
            lens = white(img[n], y0 + 24, y0 + 36) > 0
            if lens != (b == focus):
                fails.append(f"{n}: band {b + 1} LENS text {'present' if lens else 'missing'} (focus band {focus + 1})")
    for b in (2, 3):
        y0 = 40 * (b + 1)
        z = csp.zero_row(img["t_fm.png"], y0)
        lit = sum(1 for y in range(y0, y0 + 40) for x in range(csp.LANE_X0, 240)
                  if img["t_fm.png"][y][x] != (0, 0, 0) and y != z)
        if lit:
            fails.append(f"t_fm.png: band {b + 1} (past the length) has {lit} px off the ZERO-LINE")
    kit_band = lambda im: [row[csp.LANE_X0:] for row in im[40:80]]
    if kit_band(img["t_stage_after.png"]) == kit_band(img["t_stage1.png"]):
        fails.append("t_stage_after.png: the KIT LANE did not change after the snare's chance and the hat's JITTER")
    got = [l.split("leds: ", 1)[1].strip() for l in open(os.path.join(d, "time.log")) if "leds: " in l]
    if len(got) != 2 or not got[0].startswith("buttons ENV ") or "ENV" in got[1].split("|")[0]:
        fails.append(f"time.log leds lines {got}: ENV lit in TIME, not after HOME")
    for f in fails:
        print("FAIL " + f)
    if fails:
        sys.exit(1)
    print("time ok: no red; the STAGE equal after ENV / HOME; labels in every band, the LENS in the focus band; FM's "
          "pages past the length empty; the STAGE's KIT LANE follows the instrument edits; ENV lit in TIME")


def time2(d):
    """TIME page 2 (plan 03-07): no red but in the held shot (KNOB 1-2's labels and the padlock only); page 1 equal
    after a page 2 visit and the STAGE equal after ENV / HOME, pixel for pixel; every page-2 shot labels the four knobs
    and draws the voice's figure in bands 1-2 in its colour; the filled ball (the marker) while playing, none stopped;
    "inv" at the left of FM's figure only; ENV lit in TIME, not after HOME"""
    fails = []
    WHITE, KITC, FMC = (255, 255, 255), csp.c565(0xFF7A00), csp.c565(0x00E5FF)
    shots = ("t2_stage0.png", "t2_page1a.png", "t2_kit.png", "t2_page1b.png", "t2_stage1.png", "t2_mark.png",
             "t2_stopped.png", "t2_fm.png", "t2_held.png")
    # every pixel back to RGB565: the simulator expands x * 255 / 31, check_stage_png's colours by bit replication
    img = {n: [[to565(c) for c in row] for row in csp.read_png(os.path.join(d, n))] for n in shots}
    WHITE, KITC, FMC, RED = (to565(WHITE), to565(KITC), to565(FMC), to565(csp.RED))
    for n in shots:
        red = [(x, y) for y in range(240) for x in range(240) if img[n][y][x] == RED]
        if n != "t2_held.png" and red:
            fails.append(f"{n}: {len(red)} red pixels")
        if n == "t2_held.png":
            if not red:
                fails.append("t2_held.png: no red (KNOB 1-2 of a held step)")
            stray = [(x, y) for x, y in red if not (y < 40 and x < 120) and not y >= 200]
            if stray:
                fails.append(f"t2_held.png: red outside KNOB 1-2 and the status band: {stray[:4]}")
    for a, b in (("t2_page1a.png", "t2_page1b.png"), ("t2_stage0.png", "t2_stage1.png")):
        if img[a] != img[b]:
            diff = sum(1 for y in range(240) for x in range(240) if img[a][y][x] != img[b][y][x])
            fails.append(f"{b}: differs from {a} in {diff} pixels")

    def filled(im, colour):
        # the marker: a ball filled solid, centred on the balls' row (UI_FIG_BASE - UI_FIG_BALL - 1 = 99)
        return sum(1 for x in range(csp.LANE_X0 - 1, 239)
                   if all(im[y][xx] == colour for y in range(98, 101) for xx in range(x - 1, x + 2)))
    for n, colour, mark in (("t2_kit.png", KITC, 0), ("t2_mark.png", KITC, 1), ("t2_stopped.png", KITC, 0),
                            ("t2_fm.png", FMC, 0)):
        im = img[n]
        for k in range(4):
            if not any(im[y][x] == WHITE for y in range(10, 30) for x in range(60 * k, 60 * k + 56)):
                fails.append(f"{n}: KNOB {k + 1} has no label")
        lit = sum(1 for y in range(40, 100) for x in range(csp.LANE_X0, 240) if im[y][x] == colour)
        if lit < 100:
            fails.append(f"{n}: the figure has {lit} px of the voice's colour")
        f = filled(im, colour)
        if (f > 0) != bool(mark):
            fails.append(f"{n}: {f} filled-ball columns, expected {'some' if mark else 'none'}")
        inv = any(im[y][x] == WHITE for y in range(60, 72) for x in range(4, csp.LANE_X0 - 4))
        if inv != (n == "t2_fm.png"):
            fails.append(f"{n}: inv text {'present' if inv else 'missing'}")
    log = open(os.path.join(d, "time2.log")).read().splitlines()
    got = [l.split("leds: ", 1)[1].strip() for l in log if "leds: " in l]
    if len(got) != 2 or not got[0].startswith("buttons ENV ") or "ENV" in got[1].split("|")[0]:
        fails.append(f"time2.log leds lines {got}: ENV lit on page 2, not after HOME")

    # AC-5 in the sound: the click alone; onsets by check_onsets.py's detector (samples over a threshold), a new onset
    # after 20 ms under it; each ball's first gap (hit to first bounce) against the figure's last fig_gap1, within 1 ms
    spec = importlib.util.spec_from_file_location("check_onsets", os.path.join(HERE, "check_onsets.py"))
    con = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(con)
    fig = [int(l.split("==")[1].split(",")[0]) for l in log if "ok fig_gap1 ==" in l]
    nch, bits, smp = read_wav(os.path.join(d, "t2_click.wav"))
    mono = [max(abs(v) for v in smp[i:i + nch]) for i in range(0, len(smp) - nch + 1, nch)]
    over = con.onsets(mono, max(mono) // 8) if mono and max(mono) > 0 else []
    ons = [x for k, x in enumerate(over) if k == 0 or x - over[k - 1] > 882]
    fs = 24_000_000 / 544
    firsts = [(ons[k + 1] - ons[k]) * 1000 / fs for k in range(len(ons) - 1)
              if (k == 0 or ons[k] - ons[k - 1] > 0.5 * fs) and ons[k + 1] - ons[k] < 0.15 * fs]
    if not fig or len(firsts) < 2:
        fails.append(f"t2_click.wav: {len(ons)} onsets, {len(firsts)} balls found, figure gap {fig[-1:]}")
    else:
        want = fig[-1] / 10
        bad = [g for g in firsts if abs(g - want) > 1.0]
        if bad:
            fails.append(f"t2_click.wav: first gaps {[round(g, 2) for g in firsts]} ms, the figure {want} ms")
        print(f"time2: {len(firsts)} balls in t2_click.wav, first gaps {[round(g, 2) for g in firsts]} ms; the figure "
              f"{want} ms")
    for f in fails:
        print("FAIL " + f)
    if fails:
        sys.exit(1)
    print("time2 ok: red only in the held shot's KNOB 1-2 and padlock; page 1 and the STAGE equal after the round "
          "trips; knob labels and the voice's figure on page 2; the marker filled only while playing; inv on FM; "
          "ENV lit in TIME")


def pitch(d, ref):
    """PITCH (plan 04-07): no red; band 1 (the TUNING: just, reference C, FM) equal to host/ui_render's pitch-fm scene,
    pixel for pixel; the four knob columns labelled on FM and CLOUD; the CLOUD's page 2 draws the DRIFT figure in its
    colour in bands 1-2; on the KIT nothing right of the labels in bands 1, 3 and 4 and no knob label"""
    fails = []
    WHITE, FMC, CLC = (to565((255, 255, 255)), to565(csp.c565(0x00E5FF)), to565(csp.c565(0xFF2BD6)))
    RED = to565(csp.RED)
    shots = ("pitch_patch.png", "pitch_fm.png", "pitch_fm_play.png", "pitch2_fm.png", "pitch_cloud.png",
             "pitch2_cloud.png", "pitch_kit.png", "pitch_stage.png")
    img = {n: [[to565(c) for c in row] for row in csp.read_png(os.path.join(d, n))] for n in shots}
    refimg = [[to565(c) for c in row] for row in csp.read_png(ref)]
    for n in shots:
        red = sum(1 for y in range(240) for x in range(240) if img[n][y][x] == RED)
        if red:
            fails.append(f"{n}: {red} red pixels")
    diff = sum(1 for y in range(40, 80) for x in range(240) if img["pitch_fm.png"][y][x] != refimg[y][x])
    if diff:
        fails.append(f"pitch_fm.png: band 1 (the TUNING) differs from the pitch-fm scene in {diff} pixels")
    for n in ("pitch_patch.png", "pitch_fm.png", "pitch2_fm.png", "pitch_cloud.png", "pitch2_cloud.png"):
        for k in range(4):
            if not any(img[n][y][x] == WHITE for y in range(2, 14) for x in range(60 * k, 60 * k + 56)):
                fails.append(f"{n}: KNOB {k + 1} has no label")
    lit = sum(1 for y in range(40, 120) for x in range(csp.LANE_X0, 240) if img["pitch2_cloud.png"][y][x] == CLC)
    if lit < 60:
        fails.append(f"pitch2_cloud.png: the DRIFT figure has {lit} px of the CLOUD's colour")
    kit = img["pitch_kit.png"]          # (page 2 when shot: the one label in band 1)
    ink = [sum(1 for y in range(40 * b, 40 * b + 40) for x in range(csp.LANE_X0 if b else 0, 240)
               if kit[y][x] != kit[0][239]) for b in range(5)]
    if ink[0] or sum(1 for n in ink[1:] if n) != 1:
        fails.append(f"pitch_kit.png: ink per band 0-4 {ink}: want the knob row empty and one label")
    for f in fails:
        print("FAIL " + f)
    if fails:
        sys.exit(1)
    print("pitch ok: no red; band 1 equal to the pitch-fm scene; knob labels on FM and CLOUD; the DRIFT figure on page "
          "2; the KIT empty")


def sound(d, ref):
    """SOUND (plan 04-08): no red; bands 0-4 of the first shot (FM page 1 on the KEYS factory patch, marked) equal to
    host/ui_render's sound-keys scene, pixel for pixel; the four knob columns labelled on FM pages 1 and 2 and CLOUD page
    1; each figure in its TRACK's colour in bands 1-2 and value rows in bands 3-4; on the KIT the knob row empty and
    one label"""
    fails = []
    WHITE, FMC, CLC = (to565((255, 255, 255)), to565(csp.c565(0x00E5FF)), to565(csp.c565(0xFF2BD6)))
    RED = to565(csp.RED)
    shots = ("sound_patch.png", "sound_fm.png", "sound2_fm.png", "sound_cloud.png", "sound2_cloud.png",
             "sound_kit.png", "sound_stage.png")
    img = {n: [[to565(c) for c in row] for row in csp.read_png(os.path.join(d, n))] for n in shots}
    refimg = [[to565(c) for c in row] for row in csp.read_png(ref)]
    for n in shots:
        red = sum(1 for y in range(240) for x in range(240) if img[n][y][x] == RED)
        if red:
            fails.append(f"{n}: {red} red pixels")
    diff = sum(1 for y in range(0, 200) for x in range(240) if img["sound_patch.png"][y][x] != refimg[y][x])
    if diff:
        fails.append(f"sound_patch.png: bands 0-4 differ from the sound-keys scene in {diff} pixels")
    for n in ("sound_patch.png", "sound_fm.png", "sound2_fm.png", "sound_cloud.png", "sound2_cloud.png"):
        cols = 3 if n == "sound2_fm.png" else 4    # (shot after SEL's release: page 2's four envelope knobs)
        for k in range(cols):
            if not any(img[n][y][x] == WHITE for y in range(2, 14) for x in range(60 * k, 60 * k + 56)):
                fails.append(f"{n}: KNOB {k + 1} has no label")
        c = CLC if "cloud" in n else FMC
        lit = sum(1 for y in range(40, 120) for x in range(48, 240) if img[n][y][x] == c)
        if lit < 40:
            fails.append(f"{n}: the figure has {lit} px of its TRACK's colour")
        rows = sum(1 for y in range(120, 200) for x in range(240) if img[n][y][x] == WHITE)
        if rows < 200:
            fails.append(f"{n}: the value rows have {rows} white px")
    kit = img["sound_kit.png"]
    ink = [sum(1 for y in range(40 * b, 40 * b + 40) for x in range(240) if kit[y][x] != kit[0][239]) for b in range(5)]
    if ink[0] or sum(1 for n in ink[1:] if n) != 1 or not ink[2]:
        fails.append(f"sound_kit.png: ink per band 0-4 {ink}: want the knob row empty and one label in band 2")
    for f in fails:
        print("FAIL " + f)
    if fails:
        sys.exit(1)
    print("sound ok: no red; the KEYS page equal to the sound-keys scene; knob labels; each figure in its TRACK's "
          "colour with its value rows; the KIT empty")


def signal(d):
    """SIGNAL (plan 05-05): no red; four knob labels on both pages; on page 1 stopped (signal_p1.png) the ZERO-LINE
    whole in GRID on row 80 (the residual flat: no other ink in bands 1-2 past the LENS text); playing with WEAR
    (signal_wear.png) the PUMP curve in the focus TRACK's colour in band 3; on page 2 (signal_p2.png) the piston and
    the envelope in the TRACK's colour in bands 1-2"""
    fails = []
    WHITE, RED, GRID, BLACK = to565((255, 255, 255)), to565(csp.RED), to565(csp.GRID), to565(csp.BLACK)
    KIT, FMC = to565(csp.KIT), to565(csp.c565(0x00E5FF))
    shots = ("signal_p1.png", "signal_p2.png", "signal_wear.png")
    img = {n: [[to565(c) for c in row] for row in csp.read_png(os.path.join(d, n))] for n in shots}
    for n in shots:
        red = sum(1 for y in range(240) for x in range(240) if img[n][y][x] == RED)
        if red:
            fails.append(f"{n}: {red} red pixels")
        for k in range(4):
            if not any(img[n][y][x] == WHITE for y in range(2, 14) for x in range(60 * k, 60 * k + 56)):
                fails.append(f"{n}: KNOB {k + 1} has no label")
    p1 = img["signal_p1.png"]
    zero = sum(1 for x in range(48, 240) if p1[80][x] == GRID)
    if zero != 192:
        fails.append(f"signal_p1.png: the ZERO-LINE has {zero} of 192 GRID px on row 80")
    ink = sum(1 for y in range(44, 120) for x in range(48, 240) if y != 80 and p1[y][x] != BLACK)
    if ink:
        fails.append(f"signal_p1.png: {ink} px off the ZERO-LINE stopped (the residual is not flat)")
    curve = sum(1 for y in range(120, 160) for x in range(48, 240) if img["signal_wear.png"][y][x] == FMC)
    if curve < 400:
        fails.append(f"signal_wear.png: the PUMP curve has {curve} px of FM's colour in band 3")
    fig = sum(1 for y in range(40, 120) for x in range(48, 240) if img["signal_p2.png"][y][x] == KIT)
    if fig < 60:
        fails.append(f"signal_p2.png: the PUMP figure has {fig} px of the KIT's colour")
    for f in fails:
        print("FAIL " + f)
    if fails:
        sys.exit(1)
    print(f"signal ok: no red; knob labels; the ZERO-LINE whole and flat stopped; the PUMP curve ({curve} px) and the "
          f"figure ({fig} px) in their TRACK's colour")


def wear_ui(d):
    """the wear visual (plan 05-06): no red in any shot; stopped, the CLEAN SCREEN shot equals the WEAR 0 shot; the
    WEAR 100 shot keeps every measure pixel of the WEAR 0 shot (any pixel not black and not in the data set: the four
    TRACK colours and their 40 % dims) and wears some data"""
    fails = []
    RED, BLACK = to565(csp.RED), to565(csp.BLACK)

    def dim(c):   # ui_dim on (r5, g6, b5)
        return (c[0] * 2 // 5, c[1] * 2 // 5, c[2] * 2 // 5)

    full = [to565(csp.c565(h)) for h in (0xFF7A00, 0x00E5FF, 0xFF2BD6, 0xC6FF00)]
    data = set(full) | {dim(c) for c in full}
    shots = ("wu_stage_w0.png", "wu_stage_w100.png", "wu_stage_clean.png", "wu_stage_play100.png",
             "wu_time100.png", "wu_pitch100.png", "wu_signal100.png")
    img = {n: [[to565(c) for c in row] for row in csp.read_png(os.path.join(d, n))] for n in shots}
    for n in shots:
        red = sum(row.count(RED) for row in img[n])
        if red:
            fails.append(f"{n}: {red} red pixels")
    w0, w100 = img["wu_stage_w0.png"], img["wu_stage_w100.png"]
    if img["wu_stage_clean.png"] != w0:
        fails.append("wu_stage_clean.png differs from wu_stage_w0.png (CLEAN SCREEN is the WEAR 0 screen)")
    melted = sum(1 for y in range(240) for x in range(240)
                 if w0[y][x] != BLACK and w0[y][x] not in data and w100[y][x] != w0[y][x])
    if melted:
        fails.append(f"wu_stage_w100.png: {melted} measure pixels differ from WEAR 0 (AC-15)")
    worn = sum(1 for y in range(40, 200) for x in range(240) if w100[y][x] != w0[y][x])
    if worn < 50:
        fails.append(f"wu_stage_w100.png: only {worn} px worn")
    for f in fails:
        print("FAIL " + f)
    if fails:
        sys.exit(1)
    print(f"wear_ui ok: no red; CLEAN SCREEN = WEAR 0; at WEAR 100 the measure identical, {worn} data px worn")


def tape(d):
    """plan 06-04 (audit S5): the TAPE's SOUND page in the app. Shots taken while the TAPE writes allow red only on the
    rec and TAPE reel pictograms (band 5's boxes) and the write head (one column in bands 3-4), and show all three;
    the others show no red; the figure (bands 1-2) and the wave (bands 3-4) are in the TAPE's colour."""
    fails = []
    tape_c = to565(csp.c565(0xC6FF00))
    rec_box, reel_box = (71, 215, 11, 11), (197, 215, 11, 11)

    def inside(b, x, y):
        return b[0] <= x < b[0] + b[2] and b[1] <= y < b[1] + b[3]
    img = csp.read_png(os.path.join(d, "tape_writing.png"))
    red = [(x, y) for y in range(240) for x in range(240) if to565(img[y][x]) == RED]
    cols = {x for x, y in red if 120 <= y < 200}
    stray = [(x, y) for x, y in red if not inside(rec_box, x, y) and not inside(reel_box, x, y)
             and not (120 <= y < 200)]
    if stray or len(cols) != 1 or not any(inside(rec_box, x, y) for x, y in red) \
            or not any(inside(reel_box, x, y) for x, y in red):
        fails.append(f"tape_writing.png: red {len(red)} px, write head columns {sorted(cols)}, {len(stray)} stray")
    for n in ("tape_sound.png", "tape_snd2.png"):
        r = reds(csp.read_png(os.path.join(d, n)))
        if r:
            fails.append(f"{n}: {r} red pixels with the TAPE not writing (AC-23)")
    img = csp.read_png(os.path.join(d, "tape_snd2.png"))
    fig = sum(1 for y in range(40, 120) for x in range(240) if to565(img[y][x]) == tape_c)
    wave = sum(1 for y in range(120, 200) for x in range(48, 240) if to565(img[y][x]) == tape_c)
    if fig < 200 or wave < 20:
        fails.append(f"tape_snd2.png: the figure {fig} px, the wave {wave} px in the TAPE's colour")
    for f in fails:
        print("FAIL " + f)
    if fails:
        sys.exit(1)
    print(f"tape ok: red while writing only on the rec and reel pictograms and the write head (x {sorted(cols)}); "
          f"none otherwise; the figure {fig} px and the wave {wave} px in the TAPE's colour")


def same(a_path, b_path, min_s="5.5", differ=None):
    """plan 07-06 AC-3: two recordings of the simulator, each from its first non-zero sample (the recordings may start
    a block apart), equal sample for sample over their common length, at least min_s seconds of it. With differ: a
    third recording (another tempo) that must NOT be equal: the comparison bites."""
    def from_sound(p):
        ch, bits, s = read_wav(p)
        i = next((k for k, v in enumerate(s) if v), len(s))
        return ch, s[i - i % ch:]
    ca, a = from_sound(a_path)
    cb, b = from_sound(b_path)
    n = min(len(a), len(b))
    if ca != cb or n < float(min_s) * 44100 * ca:
        sys.exit(f"FAIL same: {n // max(ca, 1)} common frames (want {min_s} s) or channels {ca} / {cb}")
    if a[:n] != b[:n]:
        k = next(i for i in range(n) if a[i] != b[i])
        sys.exit(f"FAIL same: {a_path} and {b_path} differ at sample {k} of {n}")
    if differ:
        cc, c = from_sound(differ)
        m = min(n, len(c))
        if c[:m] == a[:m]:
            sys.exit(f"FAIL same: {differ} equals {a_path}: the comparison does not tell tempos apart")
    print(f"same ok: {a_path} = {b_path} over {n // ca} frames from the first sound" +
          (f"; {differ} differs" if differ else ""))


def main():
    if len(sys.argv) in (4, 5) and sys.argv[1] == "same":
        same(sys.argv[2], sys.argv[3], differ=sys.argv[4] if len(sys.argv) == 5 else None)
    elif len(sys.argv) == 3 and sys.argv[1] == "tape":
        tape(sys.argv[2])
    elif len(sys.argv) == 4 and sys.argv[1] == "png":
        png(sys.argv[2], sys.argv[3])
    elif len(sys.argv) == 4 and sys.argv[1] == "audio":
        audio(sys.argv[2], sys.argv[3])
    elif len(sys.argv) == 3 and sys.argv[1] == "controls":
        controls(sys.argv[2])
    elif len(sys.argv) == 3 and sys.argv[1] == "steps":
        steps(sys.argv[2])
    elif len(sys.argv) == 3 and sys.argv[1] == "keys":
        keys(sys.argv[2])
    elif len(sys.argv) == 3 and sys.argv[1] == "time":
        time(sys.argv[2])
    elif len(sys.argv) == 3 and sys.argv[1] == "time2":
        time2(sys.argv[2])
    elif len(sys.argv) == 4 and sys.argv[1] == "pitch":
        pitch(sys.argv[2], sys.argv[3])
    elif len(sys.argv) == 4 and sys.argv[1] == "sound":
        sound(sys.argv[2], sys.argv[3])
    elif len(sys.argv) == 3 and sys.argv[1] == "signal":
        signal(sys.argv[2])
    elif len(sys.argv) == 3 and sys.argv[1] == "wear_ui":
        wear_ui(sys.argv[2])
    else:
        sys.exit("usage: check_app_sim.py same A.wav B.wav [OTHER.wav] | png SIM REF | audio SIM.wav CORE.wav | controls DIR | steps DIR | keys DIR | time DIR | time2 DIR | pitch DIR REF.png | sound DIR REF.png | signal DIR | wear_ui DIR | tape DIR")


if __name__ == "__main__":
    main()
