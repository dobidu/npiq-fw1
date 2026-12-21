#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""npiq FW-1 - design of the polyphase IIR half-band filter the FX use to go Fs -> Fs/2 -> Fs (plan 05-03,
docs/FX.md "Half rate").

Structure (Valenzuela and Constantinides, "Digital signal processing schemes for efficient interpolation and
decimation", IEE Proc. G 130(6), 1983; also Harris, "Multirate Signal Processing", ch. 10): two branches of
first-order allpass sections in z^2,

    H(z) = 1/2 [ A0(z^2) + z^-1 A1(z^2) ],   Ai(z) = prod_k (a_ik + z^-1) / (1 + a_ik z^-1)

with the coefficients from the elliptic half-band prototype (the closed form below, a Jacobi theta series). The
coefficients alternate between the branches: a[0], a[2], ... in A0; a[1], a[3], ... in A1. This script prints them
and checks the response numerically (the measurement is what counts, not the formula).

Usage: halfband_design.py [n_coefs] [transition]
  transition: the half-width of the transition band around Fs/4, as a fraction of Fs (pass edge (0.25 - t) Fs,
  stop edge (0.25 + t) Fs)."""
import math
import sys

import numpy as np


def theta_param(t):
    k = math.tan((1.0 - 4.0 * t) * math.pi / 4.0) ** 2   # selectivity of the prototype
    kk = (1.0 - k * k) ** 0.25
    e = 0.5 * (1.0 - kk) / (1.0 + kk)
    e4 = e ** 4
    q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)))   # the nome
    return k, q


def coef(i, k, q, order):
    c = i + 1
    num, j, n = 0.0, 1.0, 0
    while True:
        term = q ** (n * (n + 1)) * math.sin((2 * n + 1) * c * math.pi / order) * j
        num += term
        j, n = -j, n + 1
        if abs(term) < 1e-100:
            break
    num *= q ** 0.25
    den, j, n = 0.0, -1.0, 1
    while True:
        term = q ** (n * n) * math.cos(2 * n * c * math.pi / order) * j
        den += term
        j, n = -j, n + 1
        if abs(term) < 1e-100:
            break
    den = den + 0.5
    ww = num / den
    w2 = ww * ww
    x = math.sqrt((1.0 - w2 * k) * (1.0 - w2 / k)) / (1.0 + w2)
    return (1.0 - x) / (1.0 + x)


def design(n, t):
    k, q = theta_param(t)
    order = 2 * n + 1
    return [coef(i, k, q, order) for i in range(n)]


def response(a, f):
    """H at normalised frequencies f (fraction of Fs)"""
    z1 = np.exp(-2j * np.pi * np.asarray(f))
    z2 = z1 * z1
    A0 = np.ones_like(z1)
    A1 = np.ones_like(z1)
    for i, c in enumerate(a):
        sec = (c + z2) / (1.0 + c * z2)
        if i % 2 == 0:
            A0 = A0 * sec
        else:
            A1 = A1 * sec
    return 0.5 * (A0 + z1 * A1)


def main():
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 6
    t = float(sys.argv[2]) if len(sys.argv) > 2 else 0.03
    a = design(n, t)
    fs = 24e6 / 544
    f = np.linspace(0, 0.5, 20001)
    h = np.abs(response(a, f))
    pas = f <= 0.25 - t
    stp = f >= 0.25 + t
    print("coefs (%d, transition %.4f): pass edge %.0f Hz, stop edge %.0f Hz" % (n, t, (0.25 - t) * fs, (0.25 + t) * fs))
    for i, c in enumerate(a):
        print("  a[%d] = %.9ff   (branch %d)" % (i, c, i % 2))
    print("stopband max %.1f dB, passband ripple %.2e dB" %
          (20 * np.log10(h[stp].max()), 20 * np.log10(h[pas].max() / h[pas].min())))
    for hz in (1000, 5000, 8000, 9000, 10000, 11000, 12000, 13000, 15000, 19000):
        print("  %6d Hz: %8.2f dB" % (hz, 20 * np.log10(abs(response(a, [hz / fs])[0]))))


if __name__ == "__main__":
    main()
