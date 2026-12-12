#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - check the npiq app's runs in fm1-base's host simulator (plan 02-04, docs/APP.md).
#
#   check_app_sim.py png SIM.png REF.png      the simulator's screen equals host/ui_render's, pixel for pixel (RGB565)
#   check_app_sim.py audio SIM.wav CORE.wav   the simulator's 16-bit WAV equals core/'s 24-bit render converted the way
#                                             fm1-base's simulator converts it (host/plat_host.c: float l = s / 8388608.0f;
#                                             (int16_t)(l * 32767.0f)), for every frame both have
#   check_app_sim.py controls DIR             the shots of app/npiq/tests/controls.txt: what each step must show
import importlib.util
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location("check_stage_png", os.path.join(HERE, "check_stage_png.py"))
csp = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(csp)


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

    def white_in(img, x0, x1, y0, y1):
        return sum(1 for y in range(y0, y1) for x in range(x0, x1) if to565(img[y][x]) == (31, 63, 31))

    drag = csp.read_png(os.path.join(d, "drag.png"))
    z = csp.zero_row(drag, 40)
    dots = [csp.dot_centre(drag, 40, s, kit_orange) for s in (0, 4, 8, 12)]
    if any(v is None or v - z != 14 for v in dots):
        fails.append(f"drag.png: KIT dots at {[None if v is None else v - z for v in dots]} px, expected +14 (DRAG 20 ms, LENS 25)")
    if white_in(drag, 1, 59, 2, 26) < 150:
        fails.append("drag.png: no big value in KNOB 1's column")
    labels = csp.read_png(os.path.join(d, "labels.png"))
    if white_in(labels, 1, 59, 2, 12) > 0 or white_in(labels, 4, 40, 14, 26) == 0:
        fails.append("labels.png: KNOB 1's column is not back to its label")
    focus = csp.read_png(os.path.join(d, "focus.png"))
    bar = lambda img, y0: sum(1 for y in range(y0 + 4, y0 + 36) for x in (0, 1) if to565(img[y][x]) != (0, 0, 0))
    if bar(focus, 80) != 64 or bar(focus, 40) != 0:
        fails.append(f"focus.png: the focus bar is not on the FM LANE alone (fm {bar(focus, 80)}, kit {bar(focus, 40)} px)")
    zf = csp.zero_row(focus, 40)
    if csp.dot_centre(focus, 40, 0, csp.c565(0x662F00)) is None and csp.dot_centre(focus, 40, 0, kit_orange) is not None:
        fails.append("focus.png: the KIT LANE is still at full brightness")
    if zf != 60:
        fails.append(f"focus.png: KIT ZERO-LINE at row {zf}")
    for f in fails:
        print("FAIL " + f)
    if fails:
        sys.exit(1)
    print("controls ok: DRAG moves the KIT dots +14 px and shows +20 ms; the column returns to its label; SEL+SELECT moves the focus to FM")


def main():
    if len(sys.argv) == 4 and sys.argv[1] == "png":
        png(sys.argv[2], sys.argv[3])
    elif len(sys.argv) == 4 and sys.argv[1] == "audio":
        audio(sys.argv[2], sys.argv[3])
    elif len(sys.argv) == 3 and sys.argv[1] == "controls":
        controls(sys.argv[2])
    else:
        sys.exit("usage: check_app_sim.py png SIM REF | audio SIM.wav CORE.wav | controls DIR")


if __name__ == "__main__":
    main()
