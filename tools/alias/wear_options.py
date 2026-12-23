#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - the WEAR saturation options (plan 05-07 Task 2, AC-3; docs/ALIASING.md "Phase 5"). Host only (numpy).
# The threshold and the grid were fixed and committed
# before measuring (docs/ALIASING.md "Phase 5"):
#   (c) the stage as built: first-order ADAA of the cubic, the dry crossfade, the make-up (core/wear/wear.c)
#   (a) second-order ADAA of the same cubic (Bilbao, Esqueda, Parker, Valimaki, IEEE SPL 24(7), 2017), in double
#       and in float32 step by step as tools/alias/wear_options_kernels.c computes it
#   (b) the whole stage (ADAA1, crossfade inside) at 2 Fs through core/fx/halfrate.h's polyphase half-band
# The (c) model is checked against the C (wear_tone, the 05-02 grid): within 1 dB in SAR and AMAX in every case, or
# the run stops (no model is trusted). Constants are read from core/ (the make-up table, the knee, eps, the
# half-band's coefficients), never retyped. Costs come from the kernels compiled for the target through tools/cost/'s
# static model (an upper bound: every branch counted), beside make cost's wear_sat.
#
#   wear_options.py WEAR_TONE --objdump OBJDUMP --kernels KERNELS.o --cost-elf COST.elf [--out FILE]
import argparse
import importlib.util
import os
import re
import subprocess
import sys
import tempfile

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import alias_common as ac  # noqa: E402

N = 8192
START = int(0.25 * ac.FS)      # wear_aliasing.py's frame: 0.25 s into wear_tone's output (after its 1 s settle)
SETTLE = int(ac.FS)
WARM = 4096                    # the models' warm-up before the frame (the half-band's state)
GRID = [(pct, f0, db) for pct in (50, 100) for f0 in (1000.0, 5000.0, 10000.0, 15000.0) for db in (-12.0, 0.0)]
EPS_CANDIDATES = (1e-4, 3e-4, 1e-3, 3e-3, 1e-2, 3e-2, 1e-1)


def read_core():
    """The make-up table, the knee, ADAA1's eps, the drive's range and the half-band's coefficients, from core/."""
    w = open(os.path.join(ROOT, "core/wear/wear.c")).read()
    h = open(os.path.join(ROOT, "core/wear/wear.h")).read()
    hb = open(os.path.join(ROOT, "core/fx/halfrate.h")).read()
    tab = re.search(r"sat_makeup\[19\]\s*=\s*\{([^}]*)\}", w).group(1)
    k = {"makeup": [float(v.rstrip("f")) for v in re.findall(r"[-0-9.]+f", tab)]}

    def define(src, name):
        return float(re.search(r"#define\s+%s\s+([-0-9.e]+)f?" % name, src).group(1))
    k["knee"] = define(h, "NPIQ_WEAR_KNEE")
    k["eps1"] = define(h, "NPIQ_WEAR_ADAA_EPS")
    k["sat_db"] = define(h, "NPIQ_WEAR_SAT_DB")
    k["tick"] = int(define(h, "NPIQ_WEAR_TICK"))
    k["hb"] = [define(hb, "NPIQ_HB_A%d" % i) for i in range(5)]
    if len(k["makeup"]) != 19:
        raise SystemExit("the make-up table: %d entries, 19 expected" % len(k["makeup"]))
    return k


K = read_core()


def coeffs(a):
    """The stage's settled coefficients at amount a (0..1), as npiq_wear_set computes them: (drive, post, dry)."""
    if a == 0.0:
        return 1.0, 0.0, 1.0
    db = K["sat_db"] * a
    i = min(int(db), 17)
    fr = db - i
    mk = K["makeup"][i] + fr * (K["makeup"][i + 1] - K["makeup"][i])
    g = 10.0 ** (db / 20.0)
    return g, a * mk / g, 1.0 - a


# --- the curve and its antiderivatives, vectorised; dt = np.float64 or np.float32 (every constant in dt) ---

def _c(dt, v):
    return dt(v)


