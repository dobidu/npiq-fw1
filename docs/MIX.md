# The mix bus and the master limiter (plan 05-01)

## Limiter aliasing

Fixed before measuring (plan 05-01 AC-4, written and committed before the limiter was built). The limiter changes
its gain sample by sample, and that modulation is its non-linearity. Instant attack with no lookahead makes the
modulation sharpest at the first peak over the threshold; between peaks the release ripples the gain.

**Grid**
- Sines at 1, 5, 10 and 15 kHz, the same on L and R (stereo-linked), at +6 dB and +12 dB over the threshold
  (−1 dBFS).
- 1.5 s each at Fs = 24 MHz / 544 = 44 117.647 Hz.
- Two frames per case, each an 8 192-point Blackman-Harris FFT:
  - onset: the first 8 192 frames, containing the attack;
  - steady: starting at 0.5 s, after the first release has settled into its ripple.
- Harmonics k·f0, folded, with ±6 bins around each, are not alias. Everything else in 20 Hz..16 kHz is alias.
  This is the same method as tools/alias/alias_common.py (04-09).

**Metrics**
- SAR: harmonic over non-harmonic power, in dB.
- AMAX: the largest alias, relative to the fundamental, in dB.
- A2k: the largest alias below 2 kHz.

**Threshold (the 04-04 one)**
- SAR ≥ 60 dB.
- AMAX ≤ −70 dB.
- Pass or FAIL per case and frame.

**Other cases**
- **A sine below the threshold** (1 kHz at −3 dBFS) must pass bit for bit, with gain exactly 1. This is checked,
  not measured.
- **A kick-like burst:** 55 Hz, exponential decay τ = 150 ms, peak +12 dB over the threshold. It is reported, not
  gated: its spectrum is a dense comb of 55 Hz harmonics, so SAR does not separate alias from harmonics. The
  report gives the power above 2 kHz relative to the burst, for the limited and for the unlimited burst.

**Verdicts.** A failing case gets one of two verdicts at the 05-01 checkpoint: a proposed fix with its cost, or
"accept". Possible fixes are a short lookahead with a slower attack, or oversampling the gain computer. The limiter
does not change in 05-01 for this.
