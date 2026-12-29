#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - plan 08-01 (AC-20: each note's time within 1 ms of the host render). Compares the FM-1's MIDI out, captured
# live from its port or exported from Ableton as a .mid, with tools/device/midi_expect.py's list for npiq's M pattern.
#
#   python midi_timing.py capture --expect midi_expect.csv [--port NAME] [--bars 16] [--out capture.csv]
#       sends F0 7D 4E 50 4D F7 (M: the pattern, from its first step), records every note-on with the PC's
#       performance counter, then compares
#   python midi_timing.py compare --expect midi_expect.csv (--csv capture.csv | --mid ableton.mid)
#   python midi_timing.py selftest                       (synthetic data, no FM-1: run by make test-tools)
#
# Pairing: the notes of each (channel, note) in time order, the k-th with the k-th; a count that differs is a FAIL with
# the missing or extra notes listed, never a timing figure (audit M3). The device's notes after the last expected one
# (it plays on) are left out. One constant offset and one linear drift (the two crystals) are fitted and taken out;
# the residuals' max and 99th percentile are the result, PASS when the max is within 1 ms. The capture's own timestamp
# resolution (its smallest nonzero step) is printed: a figure below it means nothing. Sends only npiq's NP frames.
import argparse
import csv
import sys
import time

LIMIT_MS = 1.0
M_FRAME = [0xF0, 0x7D, 0x4E, 0x50, 0x4D, 0xF7]


def read_expect(path):
    rows = []
    with open(path) as f:
        for r in csv.reader(l for l in f if not l.startswith("#")):
            if r and r[0] != "ms":
                rows.append((float(r[0]), int(r[1]), int(r[2])))
    return rows


def read_capture_csv(path):
    rows = []
    with open(path) as f:
        for r in csv.reader(l for l in f if not l.startswith("#")):
            if r and r[0] != "ms":
                rows.append((float(r[0]), int(r[1]), int(r[2])))
    return rows


def read_mid(path):
    import mido
    rows, t = [], 0.0
    for msg in mido.MidiFile(path):          # iterating a MidiFile gives delta seconds through its tempo map
        t += msg.time
        if msg.type == "note_on" and msg.velocity > 0:
            rows.append((t * 1000.0, msg.channel + 1, msg.note))
    return rows


def fit(xs, ys):
    n = len(xs)
    mx, my = sum(xs) / n, sum(ys) / n
    sxx = sum((x - mx) ** 2 for x in xs)
    b = sum((x - mx) * (y - my) for x, y in zip(xs, ys)) / sxx if sxx else 1.0
    return my - b * mx, b


def compare(exp, dev):
    """(ok, report lines)"""
    out = []
    if not exp or not dev:
        return False, ["FAIL an empty list (expected %d, captured %d)" % (len(exp), len(dev))]
    dev = sorted(dev)
    off = dev[0][0] - min(e[0] for e in exp)
    last = max(e[0] for e in exp)
    dev = [d for d in dev if d[0] - off <= last + 50.0]          # the device plays on: its later loops left out
    keys = sorted({(c, n) for _, c, n in exp} | {(c, n) for _, c, n in dev})
    pairs, bad = [], []
    for k in keys:
        e = sorted(t for t, c, n in exp if (c, n) == k)
        d = sorted(t for t, c, n in dev if (c, n) == k)
        if len(e) != len(d):
            bad.append(f"  channel {k[0]} note {k[1]}: expected {len(e)}, captured {len(d)}")
            continue
        pairs += list(zip(e, d))
    if bad:
        return False, ["FAIL note counts differ (a lost or an extra note; no timing figure):"] + bad
    xs, ys = [p[0] for p in pairs], [p[1] for p in pairs]
    a, b = fit(xs, ys)
    res = sorted(abs(y - (a + b * x)) for x, y in zip(xs, ys))
    p99 = res[min(len(res) - 1, int(0.99 * len(res)))]
    steps = sorted({round(abs(y2 - y1), 6) for y1, y2 in zip(sorted(ys), sorted(ys)[1:])} - {0.0})
    resol = steps[0] if steps else 0.0
    ok = res[-1] <= LIMIT_MS
    out.append(f"notes {len(pairs)}; offset {a:.3f} ms; drift {(b - 1.0) * 1e6:+.1f} ppm")
    out.append(f"error after the fit: max {res[-1]:.3f} ms, p99 {p99:.3f} ms; capture resolution {resol:.3f} ms")
    out.append(("PASS" if ok else "FAIL") + f" AC-20: max {res[-1]:.3f} ms against {LIMIT_MS} ms")
    return ok, out


