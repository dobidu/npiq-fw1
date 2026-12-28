# ALIASING — the phase 4 and phase 5 aliasing audits

Phase 4 (plan 04-09) first; phase 5 (plan 05-07) in [its own part](#phase-5-plan-05-07) after the phase 4 appendix.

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

Everything is reproduced by one command:

```sh
make alias-audit
```

It writes reports to `build/gcc/` and is not part of `make test`. It runs these steps:

| Step | Command | Report |
|---|---|---|
| 04-02 report again | `tools/alias/fm_aliasing.py build/gcc/fm_tone [--bandlimit]` | `fm_alias.txt`, `fm_alias_capped.txt` |
| 04-04 report again | `tools/alias/cloud_aliasing.py build/gcc/cloud_tone` | `cloud_alias.txt` |
| FM grid and extremes | `tools/alias/fm_aliasing.py build/gcc/fm_tone --audit` | `fm_audit.txt` |
| CLOUD grid and extremes | `tools/alias/cloud_aliasing.py build/gcc/cloud_tone --audit` | `cloud_audit.txt` |
| KIT | `tools/alias/kit_aliasing.py build/gcc/kit_tone` | `kit_audit.txt` |

The renders come from three host programs that call the voices themselves, not a model:
- `host/fm_tone.c` and `host/cloud_tone.c`. Plan 04-09 adds `name=value` options to both: rise (`cents=`), DRIFT,
  vibrato, duration, factory patch, oscillators, spread, filter envelope, and a per-tick log of every phase step.
- `host/kit_tone.c` (new): one KIT hit.

Host files only; `core/` is untouched.

### FM and CLOUD: harmonic separation

This is the 04-02 / 04-04 method, shared in `tools/alias/alias_common.py`:
1. Blackman-Harris window over 65 536 samples.
2. Bins within 6 of a harmonic k·f0 below Nyquist count as harmonic (both oscillators' harmonics when there are
   two). Every other bin in 20 Hz – 16 kHz is alias.
3. Metrics:
   - **SAR**: harmonic power over alias power.
   - **AMAX**: the largest alias bin, in dB relative to the fundamental.
   - **A2k**: the same, below 2 kHz, relative and in dBFS.
   - **AMAXF**: AMAX up to Nyquist.

A saw, a pulse and an FM patch with integer ratios have every unfolded partial on a harmonic, so a non-harmonic
bin is alias plus the window's floor (about −90 dB under each harmonic).

Adjustments for particular sounds:
- **Inharmonic factory patches** (the FM bass at ×0.5, the bell, the keys' detuned carrier). The patch's own
  partials are predicted from its ratios and graph and used in place of the harmonics. Each is listed in
  `FACTORY_PARTIALS`.
- **Decaying FM patches.** The tail is measured, with partials ±16 bins, because a decaying partial is wider than
  the window's main lobe.
- **CLOUD factory patches.** The last 65 536 samples of 8 s are measured, after their envelopes settle.

### The moving extremes

The extreme runs are 6 s long, with DRIFT 100 cents at 0.05 Hz and vibrato 100 cents at 0.1 Hz (both rates at
their minimum). They are cut into frames of 8 192 samples at a hop of 4 096.

The pitch of each frame comes from the voice's own per-tick phase steps, written by the tone programs. A harmonic's
band covers k·(lowest f0) to k·(highest f0) in that frame. Only frames where the pitch moves 5 cents or less are
measured. The vibrato is slowest at its peak, so the top pitch is among them.

The same log gives:
- the largest phase step, checked against `NPIQ_PITCH_INC_MAX`;
- the highest pitch reached;
- finiteness.

### KIT: predicted partials

AC-1 allowed a 4× render through a guarded `NPIQ_KIT_FS` only if every rate-bound constant in `kit.c` derives from
`FS`. They do not:
- the clap's bursts are 450 samples apart;
- the retrigger crossfade is 32 samples;
- the noise is white per sample.

So `core/` is unchanged and the KIT is measured by its predicted partials (`kit_aliasing.py`), in three steps:

1. **Model.** Each voice's deterministic part is rewritten from `kit.c` and evaluated at 32 × Fs in double
   precision, so nothing folds. The parts are:
   - the drums' and hats' phase-modulated sines, with their pitch and index envelopes;
   - the snare's two sines;
   - the click's sine.

   The model uses the voice's own parabolic sine (`npiq_sin_turn`) and its frequency clamps at 0.45 Fs.
2. **Check.** The model taken at every 32nd sample is the voice at Fs. It is compared with the voice's own render
   (`host/kit_tone`) and the residual is reported:
   - Hats: the replica adds the voice's noise (xorshift32 with the same seed) and its TPT high-pass, so the whole
     voice is checked. Residual −68 to −96 dB.
   - Kick and toms: −69 to −85 dB.
   - Snare and click at colour 0: −93 and −109 dB.
   - Snare and click at their default colour: the noise share is not replicated, so the residual is that share.
3. **Alias.** The model's energy above Fs / 2 folds to |((f + Fs/2) mod Fs) − Fs/2|. For the hats, each component
   is then weighted by the high-pass at the frequency where it lands.

The metrics cover the first 200 ms of the hit: a rectangular window with a 20 ms half-cosine fade-out, and a 1 ms
fade-in so that the tone is measured rather than the start from silence (PARon includes the start):
- **PAR**: partial power over alias power in 20 Hz – 16 kHz (SAR's analogue; harmonics do not apply to inharmonic
  hits).
- **AMAX**: the largest alias relative to the largest partial.
- **A2k**: the largest alias below 2 kHz, in dBFS on the louder channel.
- **PARsin / AMAXsin**: the same model with a true sine. This is a diagnosis, separating the FM sidebands from the
  parabola's own harmonics.

The noise parts are not alias sources:
- the noise is generated at Fs, so it has no image above Nyquist;
- the TPT SVF is the bilinear transform, which does not alias.

The clap is noise only.

### Classification (the skill's step 1)

| Source | Kind |
|---|---|
| FM operators | Smooth, but phase modulation spreads partials past Nyquist wherever the index is high relative to the room above the note. Bounded by the band cap (Carson's rule per note). |
| FM feedback | A nonlinear loop (operator 4 modulating itself). It sounds noisy at the top by design. |
| CLOUD saw and pulse | Discontinuities in the signal, bounded by the mip-mapped tables. The filter is linear and does not alias. |
| KIT hats | Phase modulation at a fixed, high index (β = 4.0 rad by default), carrier 5.4 kHz × 1.4831 modulator. |
| KIT click | A sine from a parabola: harmonics of the approximation fold at high tune. |
| KIT drums | Pitch-swept phase modulation at low frequencies; nothing reaches Nyquist. |

## Results

### Reruns: 04-02 and 04-04

`fm_alias.txt`, `fm_alias_capped.txt` and `cloud_alias.txt` are byte-identical to the reports before plan 04-09
(compared with `cmp`). Their numbers equal 04-02-EVIDENCE.md and 04-04-EVIDENCE.md. No change, so no finding.

One cosmetic slip in 04-02-EVIDENCE.md's table: its headers are shifted one column from the numbers under them. The
numbers themselves match the report.

### FM

**The grid** (every operator at ratio 1 and level 99: the full-index stack):

| Band cap | Cases below the threshold |
|---|---|
| Off | 42 of 64 |
| On | 22 of 64 |

With the cap on, 17 of the 22 have feedback 7. The 5 at feedback 0 are:

| Algorithm | Note | SAR | AMAX |
|---|---|---|---|
| 3 | 48 | 82.1 dB | −57.9 dB |
| 4 | 48 | 82.1 dB | −57.9 dB |
| 5 | 96 | 60.6 dB | −56.4 dB |
| 6 | 96 | 60.6 dB | −56.4 dB |
| 7 | 96 | 69.2 dB | −69.2 dB (0.8 dB short) |

In each feedback-0 case the alias is a single folded harmonic, for example harmonic 215 of note 48 landing at 15 994
Hz. It is what Carson's rule leaves outside the cap's bandwidth, about 2 % of the power, at full index.

**The factory patches** (BASS, BELL, LEAD, KEYS at notes 24–96, measured against their own partials):

| Patch | Result |
|---|---|
| LEAD | Passes everywhere |
| KEYS | Passes everywhere |
| BASS | Passes from note 48. At note 24 SAR is 58.4 dB while AMAX is −94.7 dB: the harmonics of f0 / 2 = 16 Hz are 24 bins apart, and the window's skirts of about 900 partials add up. A floor, not an alias. |
| BELL | SAR 57.0 dB, AMAX −68 to −69 dB, always 17 bins below a partial. That is the edge of the decaying carrier's line, which moves with the band width (7 bins out at ±6, 17 bins out at ±16). A line-width effect, not an alias. |

Note that the patch's own comment in `core/voice/fm_patches.c` says x3.5 / x7.23. The ratios the code computes,
coarse × (1 + fine %), are ×4.5 and ×8.61. The comment was wrong. Task 1 changed no `core/` file; Task 2
corrected the comment (a comment only: no golden moves).

**Extremes:**

- **Note 127, steady, cap on.** Algorithm 1 at feedback 0 and 7 meets the threshold (SAR 90.2 dB, AMAX −94.2 dB).
  Algorithm 8 meets it at feedback 0 and is below it at feedback 7 (SAR 46.9 dB, AMAX −46.7 dB): the feedback
  residual. With the cap off, algorithm 1 is at −2 to −4 dB.
- **Note 120 + rise +1200 + DRIFT 100 + vibrato 100, 6 s:**
  - The pitch never passes MIDI 127.00. The voice clamps the whole pitch, modulation included. The lowest is
    125.64.
  - The largest phase step is 0.2843, within 0.45.
  - No NaN or Inf.
  - With the cap on, the worst still frame is SAR 68.3 dB and AMAX −68.3 dB, and the top frame is 79.8 dB and
    −83.9 dB. Algorithm 8 at feedback 7 is 48.9 dB.

### CLOUD

**The grid:**

| Filter | Result |
|---|---|
| Open (1 and 2 oscillators, saw and pulse, notes 24–96) | Every case passes |
| Reso 99 | 20 of 48 cases below |

At reso 99, the worst AMAX is −63.6 dB, and the alias always sits at the cutoff:
- 7.7–8.1 kHz for the 7.9 kHz cutoff;
- 11.8–12.1 kHz for 11.8 kHz;
- 15.8–15.9 kHz for 15.8 kHz.

These are the tables' own residual aliases (about −89 dB with the filter open, 04-04). The Q = 20 peak raises them
by up to 26 dB when one lands near the cutoff. The filter is linear and adds none of its own. A2k stays ≤ −89 dB
relative.

**The factory patches** (WARM, GLASS, DARK, BREATH at notes 24–96): every case passes. The worst is WARM at note 96,
with AMAX −78.7 dB.

**Extremes:**

- **Note 127, steady, filter open:** SAR 66.0 dB and AMAX −66.2 dB, 4 dB below the threshold. Table 0 holds one
  harmonic, and its linear interpolation leaves images.
  - With tune +200 (the oscillators past the note's clamp): 62.8 dB and −64.1 dB.
  - With tune +1200, the step is clamped at 0.45 Fs (19.85 kHz) and no harmonic is left below 16 kHz. AMAX is −48.6
    dB at Fs / 4.
  - With reso 99 at 15.8 kHz: it meets the threshold (73.9 dB, −75.3 dB).
- **Note 120 + rise +1200 + DRIFT 100 + vibrato 100, 6 s:**
  - With one oscillator the top is MIDI 127.00. With two, 128.41: each oscillator's DRIFT and spread ride above
    the note's clamp, as designed.
  - The largest step is 0.3084, within 0.45.
  - No NaN or Inf.
  - The worst still frame is SAR 65.9 dB and AMAX −72.8 dB.

### KIT

| Voice | Default | Extreme (tune and rise +2400 cents, colour 0 / 100) | Verdict |
|---|---|---|---|
| kick | PAR 125.8, AMAX −151.4 | worst PAR 96.7, AMAX −118.6 | meets |
| snare | 114.1, −129.5 | 97.5, −99.2 (colour 100: noise only) | meets |
| low tom | 129.6, −148.9 | 103.3, −117.8 | meets |
| high tom | 121.4, −138.4 | 92.2, −100.9 | meets |
| clap | noise only | noise only | not a source |
| click | 78.6, −80.9 | 62.2, **−63.5** | below at the extreme |
| closed hat | **−1.7, +2.0** | −68.7 to −73.5, +75.8 to +79.9 | below everywhere |
| open hat | **−1.7, +3.1** | −78.9 to −83.7, +95.3 to +99.4 | below everywhere |

All figures are dB.

**The hats.** Alias power is about equal to partial power in 20 Hz – 16 kHz at the default settings. One folded
sideband is louder than the largest unfolded partial after the 7 kHz high-pass:
- The model with a true sine gives the same figures, so these are the FM sidebands, not the parabola.
- Carrier 5.4 kHz with modulator 8.0 kHz at β = 4.0 rad: the sidebands at fc + 3 fm = 29.4 kHz and fc + 4 fm =
  37.4 kHz fold to 14.7 and 6.7 kHz, and |fc − 4 fm| = 26.6 kHz folds to 17.5 kHz (J3, J4 ≈ 0.43, 0.28). The "near
  18.6 kHz" of 03-02 is |fc − 3 fm|, a negative-frequency sideband reflected at 0 Hz: an FM partial in its own
  right, not an alias.
- A2k is −103 dBFS (closed) and −84 dBFS (open): nothing folds low.
- At the extreme, both oscillators sit on the 0.45 Fs clamp (19.85 kHz), so almost every in-band component is
  folded. The high-pass, also at 19.85 kHz, takes the level down with it (A2k −160 to −200 dBFS).

**The click.** At its default it meets the threshold. At tune +1200 with a rise of +1200 (11.2 kHz), the parabolic
sine's 5th harmonic folds to 11.9 kHz at −63.5 dB. With a true sine that alias is at −97.9 dB.

## Verdicts and proposals (the skill's step 3)

These were for Carlos at the checkpoint. No proposal is applied in this plan. Costs are cycles a frame at ×2 unless
stated.

**Decision (Carlos, 2026-12-20, 04-09 checkpoint): every recommendation accepted.** A1–A4, B1–B3 and C1–C3 stand as
stated in the last column; the remaining aliasing in phase 4's sounds is a choice. A fix (A1/A2 with the cap, B1 with
the tables' top) is a later plan's, only if heard.

| # | Source | Verdict | Proposal and cost | Recommendation |
|---|---|---|---|---|
| A1 | FM, cap on, full-index stack with feedback 7 (17 of 64) | Below. The 04-02 feedback residual ("meant to sound noisy", docs/FM.md), now seen in every algorithm. | Fold feedback into the cap's bandwidth (scale fb by the note's room): about 0 cycles a frame (once a note), but it moves the fm golden and every capped patch with feedback. | **Accept** (as 04-02) |
| A2 | FM, cap on, feedback 0, five cases | Below by 1–14 dB. Every operator at full level, Carson's rule edge. | Lower BAND_LIMIT 0.45 → 0.35 (0 cycles a frame; once a note). Every capped bright patch gets a little darker, and the fm / fm_beat / sound_beat goldens move. | **Accept**. Revisit with A1 in a later plan if heard. The factory patches pass. |
| A3 | FM, cap off | Below (42 of 64), known since 04-02. The cap is on by default (Carlos, 2026-12-18), and turning it off is the player's choice on SOUND page 2. | Remove the option (0 cycles), or warn on screen. | **Accept**: an explicit setting |
| A4 | FM at note 127 / the moving extremes | Meets with the cap on, except feedback 7. The pitch never passes MIDI 127, and the step stays within 0.45. | none | **Accept** |
| B1 | CLOUD, reso 99 near the cutoff (20 of 48) | Below by up to 6.4 dB. The table residual is raised by the Q = 20 peak. | Lower the tables' top from 16 to 14 kHz, regenerating cloud_saw.c. That costs 0 cycles and the same memory, but loses 2 kHz of brightness at high notes, and the cloud and cloud_beat goldens move. | **Accept**. The factory patches pass, and the alias sits at the resonance's own frequency. |
| B2 | CLOUD at note 127 (+200 cents) | Below by 4–6 dB. Table 0's interpolation images. | A longer table 0 or cubic interpolation: about +4 cycles per oscillator per sample at the top octave only, with a golden change if any test plays there. | **Accept** (above note 96, not gated) |
| B3 | CLOUD at tune +1200 on note 127 | The step is clamped at 0.45 Fs: a pitch above Nyquist was asked for. | none | **Accept** |
| C1 | KIT hats | Below at every setting. The FM sidebands fold, all above 2 kHz (A2k −103 / −84 dBFS by default). | (a) Accept, 0 cycles. (b) A Carson cap per hit, about 0 cycles a frame (20 cycles a hit); but the default would need β ≤ 1.1 rad (index 0.17 turns instead of 0.64), a different, much less metallic hat, and the kit golden moves. (c) 4× oversampling of the two hat voices: +2 × 2 × ~590 ≈ **+2 360** at ×2. No budget. | **Accept**. Carlos accepted the hats by ear in 03-02. The folded sidebands are inharmonic partials in the same 7–20 kHz region as the unfolded ones. |
| C2 | KIT click at its extreme tune | Below (−63.5 dB). The parabola's 5th harmonic. | The FM table sine for the click: about +3 cycles a sample on the click voice while it sounds (5 ms), and the kit golden moves. | **Accept** (extreme tune only) |
| C3 | KIT kick, snare, toms, clap | Meet the threshold's numbers, or not a source | none | none |

Two documentation slips were found, with no sound change:
- the BELL comment in `core/voice/fm_patches.c` (fixed in 04-09 Task 3);
- the shifted headers in 04-02-EVIDENCE.md (kept as a historical record; this report supersedes that table).

## Sources

- The `/aliasing-auditor` method: Blackman-Harris window, SAR, A2k (the skill's step 2). Its decision table (`13`
  §8) gives the fixes above. Oversampling is costed and not proposed for the hats (rule: never by default).
- Carson's rule, and FM spectra as Bessel sidebands: J. Chowning, "The synthesis of complex audio spectra by means
  of frequency modulation", JAES 21(7), 1973.
- The TPT SVF does not alias: it is the bilinear transform of a linear filter (Zavalishin, "The Art of VA Filter
  Design" 2.1.0, ch. 3–4).

Deviations from the published method:
- The KIT uses predicted partials instead of the skill's tone sweep, because the voices are hits, not tones.
- The skill's 1–19 kHz sine sweep at 44.1 / 48 kHz is replaced by the voices' own notes at the one rate the FM-1
  runs (24 MHz / 544). This is the 04-02 / 04-04 practice.

## Appendix: the reports

These are `make alias-audit`'s three new reports as of plan 04-09, verbatim. The 04-02 / 04-04 reruns are
unchanged from those plans' EVIDENCE.

### FM (`build/gcc/fm_audit.txt`)

```text
threshold: SAR >= 60.0 dB, AMAX <= -70.0 dB (20 Hz..16 kHz), notes <= 96
grid: every operator at ratio 1, level 99 (the full-index stack); alg 1..8 = fm_tone ALG 0..7
alg fb cap note   SAR dB  AMAX dB   fa Hz   A2k dB  A2k dBFS  verdict
  1  0   0   24     48.8    -50.9   14100    -64.9     -75.0  FAIL
  1  0   0   48      0.3    -11.9   11153    -14.4     -24.2  FAIL
  1  0   0   72     -3.1    -11.2   11318    -11.8     -21.5  FAIL
  1  0   0   96     -4.5    -11.2    1152    -11.2     -20.7  FAIL
  1  7   0   24     20.8    -37.4   13089    -40.5     -53.3  FAIL
  1  7   0   48      1.0     -9.6   14292    -10.5     -22.9  FAIL
  1  7   0   72     -5.8     -8.5    7490    -10.1     -23.7  FAIL
  1  7   0   96    -11.5     -6.6   15145     -8.7     -23.2  FAIL
  2  0   0   24     73.3    -79.6    5783    -91.1    -102.6  pass
  2  0   0   48      4.2     -9.3   14292    -17.4     -28.7  FAIL
  2  0   0   72     -3.2     -5.2    4380     -5.9     -17.1  FAIL
  2  0   0   96     -6.6     -5.4    1270     -5.4     -16.4  FAIL
  2  7   0   24     25.7    -19.4   12389    -22.5     -60.1  FAIL
  2  7   0   48     12.7      3.6   13769     -1.1     -38.7  FAIL
  2  7   0   72     -1.6     -1.9   11347     -4.1     -21.3  FAIL
  2  7   0   96    -12.4     -2.5    6444     -5.5     -21.0  FAIL
  3  0   0   24     79.1    -81.9    4279    -85.5     -99.4  pass
  3  0   0   48     38.2    -34.2   15077    -89.4    -103.0  FAIL
  3  0   0   72     -0.2     -1.9    3827     -5.1     -18.7  FAIL
  3  0   0   96     -3.6     -0.9   12229     -4.4     -17.8  FAIL
  3  7   0   24     25.9    -44.4    3266    -46.0     -58.7  FAIL
  3  7   0   48     13.6    -21.5    7752    -23.2     -35.7  FAIL
  3  7   0   72      1.0     -6.4   10106    -10.3     -23.2  FAIL
  3  7   0   96     -8.7      2.1    6444     -1.4     -18.3  FAIL
  4  0   0   24     79.1    -81.9    4279    -85.5     -99.4  pass
  4  0   0   48     38.2    -34.2   15077    -89.4    -103.0  FAIL
  4  0   0   72     -0.2     -1.9    3827     -5.1     -18.7  FAIL
  4  0   0   96     -3.6     -0.9   12229     -4.4     -17.8  FAIL
  4  7   0   24     73.1    -80.6    4213    -88.4    -101.9  pass
  4  7   0   48     22.9    -29.7   15600    -32.0     -45.0  FAIL
  4  7   0   72     -1.9     -1.3    5068     -2.3     -17.8  FAIL
  4  7   0   96     -9.0      3.4   13993     -1.0     -18.1  FAIL
  5  0   0   24     91.8    -89.7     322    -89.7     -99.7  pass
  5  0   0   48     91.6    -91.3     659    -91.3    -101.0  pass
  5  0   0   72     90.1    -90.7    6274    -94.9    -104.5  pass
  5  0   0   96     10.1     -4.5   14815    -57.6     -67.0  FAIL
  5  7   0   24     77.3    -86.6      93    -86.6    -100.1  pass
  5  7   0   48     24.6    -34.5    4874    -36.4     -48.4  FAIL
  5  7   0   72     14.8    -12.5   13246    -15.9     -29.5  FAIL
  5  7   0   96      2.5     -0.6    4022     -8.9     -27.3  FAIL
  6  0   0   24     91.8    -89.7     322    -89.7     -99.7  pass
  6  0   0   48     91.6    -91.3     659    -91.3    -101.0  pass
  6  0   0   72     90.1    -90.7    6274    -94.9    -104.5  pass
  6  0   0   96     10.1     -4.5   14815    -57.6     -67.0  FAIL
  6  7   0   24     72.4    -85.1      93    -85.1     -97.9  pass
  6  7   0   48     19.4    -29.8    4874    -31.8     -42.4  FAIL
  6  7   0   72      9.8     -9.5   13246    -13.0     -23.5  FAIL
  6  7   0   96     -3.9     -0.0    4022     -8.3     -21.2  FAIL
  7  0   0   24     89.3    -92.5      28    -92.5     -95.2  pass
  7  0   0   48     90.3    -94.1     126    -94.1     -96.6  pass
  7  0   0   72     90.7    -94.8     518    -94.8     -97.3  pass
  7  0   0   96     20.5    -21.2   14815    -74.4     -76.6  FAIL
  7  7   0   24     79.4    -92.2      28    -92.2     -96.1  pass
  7  7   0   48     27.1    -46.6    4874    -48.6     -51.9  FAIL
  7  7   0   72     17.7    -25.8   13246    -29.2     -33.0  FAIL
  7  7   0   96      9.7    -18.2    4022    -26.5     -30.8  FAIL
  8  0   0   24     88.9    -92.5      28    -92.5     -93.1  pass
  8  0   0   48     90.1    -94.1     126    -94.1     -94.4  pass
  8  0   0   72     90.9    -94.8     518    -94.8     -95.1  pass
  8  0   0   96     96.6   -100.8    2088   -122.1    -122.1  pass
  8  7   0   24     88.8    -92.5      28    -92.5     -94.1  pass
  8  7   0   48     76.3    -86.5   15993    -94.1     -95.5  pass
  8  7   0   72     54.7    -58.2   14815    -94.8     -96.3  FAIL
  8  7   0   96     38.3    -39.7   14815    -70.0     -71.6  FAIL
  1  0   1   24     74.0    -83.2    7778    -90.4    -100.5  pass
  1  0   1   48     86.6    -94.2     126    -94.2     -97.7  pass
  1  0   1   72     89.2    -75.2    1052    -75.2     -94.8  pass
  1  0   1   96     96.6   -100.8    2088   -122.1    -122.1  pass
  1  7   1   24     80.3    -67.4     649    -67.4     -99.9  FAIL
  1  7   1   48     89.6    -94.1     126    -94.1     -98.4  pass
  1  7   1   72     89.3    -78.3    1052    -78.3     -95.8  pass
  1  7   1   96     96.6   -100.8    2088   -122.1    -122.1  pass
  2  0   1   24     73.3    -79.6    5783    -91.1    -102.6  pass
  2  0   1   48     80.8    -86.6     755    -86.6     -96.1  pass
  2  0   1   72     89.9    -92.5    1052    -92.5     -98.3  pass
  2  0   1   96     85.7    -86.9   14815   -122.4    -121.1  pass
  2  7   1   24     27.7    -45.6   13185    -45.9     -59.5  FAIL
  2  7   1   48     36.6    -35.3   15993    -73.8     -85.5  FAIL
  2  7   1   72     86.2    -84.7   15862    -91.5     -98.6  pass
  2  7   1   96     96.6   -100.8    2088   -122.1    -122.1  pass
  3  0   1   24     79.1    -81.9    4279    -85.5     -99.4  pass
  3  0   1   48     82.1    -57.9   15993    -61.5    -100.0  FAIL
  3  0   1   72     83.5    -82.4   15862    -94.8    -100.0  pass
  3  0   1   96     91.7    -95.9    4181   -123.1    -130.2  pass
  3  7   1   24     25.9    -44.4    3266    -46.0     -58.7  FAIL
  3  7   1   48     17.5    -18.6   14292    -20.5     -37.6  FAIL
  3  7   1   72     67.7    -70.9   15862    -94.8     -95.2  pass
  3  7   1   96     91.1    -95.3    4181   -121.6    -129.0  pass
  4  0   1   24     79.1    -81.9    4279    -85.5     -99.4  pass
  4  0   1   48     82.1    -57.9   15993    -61.5    -100.0  FAIL
  4  0   1   72     83.5    -82.4   15862    -94.8    -100.0  pass
  4  0   1   96     91.7    -95.9    4181   -123.1    -130.2  pass
  4  7   1   24     73.1    -80.6    4213    -88.4    -101.9  pass
  4  7   1   48     41.9    -44.0   15993    -73.6     -83.9  FAIL
  4  7   1   72     90.8    -94.3    1041    -94.3     -97.3  pass
  4  7   1   96     91.6    -96.7    4181   -122.5    -129.4  pass
  5  0   1   24     91.8    -89.7     322    -89.7     -99.7  pass
  5  0   1   48     91.6    -91.3     659    -91.3    -101.0  pass
  5  0   1   72     90.1    -90.7    6274    -94.9    -104.5  pass
  5  0   1   96     60.6    -56.4   14815   -107.0    -111.5  FAIL
  5  7   1   24     77.3    -86.6      93    -86.6    -100.1  pass
  5  7   1   48     24.6    -34.5    4874    -36.4     -48.4  FAIL
  5  7   1   72     16.2    -17.1   14292    -17.4     -31.9  FAIL
  5  7   1   96     51.1    -51.3   14815    -94.3     -95.4  FAIL
  6  0   1   24     91.8    -89.7     322    -89.7     -99.7  pass
  6  0   1   48     91.6    -91.3     659    -91.3    -101.0  pass
  6  0   1   72     90.1    -90.7    6274    -94.9    -104.5  pass
  6  0   1   96     60.6    -56.4   14815   -107.0    -111.5  FAIL
  6  7   1   24     72.4    -85.1      93    -85.1     -97.9  pass
  6  7   1   48     19.4    -29.8    4874    -31.8     -42.4  FAIL
  6  7   1   72     12.7    -17.0   14292    -17.3     -25.8  FAIL
  6  7   1   96     45.8    -46.3   14815    -89.2     -89.4  FAIL
  7  0   1   24     89.3    -92.5      28    -92.5     -95.2  pass
  7  0   1   48     90.3    -94.1     126    -94.1     -96.6  pass
  7  0   1   72     90.7    -94.8     518    -94.8     -97.3  pass
  7  0   1   96     69.2    -69.2   14815   -117.2    -118.5  FAIL
  7  7   1   24     79.4    -92.2      28    -92.2     -96.1  pass
  7  7   1   48     27.1    -46.6    4874    -48.6     -51.9  FAIL
  7  7   1   72     20.1    -31.6   14292    -32.0     -35.4  FAIL
  7  7   1   96     46.0    -46.6   14815    -89.5     -98.9  FAIL
  8  0   1   24     88.9    -92.5      28    -92.5     -93.1  pass
  8  0   1   48     90.1    -94.1     126    -94.1     -94.4  pass
  8  0   1   72     90.9    -94.8     518    -94.8     -95.1  pass
  8  0   1   96     96.6   -100.8    2088   -122.1    -122.1  pass
  8  7   1   24     88.8    -92.5      28    -92.5     -94.1  pass
  8  7   1   48     76.3    -86.5   15993    -94.1     -95.5  pass
  8  7   1   72     54.7    -58.2   14815    -94.8     -96.3  FAIL
  8  7   1   96     38.3    -39.7   14815    -70.0     -71.6  FAIL
summary cap off: 42 of 64 cases fail
summary cap on : 22 of 64 cases fail: alg 1 fb 7 note 24, alg 2 fb 7 note 24, alg 2 fb 7 note 48, alg 3 fb 0 note 48, alg 3 fb 7 note 24, alg 3 fb 7 note 48, alg 4 fb 0 note 48, alg 4 fb 7 note 48, alg 5 fb 0 note 96, alg 5 fb 7 note 48, alg 5 fb 7 note 72, alg 5 fb 7 note 96, alg 6 fb 0 note 96, alg 6 fb 7 note 48, alg 6 fb 7 note 72, alg 6 fb 7 note 96, alg 7 fb 0 note 96, alg 7 fb 7 note 48, alg 7 fb 7 note 72, alg 7 fb 7 note 96, alg 8 fb 7 note 72, alg 8 fb 7 note 96

factory patches (their own cap, DRIFT and vibrato depths 0 for a steady tone), measured against each patch's own partials (FACTORY_PARTIALS); AMAX relative to the strongest partial; 3 s rendered, the last 65 536 samples measured (the modulators' decays over); partials +-16 bins (+-10.8 Hz): a decaying partial is wider than the window's main lobe (the bell: -29 dB 7 bins out)
patch  note   SAR dB  AMAX dB   fa Hz   A2k dB  verdict
bass     24   3016.9   -300.0       0  -3048.0  pass
bass     48    108.4   -120.5      77   -120.5  pass
bass     72    102.1   -116.0     250   -116.0  pass
bass     96    101.3   -115.1    1035   -115.1  pass
bell     24     59.1    -67.9      54    -67.9  FAIL
bell     48     57.0    -68.6     250    -68.6  FAIL
bell     72     57.0    -68.8    1035    -68.8  FAIL
bell     96     57.0    -69.1    4197   -118.8  FAIL
lead     24    113.8   -120.1      77   -120.1  pass
lead     48    102.3   -115.8     250   -115.8  pass
lead     72    101.4   -115.1    1035   -115.1  pass
lead     96    103.3   -111.5    2143   -124.0  pass
keys     24    106.6   -115.9      21   -115.9  pass
keys     48    103.0   -119.6     143   -119.6  pass
keys     72    103.8   -121.1    6398   -121.7  pass
keys     96    104.4   -111.2    2143   -123.0  pass

extremes: note 127, steady (the threshold is reported above note 96, not gated); AMAXF = to Nyquist
alg fb cap note   SAR dB  AMAX dB  AMAXF dB   fa Hz  verdict
  1  0   0  127     -8.0     -4.1      -4.1    6486  below
  1  0   1  127     90.2    -94.2     -94.2   12549  meets
  1  7   0  127    -12.0     -2.1      -2.1    6058  below
  1  7   1  127     90.2    -94.2     -94.2   12549  meets
  8  0   0  127     90.2    -94.2     -94.2   12549  meets
  8  0   1  127     90.2    -94.2     -94.2   12549  meets
  8  7   0  127     21.9    -23.9     -17.5    6486  below
  8  7   1  127     46.9    -46.7     -29.0    6486  below

extremes: note 120, rise +1200 cents (held at MIDI 127), DRIFT 100 cents (0.05 Hz), vibrato 100 cents (0.1 Hz), 6 s; frames of 8192 at hop 4096, the pitch from the voice's own per-tick steps
alg fb cap  top MIDI  low MIDI  max step  <=0.45  finite  frames(span<=5c)  worst SAR  worst AMAX  top-frame SAR  top-frame AMAX
  1  0   0    127.00    125.64    0.2843  yes     yes                   14       -8.6       -4.1           -8.3            -7.0
  1  0   1    127.00    125.64    0.2843  yes     yes                   14       68.3      -68.3           79.8           -83.9
  1  7   0    127.00    125.64    0.2843  yes     yes                   14      -12.6       -3.3          -11.7            -8.8
  1  7   1    127.00    125.64    0.2843  yes     yes                   14       68.3      -68.3           79.8           -83.9
  8  0   0    127.00    125.64    0.2843  yes     yes                   14       68.3      -68.3           79.8           -83.9
  8  0   1    127.00    125.64    0.2843  yes     yes                   14       68.3      -68.3           79.8           -83.9
  8  7   0    127.00    125.64    0.2843  yes     yes                   14       24.4      -29.8           24.5           -35.9
  8  7   1    127.00    125.64    0.2843  yes     yes                   14       48.9      -48.8           48.9           -51.8
max step: the largest phase step of any operator, turns a sample (operators at ratio 1 here: the note's own step, which core/ clamps at NPIQ_PITCH_INC_MAX = 0.45)
not finite: 0
```

### CLOUD (`build/gcc/cloud_audit.txt`)

```text
threshold: SAR >= 60.0 dB, AMAX <= -70.0 dB (20 Hz..16 kHz), notes <= 96
wave  osc filter     note   SAR dB  AMAX dB   fa Hz   A2k dB  A2k dBFS  verdict
saw     1 open         24     74.7    -92.2      28    -92.2     -96.7  pass
saw     1 open         48     85.4    -94.0     126    -94.0     -98.2  pass
saw     1 open         72     80.5    -93.0    8253    -94.9     -99.0  pass
saw     1 open         96     82.9    -89.9    6042    -91.4     -95.5  pass
saw     1 r99  7.9k    24     58.0    -67.5    7887    -92.2     -96.7  FAIL
saw     1 r99  7.9k    48     73.8    -77.1    7861    -94.0     -98.2  pass
saw     1 r99  7.9k    72     71.3    -68.3    7730    -94.9     -99.0  FAIL
saw     1 r99  7.9k    96     73.3    -67.8    8135    -91.5     -95.0  FAIL
saw     1 r99 11.8k    24     60.0    -69.6   11866    -92.2     -96.7  FAIL
saw     1 r99 11.8k    48     70.8    -75.5   11916    -94.0     -98.2  pass
saw     1 r99 11.8k    72     65.4    -63.6   11916    -94.9     -99.0  FAIL
saw     1 r99 11.8k    96     76.8    -76.4   12486    -91.4     -95.3  pass
saw     1 r99 15.8k    24     71.4    -91.3    8966    -92.2     -96.7  pass
saw     1 r99 15.8k    48     76.1    -81.3   15816    -94.0     -98.2  pass
saw     1 r99 15.8k    72     70.1    -69.6   15816    -94.9     -99.0  FAIL
saw     1 r99 15.8k    96     79.1    -81.4   14579    -91.4     -95.3  pass
saw     2 open         24     78.8    -96.0      28    -96.0     -98.3  pass
saw     2 open         48     86.2    -92.3     137    -92.3     -98.4  pass
saw     2 open         72     80.6    -91.3    7340    -93.5    -100.5  pass
saw     2 open         96     83.1    -88.3    2048    -88.9     -96.0  pass
saw     2 r99  7.9k    24     61.8    -71.0    7852    -96.0     -98.3  pass
saw     2 r99  7.9k    48     74.1    -77.3    7867    -92.3     -98.4  pass
saw     2 r99  7.9k    72     69.7    -63.7    7867    -93.1    -100.2  FAIL
saw     2 r99  7.9k    96     73.8    -66.5    7944    -89.6     -96.0  FAIL
saw     2 r99 11.8k    24     64.4    -75.6   11884    -96.0     -98.3  pass
saw     2 r99 11.8k    48     71.6    -74.6   11814    -92.3     -98.4  pass
saw     2 r99 11.8k    72     67.5    -65.0   11775    -93.3    -100.4  FAIL
saw     2 r99 11.8k    96     74.2    -68.6   12106    -89.2     -96.1  FAIL
saw     2 r99 15.8k    24     75.2    -94.0   15849    -96.0     -98.3  pass
saw     2 r99 15.8k    48     72.2    -75.9   15810    -92.3     -98.4  pass
saw     2 r99 15.8k    72     66.1    -66.3   15938    -93.4    -100.4  FAIL
saw     2 r99 15.8k    96     79.5    -80.8   14187    -89.1     -96.0  pass
pulse   1 open         24     76.3    -92.4      38    -92.4     -90.9  pass
pulse   1 open         48     86.5    -94.0     126    -94.0     -92.2  pass
pulse   1 open         72     82.2    -93.0    7730    -94.9     -93.0  pass
pulse   1 open         96     85.6    -89.9    6042    -91.4     -89.5  pass
pulse   1 r99  7.9k    24     59.7    -68.4    7854    -92.4     -90.9  FAIL
pulse   1 r99  7.9k    48     75.1    -77.1    7861    -94.0     -92.2  pass
pulse   1 r99  7.9k    72     72.1    -68.3    7730    -94.9     -93.0  FAIL
pulse   1 r99  7.9k    96     80.8    -82.9    6042    -91.5     -89.0  pass
pulse   1 r99 11.8k    24     61.8    -69.7   11833    -92.4     -90.9  FAIL
pulse   1 r99 11.8k    48     72.4    -75.5   11785    -94.0     -92.2  pass
pulse   1 r99 11.8k    72     65.1    -63.6   11916    -94.9     -93.0  FAIL
pulse   1 r99 11.8k    96     76.9    -76.4   12486    -91.4     -89.2  pass
pulse   1 r99 15.8k    24     73.1    -91.4    8966    -92.4     -90.9  pass
pulse   1 r99 15.8k    48     77.8    -84.0   15686    -94.0     -92.2  pass
pulse   1 r99 15.8k    72     75.2    -81.0   14009    -94.9     -93.0  pass
pulse   1 r99 15.8k    96     83.0    -86.0   12486    -91.4     -89.3  pass
pulse   2 open         24     79.4    -96.3      28    -96.3     -92.6  pass
pulse   2 open         48     87.3    -92.3     137    -92.3     -92.4  pass
pulse   2 open         72     82.5    -91.5    7867    -93.5     -94.5  pass
pulse   2 open         96     85.5    -88.9      57    -88.9     -90.0  pass
pulse   2 r99  7.9k    24     62.2    -70.9    7983    -96.3     -92.6  pass
pulse   2 r99  7.9k    48     75.7    -77.7    7999    -92.3     -92.4  pass
pulse   2 r99  7.9k    72     70.0    -63.7    7867    -93.2     -94.2  FAIL
pulse   2 r99  7.9k    96     70.7    -66.5    7944    -89.6     -90.0  FAIL
pulse   2 r99 11.8k    24     66.3    -75.6   11884    -96.3     -92.6  pass
pulse   2 r99 11.8k    48     73.2    -76.2   11946    -92.3     -92.4  pass
pulse   2 r99 11.8k    72     68.6    -65.0   11775    -93.3     -94.4  FAIL
pulse   2 r99 11.8k    96     72.8    -68.6   12106    -89.2     -90.0  FAIL
pulse   2 r99 15.8k    24     76.1    -94.7   15849    -96.3     -92.6  pass
pulse   2 r99 15.8k    48     74.0    -75.9   15810    -92.3     -92.4  pass
pulse   2 r99 15.8k    72     68.2    -66.3   15938    -93.4     -94.4  FAIL
pulse   2 r99 15.8k    96     82.7    -85.6   14589    -89.1     -90.0  pass
summary: 20 of 64 cases fail: saw 1 osc r99  7.9k 24; saw 1 osc r99  7.9k 72; saw 1 osc r99  7.9k 96; saw 1 osc r99 11.8k 24; saw 1 osc r99 11.8k 72; saw 1 osc r99 15.8k 72; saw 2 osc r99  7.9k 72; saw 2 osc r99  7.9k 96; saw 2 osc r99 11.8k 72; saw 2 osc r99 11.8k 96; saw 2 osc r99 15.8k 72; pulse 1 osc r99  7.9k 24; pulse 1 osc r99  7.9k 72; pulse 1 osc r99 11.8k 24; pulse 1 osc r99 11.8k 72; pulse 2 osc r99  7.9k 72; pulse 2 osc r99  7.9k 96; pulse 2 osc r99 11.8k 72; pulse 2 osc r99 11.8k 96; pulse 2 osc r99 15.8k 72

factory patches (DRIFT and vibrato depths 0 for a steady tone; their own spread, filter, oscillators); 8 s rendered, the last 65 536 samples measured (envelopes settled)
patch  note   SAR dB  AMAX dB   fa Hz   A2k dB  verdict
warm     24     92.2    -94.8      38    -94.8  pass
warm     48     93.3    -97.5     268    -97.5  pass
warm     72     89.6    -93.9     277    -93.9  pass
warm     96     79.4    -78.7     555    -78.7  pass
glass    24     88.1    -93.2      28    -93.2  pass
glass    48     93.4    -97.8     267    -97.8  pass
glass    72     86.9    -87.9    1343    -87.9  pass
glass    96     86.1    -83.0    4296    -91.9  pass
dark     24     90.6    -93.1      22    -93.1  pass
dark     48     93.1    -95.5      71    -95.5  pass
dark     72     91.9    -97.1     184    -97.1  pass
dark     96     87.1    -88.8     185    -88.8  pass
breath   24     90.2    -93.7      28    -93.7  pass
breath   48     93.3    -96.1     125    -96.1  pass
breath   72     88.9    -93.6     516    -93.6  pass
breath   96     87.3    -89.3    2388    -91.7  pass

extremes: note 127 steady (tune moves the oscillators past the note's clamp; their step is clamped at 0.45); reported, not gated; AMAXF = to Nyquist
wave  tune filter     note   SAR dB  AMAX dB  AMAXF dB   fa Hz  verdict
saw      0 open        127     66.0    -66.2     -66.2    3855  below
saw    200 open        127     62.8    -64.1     -64.1    4687  below
saw   1200 open        127     -inf    -48.6     -48.6   11029  below
saw      0 r99 15.8k   127     73.9    -75.3     -75.3    3855  meets
pulse    0 open        127     66.0    -66.2     -66.2    3855  below
pulse  200 open        127     62.8    -64.1     -64.1    4687  below
pulse 1200 open        127     -inf    -48.6     -48.6   11029  below
pulse    0 r99 15.8k   127     73.9    -75.3     -75.3    3855  meets

extremes: note 120, rise +1200 cents (held at MIDI 127), DRIFT 100 cents (0.05 Hz, each oscillator), vibrato 100 cents (0.1 Hz), 6 s, filter open; frames of 8192 at hop 4096, the pitch from each oscillator's own per-tick step
wave  osc  top MIDI  low MIDI  max step  <=0.45  finite  frames(span<=5c)  worst SAR  worst AMAX
saw     1    127.00    125.56    0.2844  yes     yes                   11       65.9      -72.8
saw     2    128.41    125.46    0.3084  yes     yes                    6       66.2      -72.9
pulse   1    127.00    125.56    0.2844  yes     yes                   11       65.9      -72.8
pulse   2    128.41    125.46    0.3084  yes     yes                    6       66.2      -72.9
not finite: 0
```

### KIT (`build/gcc/kit_audit.txt`)

```text
KIT by predicted partials: the voice's deterministic part at 32 x Fs, its energy above Fs/2 folded (first 200 ms, velocity 127, level 100)
threshold numbers (not a gate for the KIT): PAR >= 60 dB, AMAX <= -70 dB in 20 Hz..16 kHz
voice  case       tune color cents    PAR dB   PARF dB  AMAX dB    fa Hz   A2k dBFS  check dB  PARon  PARsin AMAXsin  verdict
kick   default       0    40     0     125.8     120.5   -151.4    15271     -183.4    -84.6   84.0   125.9  -152.0  meets
kick   hi c0      1200     0  1200     117.5     112.3   -136.8    15846     -172.6    -80.1   75.6   122.6  -147.2  meets
kick   hi c100    1200   100  1200      96.7      91.7   -118.6    15171     -153.6    -79.9   60.9   121.4  -143.7  meets
snare  default       0    60     0     114.1     108.6   -129.5    14086     -191.8     -2.5   75.9   114.2  -133.3  meets
snare  hi c0      1200     0  1200      97.5      91.0    -99.2    13756     -154.3    -92.9   63.8   132.2  -148.2  meets
snare  hi c100    1200   100  1200   noise only at this colour                                            n/a  n/a
chat   default       0    40     0      -1.7       1.7      2.0    14691     -103.3    -88.0   -1.8    -1.8     2.0  below
chat   hi c0      1200     0  1200     -68.7      19.9     75.8    15441     -200.7    -95.7  -25.6   -68.7    75.8  below
chat   hi c100    1200   100  1200     -73.5      12.8     79.9    15441     -164.4    -91.6  -34.9   -73.6    79.9  below
ohat   default       0    40     0      -1.7       1.7      3.1    14691      -83.5    -68.0   -1.8    -1.8     3.1  below
ohat   hi c0      1200     0  1200     -78.9      19.9     95.3    15441     -200.1    -76.1  -35.6   -78.9    95.3  below
ohat   hi c100    1200   100  1200     -83.7      12.8     99.4    15441     -163.7    -71.2  -44.9   -83.7    99.4  below
clap   default       0    40     0   noise only: no deterministic part, nothing above Nyquist to fold   n/a
clap   hi c0      1200     0  1200   noise only: no deterministic part, nothing above Nyquist to fold   n/a
clap   hi c100    1200   100  1200   noise only: no deterministic part, nothing above Nyquist to fold   n/a
ltom   default       0    40     0     129.6     124.2   -148.9    15756     -195.6    -84.6  107.3   129.7  -150.8  meets
ltom   hi c0      1200     0  1200     115.3     110.0   -127.4    13301     -177.0    -72.5   76.6   125.0  -142.5  meets
ltom   hi c100    1200   100  1200     103.3      97.9   -117.8    14721     -166.9    -72.5   71.5   121.7  -139.0  meets
htom   default       0    40     0     121.4     116.0   -138.4    14096     -187.2    -81.2  102.5   121.8  -141.3  meets
htom   hi c0      1200     0  1200     105.0      99.7   -112.2    15986     -167.5    -69.3   71.8   138.5  -149.4  meets
htom   hi c100    1200   100  1200      92.2      87.5   -100.9    14296     -155.3    -69.3   66.7   129.7  -140.6  meets
click  default       0    40     0      78.6      74.1    -80.9    13316     -172.4    -11.1   45.0   105.1  -112.2  meets
click  hi c0      1200     0  1200      62.2      62.2    -63.5    11881     -192.4   -109.0   32.0    91.6   -97.9  below
click  hi c100    1200   100  1200      62.2      62.2    -63.5    11881     -200.3     -1.4   32.0    91.6   -97.9  below

PAR, PARF, AMAX, A2k: the hit after a 1 ms fade-in (the tone). PARon: PAR with the hit's start from silence included. PARsin, AMAXsin: the model with a true sine instead of the voice's parabola (diagnosis: what the FM sidebands alone fold)
check: the replica at Fs against the voice's render, residual dB (deterministic voices exact up to float; snare/click noise at default colour not replicated: their check is the residual of the noise share)
below the threshold's numbers: chat: default, hi c0, hi c100
below the threshold's numbers: ohat: default, hi c0, hi c100
below the threshold's numbers: click: hi c0, hi c100
```

# Phase 5 (plan 05-07)

Plan 05-07, Task 2 (`/aliasing-auditor`). Phase 5 cannot close until every alias in its signal path has been measured
and kept or removed on purpose (SPECIAL-FLOWS). This part covers what 05-07 changed (the limiter's peak hold, the echo
loop's ADAA1), the WEAR saturation options left open by 05-02, and PUMP again. The threshold and the grid below were
written and committed before anything was measured.

## Threshold (fixed before measuring)

The 04-04 threshold, unchanged, at Fs = 24 MHz / 544 = 44 117.647 Hz, with tools/alias/alias_common.py's measure
(04-09): an 8192-point Blackman-Harris window, harmonics k·f0 folded with ±6 bins, alias = everything else in
20 Hz – 16 kHz.

- **SAR ≥ 60 dB**: harmonic power over non-harmonic power.
- **AMAX ≤ −70 dB**: the largest non-harmonic component re the fundamental.
- A2k (the largest alias below 2 kHz, dBFS) is reported beside them.

## Grid (fixed before measuring)

Each grid is the one its plan fixed; 05-07 adds no case to them, only the after column (and, for WEAR, the options).

| Source | Grid | Before | Gated |
|---|---|---|---|
| Limiter (05-01, docs/MIX.md "Limiter aliasing") | Sines at 1 / 5 / 10 / 15 kHz, stereo-linked, +6 and +12 dB over the threshold, 1.5 s; onset (first 8192 frames) and steady (from 0.5 s) frames. The kick-like burst (55 Hz, τ 150 ms, +12 dB): power 2–16 kHz, reported. | The 05-01 table (no hold) | yes |
| Echo loop (05-03, docs/FX.md "Aliasing") | Echo alone, 100 ms, tone open, return 100 %, feedback 50 / 100 / 120 %, sines 1 and 5 kHz at −12 and 0 dBFS held into its send, measured after 2 s; the ±5 % diagnostic beside the grid's measure. The half-rate round trip (6 sines, gated A10 ≤ −60 dB) and the reverb (reported) are rerun with it. | The 05-03 table (plain soft clip) | reported (the 05-03 form: the loop self-oscillates through the clip) |
| PUMP (05-04, docs/PUMP.md "Aliasing") | The gain alone, 16 hits a second, attacks 0 and 30, sines 1 / 2 / 5 / 10 / 15 / 19 kHz at −12 dBFS: largest folded sideband and folded power. | The 05-04 table | reported; re-confirmed (no PUMP code changed) |
| WEAR saturation options (05-02, docs/WEAR.md "Aliasing", item 1) | Saturation alone at 50 and 100 %, sines 1 / 5 / 10 / 15 kHz at −12 and 0 dBFS (16 cases), at the stage's settled coefficients, after one second. Options: (c) the stage as built (ADAA1); (a) second-order ADAA on the same cubic, in double and in float32 step by step; (b) the whole stage (crossfade inside) at 2 Fs through core/fx/halfrate.h's half-band. | The 05-02 table (ADAA1, the C) | yes, per option |

Checks on the WEAR models, fixed with the grid:
- **Model check.** The (c) model must match the C stage's measurement (`wear_aliasing.py`) within 1 dB in SAR and
  AMAX in all 16 cases, or no model is trusted and the work stops.
- **float32.** (a)'s pass/fail and its eps come from the float32 model; any case where float32 is worse than double
  by more than 3 dB (SAR or AMAX) is flagged.
- **Dry/wet alignment.** At amount 50 %, the stage's response (output over input, a −40 dBFS sine where the curve is
  linear) at 5 / 10 / 15 / 20 kHz, for (c) (wet ½ sample behind the dry), (a) (1 sample) and (a) with the dry
  delayed 1 sample; (b) keeps dry and wet in one path.
- **Engage of (b).** From amount 0 (bypass, the half-band's state 0) a 1 kHz sine at −12 dBFS with the amount
  ramping 0 → 40 % over one 32-frame tick: the largest first difference |y[n] − y[n−1]| in the 10 ms from the
  engage must not exceed (c)'s under the same ramp by more than 1 %; the transient (output minus the same with the
  half-band primed) is reported in dBFS.
- **Cost and state.** Per option: cycles a frame at ×2 (op counts, the project's ×2 rule, beside the 05-02
  saturation line of 476.9) and bytes of state. Estimates, not built.

Not audited, with the reason:
- **Mix and pan** (05-01): gains and a constant-power pan law, per TRACK, ramped once a chunk; linear in the signal.
- **Reverb** (05-03): a linear FDN at Fs/2 (its modulation is a slow delay drift, no non-linearity); its 05-03
  numbers are rerun with the echo for the record.
- **The SIGNAL scope (D2)**: reads the bus, writes nothing into it (test_scope checks the output is unchanged).

## Results (`make alias-phase5`, 2026-12-23)

`make alias-phase5` reruns `alias-limiter`, `alias-fx`, `alias-pump` and `alias-wear` on the code as built, then
`tools/alias/wear_options.py`. Reports: `build/gcc/limiter_alias.txt`, `fx_alias.txt`, `pump_alias.txt`,
`wear_alias.txt`, `wear_options.txt`.

### Classification (the skill's step 1)

| Source | Class | Why |
|---|---|---|
| Limiter | Time-varying gain (a product, no static curve) | The gain is a function of the peaks: its corners and its ripple at f0 make sidebands that fold. |
| Echo loop | Non-linear loop | A soft clip (cubic, ceiling 0.8) inside a feedback loop at Fs/2, with the tone filter and the wow in the loop. |
| PUMP | Time-varying gain | A ramped envelope from the key TRACK: its corners only. |
| WEAR saturation | Smooth static non-linearity, hard beyond the knee | The cubic S(u) = u − 4u³/27 is flat at ±1.5 (a corner in the second derivative), after up to 18 dB of drive. |

### Limiter: before (05-01, no hold) and after (5 ms hold)

Onset and steady frames are equal in both runs; one row per case.

| f0 | over | before SAR / AMAX | after SAR / AMAX | largest alias after | verdict after |
|---|---|---|---|---|---|
| 1 kHz | +6 dB | 62.6 / −66.6 | 61.2 / −68.8 | 883 Hz | FAIL (1.2 dB short) |
| 1 kHz | +12 dB | 61.9 / −66.2 | 52.8 / −63.6 | 883 Hz | FAIL |
| 5 kHz | +6 dB | 55.2 / −59.9 | 83.6 / −92.7 | 4 960 Hz | pass |
| 5 kHz | +12 dB | 48.2 / −52.6 | 75.4 / −92.7 | 4 960 Hz | pass |
| 10 kHz | +6 dB | 51.3 / −54.9 | 86.3 / −99.7 | 10 038 Hz | pass |
| 10 kHz | +12 dB | 48.4 / −53.8 | 77.3 / −95.8 | 9 608 Hz | pass |
| 15 kHz | +6 dB | 56.4 / −58.8 | 84.3 / −94.9 | 14 961 Hz | pass |
| 15 kHz | +12 dB | 46.9 / −49.3 | 75.7 / −93.2 | 10 098 Hz | pass |

**0 of 16 → 12 of 16.** The kick-like burst, power 2–16 kHz: −66.8 dB → **−73.0 dB** (unlimited −120.2 dB).

The 1 kHz cases (4 of 16) still fail. Their alias is one line 117 Hz below f0. A 1 kHz cycle is 44.12 samples, so
the sampled peak repeats its pattern every 1 / 0.1176 ≈ 8.5 cycles (8.5 ms). A 5 ms hold runs out between two of the
pattern's highest peaks, so the gain releases and attacks again 117 times a second. Proposals, not applied: a hold of
at least 10 ms (0 cycles; a longer duck after each peak), or a true-peak detector (interpolate the peak between
samples: about +10 cycles a frame). The higher sines' patterns repeat faster than 5 ms and pass.

### Echo loop: before (05-03, plain soft clip) and after (ADAA1)

The grid's measure, then the ±5 % diagnostic (the wow's smear left out):

| fb | f0 | in | before: grid SAR / AMAX | after: grid SAR / AMAX | before: ±5 % SAR / AMAX | after: ±5 % SAR / AMAX |
|---|---|---|---|---|---|---|
| 50 % | 1 kHz | −12 | 51.2 / −51.1 | 51.3 / −51.2 | 61.8 / −63.1 | 62.0 / −63.2 |
| 50 % | 1 kHz | 0 | 51.2 / −51.3 | 51.3 / −51.3 | 62.0 / −63.3 | 62.2 / −63.4 |
| 50 % | 5 kHz | −12 | 24.2 / −25.0 | 26.0 / −27.8 | 51.6 / −58.9 | 52.0 / −59.7 |
| 50 % | 5 kHz | 0 | 24.9 / −26.5 | 26.1 / −27.8 | 45.0 / −47.4 | 51.9 / −59.9 |
| 100 % | 1 kHz | −12 | 38.6 / −46.1 | 39.9 / −46.0 | 43.1 / −53.2 | 43.5 / −54.7 |
| 100 % | 1 kHz | 0 | 45.4 / −49.1 | 49.3 / −50.5 | 60.0 / −61.2 | 60.3 / −61.2 |
| 100 % | 5 kHz | −12 | 7.5 / −7.0 | 14.1 / −13.8 | 41.1 / −44.8 | 47.3 / −58.5 |
| 100 % | 5 kHz | 0 | 14.9 / −14.7 | 19.0 / −18.8 | 24.1 / −28.0 | 43.7 / −47.4 |
| 120 % | 1 kHz | −12 | 30.4 / −35.0 | 33.0 / −44.2 | 37.4 / −52.9 | 34.8 / −50.4 |
| 120 % | 1 kHz | 0 | 40.3 / −42.5 | 45.6 / −48.9 | 59.9 / −61.0 | 60.4 / −61.1 |
| 120 % | 5 kHz | −12 | 4.9 / −4.6 | 8.7 / −9.7 | 15.8 / −26.7 | 14.4 / −30.4 |
| 120 % | 5 kHz | 0 | 13.7 / −14.0 | 17.4 / −16.8 | 20.5 / −24.6 | 37.1 / −41.4 |

Of the 48 numbers, ADAA1 improves 42 (by up to 19.6 dB: ±5 %, 100 %, 5 kHz, 0 dBFS), leaves 2 within 0.05 dB and
makes 4 worse: 100 %, 1 kHz, −12 dBFS, grid AMAX by 0.1 dB; 120 %, 1 kHz, −12 dBFS, ±5 % SAR and AMAX by 2.6 and
2.5 dB; 120 %, 5 kHz, −12 dBFS, ±5 % SAR by 1.4 dB. At 120 % the loop self-oscillates, and the half sample given back
moves its period, so the frame lands on a different state. The grid's measure stays far below the threshold, as in 05-03,
because the wow's smear is counted as alias. The half-rate round trip is unchanged (6 of 6 pass, the same numbers);
the reverb is unchanged.

### PUMP: re-confirmed

Every number equals the 05-04 table (docs/PUMP.md "Results"): no PUMP code changed. Every folded sideband is below
−87 dBFS. Nothing to correct.

### WEAR saturation options (`build/gcc/wear_options.txt`)

**Model check: ok.** The (c) model matches the C (`wear_tone`) within 0.05 dB in SAR and AMAX in all 16 cases.

**ADAA2's eps in float32.** 10 978 sample triples that take the general branch, checked against a Gauss-Legendre
quadrature of the mean of S under the hat. Below eps 0.01 float32 loses up to 1.2e-3 to cancellation; at **0.03**
the largest error is 3.4e-5 (the midpoint approximation's own, 2.6e-5 in double). No case of the grid is more than
3 dB worse in float32 than in double (0 flagged).

SAR / AMAX in dB; ✓ pass, ✗ FAIL:

| % | f0 | in | (c) as built (C) | (a) ADAA2, float32 | (b) 2 Fs + ADAA1 | (b) 2 Fs, plain curve |
|---|---|---|---|---|---|---|
| 50 | 1 kHz | −12 | 90.2 / −94.1 ✓ | 90.2 / −94.1 ✓ | 90.2 / −94.1 ✓ | 90.2 / −94.1 |
| 50 | 1 kHz | 0 | 85.6 / −88.7 ✓ | 89.3 / −94.1 ✓ | 90.2 / −94.1 ✓ | 89.6 / −94.1 |
| 50 | 5 kHz | −12 | 88.9 / −92.7 ✓ | 88.9 / −92.6 ✓ | 88.9 / −92.7 ✓ | 88.9 / −92.7 |
| 50 | 5 kHz | 0 | 62.1 / −63.3 ✗ | 73.5 / −76.7 ✓ | 80.4 / −81.2 ✓ | 63.5 / −65.3 |
| 50 | 10 kHz | −12 | 57.7 / −58.2 ✗ | 70.2 / −70.7 ✓ | 95.4 / −99.8 ✓ | 94.3 / −99.8 |
| 50 | 10 kHz | 0 | 32.7 / −33.9 ✗ | 43.5 / −45.5 ✗ | 81.3 / −83.0 ✓ | 57.9 / −59.1 |
| 50 | 15 kHz | −12 | 48.3 / −48.1 ✗ | 54.3 / −54.2 ✗ | 90.8 / −94.9 ✓ | 90.5 / −94.9 |
| 50 | 15 kHz | 0 | 28.8 / −28.7 ✗ | 33.1 / −32.9 ✗ | 60.4 / −60.7 ✗ | 30.9 / −31.2 |
| 100 | 1 kHz | −12 | 85.3 / −88.0 ✓ | 89.1 / −94.1 ✓ | 90.4 / −94.1 ✓ | 89.8 / −94.1 |
| 100 | 1 kHz | 0 | 55.7 / −58.2 ✗ | 64.2 / −65.6 ✗ | 87.3 / −94.1 ✓ | 69.7 / −76.7 |
| 100 | 5 kHz | −12 | 56.4 / −56.7 ✗ | 69.6 / −73.3 ✓ | 78.7 / −79.9 ✓ | 61.6 / −62.3 |
| 100 | 5 kHz | 0 | 31.0 / −31.1 ✗ | 49.2 / −49.9 ✗ | 48.0 / −47.7 ✗ | 30.1 / −31.5 |
| 100 | 10 kHz | −12 | 29.1 / −29.8 ✗ | 41.6 / −42.3 ✗ | 66.5 / −67.0 ✗ | 54.7 / −55.3 |
| 100 | 10 kHz | 0 | 18.5 / −19.8 ✗ | 24.8 / −27.8 ✗ | 46.7 / −47.2 ✗ | 21.5 / −22.0 |
| 100 | 15 kHz | −12 | 20.7 / −20.6 ✗ | 2.8 / −2.6 ✗ | 52.0 / −52.3 ✗ | 31.5 / −31.8 |
| 100 | 15 kHz | 0 | 16.7 / −16.8 ✗ | −6.9 / +7.1 ✗ | 33.7 / −34.1 ✗ | 14.3 / −15.0 |
| | | | **4 of 16** | **7 of 16** | **10 of 16** | (reference) |

(a) in double gives the same numbers as float32 to 0.1 dB. The largest alias below 2 kHz with (b) is −59.1 dBFS or
lower in every case; with (c) it reaches −31.4 dBFS (wear_alias.txt).

**The stage's response** (a −40 dBFS sine, where the curve is linear; output over input, dB). At 100 % the make-up
adds +4.2 dB:

| amount | option | 5 kHz | 10 kHz | 15 kHz | 20 kHz |
|---|---|---|---|---|---|
| 50 % | (c) ADAA1, wet ½ sample behind the dry | −0.17 | −1.47 | −3.59 | −5.73 |
| 50 % | (a) ADAA2, wet 1 sample behind | −1.07 | −4.75 | −5.90 | −3.66 |
| 50 % | (a) with the dry delayed 1 sample | −0.51 | −2.76 | −6.24 | −9.40 |
| 50 % | (b) 2 Fs, one path | +0.14 | −0.17 | −0.71 | −1.47 |
| 100 % | (c) | +3.68 | +1.83 | −2.10 | −12.46 |
| 100 % | (a) | +2.71 | −3.07 | −28.19 | −6.07 |
| 100 % | (b) | +4.10 | +3.68 | +2.94 | +1.83 |

On a linear signal Bilbao's second-order ADAA is the 3-tap mean (u[n] + u[n−1] + u[n−2]) / 3. That mean has a zero
at Fs/3 (14.7 kHz). So (a) darkens the wet far more than (c), and at 100 % it nearly removes a 15 kHz fundamental,
while that sine's aliases, lower down, are kept. That is why its 15 kHz SAR is negative. Delaying the dry does not
help it.

**Engage of (b) from the bypass** (amount 0 → 40 % over one tick, 1 kHz at −12 dBFS; the largest first difference in
the 10 ms after the engage; (c) 0.0362, the sine alone 0.0357):

| (b) variant | largest step | vs (c) |
|---|---|---|
| raw (the half-band's state from 0) | 0.1493 | +312 % OVER |
| primed (the half-band run all along) | 0.0399 | +10 % OVER |
| crossfade from the bypass, 1 tick | 0.0414 | +14.5 % OVER |
| crossfade, 4 ticks | 0.0369 | +1.8 % OVER |
| crossfade, 16 ticks (11.6 ms) | 0.0357 | −1.3 % ok |

Raw, the transient peaks at −14.5 dBFS: a click. Priming is not enough. The path is about 2.5 samples late (the
half-band's group delay), so going from the undelayed bypass to it is itself a step. A 16-tick crossfade from the
bypass into the path (and back, on the way out) removes it, for about 1 multiply-add a sample while it runs and a
4-byte counter.

**Cost and state** (the kernels in `tools/alias/wear_options_kernels.c` compiled for the target. tools/cost/'s static
model counts every branch, so these are upper bounds, in cycles a frame × 2, make cost's form. The calibration copy
of (c) costs 480.4 against make cost's wear_sat at 476.9, +0.7 %.):

| option | cycles a frame × 2 | over (c) | % of the ceiling (4 896) | state |
|---|---|---|---|---|
| (c) as built | 476.9 | — | — | 8 B |
| (a) ADAA2 | 2 099.0 | +1 618.6 | +33.1 % | 16 B (+8) |
| (a) + the dry delayed 1 | 2 133.4 | +1 653.0 | +33.8 % | 24 B (+16) |
| (b) 2 Fs + half-band | 1 298.8 | +818.4 | +16.7 % | 104 B (+96), + 4 B for the crossfade |

The engine has 112 B left of its 24 576 (after 05-07's +8). (b) would leave 12 B. The WEAR line is already 1 135
against `NPIQ_CYC_WEAR` 230 (05-02).

## Verdicts and proposals (the skill's step 3)

For Carlos at the 05-07 checkpoint. Costs are cycles a frame at ×2.

**Decision (Carlos, 2026-12-23, 05-07 checkpoint): every recommendation accepted.** P1 the hold kept, the 1 kHz cases
accepted; P2 ADAA1 kept, the darker repeats accepted (no tone change); P3 nothing to do; P4 WEAR saturation **(c)**,
as built: the remaining folds at full drive on full-scale highs are part of the degradation chain, and (b) stays the
documented fix if it is ever heard. No core/ change follows from this audit.

| # | Source | Verdict | Proposal and cost | Recommendation |
|---|---|---|---|---|
| P1 | Limiter, 5 ms hold | 12 of 16 meet the threshold (0 before). The 1 kHz cases are 1.2 and 6.4 dB short: the sampled peak's 8.5 ms pattern. | A 10 ms hold (0 cycles; the duck lasts longer after each peak) or a true-peak detector (about +10). | **Keep the hold; accept the 1 kHz cases.** The kick's highs improved by 6 dB, and a sustained full-scale 1 kHz sine over the threshold is not the bus's normal material. |
| P2 | Echo loop, ADAA1 | 42 of 48 numbers better, 4 worse by up to 2.6 dB (120 %). The loop still fails the grid's measure, as in 05-03: wow smear plus the clip in a self-oscillating loop. | Already applied. The loss in the loop is for Carlos to judge by ear (Task 3: per-repeat magnitude). | **Keep.** |
| P3 | PUMP | Re-confirmed, unchanged. | none | none |
| P4 | WEAR saturation | (c) 4 of 16, (a) 7 of 16, (b) 10 of 16. (a) is not cheaper in the static model, and it darkens the wet (a zero at Fs/3). (b) fixes everything at −12 dBFS up to 15 kHz at 50 % and the 1 kHz cases at 0 dBFS. | (a) +1 619 and +8 B: not recommended. (b) +818 and +100 B, with a 16-tick crossfade at the engage. | **(c), accept**, unless the demo (Task 3) is heard as harsh. WEAR is the degradation chain: its line is already 5× over, and the remaining folds sit at full drive on full-scale highs. If it is heard: (b). |

Sources: Parker, Zavalishin, Le Bivic, "Reducing the aliasing of nonlinear waveshaping using continuous-time
convolution", DAFx-16 (ADAA1); Bilbao, Esqueda, Parker, Välimäki, "Antiderivative antialiasing for memoryless
nonlinearities", IEEE Signal Processing Letters 24(7), 2017 (ADAA2; its ill-conditioned cases); Valenzuela and
Constantinides, IEE Proc. G 130(6), 1983 (the polyphase half-band). One departure from the published method: inside
the knee (a)'s second divided difference is computed in closed form (the complete homogeneous polynomials h1 and h3),
so the common case has no division and no cancellation.

# Phase 6 (plan 06-01): the TAPE

Plan 06-01, Task 2 (`/aliasing-auditor`). The TAPE records the worn master at Fs/2 through the half-band decimator
and plays it back at 25–200 % (or reversed) through a four-point Hermite read and the half-band interpolator
(docs/TAPE.md). The threshold and the grid below were written and committed before anything was measured.

## Threshold (fixed before measuring)

The 04-04 threshold, unchanged, at Fs = 24 MHz / 544 = 44 117.647 Hz, with tools/alias/alias_common.py's measure
(an 8192-point Blackman-Harris window, harmonics k·f0 folded with ±6 bins, alias = everything else in 20 Hz – 16 kHz).
The line itself is at Fs/2 (22 058.8 Hz): its cases are measured at Fs/2 with the band 20 Hz – 10 kHz.

- **SAR ≥ 60 dB**: harmonic power over non-harmonic power.
- **AMAX ≤ −70 dB**: the largest non-harmonic component re the fundamental.
- A2k (the largest alias below 2 kHz, dBFS) is reported beside them.

## Grid (fixed before measuring)

Through the C as built (a host build of core/tape, `host/tape_tone.c`), measured by `tools/alias/tape_aliasing.py`
(`make alias-tape`). Every case is gated; a case over the threshold goes to the checkpoint with its cause and a costed
remedy, and nothing is tuned to pass without being shown.

| Source | Grid | Where measured |
|---|---|---|
| R1. The record decimator | Sines at 1 / 5 / 10 kHz, −12 dBFS, through `npiq_tape_rec` (dub 0, input 100 %), after 0.5 s | the line, at Fs/2, band 20 Hz – 10 kHz |
| R2. Its stopband (reported) | Sines at 12 / 15 / 19 kHz, −12 dBFS, the same path: what is left in the line (dBFS), folded to 22 059 − f | the line, at Fs/2 |
| R3. The int16 clamp | Sines at 1 / 5 kHz driven 6 dB into the clamp (the tap at 2× full scale: a hard clip at Fs/2) | the line, at Fs/2, band 20 Hz – 10 kHz |
| P1. The read | The line filled with a sine at 1 / 5 / 10 kHz, −12 dBFS (written as int16 at Fs/2, the full 131 072-sample line of 06-01), played at 50 / 100 / 141 / 200 % and reversed (−100 %), the output at Fs, a frame away from the seam, after the glide | the TAPE's output, at Fs, band 20 Hz – 16 kHz; the harmonic is f·|v| |

The causes to look for, classified before measuring (the skill's step 1):
- **Varispeed folding (P1, v > 100 %).** The read resamples by v with no anti-alias filter of its own: line content
  above (Fs/4)/v (11 029 Hz / v) lands above the half-rate Nyquist and folds. A pure tone at f folds when f·v >
  11 029 Hz: 10 kHz at 141 and 200 %, 5 kHz at 200 % are expected to.
- **Interpolation images (P1, every v ≠ 100 %).** The Hermite's own images (a non-ideal interpolator), then the
  half-band interpolator's images above Fs/4.
- **The clamp (R3).** A hard clip at Fs/2: a discontinuity in the derivative, with no ADAA.
- **The decimator (R1, R2).** Linear; its only alias is the stopband's leak.

Not audited, with the reason: the dub (a gain), the crossfades and windows (gains of 32–135 samples, linear), the
PUMP on TRACK 4 (05-04's gain, already measured).

## Results (`make alias-tape`, 2026-12-23)

`build/gcc/tape_alias.txt`. 10 of 25 gated cases are over the threshold; each one's cause is below.

### R1. The record decimator: all pass

| tone | SAR | AMAX | A2k |
|---|---|---|---|
| 1 kHz | 79.8 dB | −93.2 dB | −105.7 dBFS |
| 5 kHz | 78.1 dB | −87.1 dB | −104.3 dBFS |
| 10 kHz | 73.6 dB | −85.2 dB | −102.7 dBFS |

### R2. The stopband (reported)

| tone | what is left in the line |
|---|---|
| 12 kHz | −53.2 dBFS at 10 059 Hz (−41.2 dB re the input): the half-band's transition band (11 029 – 12 000 Hz) |
| 15 kHz | the line holds 0 throughout: what is left is under 1 LSB (−84.3 dBFS), more than 72 dB under the input |
| 19 kHz | the same |

### R3. The int16 clamp: both over

| tone | SAR | AMAX | A2k |
|---|---|---|---|
| 1 kHz, 6 dB into the clamp | 38.7 dB | −42.0 dB at 7 058 Hz | −40.1 dBFS |
| 5 kHz, 6 dB into the clamp | 12.7 dB | −13.5 dB at 7 058 Hz | −25.4 dBFS |

A hard clip at Fs/2 with no ADAA: the classified cause. The clamp is reached only past ±2.0 (the line's full range,
6 dB over the master's full scale): overdub accumulation (dub and input both high; the 60 s test at 100 / 100 clamps
1.2 M times) or a bus driven past the limiter's input.

### P1. The read

| tone | 50 % | 100 % | 141 % | 200 % | −100 % |
|---|---|---|---|---|---|
| 1 kHz | 81.7 / −94.1 pass | 80.1 / −93.8 pass | 70.7 / −73.5 pass | 80.0 / −93.3 pass | 80.1 / −93.7 pass |
| 5 kHz | 27.4 / −27.4 at 8 531 Hz | 80.0 / −86.0 pass | 26.5 / −26.8 at 1 993 Hz | 43.7 / −43.7 at 12 058 Hz | 80.0 / −86.0 pass |
| 10 kHz | 3.8 / −3.8 at 6 032 Hz | 43.7 / −43.7 at 12 058 Hz | f·v = 14 100 Hz > Fs/4: −16.6 dBFS | f·v = 20 000 Hz > Fs/4: −12.3 dBFS | 43.7 / −43.7 at 12 058 Hz |

(Measured after T1 (a), the forward head at the integer 3, approved at the 06-01 checkpoint. Before it, at the
fraction 0.518: the same verdicts; 10 kHz at 200 % −25.3 dBFS, the Hermite's low-pass hiding part of the fold.)

(SAR dB / AMAX dB.) The causes, each matched to its frequency:
- **The Hermite's images (50 %, 141 %).** At v, the line's image at (Fs/2 − f) comes out at (Fs/2 − f)·v: 5 kHz at
  50 % → 8 530 Hz, 10 kHz at 50 % → 6 030 Hz. At 141 % the image (17 059 Hz × 1.41 = 24 053 Hz) passes the half-rate
  Nyquist and folds to 1 994 Hz: 5 kHz at 141 % → 1 993 Hz (A2k −39.2 dBFS). A four-point Hermite barely rejects a
  tone at 0.45 of the line's rate (10 kHz): its image is 3.8 dB under it.
- **The half-band interpolator's image (10 kHz at ±100 %, 5 kHz at 200 %).** A tone at 10 kHz in the half-rate
  domain images at 22 059 − 10 000 = 12 059 Hz, inside the half-band's transition band (−43.7 dB). The same at
  5 kHz × 200 %. Reverse is identical: the read is linear and does not care about direction.
- **Varispeed folding (10 kHz at 141 and 200 %).** As classified: the tone itself is above the half-rate Nyquist
  and only folded products come out.

**The read's passband (reported, not gated).** As first measured, the forward head started `NPIQ_TAPE_D` = 2.518 ahead
of the write head (the round trip, so a pass lands where it was read), so at 100 % every read was at the fraction 0.518, where the
Hermite is a low-pass: 9/8·cos(ω/2) − 1/8·cos(3ω/2) = −13.2 dB at 10 kHz, −0.7 dB at 5 kHz. Measured: −13.1 dB at
10 kHz, −1.4 dB at 5 kHz (with the half-band). Reversed (fraction 0) the same tones lose −0.1 and −0.6 dB. At input
100 % each pass re-records the playback, so the loss compounds: a generation loss steeper above 5 kHz than the
Fs/2 line's own. **T1 (a) applied** at the checkpoint: the head starts at `NPIQ_TAPE_HEAD` = 3; at 100 % forward now
−0.1 dB at 10 kHz, −0.6 dB at 5 kHz (as reversed), and test_passband holds 8 kHz flat within 0.5 dB through a pass.
The re-recorded layer moves D − 3 = −0.48 half-rate samples a pass (22 µs earlier; test_alignment). The cost: at
200 % every read lands on a sample too, so the fold of T4 comes out whole (10 kHz: −12.3 dBFS, −0.3 dB re the line).

## Verdicts and proposals

| # | Source | Verdict | Proposal and cost (estimates, not built) | Recommendation |
|---|---|---|---|---|
| T1 | Read at 100 %, the passband | −13 dB at 10 kHz, −1.4 dB at 5 kHz forward; compounds pass after pass | (a) Start the forward head at the integer 3 instead of 2.518: at 100 % every read lands on a sample, no loss at all; each pass lands 0.48 half-rate samples (22 µs) late, so the re-recorded layer drifts 22 µs a pass against the GRID (1 ms after 45 passes). 0 cycles. (b) A six-point interpolator (T2) halves the loss at 5 kHz and keeps 2.518. | **(a)**: 100 % is the TAPE's normal speed. **Approved and applied** (06-01 checkpoint, 2026-12-24); the drift is 22 µs *earlier* a pass. |
| T2 | Read at 50 % and 141 %: the Hermite's images | 5 kHz −27 dB, 10 kHz −4 dB at 50 %; 5 kHz folds to 2 kHz at 141 % | (a) A six-point interpolator (Lagrange or Niemitalo's 6p5o): about +30 cycles/frame ×2 (two more taps on each of two heads). (b) A band-limited polyphase read (16 taps × 32 phases, its cut at min(1, 1/v)): about +80 cycles/frame ×2 and a 2 KiB table; it also removes T4. | **Accept**: the images sit under program material that has little left above 5 kHz after WEAR. Re-open at the Task 3 listening if 50 % sounds metallic: (a) first. |
| T3 | Half-band interpolator's image | −43.7 dB at 12 059 Hz for a 10 kHz tone (any direction), and 5 kHz at 200 % | A longer half-band (halfband.h, shared with the FX): about +20 cycles/frame ×2 here, the same again in the FX if shared. | **Accept**: the transition band of an Fs/2 line (HANDOFF §5.1's 5.94 s). |
| T4 | Varispeed folding above 100 % | 10 kHz at 141 / 200 % fold whole | T2 (b) only. | **Accept** as the varispeed's character (a sampler's pitch-up). |
| T5 | The int16 clamp | SAR 39 / 13 dB at 6 dB into the clamp | An ADAA1 soft clip in the record (as the echo's loop, 05-07): about +25 cycles/frame ×2; it rounds the clamp, so the 60 s overdub at 100 / 100 still saturates, softer. | **Accept**: reached only by overdub accumulation past ±2.0; lower dub or input avoids it. |

Sources: Niemitalo, "Polynomial interpolators for high-quality resampling of oversampled audio", 2001 (the Hermite
and the 6p5o images); Laakso, Välimäki, Karjalainen, Laine, "Splitting the unit delay", IEEE Signal Processing
Magazine 13(1), 1996 (fractional-delay interpolators, their frequency response at half a sample); Valenzuela and
Constantinides, IEE Proc. G 130(6), 1983 (the polyphase half-band). No departure from the grid: every case was run as
committed in 844405e. Added beside it, not gated: the read's gain column and R2's "under 1 LSB" wording.

### Slices (plan 06-02): no new nonlinear path

The aliasing-auditor's step 1 (classification), on the slice path that 06-02 adds to `npiq_tape_play`:

- **The jump** is 06-01's crossfade between two read heads: a sum of two linear reads with linear weights over 32
  half-rate samples. Each head is the same Hermite read and half-band interpolator that P1 measured (T1–T4). Forward,
  a slice starts at fraction 0, so at 100 % it reads exact samples, as the loop start does.
- **The velocity** is a gain that ramps linearly to vel / 127 over the same 32 samples, then holds. That is amplitude
  modulation, not a static nonlinearity: it spreads a tone by about 1/1.45 ms around itself and folds nothing.
- **The click.** A jump is a step in the signal, softened by the crossfade. Its bound is 06-01's restart bound, which
  `test_slice_late` holds: 2nd difference 0.0090 against the bound 0.0111, with events every 3 to 40 frames. A jump
  never crossfades twice at once (06-02-AUDIT A2), so no step goes through without a fade.
- **The record** is unchanged. While armed, a chop is re-recorded through the same decimator and int16 clamp (R1, R3,
  T5).

So there is no new grid and no new threshold case. 06-01's verdicts T1–T5 cover the slices as they are.

### Glitch (plan 06-03): no new nonlinear path

The aliasing-auditor's step 1 (classification), on the second read head that 06-03 adds to `npiq_tape_play`:

- **Freeze and repeat** read a window of the loop over and over. A window's wrap is 06-01's crossfade (two linear
  reads, linear weights over 32 half-rate samples), the same as a slice's jump. The repeated window is a periodic
  signal: spectral lines at 1 / window (21.5 Hz for freeze, 2.1–33 Hz for the repeats at 124 bpm) around the program.
  That is the effect, not a fold.
- **Half speed** multiplies the head's speed by k = 1 − p / 254 (0.5 at the fixed intensity 127). It is the same
  Hermite read and half-band interpolator. At the TAPE's 100 % it is T2's 50 % case, accepted at 06-01. **Not in
  06-01's grid:** half speed at a TAPE speed under 50 % reads under 25 % (12.5 % at the slowest). The Hermite's images
  grow as the speed falls (T2: 10 kHz −4 dB at 50 %), so there they are louder than anything measured. Left open for
  the 06-03 checkpoint's listening; the remedy is T2's (a), a six-point interpolator, if it sounds metallic.
- **Reverse** negates the speed: T1–T5 hold with the sign flipped. 06-01 measured them reversed.
- **The level** is a gain that ramps linearly to p / 127 over 32 samples (G1), like a slice's velocity. That is
  amplitude modulation, not a static nonlinearity.
- **The click.** `test_glitch_return` holds the entry, 35 wraps, a re-take and the release under 06-01's restart
  bound: 2nd difference 0.00458 against 0.01112, the same run without a gesture 0.00495. A wrap never crossfades
  while another crossfade runs: the take waits, `glitch_late`.
- **Recording during a gesture (7a)** re-records the glitch through the same decimator and int16 clamp (R1, R3, T5).

So there is no new nonlinear path and no new threshold case. One case falls outside 06-01's grid: half speed under a
TAPE speed of 50 %.

## Phase 6 close (plan 06-05)

Plan 06-05, Task 1 (`/aliasing-auditor`). Two cases that 06-01's grid does not cover. The grid was copied from
06-05-PLAN.md AC-1 into `tools/alias/tape_aliasing.py`'s header and committed alone before any run (e07e3c3). That
commit also records what AC-1 leaves open:
- the stacked case's signs;
- the start of P2's frame;
- J1's amplitude and loop;
- the jumps' spacing;
- the spectrum's frames.

`make alias-phase6` runs alias-tape (unchanged: 10 of 25 over, as above), then P2 and J1 into
`build/gcc/tape_alias6.txt`. It is not part of make test.

### Classification (the skill's step 1)

- **P2, half speed under a slow TAPE.** The same Hermite read and half-band interpolator as P1, at a composed speed
  v × k of 12.5–25 %. The cause looked for is T2's: the Hermite's image of a line tone at f sits at (Fs/2 − f) in the
  line. Read at v × k, it comes out at (Fs/2 − f) × v × k. Nothing folds (v × k < 100 %).
- **J1, a jump.** 06-01's crossfade, two linear reads with linear weights over 32 half-rate samples. It is not a
  static nonlinearity and not stationary, so SAR does not apply. The gate is the step it leaves: the 2nd difference
  against 06-01's restart bound, the method of `test_glitch_return`.

### P2: all eight over, as classified

The word is written to `glitch_req` and taken by `npiq_tape_begin`. The frame starts 0.5 s after the take, past the
glide and the ramp.

| tone | TAPE 25 % (12.5 %) | 35 % (17.5 %) | 50 % (25 %) | −35 %, reverse + half (+17.5 %) |
|---|---|---|---|---|
| 5 kHz | 26.5 / −26.5 at 2 133 Hz | 26.5 / −26.1 at 2 984 Hz | 26.5 / −26.6 at 4 265 Hz | 26.5 / −26.1 at 2 984 Hz |
| 10 kHz | 3.8 / −3.8 at 1 508 Hz, A2k −20.3 dBFS | 3.8 / −3.9 at 2 111 Hz | 3.8 / −3.8 at 3 016 Hz | 3.8 / −3.9 at 2 111 Hz |

(SAR dB / AMAX dB.) Every image is where the classification puts it: (22 059 − f) × v × k. For example,
12 059 × 0.125 = 1 507 Hz.

The image's level re the tone does not depend on the speed: 26.5 dB at 5 kHz and 3.8 dB at 10 kHz, the same as T2 at
50 %. It is set by where the tone sits in the line's band, f / (Fs/2). A slow read only moves the image down, and
under 2 kHz only at the slowest (10 kHz at 12.5 %). 06-03's note expected the images to be louder under 25 %. The
measurement corrects that: they are no louder, only lower in frequency.

The read's passband at 10 kHz is −4.5 dB, the Hermite at fractional positions, as T2.

### J1: every jump under the bound

A 999.8 Hz sine loop at −12 dBFS (1 935 periods in 42 692 half-rate samples, the seam continuous), the TAPE at 100 %,
seed 605. Each jump is gated from 64 frames before it to 64 after its crossfade.

| jumps | count | worst 2nd difference | median | sidebands, worst / median (reported) |
|---|---|---|---|---|
| slices | 64 | 0.00842 | 0.00584 | −14.8 / −19.9 dB |
| repeat 1/16 wraps | 64 | 0.00880 | 0.00564 | −14.4 / −31.2 dB |
| gesture entries | 8 | 0.00510 | 0.00508 | −89.9 / −92.0 dB (no jump: the take is at the flow head) |
| gesture releases | 8 | 0.00880 | 0.00818 | −14.3 / −14.3 dB |
| loop starts | 13 | 0.01042 | 0.00875 | −15.3 / −16.8 dB |
| slices under DUB 50 % | 8 | 0.00705 | 0.00559 | −15.0 / −19.8 dB |
| slice_near under DUB | 8 | 0.00509 | 0.00507 | −87.0 / −88.5 dB (lands where the head is) |

The bound is 0.01112. All 173 jumps are under it, so J1 passes. The sine's own 2nd difference is 0.00507. The
sidebands (the largest non-harmonic component in a 2048-sample frame centred on the crossfade) are the jump itself: a
phase step in a sine, spread by a 1.45 ms fade. They are reported, not gated.

### Outside the grid: the punch-in

J1's overdub run arms the TAPE in the middle of a loop, the way 06-03's glitch demo does (7a). That arm leaves a step
in the line, heard on every pass after it:
- 2nd difference 0.0576 at its worst, median 0.0405 over 13 passes: 5× the restart bound.
- 0.0207 where a later pass re-recorded it, at half its level (dub 50 %).

The settings were ramped before the arm, so the step is the arm alone. Two causes:
- **The decimator rests while disarmed.** `npiq_tape_rec` does not run it while disarmed. At the arm it resumes from
  stale state, here zeros, and its transient is written into the line.
- **Nothing fades the write.** From the arm on, the write is in × input + old × dub; before it, the line held old.
  With other material on the bus this is a step of (in × input + old × (dub − 1)) at the arm's position. The
  punch-out does the same in reverse. Here it measured 0.0016, because the bus re-recorded the same sine.

| # | Source | Measured | Proposal and cost (estimates, not built) | Recommendation |
|---|---|---|---|---|
| R4 | Punch-in and punch-out mid-loop | 0.0576 at the arm's position, 5× the restart bound | A punch fade: a write weight ramped 0→1 at the arm and 1→0 at the disarm over NPIQ_TAPE_RAMP (32 half-rate samples), s = old + a × (in × input + old × (dub − 1)). Also keep the decimator running while the TAPE plays, so it is primed at the arm. About +3 cycles a half-rate sample on the armed path: about +1.5 cycles/frame ×2 on make cost, which counts the armed path. Priming the decimator while disarmed adds nothing to that bound, which already counts it armed. One float of state. | Put to the 06-05 checkpoint (decision 4). It is a core change, so it is a plan of its own with a golden prediction; tape_glitch's 7a arm would move. |

## Phase 6 verdicts (closing table)

| # | Source | Measured | Verdict | Remedy and cost (not built) | Recommendation |
|---|---|---|---|---|---|
| T1 | Read at 100 %, the passband | −0.1 dB at 10 kHz after (a) | Fixed at 06-01 (head at the integer 3) | none | closed |
| T2 | The Hermite's images, 50 % / 141 % | 5 kHz −27 dB; 10 kHz −4 dB; 5 kHz folds to 2 kHz at 141 % | Over; accepted at 06-01 | (a) six-point read, about +30 cycles/frame ×2; (b) polyphase, about +80 ×2 and 2 KiB | accept (06-01) |
| T3 | The half-band interpolator's image | −43.7 dB at 12 059 Hz | Over; accepted | a longer half-band, about +20 ×2 | accept (06-01) |
| T4 | Varispeed folding above 100 % | 10 kHz at 141 / 200 % fold whole | Over; accepted as the varispeed's character | T2 (b) | accept (06-01) |
| T5 | The int16 clamp | SAR 39 / 13 dB, 6 dB in | Over; accepted | ADAA1 soft clip, about +25 ×2 | accept (06-01) |
| P2 | Half speed under a slow TAPE (12.5–25 %) | 5 kHz −26.5 dB; 10 kHz −3.8 dB; 10 kHz at 12.5 % images at 1 508 Hz (A2k −20.3 dBFS) | Over: T2's images, the same level at any speed, moved down by v × k | (a) T2 (a), about +30 cycles ×2; (b) clamp v × k at 25 %, about 2 cycles: it keeps the images above 3 kHz for a 10 kHz tone but does not lower them | **(a) accept**, as heard at 06-03. The clamp buys only the image's frequency. |
| J1 | Slice, window, gesture and loop jumps (173) | worst 0.01042 against 0.01112 | Pass | none | closed |
| R4 | Punch-in and punch-out mid-loop (outside the grid) | 0.0576, 5× the bound; after 06-06: in 0.00520, out 0.00128 | Pass (06-06) | the punch fade and the decimator running while playing, built in 06-06 | closed (gated in alias-phase6) |

R4 closed by plan 06-06. The write fades over NPIQ_TAPE_RAMP: pw 0→1 from a mid-loop arm, and 1→0 over a 32-sample
tail after a disarm, with rec already IDLE. The write is s = old + pw × (in × input + old × (dub − 1)); at pw = 1 it
is the old expression, bit for bit. The decimator runs whenever the TAPE plays. `make alias-phase6` now gates the
punch rows: 13 punch-ins worst 0.00520 (a sine of its own measures 0.00507), the punch-out 0.00128, both under
0.01112. Still outside the fix: a stop or a panic while armed still cuts the write with no fade (test_punch reports
0.07965), put to the 06-06 checkpoint. 06-06-EVIDENCE.md.

Sources:
- Niemitalo, "Polynomial interpolators for high-quality resampling of oversampled audio", 2001: the Hermite's images
  and their level against the tone's position in the band.
- Laakso, Välimäki, Karjalainen and Laine, "Splitting the unit delay", IEEE Signal Processing Magazine 13(1), 1996.
- Valenzuela and Constantinides, IEE Proc. G 130(6), 1983: the polyphase half-band (the decimator R4 resumes).
- 06-01's restart bound (tests/test_tape.c test_seam, test_glitch_return).

Departures from the grid, all written in e07e3c3 before the run:
- J1's window runs from 64 frames before a jump to 64 after its crossfade. That is stricter than ±64 around the take,
  because it includes the crossfade's end.
- The spectrum is each jump's frame against the sine, not the output minus an ideal crossfaded loop.

After the first run, two changes:
- `tape_tone jump` ramps the overdub settings before the arm, so the step is the arm alone.
- It ends with a disarm and one more loop, so the punch-out is heard.

These moved only the punch rows and the loop starts' row. The extra loop added two loop starts (11 → 13; worst 0.01042
both times). The other J1 rows are the same as the first run's, to the digit.

## Phase 7: the TAPE's USB source (plan 07-04)

`/aliasing-auditor`, Task 1.

**Classification (step 1).** No new nonlinear path:
- The computer's audio enters as (L + R) × 2⁻²⁴, at most ±1.0, under `tape_san`'s ±4 clamp, so the clamp is never
  reached by the input alone.
- The input goes through a linear crossfade into the same half-band decimator and int16 clamp as the bus (R1, R2, R3).
- The monitor adds it to TRACK 4's strip, a linear path.
- The sample-rate conversion from the computer's rate to Fs is fm1-base's (a boundary of the plan, checked at [M0]).

**Measurement (step 2).** The equivalence was measured, not the spectra:
- For tones at 1, 5 and 10 kHz (passband, R1) and 12, 15 and 19 kHz (stopband, R2), at −12 dBFS, over 24 000 frames,
  the line recorded from the USB input was compared with the line the bus path records from the same mono signal
  (`npiq_tape_rec`, L = R).
- They are equal **bit for bit** (`tests/test_start.c`, `test_alias_same_path`).
- So 06-01's R1 numbers (SAR 73.6–79.8 dB, A2k ≤ −102.7 dBFS), R2's stopband leak (−41.2 dB re the input at 12 kHz,
  under 1 LSB from 15 kHz) and R3's clamp hold unchanged for the USB source.

**Verdict (step 3).** Nothing to propose. The 48 kHz content of a computer above Fs/4 (11 kHz) folds exactly as the
bus's own does (R2); the half-band's transition band (11–12 kHz) is the only leak, as in 06-01.

### Phase 7 close (plan 07-07)

Phase 7 added no other nonlinear path. The SCENES morph, save/load, MIDI, the clock, the legends, SETUP and the
opening touch no signal. The USB source (above) is the only new audio input, so nothing new was measured. Carlos
decided this on 2026-12-28 (decision 4).


