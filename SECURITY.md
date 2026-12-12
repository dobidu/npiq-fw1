# Security and device safety

## What counts

npiq FW-1 runs on a device with a single flash bank and no recovery button. For this project, a "security" problem
is anything that can:

- **brick a device or lose user data.** Examples: a write outside the persistence API, a write to the boot area
  (`0x0–0x3FFF`) or the factory-data sectors, an install path with no way back, or a store layout that corrupts
  saves when power is cut;
- **expose private data.** Examples: a flash dump, a unit's factory data or `key_mac` committed or published, or
  a tool that uploads them;
- **compromise a build or a dependency.** Examples: an unpinned download, a hash check that is skipped, or a
  dependency under a licence this project cannot accept.

## Reporting

Please **do not open a public issue** for these. Use GitHub's private vulnerability reporting (the Security tab →
"Report a vulnerability"), or contact the maintainer through their GitHub profile. Include:

- what happens, and on which commit;
- for device problems: the FM-1's flash ID if you know it (`0x856014` or `0xB36014`), the firmware state before
  and after, and which recovery tool, if any, worked;
- **never a flash dump.**

Device-safety fixes take priority over all other work.

## If your FM-1 stopped booting

This project has not released any firmware. If an FM-1 is stuck after any custom firmware, see
[docs/RECOVERY.md](docs/RECOVERY.md) and the community tools it cites. Do not restore a dump taken from another
unit.
