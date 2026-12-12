## What and why

## Checks
- [ ] `make test` exits 0
- [ ] `make sanitize` exits 0
- [ ] `make target` exits 0 (if the JieLi toolchain is installed)
- [ ] No flash dump, firmware image or private data in the diff
- [ ] Nothing in this change writes to a device before M0; no change to the boot area or outside the persistence API

## What changed in the references
- [ ] Golden files (audio or PNG): which, and the `REASON`
- [ ] `core/budget.h` lines
- [ ] Flash map (`docs/FLASH-MAP.md`)
- [ ] Dependencies (`LICENSES/README.md`)
