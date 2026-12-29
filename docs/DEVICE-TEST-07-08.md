# Device session after plan 07-08 **[M0]**

M0 is open (`docs/M0-CHECKLIST.md`, 2026-12-28). This script installs the 07-08 build over the npiq 07-07 build on
the unit, checks the 07-08 fixes, and finishes the device checks that stopped on 2026-12-28 (block C).
**WRITE** marks the only step that writes to the FM-1. It needs Carlos's confirmation, as before.

Outputs go into Carlos's private notes (`$HOME\npiq-private\m0\notes-YYYY-MM-DD.md`), never into the repo. Back
in WSL, `/paul:resume` records them.

All commands run in a normal PowerShell window. `$py` is `$HOME\npiq-private\venv\Scripts\python.exe`.

## 0. Stage the package (read only)

```powershell
cd $HOME\npiq-private\m0
Rename-Item npiq.fwsc npiq-07-07.fwsc          # the build on the unit now: the way back to a known npiq
Copy-Item \\wsl.localhost\Ubuntu-24.04\home\bidu\npiq-fw1\app\npiq\build\npiq.fwsc .
Get-FileHash npiq-07-07.fwsc -Algorithm SHA256  # 0B521E92...
Get-FileHash npiq.fwsc -Algorithm SHA256        # the 07-08 build, below
```

| File | sha256 | Size |
|---|---|---|
| `npiq-07-07.fwsc` (on the unit now) | `0b521e92bc5e570873802f52c829291e152c29aa60670c1be2f3b0385d1238dc` | 616 895 |
| `npiq.fwsc` (07-08) | see `.paul/phases/07-persistencia-midi-e-acabamento/07-08-EVIDENCE.md`, "Package" | 616 895 |

Any other hash: **stop**.

Close the M-VAVE app, the browser and the DAW (they hold the FM-1's MIDI port).

## 1. Install 07-08 — WRITE

```powershell
& $py fm1_install.py --info          # FM-1_479700 [running] port: npiq FW-1 1
& $py fm1_install.py npiq.fwsc       # answer y only after Carlos confirms
& $py fm1_install.py --info          # FM-1_479700 [running] port: npiq FW-1 1
```

Both builds report `FM-1_479700`, so `--info` cannot tell them apart. What shows the 07-08 build is installed:
- the hash check in step 0;
- the line `done: the FM-1 runs FM-1_479700`;
- check 2.1 below, which the 07-08 build passes and the 07-07 build does not.

**If anything goes wrong:** install `npiq-07-07.fwsc` the same way to get the known npiq back. The factory firmware
comes back through `docs/M0-ROUNDTRIP.md` steps 4–6 with the own dump.

## 2. The 07-08 fixes (panel)

Write yes or no for each, and what was seen when it is no.

| # | Do | Expected |
|---|---|---|
| 2.1 | GLO (SETUP). Cursor on `clean`. Turn KNOB 1 slowly clockwise several clicks, then counter-clockwise | Clockwise: `on`, and it stays on however far you turn. Counter-clockwise: `off`, and it stays off (M0-UI-03) |
| 2.2 | Still in SETUP: OCT+ twice | `clean` flips once on each press |
| 2.3 | HOME. Page 2 of the STAGE (HOME again). Turn KNOB 2 (tempo) a few clicks. Then tap SAVE at a normal speed | The tempo stays. The knob row shows the slot over `saved` (M0-UI-04) |
| 2.4 | Hold SAVE about half a second, let go | Nothing: the tempo stays, nothing is saved or undone |
| 2.5 | Turn KNOB 2 again. Hold SAVE: at about 1 s the knob row shows the slot over `undo`. Let go | The tempo goes back to what it was before the turn |
| 2.6 | Hold SAVE until `undo` shows, then press REC, let go of REC, then of SAVE | `undo` goes away; nothing is undone |
| 2.7 | On the STAGE, turn KNOB 1 one click and let go | The value stays about 1.5 s, long enough to read (M0-UI-01) |
| 2.8 | PLAY. On STAGE page 2, turn KNOB 2 (tempo) for a few seconds, then watch the bottom of the screen | One tempo line only, in the status band. No copy of it above, in the `tape` row (M0-UI-05) |
| 2.9 | Press each of ENV, LFO, EDIT, FX and HOME at a slow, deliberate speed (about half a second) | Each opens its screen (M0-UI-02) |
| 2.10 | Hold HOME 1 s or more, let go | The help shows while held; the screen stays where it was |

## 3. B1, the M1 gate's last item

| # | Do | Expected |
|---|---|---|
| 3.1 | HOME. PLAY the demo. Listen for at least **1 minute**, without touching anything | No cut, no click, no dropout. Write it in words: "1 min sem corte" or what was heard |

## 4. M0-UI-02: the navigation, screen by screen

The host and the emulator agree on every screen (07-08 navigation walk: 400 steps; `make emu-nav`: 23 of 23).
Anything wrong here is therefore something only the panel shows. For each row write `ok`, or what showed up
instead (wrong screen, wrong page, a stale or mixed band, a delay).

| Start | Press | Expected |
|---|---|---|
| STAGE | ENV | TIME page 1 (`drag jitter chance rico`, kick / snare / hats / rest) |
| TIME | ENV | TIME page 2 (the RICOCHET figure) |
| any | LFO, then LFO | PITCH page 1 (the 12 pitch classes), then page 2 (DRIFT) |
| any | EDIT, then EDIT | SOUND page 1, then page 2 (the envelopes) |
| any | FX, then FX | SIGNAL page 1 (the residual, the PUMP curve), then page 2 (the PUMP figure) |
| any | HOME | STAGE page 1 |
| STAGE | HOME | STAGE page 2 (the morph on KNOB 1, the tempo on KNOB 2) |
| any (say TIME page 2) | GLO, then GLO | SETUP, then back to TIME page 2 |
| SETUP | OCT− | back to the screen and page it came from |
| any | SEL + turn SELECT | the focus TRACK changes; the screen stays |

If a row fails, also write: the screen before, the buttons pressed and how (quick, slow, held), and what the screen
showed.

## 5. The rest of block C

| # | Do | Expected |
|---|---|---|
| 5.1 | SETUP: `clean` on. GLO back. Power off, wait 5 s, power on | After the opening, SETUP shows `clean` on |
| 5.2 | Change the pattern (a STEPS key) and the tempo. Tap SAVE (`saved`). Power off and on. Hold SAVE and press white key 1 (load slot 1) | The pattern and tempo come back as saved |
| 5.3 | Ableton: the MIDI port `npiq FW-1` shows in and out. A MIDI clip on channel 1 plays the KIT, 2 the FM, 3 the CLOUD, 4 the TAPE slices. PLAY on the FM-1 sends its notes to an Ableton MIDI track | Notes in and out; in time by ear (the ≤ 1 ms measurement of AC-20 is phase 8) |
| 5.4 | Ableton sends MIDI clock (sync on) and plays | The status band says `usb`, underlined once locked; the FM-1 follows the tempo; Ableton's stop stops it |
| 5.5 | SETUP `clock` `int`, Ableton playing | The FM-1 ignores the clock; back to `auto`, it follows again |
| 5.6 | Hold ARP, SAVE, REC, FX and SEL, one at a time | Each legend readable at arm's length; the lit keys match the list |
| 5.7 | Hold HOME on each screen | The help readable |

## 6. The end

- Leave npiq 07-08 on the unit, or put 07-07 back (`npiq-07-07.fwsc`, step 1), as Carlos chooses.
- Back in WSL: `/paul:resume` with the notes.
