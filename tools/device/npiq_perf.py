#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - plan 08-01: reads and drives the measuring build on an FM-1 over USB-MIDI. Sends two kinds of frame only:
# fm1-base's log ask (F0 7D 4C 47 F7: the app's readout, docs/APP.md "Measuring build") and npiq's NP commands
# (F0 7D 4E 50 cmd [level] F7). Never a clear, an install, a button, WiFi or Bluetooth frame (WHITELIST below).
#
#   python npiq_perf.py read                    one readout, printed, with the cycles a frame worked out
#   python npiq_perf.py reset                   zero the counters (R)
#   python npiq_perf.py worst N                 the worst case's level N, 1..4 (W N); SAVE refused while it holds
#   python npiq_perf.py demo                    the demo again (D): ends a measuring state
#   python npiq_perf.py midi                    the AC-20 pattern (M)
#   python npiq_perf.py log SECS [--every S] [--out FILE.csv]
#                                               a readout every S seconds (default 10) for SECS, one CSV row each,
#                                               the counters reset after each (audit S1: each row is its own window,
#                                               so the sum never saturates); default file under $HOME/npiq-private/perf/
#   python npiq_perf.py selftest LOG            parses a simulator "perf log" output (make test-tools); no FM-1
# Options: --port NAME (default: fm1ports finds the FM-1 by HELLO).
import csv
import os
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "platform", "fm1-base", "tools"))

LG = [0x7D, 0x4C, 0x47]
NP = [0x7D, 0x4E, 0x50]
WHITELIST = (tuple(LG), tuple(NP))
TICKS_PER_FRAME16 = 384.0          # cycles a frame = sixteenths of a tick * MHz / 384 (256 frames, 24 MHz ticks)
BUDGET = 8160                      # NPIQ_CYC budget line a frame at 360 MHz (docs/BUDGETS.md)


def parse(lines):
    """the 11 readout lines -> dict of name: number (or str for state/build)"""
    d = {}
    for l in lines:
        w = l.split()
        if l.startswith("npiq perf "):
            d["format"], d["build"] = int(w[2]), w[4]
        elif w[0] == "state":
            d["state"], d["khz"] = w[1], int(w[3])
        elif w[0] == "render":
            d["n"], d["mean"], d["max"] = int(w[2]), int(w[4]), int(w[6])
        elif w[0] in ("bins0", "bins4"):
            base = 0 if w[0] == "bins0" else 4
            for k, v in enumerate(w[1:]):
                d[f"bin{base + k}"] = int(v)
        elif w[0] == "nested":
            d["nested"], d["odd"], d["sat"] = int(w[1]), int(w[3]), int(w[5])
        elif w[0] == "audio":
            d["cpu"], d["xruns"] = int(w[2]), int(w[4])
        elif w[0] == "ui":
            d["bands"], d["bands_over"], d["pass_us"] = int(w[2]), int(w[4]), int(w[6])
        elif w[0] == "stack":
            d["stack_main"], d["stack_irq"] = int(w[2]), int(w[4])
        elif w[0] == "midi":
            d["midi_sent"], d["midi_late"] = int(w[2]), int(w[4])
        elif w[0] == "np":
            d["np_taken"], d["np_refused"] = int(w[2]), int(w[4])
    return d


class Dev:
    def __init__(self, port):
        import mido
        import fm1ports
        self.mido = mido
        self.inp, self.out, self.name = fm1ports.connect(port)

    def send(self, data):
        if tuple(data[:3]) not in WHITELIST:
            raise SystemExit(f"refused: a frame not in this tool's list ({data[:3]})")
        # (device session 2026-12-28: under W1 a send never came back and Ctrl+C could not stop it, the driver's call
        # being native; the send runs aside and the tool ends itself if it is not back in 3 s)
        th = threading.Thread(target=self.out.send, args=(self.mido.Message("sysex", data=data),), daemon=True)
        th.start()
        th.join(3.0)
        if th.is_alive():
            print("FAIL the MIDI send did not come back in 3 s (the FM-1 not taking USB-MIDI?); stopping", flush=True)
            os._exit(3)

    def readout(self):
        end = time.time() + 0.5            # the backlog dropped, for half a second at most (a flood never ends)
        for _ in self.inp.iter_pending():
            if time.time() > end:
                break
        self.send(LG)
        got, t = [], time.time()
        while time.time() - t < 2.0:
            for m in self.inp.iter_pending():
                if time.time() - t >= 2.0:
                    break
                if m.type == "sysex" and list(m.data[:3]) == LG:
                    f = bytes(m.data[3:]).decode("latin1", "replace")
                    if f == "end":
                        return got
                    got.append(f)
            time.sleep(0.01)
        return got


