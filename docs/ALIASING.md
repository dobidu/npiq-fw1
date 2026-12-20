# ALIASING — the phase 4 aliasing audit

Plan 04-09, Task 1 (`/aliasing-auditor`). Phase 4 cannot close until every remaining alias in its sounds has been
measured and kept or removed on purpose (SPECIAL-FLOWS). This report covers:
- the FM voice;
- the CLOUD voice;
- the KIT, where the hats' FM has been known to alias since 03-02;
- the clamped pitch extremes deferred from 04-07.

The audit only measures. No `core/` file changed. A fix decided at the checkpoint, if it moves a golden, belongs to a
later plan.

## Threshold (fixed before measuring)

The 04-04 threshold, unchanged, at Fs = 24 MHz / 544 = 44 117.647 Hz:

- **SAR ≥ 60 dB** over 20 Hz – 16 kHz. SAR is harmonic power over non-harmonic power.
- **AMAX ≤ −70 dB**: every non-harmonic component at least 70 dB below the fundamental, over 20 Hz – 16 kHz.
- **Notes up to 96.**

Two parts are reported with a verdict but are not gated:
- notes above 96 (the clamped extremes);
- the KIT.

Each failing source gets either a proposed fix with its cost or an explicit "accept" recommendation. Carlos decides
at the checkpoint.

## Grid (fixed before measuring)

| Source | Cases |
|---|---|
| FM | Every algorithm 1–8 × feedback 0 and 7 × band cap off and on × notes 24 / 48 / 72 / 96. Every operator at ratio 1 and level 99: the full-index stack, the worst case for the index. The 04-02 grid is rerun beside it, and any change from 04-02 is a finding. |
| CLOUD | Saw and pulse 50 % × one oscillator and two (spread 20 cents) × filter open (cutoff 127, reso 0) and reso 99 with the cutoff at 8 / 12 / 16 kHz × notes 24 / 48 / 72 / 96. The 04-04 grid is rerun beside it. |
| KIT | Each of the 8 voices, one hit at velocity 127, over its first 200 ms. Each is measured at its default and at its extreme tune and colour (tune +1200 with a RICOCHET rise of +1200, the hit's limit of +2400 cents in all; colour 0 and 100). |
| Extremes (04-07) | FM and CLOUD at note 127. Then note 120 with DRIFT 100 cents, vibrato 100 cents and a RICOCHET rise of +1200 cents, which takes the note past 127. Checked: the phase step never passes `NPIQ_PITCH_INC_MAX` (0.45 Fs) where `core/` clamps it, and no NaN or Inf appears. |

## Method

Results, verdicts and decisions are in the sections after this one, filled from `make alias-audit`.
