# Device session after plan 08-01: the measuring build **[M0]**

This session installs the measuring build on the FM-1 and reads the real cost of the render. That covers:

- idle, the demo, and the worst case's four levels;
- 30 minutes at the highest level that plays clean;
- the AC-20 MIDI timing;
- the stacks and the crash history.

At the end the 07-08 build goes back on the unit. **WRITE** marks the only steps that write to the FM-1. Each one
needs Carlos's confirmation, as before. 08-02 records the numbers and decides the calibration; nothing is decided
here.

Outputs go into Carlos's private notes (`$HOME\npiq-private\m0\notes-YYYY-MM-DD.md`) and CSVs under
`$HOME\npiq-private\perf\`, never into the repo. Back in WSL, `/paul:resume` records them.

All commands run in a normal PowerShell window. `$py` is `$HOME\npiq-private\venv\Scripts\python.exe` (mido with
python-rtmidi, as before).

The tools send only these frames:

- `npiq_perf.py`: fm1-base's log ask (`F0 7D 4C 47`) and npiq's NP commands (`F0 7D 4E 50`);
- `midi_timing.py capture`: one NP `M` frame;
- `fm1_remote.py`: only `crashes`, read-only. **Never `--clear`.**

## 0. Stage the package and the tools (read only)

```powershell
cd $HOME\npiq-private\m0
Rename-Item npiq.fwsc npiq-07-08.fwsc          # the build on the unit now: the way back
$w = "\\wsl.localhost\Ubuntu-24.04\home\bidu\npiq-fw1"
Copy-Item $w\app\npiq\build\npiq.fwsc .
Copy-Item $w\tools\device\npiq_perf.py, $w\tools\device\midi_timing.py, $w\build\device\midi_expect.csv .
Get-FileHash npiq-07-08.fwsc, npiq.fwsc, npiq_perf.py, midi_timing.py, midi_expect.csv -Algorithm SHA256
```

| File | sha256 |
|---|---|
| `npiq-07-08.fwsc` (on the unit now) | `fa16c89f66ea40073283304b474d8aa6268906ca338a1510f220fcdd3d9f9be4` (616 895 B) |
| `npiq.fwsc` (08-01), the tools, `midi_expect.csv` | see `.paul/phases/08-endurecimento-e-1-0/08-01-EVIDENCE.md`, "Package and tools" |

`fm1ports.py`, `fm1_install.py` and `fm1_remote.py` are already in the folder from the earlier sessions.
`npiq_perf.py` finds `fm1ports.py` next to it. **Any other hash: stop.**

Close the M-VAVE app, the browser and the DAW (they hold the FM-1's MIDI port). Ableton is opened only in step 6b.

## 1. Install 08-01 — WRITE

```powershell
& $py fm1_install.py --info          # FM-1_479700 [running] port: npiq FW-1 1
& $py fm1_install.py npiq.fwsc       # answer y only after Carlos confirms
& $py fm1_install.py --info
& $py npiq_perf.py read              # first line: npiq perf 1 build ...; this shows the 08-01 build is on
```

**If anything goes wrong:** install `npiq-07-08.fwsc` the same way. The factory firmware comes back through
`docs/M0-ROUNDTRIP.md` steps 4–6 with the own dump.

## 2. Idle and the demo (60 s each)

After the install the unit is on the STAGE. If it plays, stop it with PLAY.

```powershell
& $py npiq_perf.py reset; Start-Sleep 60; & $py npiq_perf.py read        # idle
& $py npiq_perf.py demo;  Start-Sleep 5
& $py npiq_perf.py reset; Start-Sleep 60; & $py npiq_perf.py read        # the demo, playing
```

Copy both readouts into the notes. For each, note:

- `state`, `khz`;
- `render ... mean ... max` (and the `->` line);
- the bins, `nested`, `odd`, `sat`;
- `audio cpu`, `xruns`;
- `ui bands ... over ... pass`;
- `stack`;
- `midi ... late`.

## 3. The worst case: climb the levels (60 s each)

Do one level at a time and listen.

```powershell
& $py npiq_perf.py worst 1; Start-Sleep 5
& $py npiq_perf.py reset;   Start-Sleep 60; & $py npiq_perf.py read
```

Then do the same with `worst 2`, `worst 3`, `worst 4`.

**Stop climbing at the first level where any of these happens:**

- `xruns` went up from the readout before (the platform counts them since boot);
- `bins4`'s last figure (bin 7, a block past the deadline) is over 0;
- the sound breaks.

Write down which level that was. Its readout is the result; do not go higher.

- **If the unit freezes or restarts:** write down the level. After it is back, run `& $py fm1_remote.py crashes`
  (read only) and copy what it prints. Then go on with step 5.
- **While a level holds,** tap SAVE once: the knob row shows `busy`, and nothing is saved.

## 4. 30 minutes at the highest clean level

Take the highest level that passed step 3, call it N:

```powershell
& $py npiq_perf.py worst N; Start-Sleep 5; & $py npiq_perf.py reset
& $py npiq_perf.py log 1800 --every 30   # a CSV under $HOME\npiq-private\perf\, a row every 30 s
```

Each row is its own 30 s window: the tool resets the counters after each readout. Listen now and then. At the end,
note:

- the CSV's name;
- the largest `max` of all rows;
- the sum of `midi_late`, and the last row's `xruns` (the platform counts these since boot; the reset leaves them);
- that `sat` is 0 in every row.

## 5. Stacks and crash history (read only)

```powershell
& $py npiq_perf.py read              # the stack line: bytes never touched, main and IRQ
& $py fm1_remote.py crashes          # read only; NEVER --clear
```

## 6. AC-20: notes within 1 ms of the host render

### 6a. Captured by the PC

```powershell
& $py midi_timing.py capture --expect midi_expect.csv --port "npiq" --out $HOME\npiq-private\perf\ac20.csv
```

It sends `M`, records 16 bars (about 34 s), and prints one of two results:

- `PASS` or `FAIL` with the max, the p99, the offset, the drift and the capture's resolution;
- a FAIL with the missing or extra notes listed.

Copy all of it into the notes.

The PC's own MIDI timestamps may be coarser than 1 ms. If the printed resolution is near 1 ms, step 6b decides.

### 6b. Recorded in Ableton

1. In Ableton, take MIDI from the FM-1's port.
2. Arm one MIDI track, with the clock sync on.
3. Start recording.
4. Run `& $py npiq_perf.py midi`.
5. After 16 bars, stop and export the clip as `ac20.mid`.
6. Then run:

```powershell
& $py midi_timing.py compare --expect midi_expect.csv --mid $HOME\npiq-private\perf\ac20.mid
```

Also note `midi ... late` from `npiq_perf.py read`: this is the count of packets that left more than 1 ms late, as
the unit itself saw them.

## 7. Back to 07-08 — WRITE

```powershell
& $py npiq_perf.py demo                  # out of any measuring state
& $py fm1_install.py npiq-07-08.fwsc     # answer y only after Carlos confirms
& $py fm1_install.py --info
```

Check that the unit plays its demo and that the knobs answer. Back in WSL: `/paul:resume`, with the notes at hand.
