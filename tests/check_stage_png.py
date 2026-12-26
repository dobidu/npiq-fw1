#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - check the STAGE PNGs from their pixels (plan 02-03: AC-13, AC-14 contrast, AC-18, reserved red).
#
#   python3 -I tests/check_stage_png.py DIR
#
# DIR holds SCENE.png and SCENE.txt (the text sidecar of host/ui_render --text) for basic, drag20, states,
# editing and rec (the STAGE), time-kit and time-fm (TIME, plan 03-06), time2-kit and time2-fm (TIME page 2, 03-07). The PNG is decoded here with zlib + struct, independently of the C writer. Colours are taken
# from HANDOFF 5.5.2 and expanded RGB888 -> RGB565 -> RGB888 the way the panel and the PNG show them. Positions
# that are measured (ZERO-LINE row, dot centres) are found in the pixels, not taken from the renderer.
import os
import struct
import sys
import zlib

W = H = 240
STAGE_SCENES = ("basic", "drag20", "states", "editing", "rec")
TIME_SCENES = ("time-kit", "time-fm")   # plan 03-06: the TIME screen, page 1
TIME2_SCENES = ("time2-kit", "time2-fm")   # plan 03-07: page 2, the RICOCHET figure
SCENES = STAGE_SCENES + TIME_SCENES + TIME2_SCENES
TAPE_SCENES = ("sound-tape", "sound-tape-glitch", "stage-tape", "time-tape")   # plan 06-04
# plan 05-06: the wear visual; the measure is checked pixel by pixel by ui_render --sweep (AC-15), here AC-14, the
# reserved red, AC-18's labels and data positions, and stage-clean = basic
WEAR_BASE = {"stage-wear50": "basic", "stage-wear100": "basic", "time-wear100": "time-kit", "pitch-wear100": "pitch-fm",
             "signal-p1-wear100": "signal-p1-wear", "stage-clean": "basic"}
WEAR_SCENES = ("stage-wear50", "stage-wear100", "time-wear100", "pitch-wear100", "signal-p1-wear100", "stage-clean")
LANE_X0, STEP_W = 48, 12


def c565(hexrgb):
    r, g, b = (hexrgb >> 16) & 0xFF, (hexrgb >> 8) & 0xFF, hexrgb & 0xFF
    r5, g6, b5 = r >> 3, g >> 2, b >> 3
    return ((r5 << 3) | (r5 >> 2), (g6 << 2) | (g6 >> 4), (b5 << 3) | (b5 >> 2))


KIT, GRID, RED, BLACK = c565(0xFF7A00), c565(0x3A3A3A), c565(0xFF2A2A), c565(0x000000)
FM, WHITE = c565(0x00E5FF), c565(0xFFFFFF)
TAPE = c565(0xC6FF00)
WHITE565 = 0xFFFF


def read_png(path):
    data = open(path, "rb").read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise SystemExit(f"{path}: not a PNG")
    pos, idat, w = 8, b"", None
    while pos < len(data):
        n, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + n]
        if zlib.crc32(kind + body) != struct.unpack(">I", data[pos + 8 + n:pos + 12 + n])[0]:
            raise SystemExit(f"{path}: bad CRC in {kind!r}")
        if kind == b"IHDR":
            w, h, depth, ctype = struct.unpack(">IIBB", body[:10])
            if (w, h, depth, ctype) != (W, H, 8, 2):
                raise SystemExit(f"{path}: {w}x{h} depth {depth} type {ctype}, expected 240x240 RGB8")
        elif kind == b"IDAT":
            idat += body
        elif kind != b"IEND":
            raise SystemExit(f"{path}: unexpected chunk {kind!r}")
        pos += 12 + n
    raw = zlib.decompress(idat)
    rows = []
    for y in range(H):
        line = raw[y * (W * 3 + 1):(y + 1) * (W * 3 + 1)]
        if line[0] != 0:
            raise SystemExit(f"{path}: filter {line[0]} on row {y}")
        rows.append([tuple(line[1 + 3 * x:4 + 3 * x]) for x in range(W)])
    return rows


def read_text(path):
    recs = []
    for line in open(path):
        x, y, w, h, size, bx1, clipped, missing, fg, bg = line.split()
        recs.append(dict(x=int(x), y=int(y), w=int(w), h=int(h), size=int(size), bx1=int(bx1),
                         fg=int(fg, 16), bg=int(bg, 16)))
    return recs


def rgb_of(v565):
    r5, g6, b5 = (v565 >> 11) & 31, (v565 >> 5) & 63, v565 & 31
    return ((r5 << 3) | (r5 >> 2), (g6 << 2) | (g6 >> 4), (b5 << 3) | (b5 >> 2))


