# 07-02 Evidence: save / load of versioned projects

## Golden prediction (before the suite runs on the core changes)

The core changes of Task 1 are UI side only:
- `core/seq/sanitize.c` (new): `npiq_pattern_sanitize`, `npiq_scene_sanitize`. Called by the app's project load only.
- `core/voice/kit.c`: `npiq_kit_set_clamp` (new, not on the audio path; the hit's own clamp is unchanged).
- `core/seq/seq.c`: `npiq_pattern_lock_clear` zeroes the slot it frees (bytes past `nlocks`, never read by the render).

Prediction: **every audio golden byte-identical** (fixture, kit/fm/cloud/pitch/sound/mix/wear/fx/pump/scene beats,
tape_*, cloud_demo), **every UI golden byte-identical**, under gcc and clang. Cost lines and `.app_ram` unchanged
(none of the three is NPIQ_HOT).

Deviation: written after the code was drafted, before any golden or the suite was run on it, and committed alone.
