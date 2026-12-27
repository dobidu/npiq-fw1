# 07-05 EVIDENCE: LAYER legends, HOME help, breathing lights

Commits: dbaafdf (Task 1), 71fa76c (Task 2), 8eefe90 (Task 3), b4ed38e (every screen in legend.txt). Nothing
installed; `make app-device` builds only. `git diff core/ platform/` is empty.

## AC-1: the legend at 300 ms, gone at the release

`app/npiq/tests/legend.txt` checks, on the simulator:

- **The edge.** ARP at 250 ms: `legend 0`. At 330 ms: `legend 1`, 8 blocks.
- **Every screen and page.** It holds a LAYER on STAGE p2, TIME p1/p2, PITCH p1/p2, SOUND p1/p2 and SIGNAL p1/p2
  (SEL, ARP, FX, SAVE, REC). On each it checks: `legend 0` at 280 ms; `legend 1` at 330 ms; and after the release,
  the same screen with `bands_moved 0` (every band's hash equals its hash before the hold).
- **A key used before 300 ms.** The legend still comes, and the held key's block is strong (`legend_hi`).
- **A changed state.** SEL + SELECT turns the focus. At the release, `redraw` (a fresh render) gives
  `bands_moved 0` against the bands drawn after the release, so they are not a stale copy.
- **Taps.** FX opens SIGNAL, REC arms, and HOME goes back to the STAGE. None of them shows a legend.
- **One LAYER at a time.** FX pressed under ARP is ignored: no legend of its own, and nothing happens at its release.
  With REC then SEL, REC keeps the legend.
- **Bands 0 and 5.** `test_ui` checks that they are unchanged under every overlay. While playing, at most 2 bands are
  drawn a cycle (`bands_max 2`).

## AC-2: only the keys that act, lights the same

- **The table.** `app/npiq/layers.c` holds one table per state: ARP, SAVE, COPY, FX, REC KEYS, REC STEPS, SEL KEYS
  and SEL STEPS. `layers_keys` / `layers_find` give the keys and actions.
- **The self-check.** `tests/gen_layers_check.py` presses each of the 27 keys alone, in each of the 8 states:
  **697 checks, 0 failed.**
  - A key outside the table changes nothing in the snapshot: the project hash, focus, type, page, slot, saves,
    glitch, PUMP hits, notes, mutes and morph.
  - A key inside the table passes its action's named predicate (`lheldK` / `lrelK`):
    - freeze, rep, rev and half: the glitch word;
    - load: the slot;
    - copy: a save, or one pending to that slot;
    - hit: PUMP hits + 1;
    - mute: that TRACK's bit;
    - focus: the focus;
    - clear: a lock clear queued for that step;
    - step: the step toggled;
    - scene: the morph target;
    - type: the entry type.
  - `legend_lit`: the lit keys are exactly the listed ones.
- **The lights.**
  - Under REC and SEL, the light mask is taken from the table once the legend shows or a key is used.
  - A REC tap under 300 ms changes no light (`legend_lit 0` in legend.txt).
  - Steps past the TRACK's length are left out (test_ui, and the self-check with the KIT length at 8).
- **SEL band 4.** It lists `select track` and `algo sound`. `preset` is not listed, because SEL + PRESETS does
  nothing yet (deviation 2).

## AC-3: measurement, not data

`test_ui` `test_overlay` (2 502 checks in all, 0 failed) checks every legend and help:

- no red;
- WEAR 100 identical to CLEAN;
- at least 40 grey pixels;
- frames where they should be;
- the muted and white greys apart;
- text ≤ 58 px;
- `ovl 0` identical to the base.

`make ui-rules` passes: all 37 new strings are in `ui/strings.h`, ≤ 6 letters, lowercase. 18 new goldens; all 41
old lines in `tests/golden/ui/ui.sha256` are identical.

## AC-4: HOME held is help

`app/npiq/tests/help.txt` checks:

- STAGE at 300 ms: 16 help blocks, with the page unchanged.
- A tap turns the page. Help works on page 2.
- ENV, LFO, EDIT and FX, both pages: help keeps the screen and the page.
- A LAYER button under help is ignored, even after HOME is let go, until it is let go itself.
- HOME under FX: `home_ign 1`, and the FX legend stays.
- Keys and buttons pressed under help do nothing (`step_on2 0`, mode unchanged). The knobs still act (drag 3,
  wear 5).

## AC-5: three states, a slow breath

`app/npiq/tests/leds.txt`: 20.6 s logged, 1 192 frames (`ledlog 1`). It covers stopped and playing, STEPS and KEYS,
each LAYER held, and a save waiting while playing. `tests/check_leds.py`:

| Check | Measured |
|---|---|
| breath span | 800 .. 3 200 ns |
| largest step frame to frame | 118 ns (the table's largest) |
| lows apart | 4 000, 4 000, 4 000, 4 000 ms |
| a key in two states at once | 0 frames |
| a light changing 3 times in 900 ms without an input, a beat or a save's start or end | none |
| SAVE waiting: changes apart | 8 changes, 496 .. 512 ms |
| changes exempt (input, beat, save start/end, a legend coming or going) | 400 |
| `plat_dim_ns` calls | 97 in the first 6 s; 331 over the whole run (64 per 4 s) |

- **Negative checks.** `--negative`:
  - SAVE at 2 Hz fails ("button 7 at 16001 ms");
  - a black key blinking at 2 Hz with no input fails ("key 15 at 3265 ms").
- **The breath table.** `test_breath`: every entry within 0.5 ns of 2 000 − 1 200 cos(2π i/64). The ends are 800 at
  0 and 3 200 at 2 000 ms.
- **The call site.** The breath is called only from `lights()`, in the main loop. The audio path is not touched.

## AC-6: nothing else moves

- **Tests.**
  - `make test` (gcc and clang, ui-rules, app-test): rc 0. `make sanitize`: rc 0.
  - Audio goldens identical (golden ok, gcc and clang). UI goldens: 59 scenes ok, 41 old lines unchanged.
- **Cost.** `make cost` rc 0. `core/` is untouched, so the report is unchanged.
- **RAM.**
  - `.app_ram` is 46 064 (unchanged).
  - SRAM free is 12 432 B, 8 192 kept spare. It was 12 464, so `.bss` grew by 32 B, within the 64 B line.
- **Mutants.** `tests/mutate_layers.py`: **38 of 38 caught**.
  - Tables: 12.
  - The overlay gate: 4. One was replaced as equivalent: dropping the return after `ovl_band` only lets the wear pass
    run, and the wear pass changes data colours only.
  - Edges, redraw, owner and sub-states: 9.
  - HOME: 5.
  - Lights: 3.
  - Breath and SAVE blink: 5.
- **Emulator.** `make emu-smoke` passes. This is a hint only.

## Deviations, for the checkpoint

1. **A knob or encoder turn ends the legend for the rest of the hold.** `sound.txt` edits with SEL + knob, and the
   legend covered the rows it edits. The legend comes back at the next hold.
2. **SEL band 4 leaves out `preset`.** SEL + PRESETS does nothing yet, so listing it would break AC-2.
3. **4 extra help goldens (time2, pitch2, sound2, signal2).** Every page has help, so every page has a golden.
4. **The HOME tap now acts at its release, not its press.** That is the only way a hold can avoid turning the page.
   A tap still feels the same, about 100 ms later.
5. **The rules for which presses are ignored.** HOME under a LAYER is ignored. A LAYER button, or any key, under help
   is ignored until it is let go, even after HOME is let go.
6. **`check_app_sim.py`'s `leds` lines leave out the dim pulse.** The pulse now depends on the time; `check_leds.py`
   checks it.
7. **The LED log goes to the simulator's stdout (`led ...` lines), not a file.** fm1-base gives the app no output
   directory, and fm1-base stays pinned.

## [M0]

Whether the breath reads well on the FM-1 (the real dim scan at 800 ns) and whether the legend is readable at arm's
length on the real screen are checked at M0.