def s_plain(u, dt):
    kn = _c(dt, K["knee"])
    y = u - _c(dt, 4.0 / 27.0) * u * u * u
    return np.where(u > kn, _c(dt, 1.0), np.where(u < -kn, _c(dt, -1.0), y)).astype(dt)


def s_F1(u, dt):
    au = np.abs(u)
    inside = u * u * (_c(dt, 0.5) - u * u * _c(dt, 1.0 / 27.0))
    return np.where(au > _c(dt, K["knee"]), au - _c(dt, 0.5625), inside).astype(dt)


def s_F2(u, dt):
    au = np.abs(u)
    inside = u * u * u * (_c(dt, 1.0 / 6.0) - u * u * _c(dt, 1.0 / 135.0))
    r = au * (_c(dt, 0.5) * au - _c(dt, 0.5625)) + _c(dt, 0.225)
    return np.where(au <= _c(dt, K["knee"]), inside, np.where(u < 0, -r, r)).astype(dt)


def adaa1(u, u1, dt, eps=None):
    """core/wear/wear.c sat_adaa, vectorised."""
    eps = _c(dt, K["eps1"] if eps is None else eps)
    kn = _c(dt, K["knee"])
    inside = (u + u1) * (_c(dt, 0.5) - (u * u + u1 * u1) * _c(dt, 1.0 / 27.0))
    du = u - u1
    small = np.abs(du) < eps
    with np.errstate(divide="ignore", invalid="ignore"):
        q = (s_F1(u, dt) - s_F1(u1, dt)) / np.where(small, _c(dt, 1.0), du)
    q = np.clip(q, -1.0, 1.0).astype(dt)
    cross = np.where(small, s_plain(_c(dt, 0.5) * (u + u1), dt), q)
    y = np.where((np.abs(u) <= kn) & (np.abs(u1) <= kn), inside,
                 np.where((u > kn) & (u1 > kn), _c(dt, 1.0), np.where((u < -kn) & (u1 < -kn), _c(dt, -1.0), cross)))
    return y.astype(dt)


def dd1(a, b, dt, eps):
    """(F2(a) - F2(b)) / (a - b), as wear_options_kernels.c dd1."""
    kn = _c(dt, K["knee"])
    a2, b2, ab = a * a, b * b, a * b
    inside = (a2 + ab + b2) * _c(dt, 1.0 / 6.0) - (a2 * a2 + ab * (a2 + b2) + a2 * b2 + b2 * b2) * _c(dt, 1.0 / 135.0)
    pos = _c(dt, 0.5) * (a + b) - _c(dt, 0.5625)
    neg = _c(dt, -0.5) * (a + b) - _c(dt, 0.5625)
    d = a - b
    small = np.abs(d) < eps
    with np.errstate(divide="ignore", invalid="ignore"):
        q = (s_F2(a, dt) - s_F2(b, dt)) / np.where(small, _c(dt, 1.0), d)
    gen = np.where(small, s_F1(_c(dt, 0.5) * (a + b), dt), q)
    ins = (np.abs(a) <= kn) & (np.abs(b) <= kn)
    return np.where(ins, inside, np.where((a > kn) & (b > kn), pos, np.where((a < -kn) & (b < -kn), neg, gen))).astype(dt)


