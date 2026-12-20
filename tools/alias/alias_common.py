# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - shared measurement for the phase 4 aliasing audit (plan 04-09, docs/ALIASING.md). Host only (numpy).
#
# The 04-02 / 04-04 scripts keep their own copies of these steps, so their reports stay identical. This module uses
# the same steps: Blackman-Harris window, bins within 6 of a harmonic are harmonic, the rest of the band is alias.
# It adds three things:
#   - several fundamentals at once (two detuned oscillators);
#   - a harmonic band that widens with the pitch's movement inside the frame;
#   - the alias levels in dBFS as well as relative to the fundamental.
import numpy as np

FS = 24e6 / 544
SAR_MIN, AMAX_MAX, NOTE_MAX = 60.0, -70.0, 96   # the threshold, fixed before measuring (04-04, 04-09)


def f0_of(note, cents=0.0):
    return 440.0 * 2.0 ** ((note - 69) / 12.0 + cents / 1200.0)


def bh(n):
    a = [0.35875, 0.48829, 0.14128, 0.01168]
    t = 2 * np.pi * np.arange(n) / n
    return a[0] - a[1] * np.cos(t) + a[2] * np.cos(2 * t) - a[3] * np.cos(3 * t)


def fold(f, fs=FS):
    """The frequency a component at f (Hz, any value) is heard at after sampling at fs."""
    return np.abs(((np.asarray(f) + fs / 2) % fs) - fs / 2)


def measure(x, f0s, lo=20.0, hi=16000.0, half=6, spans=None, partials=None):
    """SAR and alias levels of one frame x (len = the FFT size).

    f0s: the fundamentals (Hz). Every k f0 below Nyquist is harmonic, with `half` bins either side. spans: for each
    fundamental, the lowest and highest f0 inside the frame (Hz). When given, harmonic k covers k lo .. k hi.
    partials: instead of harmonics, an explicit list of the sound's own partials (Hz; an inharmonic FM patch, a
    detuned carrier): those within `half` bins are not alias, and levels are relative to the strongest of them.
    Returns a dict with these keys:
      sar     harmonic over non-harmonic power in [lo, hi], dB
      amax    the largest non-harmonic bin in [lo, hi], dB relative to the fundamental
      amaxf   the same over [lo, Nyquist]
      a2k     the largest non-harmonic bin below 2 kHz, dB relative to the fundamental
      a2kfs   the same in dBFS (a full-scale sine = 0 dBFS)
      fa      the frequency of the largest non-harmonic bin in [lo, hi], Hz
    """
    n = len(x)
    w = bh(n)
    X = np.fft.rfft(x * w)
    p = np.abs(X) ** 2
    amp2 = (2.0 / w.sum()) ** 2          # a bin's power -> a sine's squared amplitude
    fr = np.arange(len(p)) * FS / n
    harm = np.zeros(len(p), bool)
    fund = 0.0
    if partials is not None:
        for f in partials:
            if 0 < f < FS / 2:
                c = int(round(f * n / FS))
                harm[max(c - half, 0):c + half + 1] = True
        fund = p[harm].max()
        f0s = []
    for i, f0 in enumerate(f0s):
        flo, fhi = spans[i] if spans else (f0, f0)
        k = 1
        while k * flo < FS / 2:
            a = int(np.floor(k * flo * n / FS)) - half
            b = int(np.ceil(k * fhi * n / FS)) + half
            harm[max(a, 0):b + 1] = True
            if k == 1:
                fund = max(fund, p[max(a, 0):b + 1].max())
            k += 1
    band = (fr >= lo) & (fr <= hi)
    full = fr >= lo
    nh = band & ~harm
    ph = p[band & harm].sum()
    pn = p[nh].sum()
    # no harmonic in the band (a fundamental clamped above 16 kHz): SAR is -inf, printed as such
    out = {"sar": 10 * np.log10(ph / max(pn, 1e-300)) if ph > 0 else float("-inf")}
    out["amax"] = 10 * np.log10(max(p[nh].max(), 1e-300) / fund) if nh.any() else -300.0
    out["fa"] = float(fr[nh][np.argmax(p[nh])]) if nh.any() else 0.0
    nf = full & ~harm
    out["amaxf"] = 10 * np.log10(max(p[nf].max(), 1e-300) / fund) if nf.any() else -300.0
    low = nh & (fr < 2000.0)
    pl = p[low].max() if low.any() else 1e-300
    out["a2k"] = 10 * np.log10(max(pl, 1e-300) / fund)
    out["a2kfs"] = 10 * np.log10(max(pl * amp2, 1e-300))
    return out


def verdict(m, note):
    """pass / FAIL against the threshold; above note 96 the threshold is reported, not gated ('report')."""
    ok = m["sar"] >= SAR_MIN and m["amax"] <= AMAX_MAX
    if note > NOTE_MAX:
        return "meets" if ok else "below"
    return "pass" if ok else "FAIL"


def frames_by_pitch(x, steps, skip=4410, tick=32, n=8192, hop=4096):
    """Split a tone whose pitch moves into frames for measure().

    steps: one row per tick, each row the fundamentals' phase steps in turns a sample (the voice's own log, which
    starts `skip` samples before x: the tone tools' settle). Yields
    (start, frame, f0s, spans, span_cents) for each frame, where f0s is the mean of each fundamental in the frame,
    spans its (lowest, highest) and span_cents the widest movement of any fundamental, in cents.
    """
    steps = np.atleast_2d(steps)
    for s in range(0, len(x) - n, hop):
        t0, t1 = (s + skip) // tick, (s + skip + n) // tick + 1
        seg = steps[t0:t1] * FS
        f0s, spans, worst = [], [], 0.0
        for j in range(seg.shape[1]):
            col = seg[:, j]
            if col.max() <= 0:
                continue
            f0s.append(float(col.mean()))
            spans.append((float(col.min()), float(col.max())))
            worst = max(worst, 1200 * np.log2(col.max() / col.min()))
        yield s, x[s:s + n], f0s, spans, worst
