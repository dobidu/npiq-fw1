# 07-01 Evidence

## Golden prediction (written before any core edit)

Changes:
- `npiq_track_signal`: `pad[3]` → `mute` + `pad[2]` (size 8). `npiq_mix_gains`: a block with mute != 0 takes the
  OFF level (L, R, echo and reverb gains exactly 0); the existing target compare and NPIQ_MIX_RAMP ramp carry it.
- `npiq_track_pitch`: `pad[2]` → `int8_t cents` + `pad` (size 16). `npiq_vpitch_cfg` copies `tp->cents` into
  `npiq_pmod_cfg.off` (former `pad[0]`) whatever `own` is. `npiq_pmod` gains `float off` (from `npiq_pmod_set`).
  The tick: `b = base + drift_b + v + off` (off added last). The note jump: `b = a = target + drift_b + off`. The glide
  start: `base = cur - drift_b - off`.
- Sounding notes: follow a cents change at the next control tick (32 samples), ramping linearly in cents over that
  tick as every other pmod change does (M2).
- core/seq/scene.[ch]: UI side only; the render never calls it.

Prediction:
1. Every existing golden (fixture, kit_beat, fm_beat, cloud_beat, pitch_beat, sound_beat, mix_beat, wear_beat, fx_beat,
   pump_beat, tape_beat, tape_slices, tape_glitch, cloud_demo, every UI PNG) is **byte-identical**: in all of them
   mute = 0 and cents = 0, so the mix gains are the same floats, and `x + 0.0f` is `x` for every x except -0.0f
   (which becomes +0.0f; the pitch increment and the ramp give the same values for both).
2. `sizeof(npiq_engine)` grows by 8 pmods × 4 B = 32 B (FM 6 voice slots, CLOUD 2): 24 532 → 24 564 on the host,
   within NPIQ_RAM_ENGINE_MAX 24 576 (12 B left). If the target's size crosses the line: stop, report (M1).
3. Cost: one float add per voice per control tick (1/32 of a sample) and one compare in mix_gains per call: under 0.1
   cycle a frame on any line. The cost lines are checked after the code (M1).
4. No new nonlinear path: a gain to 0 on the existing linear ramp; a pitch offset on oscillators already audited at
   any pitch in MIDI 0..127 (the vpitch clamp still holds the note).