def adaa2(a, b, c, dt, eps):
    """Second-order ADAA over (a, b, c) = (u[n], u[n-1], u[n-2]), as wear_options_kernels.c adaa2."""
    eps = _c(dt, eps)
    kn = _c(dt, K["knee"])
    s = a + b
    h1 = s + c
    a2, b2 = a * a, b * b
    h2 = a2 + a * b + b2 + c * h1
    h3 = s * (a2 + b2) + c * h2
    inside = h1 * _c(dt, 2.0 / 6.0) - h3 * _c(dt, 2.0 / 135.0)
    d = a - c
    m = _c(dt, 0.5) * (a + c)
    e = m - b
    with np.errstate(divide="ignore", invalid="ignore"):
        es = np.where(np.abs(e) < eps, _c(dt, 1.0), e)
        near = np.where(np.abs(e) < eps, s_plain(_c(dt, 0.5) * (m + b), dt),
                        _c(dt, 2.0) * (s_F1(m, dt) + (s_F2(b, dt) - s_F2(m, dt)) / es) / es)
        ds = np.where(np.abs(d) < eps, _c(dt, 1.0), d)
        far = _c(dt, 2.0) * (dd1(a, b, dt, eps) - dd1(b, c, dt, eps)) / ds
    gen = np.clip(np.where(np.abs(d) < eps, near, far), -1.0, 1.0).astype(dt)
    ins = (np.abs(a) <= kn) & (np.abs(b) <= kn) & (np.abs(c) <= kn)
    allp = (a > kn) & (b > kn) & (c > kn)
    alln = (a < -kn) & (b < -kn) & (c < -kn)
    return np.where(ins, inside, np.where(allp, _c(dt, 1.0), np.where(alln, _c(dt, -1.0), gen))).astype(dt)


def shift(x, k, first=None):
    """x delayed k samples; the samples before the start = first (default 0)."""
    if k == 0:
        return x
    f = x[0] if first is None else first
    return np.concatenate([np.full(k, f, dtype=x.dtype), x[:-k]])


# --- the stages, at constant or ramped coefficients (arrays the length of x) ---

def stage_c(x, g, p, d, dt=np.float64):
    u = (g * x).astype(dt)
    return (d * x + p * adaa1(u, shift(u, 1), dt)).astype(dt)


def stage_a(x, g, p, d, dt=np.float64, eps=3e-2, dry_delay=False):
    u = (g * x).astype(dt)
    xd = shift(x, 1) if dry_delay else x
    return (d * xd + p * adaa2(u, shift(u, 1), shift(u, 2), dt, eps)).astype(dt)


def allpass(a, x):
    """(a + z^-1) / (1 + a z^-1): halfrate.h's section, y = a x + s, s = x - a y (state 0 at the start)."""
    y = np.empty(len(x))
    s = 0.0
    for i, v in enumerate(x.tolist()):
        o = a * v + s
        s = v - a * o
        y[i] = o
    return y


def branch0(x):
    hb = K["hb"]
    return allpass(hb[4], allpass(hb[2], allpass(hb[0], x)))


def branch1(x):
    hb = K["hb"]
    return allpass(hb[3], allpass(hb[1], x))


def up2(x):
    """npiq_hb_up: each sample u gives the even 2 Fs sample A0(u) and the odd one A1(u)."""
    y = np.empty(2 * len(x))
    y[0::2] = branch0(x)
    y[1::2] = branch1(x)
    return y


def down2(y):
    """npiq_hb_down: out[k] = 1/2 [A0(y[2k]) + A1(y[2k - 1])], y[-1] = 0."""
    odd = np.concatenate([[0.0], y[1::2][:-1]])
    return 0.5 * (branch0(y[0::2]) + branch1(odd))


def ramp2(v):
    """a per-frame coefficient (the value after the frame's step) at 2 Fs: the even sample half a step back"""
    v = np.asarray(v, dtype=np.float64)
    prev = np.concatenate([[v[0]], v[:-1]])
    out = np.empty(2 * len(v))
    out[0::2] = 0.5 * (prev + v)
    out[1::2] = v
    return out


def stage_b(x, g, p, d, plain=False):
    """the whole stage at 2 Fs (ADAA1 inside, or the plain curve for the comparison), the half-band each way"""
    n = len(x)
    g2, p2, d2 = (ramp2(np.broadcast_to(v, n)) for v in (g, p, d))
    s = up2(x)
    u = g2 * s
    wet = s_plain(u, np.float64) if plain else adaa1(u, shift(u, 1), np.float64)
    return down2(d2 * s + p2 * wet)


# --- signals and measures ---

def sine(f0, db, n0, n):
    """wear_tone's sine: a sin(2 pi f n / FS) in double, stored as float32"""
    t = np.arange(n0, n0 + n, dtype=np.float64)
    return (10.0 ** (db / 20.0) * np.sin(2.0 * np.pi * f0 * t / ac.FS)).astype(np.float32)


