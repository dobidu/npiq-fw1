# 04-09 EVIDENCE

## Task 1: aliasing audit (`/aliasing-auditor`, 2026-12-20)

**Order.** The threshold and the grid were written into docs/ALIASING.md and committed (0fca22f) before any new
measurement. The only earlier run was the 04-02 / 04-04 reports, to check that they still reproduce.

**`core/` untouched.** `git diff --stat core/` is empty. The KIT's guarded `NPIQ_KIT_FS` was not added, because
kit.c's rate-bound constants do not all derive from `FS`:
- `burst_n = 450` samples;
- `FADE_N` 32;
- white noise per sample.

Per AC-1 the KIT was measured by predicted partials, and the report says so. No golden can have moved.

**Reruns.** `make alias-fm alias-cloud`, run from `git stash` (the tree before Task 1) and then with Task 1's
changes: `fm_alias.txt`, `fm_alias_capped.txt` and `cloud_alias.txt` are byte-identical (`cmp`). The new
`name=value` options of `host/fm_tone.c` and `host/cloud_tone.c` leave the old command lines' output unchanged.

**Command.** `make alias-audit` gives rc 0, with no warnings. It writes:
- `build/gcc/fm_audit.txt`;
- `build/gcc/cloud_audit.txt`;
- `build/gcc/kit_audit.txt`.

All three are copied verbatim into docs/ALIASING.md's appendix. Not finite: 0 in FM, 0 in CLOUD, and every KIT
render is finite.

**Summary** (the full verdicts and proposals are in docs/ALIASING.md, "Verdicts and proposals"):

| Source | Result | Recommendation |
|---|---|---|
| FM grid, cap on | 22 of 64 below (17 with feedback 7; 5 at feedback 0 by 1–14 dB, Carson's edge). Factory LEAD and KEYS pass; BASS and BELL are window floor / line width, not alias. | accept (A1, A2) |
| FM grid, cap off | 42 of 64 below (known since 04-02; the cap is on by default) | accept (A3) |
| FM extremes | Pitch held at MIDI 127.00 with DRIFT 100 + vibrato 100 + rise +1200. Max step 0.2843 ≤ 0.45. Finite. Cap on meets except feedback 7. | accept (A4) |
| CLOUD grid, filter open | 16 of 16 pass (1 and 2 oscillators) | — |
| CLOUD grid, reso 99 | 20 of 48 below, worst AMAX −63.6 dB, always at the cutoff (the table residual × the Q = 20 peak). Factory patches all pass. | accept (B1) |
| CLOUD extremes | Note 127: −66.2 dB (table 0 interpolation). Two oscillators reach MIDI 128.41 (DRIFT and spread past the note's clamp, by design). Max step 0.3084 ≤ 0.45. Finite. | accept (B2, B3) |
| KIT drums, snare | Meet the numbers by a wide margin (worst PAR 92.2 dB) | — |
| KIT clap | noise only, not a source | — |
| KIT click | Meets by default. At +2400 cents: −63.5 dB (the parabola's 5th harmonic). | accept (C2) |
| KIT hats | Below at every setting (PAR −1.7 dB by default: the FM sidebands fold). A2k −103 / −84 dBFS. 4× oversampling ≈ +2 360 cycles at ×2: no budget. | accept (C1), as by ear in 03-02 |

**Findings beside the numbers** (documentation only, for a later plan; no `core/` change in Task 1):
- The BELL's comment in `core/voice/fm_patches.c` gives ratios ×3.5 / ×7.23. The code computes ×4.5 / ×8.61.
- 04-02-EVIDENCE.md's aliasing table has its headers shifted one column from the numbers.
- docs/KIT.md says the hats' spectrum "peaks near 18.6 kHz" as aliasing. That component is |fc − 3 fm|, an FM
  sideband reflected at 0 Hz, not an alias. The real aliases fold to 6.7, 14.7 and 17.5 kHz (docs/ALIASING.md).

**Files.**
- New: `docs/ALIASING.md`, `host/kit_tone.c`, `tools/alias/alias_common.py`, `tools/alias/kit_aliasing.py`.
- Changed:
  - `host/fm_tone.c` and `host/cloud_tone.c`: options;
  - `tools/alias/fm_aliasing.py` and `tools/alias/cloud_aliasing.py`: `--audit`;
  - the Makefile: `alias-audit` and `$(B)/kit_tone`.

**Qualify.** AC-1:
- grid FM ✓, CLOUD ✓, KIT ✓, extremes ✓;
- step clamp and NaN / Inf checked ✓;
- a verdict per source and a proposal with cost or "accept" ✓;
- no `core/` change ✓;
- the KIT rule followed (predicted partials, stated) ✓;
- method, tables and command lines in docs/ALIASING.md ✓.

The FM / CLOUD figures for notes ≤ 96 equal 04-02 / 04-04 (byte-identical reruns) ✓. PASS.
