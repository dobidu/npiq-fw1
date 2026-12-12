# Enterprise Plan Audit Report

**Plan:** .paul/phases/01-reconhecimento-e-seguranca/01-01-PLAN.md
**Audited:** 2026-12-12
**Verdict:** conditionally acceptable → acceptable after the upgrades below (applied)

---

## 1. Executive Verdict

**Conditionally acceptable.** The plan is correctly scoped (host only, no device contact, pinned upstream, hash-checked downloads), but as written it would have:
- run third-party tooling (`build.py` and its modules, `setup_toolchain.sh`) without first verifying that none of it opens a USB/serial device. That is the one control the "nothing touches the FM-1 before M0" rule depends on;
- left non-standard dump names (`*.img`, `*.dump`, arbitrary `*.bin`) committable;
- copied MPL-2.0 files into a GPL tree without an explicit notice-preservation requirement;
- produced no reconstructible evidence trail.

With the upgrades applied I would approve it.

## 2. What Is Solid

- **Hard separation of host and device work.** The scope limits name the forbidden tools explicitly instead of saying "don't touch the device", so a violation can be checked.
- **Pinned upstream by commit** (fm1-base and bsp), with the toolchain and SDK verified by sha256 and commit through upstream's own `toolchain.lock`. This is a reproducible supply chain without inventing one.
- **Submodule kept read-only; the app lives out of tree.** Upstream updates stay a decision rather than a merge accident, and the plan stops instead of moving the app into the submodule if out-of-tree builds fail.
- **Stop-and-report over silent workaround** for a vanished commit or a different script. This is the right failure posture.

## 3. Enterprise Gaps Identified

1. **Unverified third-party tooling could reach a device.** `tools/build.py` shells out (`subprocess`; container runtime probing at lines ~675–721; app-provided scripts at ~782–789), and the repo ships device tools (`fm1_install.py`, `ram_run.py`, `fm1ports.py`) next to it. Nothing in the plan proved the build path never calls them.
2. **Dump leakage through names the ignore list did not cover.** Unbricker and Transporter output names are not standardised. `*dump*.bin` misses `backup.img`, `flash.dump` and `unit.bin`. Dumps hold per-unit factory data at `0xFF000`.
3. **MPL-2.0 notice obligations.** Copying `template/` into a GPL-3.0 repo requires keeping the MPL notices on those files (MPL §3.1/§3.3). The plan did not say so.
4. **Branding and identity carry-over.** The template's `site/`, `docs/img`, `install`/`site` URLs and `id_prefix` belong to another firmware. An `id_prefix` collision confuses installers and hubs that key on package identity.
5. **No evidence trail.** Tool versions, exit codes, test output, the mul64 report and the image hash were not required to be captured. A later "it built once on my machine" could not be reconstructed.
6. **Non-idempotent install / filesystem blast radius.** No rule covered existing `~/.jieli`, partial downloads or `rm -rf` scope.
7. **Python and container dependencies unspecified.** `build.py` may need packages or a container runtime. Without a rule, an executor could `pip install` globally or install podman/docker with sudo.
8. **GPL text provenance.** "Copy from a clone" with no integrity check.
9. **Pinned commit reachability.** A pin to a commit that is later rewritten upstream breaks fresh clones.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Tooling may access a device | New AC-7; Task 2 action; boundaries; verification | Grep and read-review of setup_toolchain.sh, build.py and its imported modules before first run; verdict logged; stop on a real finding; "no tooling before AC-7 scan" boundary |
| 2 | Dump names not covered | AC-1; Task 1 action and verify | `*.bin`, `*.img`, `*.dump`, `*dump*` ignored globally; test set extended; submodule .bin unaffected |
| 3 | MPL notice preservation | AC-2; Task 3 action; verification | SPDX MPL headers kept on copied files; our files GPL-3.0-only SPDX; LICENSES/README.md declares app/hello as derived |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Evidence trail | New AC-8; Task 3 action; frontmatter; verification | `01-01-EVIDENCE.md`: versions, commands and exit codes, test output, mul64 report, image sha256, downloads |
| 2 | Idempotency and blast radius | Task 2 action; boundaries | Reuse verified installs; delete only partial files; no `rm -rf` outside three paths; no sudo or system changes |
| 3 | Python and container deps | Task 2 action; boundaries | `.venv` from upstream `uv.lock` only; container runtime = stop and ask |
| 4 | Branding and id_prefix | Task 3 action | Don't copy `site/` or `docs/img`; check id_prefix against known firmwares and factory identities |
| 5 | GPL text integrity | Task 1 action | sha256 check against the FSF COPYING hash; stop if no copy matches |
| 6 | Pin reachability | Task 2 action | Check that the commit is on an upstream branch or tag; record the risk and suggest a mirror fork otherwise |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| 1 | Reproducible-build check (two target builds, identical .fwsc hash) | No image ships in this plan; belongs to phase 2 CI, when our own code enters the image |
| 2 | Mirror fork of fm1-base under npiq control | Only needed if the pin turns out unreachable; the plan now detects that and escalates |
| 3 | Committed pre-commit hook rejecting large binaries | .gitignore covers the known risk now; hooks are local-only in git and need a team decision |
| 4 | Toolchain binary provenance (JieLi tarball unsigned) | No signature exists upstream; sha256 pin is the best available control; recorded as residual risk |

## 5. Audit & Compliance Readiness

- **Defensible evidence:** after the upgrades, yes. `01-01-EVIDENCE.md` plus SUMMARY give hashes, commits and exit codes. Before them, no.
- **Silent failures:** guarded. Warnings must be listed; hash mismatch, missing commit, out-of-tree refusal or a container request each stop the run.
- **Post-incident reconstruction:** possible from the evidence file and pinned commits. One gap remains: the JieLi toolchain is unsigned.
- **Ownership:** Claude executes; Carlos approves any commit, any deviation and all device work. No commit happens without his request.
- **Would fail an audit as originally written:** the claim "nothing touches the device" was unverified for third-party code; the evidence trail was missing.

## 6. Final Release Bar

- **Must be true before this plan is closed:**
  - AC-7 scan logged and clean;
  - the ignore list proven against the extended test set;
  - MPL notices intact;
  - evidence file complete;
  - submodule tree clean;
  - no device tool run.
- **Remaining risks if shipped as-is (after upgrades):**
  - the JieLi toolchain is unsigned (pin only);
  - the upstream `plat.h` is beta;
  - the host-sim pass does not prove behaviour on the device. That is expected and gated by M0.
- **Sign-off:** I would sign this plan with the applied upgrades.

---

**Summary:** Applied 3 must-have + 6 strongly-recommended upgrades. Deferred 4 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
