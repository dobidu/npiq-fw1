# 04-02 Evidence

## Task 1: one FM voice

What was built:
- `core/voice/fm.{h,c}`:
  - 4 sine operators and the 8 algorithms. The table lives in fm.c and the test's own copy, and docs/FM.md
    will get the same.
  - Feedback on operator 4, as the mean of its last two outputs.
  - An envelope per operator on npiq_pmod's 32-sample tick.
  - One `npiq_pmod` per voice.
- The pool (Task 2's API) was written alongside, because the single-voice tests drive it with one voice. Its own
  tests (stealing, mono) belong to Task 2.

`tests/test_fm.c` (816 checks, gcc = clang, fm hash `c66bf9ee`):

| AC | Measured |
|----|----------|
| AC-1 graphs | The voice's sine error is e = 0.00109. The bound is e plus the downstream phase error, 2π × index × e per stage, at levels 80 and 99. Every algorithm stays within it. At level 80 the worst is 0.0040 (bound 0.0050, alg 0); at level 99 the 4-stack reaches 1.74 (bound 2.35). **The polynomial sine's error is amplified through deep stacks at full index; this weighs on Task 2's sine choice.** Carriers found by sound alone: 0x1 ×4, 0x5, 0x7, 0x7, 0xF, giving counts 1, 1, 1, 1, 2, 3, 3, 4; a modulator alone is exactly silent |
| AC-2 pitch | Tables 0–3 and a user table, notes 12..120 every 7: worst **0.051 cent** (limit 1). AC-08: +37 cents on E measures 37 ± 1. Ratio and detune (coarse 0/1/2/7 × fine 0/50/99 × detune −50/0/+50): worst **0.009 cent** (limit 0.1) |
| AC-3 envelopes | Attack 1 ms to 10 s reaches full within 33 samples. Decay to sustain 0/50/80 is within 0.5 dB at D + 32 and not before D − 33. Release reaches −60 dB at R ± 32, and 0 after. The step is constant within a tick. No value below 1e-20 other than 0, no subnormals. Velocity follows −(s/7)·40·(127−vel)/126 dB within 1e-4, so s 7 at velocity 1 gives −40 dB. **Onset exact to the sample** at 51 tick phases: with attack 0 the first sample is nonzero; with an attack it is 0 at the note's sample and rising from the next |
| AC-4 feedback | 8 algorithms × feedback 0..7 × notes 0..127 every 3: finite, peak 1.00000 (bound 1.0011); 10 s at feedback 7 on notes 24, 60, 96. Energy above Fs/4 at feedback 7: **−39.7 dB** (note 24), **−31.0 dB** (note 48), against −2.6 / −2.4 dB without the mean |
| AC-6 (voice) | Bit-identical at blocks 1, 7, 64, 128, 1 000 and random against 256, poly and mono, 1 and 6 voices. n = 0 leaves the pool byte-identical. The render adds into the buffer; an idle pool writes nothing |

### Deviations during Task 1

- **D1, feedback depth.** The plan had NPIQ_FM_FB_TURNS = INDEX_MAX / 4 = 0.5 turn (π rad) at k = 7. Measured: at
  0.5 turn the averaged feedback is noise (−1.6 dB above Fs/4), and so is the unaveraged one (−6 dB).
  Scanning β with the mean of two: clean up to 0.30 turn (−39.8 / −31.1 dB at notes 24 / 48), chaotic from 0.35.
  Without the mean it breaks at 0.20. So k = 7 is now **0.3 turn (1.9 rad)**, written as a measured constant in fm.h.
- **D2, envelope state independent of the split.** The first version accumulated `e += k·de` per segment and
  recomputed `m = g·e`, so the output depended on block size (AC-6 failed at every size). Now each operator's
  multiplier `m` is carried sample by sample in the voice, and `e` is a formula from the ramp's start
  (`e0 + (j − j0)·de`), the same at any split.
- **D3, render API as an event array.** The plan names note_on, note_off and all_off calls with offsets. The pool
  takes them as `npiq_fm_event` entries (offset, type, note, vel) in `npiq_fm_render`, the KIT's shape, with the
  same contract: in order, at most NPIQ_FM_EV_MAX, bad ones counted.
- **Target builds.** On JieLi clang, three loops became `memset`, and on gcc the held-stack shifts became `memmove`.
  All are written through volatile pointers, as tuning.c does.

Sizes on the target: `npiq_fm_voice` **432 B**, `npiq_fm` **2 896 B** (bound 4 096). fm.o has **.text 9 682 B**: the
8 algorithm loops are each specialised. RAM code is 18.4 of 24 KiB today, so if the FM render must run from RAM
(04-03), 9.7 KB does not fit as is. This goes to the checkpoint.

Runs: make test (gcc and clang, all goldens unchanged, fm hash equal), make sanitize, make target (symbols clean),
all rc 0.