def show(lines):
    d = parse(lines)
    k = next((i for i, l in enumerate(lines) if l.startswith("npiq perf ")), 0)
    if k:
        print(f"(fm1-base's own {k} lines left out; npiq_perf.py read --all shows them)")
    for l in lines[k:] if "--all" not in sys.argv else lines:
        print(l)
    if "mean" in d:
        print(f"-> mean {d['mean']} cycles a frame ({100.0 * d['mean'] / BUDGET:.1f} % of {BUDGET}), "
              f"max {d['max']} ({100.0 * d['max'] / BUDGET:.1f} %)")
    return d


def default_out():
    d = os.path.join(os.path.expanduser("~"), "npiq-private", "perf")
    os.makedirs(d, exist_ok=True)
    return os.path.join(d, time.strftime("perf-%Y%m%d-%H%M%S.csv"))


def selftest(path):
    lines = [l[3:].rstrip("\n") for l in open(path) if l.startswith("LG ")]
    assert lines and len(lines) % 11 == 0, "a whole number of 11-line readouts"
    keys = None
    for k in range(0, len(lines), 11):
        d = parse(lines[k:k + 11])
        assert d["format"] == 1 and d["state"] in ("user", "w1", "w2", "w3", "w4", "demo", "midi"), d
        assert all(f"bin{i}" in d for i in range(8)) and "np_refused" in d, d
        keys = keys or sorted(d)
        assert sorted(d) == keys, "every readout gives the same fields"
    assert tuple(LG) in WHITELIST and tuple(NP) in WHITELIST and len(WHITELIST) == 2
    print(f"npiq_perf selftest ok: {len(lines) // 11} readouts parsed, {len(keys)} fields each; frames LG and NP only")


def main(argv):
    port = None
    if "--port" in argv:
        k = argv.index("--port")
        port = argv[k + 1]
        del argv[k:k + 2]
    if not argv:
        print(__doc__ if __doc__ else "see the file's head")
        return 2
    c = argv[0]
    if c == "selftest":
        selftest(argv[1])
        return 0
    dev = Dev(port)
    if c == "read":
        lines = dev.readout()
        if not any(l.startswith("npiq perf ") for l in lines):
            print("FAIL no readout in 2 s")
            os._exit(3)
        show(lines)
    elif c == "reset":
        dev.send(NP + [ord("R")])
    elif c == "worst" and len(argv) > 1 and argv[1] in "1234" and len(argv[1]) == 1:
        dev.send(NP + [ord("W"), int(argv[1])])
    elif c == "demo":
        dev.send(NP + [ord("D")])
    elif c == "midi":
        dev.send(NP + [ord("M")])
    elif c == "log" and len(argv) > 1:
        secs, every, out = float(argv[1]), 10.0, None
        if "--every" in argv:
            every = float(argv[argv.index("--every") + 1])
        if "--out" in argv:
            out = argv[argv.index("--out") + 1]
        out = out or default_out()
        end, rows = time.time() + secs, 0
        with open(out, "w", newline="") as f:
            w = None
            while time.time() < end:
                d = parse(dev.readout())
                dev.send(NP + [ord("R")])
                d["t"] = round(time.time(), 1)
                if w is None:
                    w = csv.DictWriter(f, fieldnames=["t"] + sorted(k for k in d if k != "t"))
                    w.writeheader()
                w.writerow(d)
                f.flush()
                rows += 1
                print(f"{rows}: {d.get('state')} mean {d.get('mean')} max {d.get('max')} cpu {d.get('cpu')} "
                      f"xruns {d.get('xruns')} late {d.get('midi_late')}")
                time.sleep(every)
        print(f"{rows} readouts -> {out}")
    else:
        print("unknown command; see the file's head")
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