def frame_input(f0, db):
    """the frame's input with WARM samples before it, at wear_tone's absolute sample index"""
    return sine(f0, db, SETTLE + START - WARM, WARM + N).astype(np.float64)


def c_tone(exe, pct, f0, db):
    d = tempfile.mkdtemp(prefix="npiq-wopt-")
    out = os.path.join(d, "x.f32")
    subprocess.run([exe, "sat", str(pct), "sine", "%g" % f0, "%g" % db, "0.5", out], check=True)
    return np.fromfile(out, dtype="<f4").astype(np.float64)[START:START + N]


def verdict(m):
    return "pass" if m["sar"] >= ac.SAR_MIN and m["amax"] <= ac.AMAX_MAX else "FAIL"


def amp_at(y, f):
    """the amplitude of y at f (a windowed single-bin estimate; y holds many cycles)"""
    w = ac.bh(len(y))
    e = np.exp(-2j * np.pi * f * np.arange(len(y)) / ac.FS)
    return 2.0 * abs(np.sum(y * w * e)) / w.sum()


# --- the eps of ADAA2 in float32: the general branch against a quadrature of the mean of S under the hat ---

def hat_reference(a, b, c):
    """2 x the second divided difference of F2 = the integral of S against the linear B-spline on knots {a, b, c}:
    Gauss-Legendre (8 points: exact for the curve's degree-4 pieces) on each piece between the knots and the knee"""
    gx, gw = np.polynomial.legendre.leggauss(8)
    kn = K["knee"]
    out = np.empty(len(a))
    for i in range(len(a)):
        t0, t1, t2 = sorted((a[i], b[i], c[i]))
        if t2 - t0 < 1e-12:
            out[i] = s_plain(np.array([t0]), np.float64)[0]
            continue
        cuts = sorted({t0, t1, t2} | {v for v in (-kn, kn) if t0 < v < t2})
        acc = 0.0
        for lo, hi in zip(cuts[:-1], cuts[1:]):
            if hi - lo <= 0.0:
                continue
            t = 0.5 * (hi - lo) * gx + 0.5 * (hi + lo)
            hat = np.where(t <= t1, 2.0 * (t - t0) / ((t2 - t0) * max(t1 - t0, 1e-300)),
                           2.0 * (t2 - t) / ((t2 - t0) * max(t2 - t1, 1e-300)))
            acc += 0.5 * (hi - lo) * np.sum(gw * hat * s_plain(t, np.float64))
        out[i] = acc
    return out


def eps_scan(rng, count=60000):
    """triples from sines (20 Hz .. 16 kHz, -24 .. 0 dBFS, drive 0 .. 18 dB) that take ADAA2's general branch;
    for each candidate eps the largest and the RMS error of the float32 and the double kernel"""
    f = rng.uniform(20.0, 16000.0, count)
    amp = 10.0 ** (rng.uniform(-24.0, 0.0, count) / 20.0) * 10.0 ** (rng.uniform(0.0, K["sat_db"], count) / 20.0)
    ph = rng.uniform(0.0, 2.0 * np.pi, count)
    w = 2.0 * np.pi * f / ac.FS
    a, b, c = (amp * np.sin(ph - k * w) for k in (0, 1, 2))
    a32, b32, c32 = (v.astype(np.float32) for v in (a, b, c))
    a, b, c = (v.astype(np.float64) for v in (a32, b32, c32))   # the same inputs for both precisions
    kn = K["knee"]
    gen = ~((np.abs(a) <= kn) & (np.abs(b) <= kn) & (np.abs(c) <= kn)) & ~((a > kn) & (b > kn) & (c > kn)) & \
        ~((a < -kn) & (b < -kn) & (c < -kn))
    a, b, c, a32, b32, c32 = (v[gen] for v in (a, b, c, a32, b32, c32))
    ref = hat_reference(a, b, c)
    rows = []
    for eps in EPS_CANDIDATES:
        e32 = adaa2(a32, b32, c32, np.float32, eps).astype(np.float64) - ref
        e64 = adaa2(a, b, c, np.float64, eps) - ref
        rows.append((eps, np.abs(e32).max(), np.sqrt(np.mean(e32 ** 2)), np.abs(e64).max(), np.sqrt(np.mean(e64 ** 2))))
    return len(a), rows