def lum(c):
    def lin(v):
        s = v / 255
        return s / 12.92 if s <= 0.04045 else ((s + 0.055) / 1.055) ** 2.4
    return 0.2126 * lin(c[0]) + 0.7152 * lin(c[1]) + 0.0722 * lin(c[2])


def contrast(a, b):
    la, lb = sorted((lum(a), lum(b)), reverse=True)
    return (la + 0.05) / (lb + 0.05)


def zero_row(img, y0):
    counts = [sum(1 for x in range(LANE_X0, W) if img[y][x] == GRID) for y in range(y0, y0 + 40)]
    return y0 + counts.index(max(counts))


def dot_centre(img, y0, step, colour):
    """Centre row of the dot in a step column: rows with >= 3 pixels of the colour (the 1 px wire has one)."""
    xs = range(LANE_X0 + step * STEP_W, LANE_X0 + (step + 1) * STEP_W)
    rows = [y for y in range(y0, y0 + 40) if sum(1 for x in xs if img[y][x] == colour) >= 3]
    if not rows:
        return None
    return (rows[0] + rows[-1]) / 2


def main():
    if len(sys.argv) != 2:
        sys.exit("usage: check_stage_png.py DIR")
    d, fails = sys.argv[1], []
    img = {s: read_png(os.path.join(d, s + ".png")) for s in SCENES}
    txt = {s: read_text(os.path.join(d, s + ".txt")) for s in SCENES}

    # AC-13: snare 14 px (+-1) below the KIT ZERO-LINE, kick on it; LENS text in the LANE's corner
    z = zero_row(img["drag20"], 40)
    kick, snare = dot_centre(img["drag20"], 40, 0, KIT), dot_centre(img["drag20"], 40, 4, KIT)
    if kick is None or snare is None:
        fails.append(f"AC-13: dots not found (kick {kick}, snare {snare})")
    else:
        if kick != z:
            fails.append(f"AC-13: kick centre row {kick}, ZERO-LINE row {z}")
        if abs((snare - z) - 14) > 1:
            fails.append(f"AC-13: snare {snare - z:+} px from the ZERO-LINE, expected +14 +-1")
        print(f"AC-13: ZERO-LINE row {z} (from the grid pixels); kick {kick - z:+} px; snare {snare - z:+} px")
    lens = [r for r in txt["drag20"] if 40 <= r["y"] < 80 and r["x"] < LANE_X0 and r["y"] >= 60]
    if not lens:
        fails.append("AC-13: no LENS text in the KIT LANE's lower-left corner")

    # reserved red: only in rec
    for s in SCENES:
        n = sum(row.count(RED) for row in img[s])
        if (n > 0) != (s == "rec"):
            fails.append(f"red: {n} red pixels in {s}")
    print("red: only in rec (" + str(sum(row.count(RED) for row in img["rec"])) + " px)")

    # AC-14 from pixels: inside each text box, two colours; their contrast >= 7:1; fg is what the record says
    worst = 99.0
    for s in SCENES:
        for r in txt[s]:
            x1 = min(r["x"] + r["w"] - 1, r["bx1"])
            cols, ink_rows = {}, []
            for y in range(r["y"], r["y"] + r["h"]):
                for x in range(r["x"], x1 + 1):
                    c = img[s][y][x]
                    cols[c] = cols.get(c, 0) + 1
                    if c == rgb_of(r["fg"]):
                        ink_rows.append(y)
            if len(cols) != 2 or rgb_of(r["fg"]) not in cols or rgb_of(r["bg"]) not in cols:
                fails.append(f"AC-14 {s}: text at {r['x']},{r['y']} has colours {sorted(cols)}")
                continue
            a, b = list(cols)
            worst = min(worst, contrast(a, b))
            height = max(ink_rows) - min(ink_rows) + 1
            if r["size"] == 2 and height < 24:
                fails.append(f"AC-14 {s}: big text at {r['x']},{r['y']} is {height} px tall")
            if r["size"] == 1 and height > 12:
                fails.append(f"AC-14 {s}: label at {r['x']},{r['y']} is {height} px tall")
    if worst < 7.0:
        fails.append(f"AC-14: worst text contrast {worst:.2f}:1")
    big = [r for r in txt["editing"] if r["size"] == 2 and r["y"] < 40]
    if len(big) != 1:
        fails.append(f"AC-14: editing shows {len(big)} big values in the knob band")
    print(f"AC-14: worst text contrast {worst:.2f}:1 over {sum(len(t) for t in txt.values())} texts")

    # AC-18: grey levels; the four point states have four different masks; each LANE has its label
    def grey(c):
        return (299 * c[0] + 587 * c[1] + 114 * c[2]) // 1000
    gz = zero_row(img["states"], 40)
    gref = grey(KIT)
    masks = []
    for step in (0, 4, 8, 12):
        cx0 = LANE_X0 + step * STEP_W
        m = tuple(tuple(int(abs(grey(img["states"][y][x]) - gref) < 8) for x in range(cx0, cx0 + STEP_W))
                  for y in range(gz - 3, gz + 4))
        masks.append(m)
    if len(set(masks)) != 4:
        fails.append("AC-18: point states are not four different shapes in grey")
    for t, y0 in enumerate((40, 80, 120, 160)):
        if not [r for r in txt["states"] if y0 <= r["y"] < y0 + 20 and r["x"] < LANE_X0]:
            fails.append(f"AC-18: LANE {t} has no label")
    print("AC-18: four point states, four grey masks; four LANES labelled at fixed rows")

    # TIME (03-06 AC-2, AC-3): every band labelled at the left; the LENS text in exactly one band, the focus band
    # (time-kit: the snare, band 2; time-fm: the playhead's page, band 2); in time-fm the bands past the length
    # (3, 4) have no ruler tick and no data, only the ZERO-LINE
    for s, focus in (("time-kit", 1), ("time-fm", 1)):
        for t, y0 in enumerate((40, 80, 120, 160)):
            if not [r for r in txt[s] if y0 <= r["y"] < y0 + 20 and r["x"] < LANE_X0]:
                fails.append(f"TIME {s}: band {t + 1} has no label")
        lens_bands = [t for t, y0 in enumerate((40, 80, 120, 160))
                      if [r for r in txt[s] if y0 + 20 <= r["y"] < y0 + 40 and r["x"] < LANE_X0]]
        if lens_bands != [focus]:
            fails.append(f"TIME {s}: LENS text in bands {lens_bands}, expected [{focus}]")
    for t in (2, 3):
        y0 = 40 * (t + 1)
        z = zero_row(img["time-fm"], y0)
        lit = [(x, y) for y in range(y0, y0 + 40) for x in range(LANE_X0, W)
               if img["time-fm"][y][x] != BLACK and y != z]
        if lit:
            fails.append(f"TIME time-fm: band {t + 1} (past the length) has {len(lit)} px off the ZERO-LINE")
    print("TIME: bands labelled, LENS in the focus band only, pages past the length show the ZERO-LINE only")

    # TIME page 2 (03-07 AC-2, AC-3): the figure (bands 1-2) and the bars (band 4) in the voice's colour, the GRID grey
    # and white text only (no red: above); every text there white; the voice named at the left of band 1; the hit's
    # bar (x 47..49) is the full 30 px, at rows 167..196; band 3 is a LANE with the LENS text (its focus band)
    for s, colour in (("time2-kit", KIT), ("time2-fm", FM)):
        for y0 in (40, 80, 160):
            other = {img[s][y][x] for y in range(y0, y0 + 40) for x in range(W)} - {BLACK, colour, GRID, WHITE}
            if other:
                fails.append(f"TIME2 {s}: band {y0 // 40} has colours outside the voice's, grid and text: {sorted(other)}")
        for rec in txt[s]:
            if (40 <= rec["y"] < 120 or 160 <= rec["y"] < 200) and rec["fg"] != WHITE565:
                fails.append(f"TIME2 {s}: text at {rec['x']},{rec['y']} is {rec['fg']:04x}, not white")
        if not [rec for rec in txt[s] if 40 <= rec["y"] < 60 and rec["x"] < LANE_X0]:
            fails.append(f"TIME2 {s}: the voice is not named at the left of band 1")
        bar = [y for y in range(160, 200) if img[s][y][LANE_X0] == colour]
        if bar != list(range(167, 197)):
            fails.append(f"TIME2 {s}: the hit's bar covers rows {bar[:1]}..{bar[-1:]}, expected 167..196")
        if not [rec for rec in txt[s] if 140 <= rec["y"] < 160 and rec["x"] < LANE_X0]:
            fails.append(f"TIME2 {s}: band 3 has no LENS text (it is the focus LANE)")
        lit = sum(1 for y in range(40, 100) for x in range(LANE_X0, W) if img[s][y][x] == colour)
        if lit < 100:
            fails.append(f"TIME2 {s}: the figure has {lit} px of the voice's colour")
    print("TIME2: figure and bars in the voice's colour, text white, the hit's bar full, band 3 the focus LANE")

    # wear scenes (05-06): text untouched (AC-14), no red, every LANE labelled and its data inside its band (AC-18:
    # position is the redundant cue), stage-clean = basic
    wimg = {s: read_png(os.path.join(d, s + ".png")) for s in WEAR_SCENES}
    wtxt = {s: read_text(os.path.join(d, s + ".txt")) for s in WEAR_SCENES}
    for s in WEAR_SCENES:
        n = sum(row.count(RED) for row in wimg[s])
        if n:
            fails.append(f"red: {n} red pixels in {s}")
        base = read_png(os.path.join(d, WEAR_BASE[s] + ".png"))
        for r in wtxt[s]:   # AC-14 as on the WEAR 0 scene: every text box pixel identical to it
            x1 = min(r["x"] + r["w"] - 1, r["bx1"])
            if any(wimg[s][y][x] != base[y][x] for y in range(r["y"], min(r["y"] + r["h"], H))
                   for x in range(max(r["x"], 0), x1 + 1)):
                fails.append(f"AC-14 {s}: text at {r['x']},{r['y']} differs from {WEAR_BASE[s]}")
    for s in ("stage-wear50", "stage-wear100"):
        for t, y0 in enumerate((40, 80, 120, 160)):
            if not [r for r in wtxt[s] if y0 <= r["y"] < y0 + 20 and r["x"] < LANE_X0]:
                fails.append(f"AC-18 {s}: LANE {t} has no label")
            lit = sum(1 for y in range(y0, y0 + 40) for x in range(LANE_X0, W) if wimg[s][y][x] not in (BLACK, GRID))
            if not lit:
                fails.append(f"AC-18 {s}: LANE {t} shows no data in its band")
    if wimg["stage-clean"] != img["basic"]:
        fails.append("CLEAN SCREEN: stage-clean differs from basic")
    print("WEAR: no red, text intact, LANES labelled with data in their bands, stage-clean = basic")

    # the TAPE (06-04): red only in sound-tape (writing), on the write head (one column in bands 3-4) and the reel
    # pictogram; the figure and the wave in the TAPE's colour; time-tape's pages past the length have no data; in
    # stage-tape the dots stay solid shapes over a dithered wave (AC-18: the wave's pixels never touch each other)
    timg = {s: read_png(os.path.join(d, s + ".png")) for s in TAPE_SCENES}
    for s in TAPE_SCENES:
        red = [(x, y) for y in range(240) for x in range(240) if timg[s][y][x] == RED]
        if s != "sound-tape":
            if red:
                fails.append(f"TAPE: {len(red)} red pixels in {s}")
            continue
        cols = {x for x, y in red if 120 <= y < 200}
        reel = [(x, y) for x, y in red if 197 <= x < 208 and 215 <= y < 226]
        if len(cols) != 1 or not reel or len(red) != len(reel) + sum(1 for x, y in red if 120 <= y < 200):
            fails.append(f"TAPE: sound-tape red {len(red)} px, write head columns {sorted(cols)}, reel {len(reel)}")
    for s in ("sound-tape", "sound-tape-glitch"):
        fig = sum(1 for y in range(40, 120) for x in range(240) if timg[s][y][x] == TAPE)
        wave = sum(1 for y in range(120, 200) for x in range(LANE_X0, 240) if timg[s][y][x] == TAPE)
        if fig < 300 or wave < 1000:
            fails.append(f"TAPE: {s} figure {fig} px, wave {wave} px in the TAPE's colour")
    past = sum(1 for y in range(120, 200) for x in range(LANE_X0, 240) if timg["time-tape"][y][x] not in (BLACK, GRID))
    if past:
        fails.append(f"TAPE: time-tape pages past the length show {past} data px")
    st = timg["stage-tape"]
    lit = {(x, y) for y in range(160, 200) for x in range(LANE_X0, 240) if st[y][x] == TAPE}
    blocks = [(x, y) for (x, y) in lit if (x + 1, y) in lit and (x, y + 1) in lit and (x + 1, y + 1) in lit]
    centres = [LANE_X0 + s * STEP_W + STEP_W // 2 for s in range(16)]
    stray = [(x, y) for (x, y) in blocks if min(abs(x - c) for c in centres) > 6]
    dots = len({min(range(16), key=lambda s: abs(x - centres[s])) for (x, y) in blocks})
    single = sum(1 for (x, y) in lit if not any(n in lit for n in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1))))
    if dots < 14 or single < 300 or stray:
        fails.append(f"TAPE: stage-tape {dots} solid dots, {single} lone wave px, {len(stray)} solid blocks off the dots")
    print(f"TAPE: red only on sound-tape's write head and reel; figure and wave in the TAPE colour; pages past the "
          f"length empty; stage-tape {dots} solid dots, the wave {single} lone px with no solid block (AC-18)")

    for f in fails:
        print("FAIL " + f)
    if fails:
        sys.exit(1)
    print("stage png ok")


if __name__ == "__main__":
    main()
