# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - the USB route's hand-over at the master (plan 07-04 AC-8, docs/TAPE.md "Source").
#   python3 -I tests/check_usb_route.py sine OUT_DIR    writes OUT_DIR/sine1k.wav (1 kHz, -12 dBFS, stereo, 8 s)
#   python3 -I tests/check_usb_route.py check OUT_DIR   reads OUT_DIR/usbroute.wav (app/npiq/tests/usbroute.txt)
# The check: the level of the bus part (the computer after the app), the usb part (TRACK 4's monitor) and the bus
# part again, each within 0.1 dB of the input at MASTER 4096; no 32-frame window below half the sine's peak after
# the first 0.3 s (no dip, no gap); the largest 2nd difference anywhere within 1.5 x the steady sine's own.
import math
import struct
import sys
import wave

FS = 44100
AMP = 0.25                                 # -12 dBFS


def write_sine(path):
    w = wave.open(path, "wb")
    w.setnchannels(2)
    w.setsampwidth(2)
    w.setframerate(FS)
    fr = bytearray()
    for i in range(FS * 8):
        v = int(AMP * 32767 * math.sin(2 * math.pi * 1000 * i / FS))
        fr += struct.pack("<hh", v, v)
    w.writeframes(bytes(fr))
    w.close()


def check(path):
    w = wave.open(path)
    n, fs, ch = w.getnframes(), w.getframerate(), w.getnchannels()
    x = struct.unpack("<%dh" % (n * ch), w.readframes(n))
    w.close()
    if ch != 2 or n < int(4.4 * fs):
        print(f"FAIL {path}: {ch} channels, {n / fs:.2f} s (2 and at least 4.4 s expected)")
        return 1
    bad = 0
    want = 20 * math.log10(AMP / math.sqrt(2))
    for k, side in ((0, "L"), (1, "R")):
        s = x[k::2]

        def rms(a, b):
            seg = s[int(a * fs):int(b * fs)]
            return 20 * math.log10(math.sqrt(sum(v * v for v in seg) / len(seg)) / 32768 + 1e-12)
        parts = [("bus", rms(0.3, 1.4)), ("usb", rms(1.8, 2.9)), ("bus again", rms(3.3, 4.4))]
        for name, db in parts:
            off = db - want
            ok = abs(off) <= 0.1
            bad += not ok
            print(f"{'  ok' if ok else 'FAIL'} {side} {name}: {db:.2f} dBFS ({off:+.2f} dB against the input)")
        half = int(AMP * 32767 / 2)
        dips = [j for j in range(int(0.3 * fs), n - 32, 32) if max(abs(v) for v in s[j:j + 32]) < half]
        d2 = [abs(s[i] - 2 * s[i - 1] + s[i - 2]) for i in range(int(0.3 * fs), n)]
        steady = max(abs(s[i] - 2 * s[i - 1] + s[i - 2]) for i in range(int(0.5 * fs), int(1.0 * fs)))
        ok = not dips and max(d2) <= 1.5 * steady
        bad += not ok
        print(f"{'  ok' if ok else 'FAIL'} {side} hand-overs: {len(dips)} dips; 2nd difference {max(d2)} at most, "
              f"the steady sine's {steady}")
    return 1 if bad else 0


def main():
    if len(sys.argv) != 3 or sys.argv[1] not in ("sine", "check"):
        print(__doc__ or "usage: check_usb_route.py sine|check OUT_DIR")
        return 2
    if sys.argv[1] == "sine":
        write_sine(sys.argv[2] + "/sine1k.wav")
        return 0
    return check(sys.argv[2] + "/usbroute.wav")


if __name__ == "__main__":
    sys.exit(main())
