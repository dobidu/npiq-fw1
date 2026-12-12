# Contributing to npiq FW-1

Thank you for your interest. The project is pre-alpha and its scope is fixed by [HANDOFF.md](HANDOFF.md), so please
open an issue before starting anything large.

## Ground rules

1. **Never write to an FM-1 from this repository's work before the M0 gate.** Building is fine. Installing,
   flashing or "just testing" on a device is not ([docs/M0-CHECKLIST.md](docs/M0-CHECKLIST.md)). After M0, never
   touch the boot area (`0x0–0x3FFF`), and write flash only through the persistence API
   ([docs/FLASH-MAP.md](docs/FLASH-MAP.md)).
2. **Never attach a flash dump** to an issue, a pull request or a commit. Dumps hold per-unit factory data.
   `.gitignore` blocks the usual names, but check anyway.
3. **Scope:** a feature enters only if it is a DEVIATION in TIME, PITCH or SIGNAL. HANDOFF §6 lists what is out of
   scope for 1.0.
4. **Use the frozen vocabulary** (README, "Vocabulary"). Do not invent synonyms.

## Code

- **C99**, built warning-free with `-std=c99 -pedantic -Wall -Wextra -Werror` on gcc and clang. It must also
  build with the target's JieLi clang 4.0.1 (`make target`).
- **`core/`** knows nothing about the platform: no SDK, no fm1-base headers.
- **The audio path** (`npiq_render` and everything it calls): no allocation, no locks, no I/O, no flash, no
  printf, no libm, no writable globals. `tests/check_core_symbols.sh` enforces this on the object files. Use
  single-precision `float`. Every `int64` multiply goes through a `noinline` helper (`core/util/fixed.h`).
- **`ui/`** draws one band at a time: integer arithmetic only, no full-screen buffer, and no string literal
  outside `ui/strings.h`.
- **Budgets:** CPU and RAM numbers live in `core/budget.h`. A new module must fit its line there, and
  `make cost` checks the per-frame estimate ([docs/BUDGETS.md](docs/BUDGETS.md)).
- **Dependencies:** only MIT, Apache-2.0, CC0, OFL or MPL-2.0. Register each in
  [LICENSES/README.md](LICENSES/README.md) with its source and pinned commit. Do not use the FM1 Open SDK.
- **Language:** code, comments, docs, on-screen text and commit messages are in English. Planning documents
  (`HANDOFF.md`, `.paul/`) are in Portuguese.

## Tests

Run these before every pull request:

```sh
make test       # must exit 0
make sanitize   # must exit 0
make target     # if you have the JieLi toolchain
```

**Golden files** (`tests/golden/`) are bit-exact references. Never regenerate one to make a test pass. A golden
changes only when the output is meant to change:

```sh
make golden    GOLDEN_UPDATE=1 REASON="why the audio changed"
make golden-ui GOLDEN_UPDATE=1 REASON="why the screen changed"
```

Each regeneration appends a line to `tests/golden/README.md`. Explain the change in the pull request.

To change the font, edit `ui/font/*.txt` and run `make font`. Never edit `ui/font_npiq.h` by hand.

## Commits and pull requests

- One logical change per commit. Write the subject in the imperative, and use the body to explain *why*.
- Fill in the pull request template. Say what you tested, and whether any golden, budget line or flash-map entry
  changed.
- Work is planned in `.paul/` (plan → apply → unify). Larger changes get a plan there first.
- By contributing, you agree to license your contribution under GPL-3.0-only.