def find_port(names, want):
    for n in names:
        if want.lower() in n.lower():
            return n
    raise SystemExit(f"no MIDI port with '{want}' in its name: {names}")


def capture(args):
    import mido
    exp = read_expect(args.expect)
    span = max(e[0] for e in exp) / 1000.0 + 2.0
    inp = mido.open_input(find_port(mido.get_input_names(), args.port))
    outp = mido.open_output(find_port(mido.get_output_names(), args.port))
    assert M_FRAME[1:4] == [0x7D, 0x4E, 0x50]                     # only npiq's NP frames go out
    rows, t0 = [], None
    outp.send(mido.Message("sysex", data=M_FRAME[1:-1]))
    end = time.perf_counter() + span + 5.0
    while time.perf_counter() < end:
        for msg in inp.iter_pending():
            now = time.perf_counter() * 1000.0
            if msg.type == "start":
                t0 = now
            elif msg.type == "note_on" and msg.velocity > 0 and t0 is not None:
                rows.append((now - t0, msg.channel + 1, msg.note))
        time.sleep(0.0002)
    with open(args.out, "w", newline="") as f:
        f.write("# npiq_fw1 midi_timing capture; ms from the Start (FA) as the PC saw it\nms,channel,note\n")
        for r in rows:
            f.write(f"{r[0]:.4f},{r[1]},{r[2]}\n")
    print(f"captured {len(rows)} note-ons -> {args.out}")
    return rows


def selftest():
    exp = [(i * 31.25 + (3.0 if i % 3 else 0.0), 1 + i % 3, 36 + i % 5) for i in range(400)]
    ok, _ = compare(exp, [(t * 1.00002 + 12.0, c, n) for t, c, n in exp])
    assert ok, "an exact copy with an offset and 20 ppm drift must pass"
    shifted = list(exp)
    shifted[200] = (shifted[200][0] + 2.0, shifted[200][1], shifted[200][2])
    ok2, _ = compare(exp, shifted)
    assert not ok2, "one note 2 ms late must fail"
    ok3, rep = compare(exp, exp[:150] + exp[151:])
    assert not ok3 and "counts differ" in rep[0], "a lost note must fail as a count"
    ok4, _ = compare(exp, exp + [(t + 99999.0, c, n) for t, c, n in exp[:10]])
    assert ok4, "notes after the last expected one (the device plays on) are left out"
    print("midi_timing selftest ok: exact+drift passes, 2 ms fails, a lost note fails as a count, later loops ignored")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    sub = ap.add_subparsers(dest="cmd", required=True)
    c = sub.add_parser("capture")
    c.add_argument("--expect", required=True)
    c.add_argument("--port", default="npiq FW-1")
    c.add_argument("--out", default="capture.csv")
    m = sub.add_parser("compare")
    m.add_argument("--expect", required=True)
    g = m.add_mutually_exclusive_group(required=True)
    g.add_argument("--csv")
    g.add_argument("--mid")
    sub.add_parser("selftest")
    a = ap.parse_args()
    if a.cmd == "selftest":
        selftest()
        return 0
    exp = read_expect(a.expect)
    if a.cmd == "capture":
        dev = capture(a)
    else:
        dev = read_capture_csv(a.csv) if a.csv else read_mid(a.mid)
    ok, rep = compare(exp, dev)
    print("\n".join(rep))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