# --- costs: the kernels through tools/cost/'s static model ---

def load_cost(name):
    s = importlib.util.spec_from_file_location(name, os.path.join(ROOT, "tools/cost/%s.py" % name))
    m = importlib.util.module_from_spec(s)
    s.loader.exec_module(m)
    return m


def costs(objdump, kernels, cost_elf, block=256):
    """{name: (a0, a1, cycles a frame x 2)} as make cost's WEAR line: (runs x a0 + block x a1) / block x 2, runs =
    block / tick + 1; each loop the compiler made bounded @1 (no instruction counted twice a sample)"""
    tc, fmc = load_cost("target_cost"), load_cost("fm_cost")
    runs = block // K["tick"] + 1
    out = {}
    for obj, names in ((cost_elf, ("wear_sat",)), (kernels, ("opt_c", "opt_a", "opt_ad", "opt_b"))):
        f = tc.parse(subprocess.run([objdump, "-d", "-mcpu=r3", obj], capture_output=True, text=True, check=True).stdout)
        for nm in names:
            k = len(tc.loops_of(nm, f[nm]))
            a0 = fmc.one(f, nm, ["@0"] * k)
            a1 = fmc.one(f, nm, ["@1"] * k) - a0
            out[nm] = (a0, a1, (runs * a0 + block * a1) / block * 2.0)
    return out


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("exe", help="build/gcc/wear_tone")
    ap.add_argument("--objdump", required=True)
    ap.add_argument("--kernels", required=True, help="tools/alias/wear_options_kernels.c compiled for the target")
    ap.add_argument("--cost-elf", required=True, help="build/target/cost.elf (make cost's: wear_sat)")
    ap.add_argument("--out")
    a = ap.parse_args(argv)
    rng = np.random.default_rng(0x05072)
    L = ["WEAR saturation options (plan 05-07 AC-3; gated: SAR >= %g dB, AMAX <= %g dB, 20 Hz..16 kHz; Fs 44117.647 Hz; "
         "8192-point Blackman-Harris; A2k in dBFS)" % (ac.SAR_MIN, ac.AMAX_MAX), ""]

    # 1. ADAA2's eps in float32
    n_gen, rows = eps_scan(rng)
    best = min(rows, key=lambda r: (r[1], r[2]))
    eps2 = best[0]
    L += ["1. ADAA2's eps: %d triples taking the general branch (sines 20 Hz..16 kHz, -24..0 dBFS, drive 0..18 dB), "
          "error against a Gauss-Legendre quadrature of the mean of S under the hat" % n_gen,
          "   eps      float32: max      rms  |  double: max      rms"]
    for eps, m32, r32, m64, r64 in rows:
        L.append("   %-7g  %13.2e %8.2e |  %12.2e %8.2e%s" % (eps, m32, r32, m64, r64, "   <- chosen" if eps == eps2 else ""))
    L.append("")

    # 2. the grid: C (c), the models
    L += ["2. the 05-02 grid, saturation alone at the settled coefficients",
          "pct  f0 Hz  in dB | C (c)  SAR   AMAX | model (c) SAR  AMAX  dSAR dAMAX | (a) f64 SAR  AMAX   A2k  verdict | "
          "(a) f32 SAR  AMAX   A2k  verdict flag | (b) SAR  AMAX   A2k  verdict | (b) plain SAR AMAX"]
    bad_model = 0
    tally = {"c": 0, "a64": 0, "a32": 0, "b": 0}
    flags = 0
    for pct, f0, db in GRID:
        g, p, d = coeffs(pct / 100.0)
        x = frame_input(f0, db)
        x32 = x.astype(np.float32)
        sl = slice(WARM, WARM + N)
        mC = ac.measure(c_tone(a.exe, pct, f0, db), [f0])
        mc = ac.measure(stage_c(x, g, p, d)[sl], [f0])
        ma = ac.measure(stage_a(x, g, p, d, np.float64, eps2)[sl], [f0])
        y32 = stage_a(x32, np.float32(g), np.float32(p), np.float32(d), np.float32, eps2)
        ma32 = ac.measure(y32.astype(np.float64)[sl], [f0])
        mb = ac.measure(stage_b(x, g, p, d)[sl], [f0])
        mbp = ac.measure(stage_b(x, g, p, d, plain=True)[sl], [f0])
        ds, dm = mc["sar"] - mC["sar"], mc["amax"] - mC["amax"]
        bad_model += abs(ds) > 1.0 or abs(dm) > 1.0
        fl = (ma["sar"] - ma32["sar"] > 3.0) or (ma32["amax"] - ma["amax"] > 3.0)
        flags += fl
        for key, m in (("c", mC), ("a64", ma), ("a32", ma32), ("b", mb)):
            tally[key] += verdict(m) == "pass"
        L.append("%3d  %5.0f  %5.0f | %6.1f %6.1f | %13.1f %5.1f %5.1f %5.1f | %11.1f %5.1f %6.1f  %-7s| %11.1f %5.1f "
                 "%6.1f  %-7s %-4s | %7.1f %5.1f %6.1f  %-7s| %13.1f %5.1f"
                 % (pct, f0, db, mC["sar"], mC["amax"], mc["sar"], mc["amax"], ds, dm, ma["sar"], ma["amax"],
                    ma["a2kfs"], verdict(ma), ma32["sar"], ma32["amax"], ma32["a2kfs"], verdict(ma32),
                    "FLAG" if fl else "", mb["sar"], mb["amax"], mb["a2kfs"], verdict(mb), mbp["sar"], mbp["amax"]))
    L += ["", "model check: %s (%d of 16 cases off by more than 1 dB)" % ("ok" if bad_model == 0 else "FAILED", bad_model),
          "passes of 16: (c) as built %d; (a) double %d; (a) float32 %d (%d flagged > 3 dB worse than double); "
          "(b) %d" % (tally["c"], tally["a64"], tally["a32"], flags, tally["b"]), ""]

    # 3. the response at partial amounts: the dry/wet alignment, the ADAA kernels' own low-pass
    L += ["3. the stage's response, a -40 dBFS sine (the curve linear), output over input in dB",
          "amount  option                        5 kHz   10 kHz   15 kHz   20 kHz"]
    for pct in (50, 100):
        g, p, d = coeffs(pct / 100.0)
        for name, fn in (("(c) ADAA1, wet 1/2 behind", lambda x: stage_c(x, g, p, d)),
                         ("(a) ADAA2, wet 1 behind", lambda x: stage_a(x, g, p, d, np.float64, eps2)),
                         ("(a) dry delayed 1 sample", lambda x: stage_a(x, g, p, d, np.float64, eps2, True)),
                         ("(b) 2 Fs, one path", lambda x: stage_b(x, g, p, d))):
            r = []
            for f0 in (5000.0, 10000.0, 15000.0, 20000.0):
                x = frame_input(f0, -40.0)
                r.append(20.0 * np.log10(amp_at(fn(x)[WARM:WARM + N], f0) / amp_at(x[WARM:WARM + N], f0)))
            L.append("%4d %%   %-28s %7.2f  %7.2f  %7.2f  %7.2f" % (pct, name, *r))
    L.append("")

    # 4. engage from the bypass: amount 0 -> 40 % over one tick, a 1 kHz sine at -12 dBFS
    E, T = 2048, K["tick"]
    nn = E + int(0.1 * ac.FS)
    x = sine(1000.0, -12.0, 0, nn).astype(np.float64)
    g1, p1, d1 = coeffs(0.40)
    k = np.arange(nn, dtype=np.float64)
    t = np.clip((k - E + 1.0) / T, 0.0, 1.0)            # the value after the frame's step (wear_sat: g += gi first)
    gr, pr, dr = 1.0 + t * (g1 - 1.0), t * p1, 1.0 + t * (d1 - 1.0)
    on = k >= E
    # (c): from the engage, ADAA1's history = the first input times the drive before its first step (fresh)
    u = gr * x
    u1 = shift(u, 1)
    u1[E] = 1.0 * x[E]
    yc = np.where(on, dr * x + pr * adaa1(u, u1, np.float64), x)
    # (b): the half-band's state 0 at the engage (bypassed before), raw and with a one-tick crossfade from the bypass
    yb_path = np.concatenate([x[:E], stage_b(x[E:], gr[E:], pr[E:], dr[E:])])
    yb_primed = np.concatenate([x[:E], stage_b(x, gr, pr, dr)[E:]])
    ys = [("sine", x), ("(c)", yc), ("(b) raw", yb_path), ("(b) primed", yb_primed)]
    for ticks in (1, 4, 16):                            # the fix: a crossfade from the bypass into the path
        xf = np.clip((k - E + 1.0) / (T * ticks), 0.0, 1.0)
        ys.append(("(b) xfade %d tick%s" % (ticks, "s" if ticks > 1 else ""), np.where(on, (1.0 - xf) * x + xf * yb_path, x)))
    win = slice(E - 1, E + int(0.010 * ac.FS))
    dmax = {nm: np.abs(np.diff(y[win])).max() for nm, y in ys}
    L += ["4. engage from the bypass: amount 0 -> 40 %% over one %d-frame tick, 1 kHz at -12 dBFS; the largest "
          "|y[n] - y[n-1]| in the 10 ms from the engage (the sine's own: %.4f)" % (T, dmax["sine"])]
    for nm, _ in ys[1:]:
        L.append("   %-17s %.4f  (%+.1f %% of (c)'s)  %s" % (nm, dmax[nm], 100.0 * (dmax[nm] / dmax["(c)"] - 1.0),
                                                        "ok" if dmax[nm] <= 1.01 * dmax["(c)"] else "OVER"))
    tr = np.abs(yb_path - yb_primed)[E:E + int(0.010 * ac.FS)].max()
    L += ["   (b)'s transient (raw minus primed, the half-band's state from 0): %.1f dBFS peak" % (20 * np.log10(tr)), ""]

    # 5. costs and state
    c = costs(a.objdump, a.kernels, a.cost_elf)
    L += ["5. cost (tools/cost/ static model, every branch counted: an upper bound; cycles a frame x 2, make cost's form)",
          "   wear_sat (core/, make cost)            %7.1f" % c["wear_sat"][2],
          "   (c) opt_c, the calibration copy         %7.1f  (%+.1f %% of wear_sat)"
          % (c["opt_c"][2], 100.0 * (c["opt_c"][2] / c["wear_sat"][2] - 1.0)),
          "   (a) opt_a, ADAA2                        %7.1f  (+%.1f over (c))" % (c["opt_a"][2], c["opt_a"][2] - c["opt_c"][2]),
          "   (a) opt_ad, ADAA2 + dry delayed 1       %7.1f  (+%.1f)" % (c["opt_ad"][2], c["opt_ad"][2] - c["opt_c"][2]),
          "   (b) opt_b, 2 Fs + half-band             %7.1f  (+%.1f)" % (c["opt_b"][2], c["opt_b"][2] - c["opt_c"][2]),
          "   state: (c) 8 B (u, 2 channels); (a) 16 B (+8: u[n-2]); (a) + dry delay 24 B (+16); "
          "(b) 8 B + 2 x (npiq_hb_int + npiq_hb_dec) = 8 + 96 = 104 B (+96)", ""]
    ok = bad_model == 0
    L.append("model check %s; ADAA2 eps (float32) %g" % ("ok" if ok else "FAILED: no model trusted", eps2))
    text = "\n".join(L) + "\n"
    if a.out:
        with open(a.out, "w") as fh:
            fh.write(text)
    sys.stdout.write(text)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
