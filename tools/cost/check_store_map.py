#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - checks npiq's flash store map (docs/FLASH-MAP.md, the ```store-map block) against fm1-base's rules
# and this unit's dump (plan 02-02, AC-4). Reads the map, writes nothing. Run with python3 -I.
#
#   check_store_map.py docs/FLASH-MAP.md
#   check_store_map.py --self-test docs/FLASH-MAP.md     every seeded violation must be caught
#   check_store_map.py --app-h app/npiq/app.h docs/FLASH-MAP.md   app.h's objects and APP_STORE_MAP = the map's
#
# Two rule sets, kept apart:
#   PLATFORM       fm1-base include/plat.h: true on every FM-1 (hard errors)
#   UNIT_0xB36014  regions this unit's dump shows in use (01-02-EVIDENCE.md): other units may differ
import re
import sys

SECTOR = 0x1000
DATA_LO, DATA_HI = 0x97000, 0xE0000          # PLAT_DATA_LO / PLAT_DATA_HI (default app_end)
PAIR_EXTRA = (0xFC000, 0xE5000)               # Felucca's pairs a store object may also use (plat.h, build.py)
FILE_WINDOWS = [(0x93000, 0x97000, "PLAT_XDATA0"), (DATA_LO, DATA_HI, "data area"),
                (0xE5000, 0xFC000, "PLAT_XDATA1"), (0xFC000, 0xFF000, "PLAT_XDATA2")]
STORE_MAX = 3840                              # PLAT_STORE_MAX
FILE_HEAD = 32                                # PLAT_FILE_HEAD

PLATFORM_FORBIDDEN = [
    (0x000000, 0x004000, "boot area"),
    (0x004000, 0x093000, "app slot"),
    (0x0E0000, 0x0E5000, "update staging (updater records)"),
    (0x0FF000, 0x100000, "key_mac (never written)"),
]
UNIT_FORBIDDEN = [                            # UNIT_0xB36014: this unit's dump
    (0x093000, 0x094000, "factory settings sector"),
    (0x0E9000, 0x0EA000, "Bluetooth data"),
    (0x0EA000, 0x0FC000, "factory voices"),
]
# npiq's own rule: everything in the data area (FLASH-MAP.md)
NPIQ_AREA = (DATA_LO, DATA_HI)

BLOCK = re.compile(r"```store-map\n(.*?)```", re.S)


def parse(text):
    m = BLOCK.search(text)
    if not m:
        raise ValueError("no ```store-map block")
    entries = []
    for n, line in enumerate(m.group(1).splitlines(), 1):
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        f = line.split()
        if f[0] == "obj" and len(f) == 3:
            entries.append({"kind": "obj", "name": f[1], "a": int(f[2], 16)})
        elif f[0] == "file" and len(f) == 5:
            entries.append({"kind": "file", "name": f[1], "a": int(f[2], 16), "b": int(f[3], 16), "n": int(f[4], 16)})
        else:
            raise ValueError(f"store-map line {n}: cannot read {line!r}")
    return entries


def spans(e):
    """[(lo, hi, label)] the flash an entry occupies."""
    if e["kind"] == "obj":
        return [(e["a"], e["a"] + 2 * SECTOR, e["name"])]
    return [(e["a"], e["a"] + e["n"], e["name"] + ".a"), (e["b"], e["b"] + e["n"], e["name"] + ".b")]


def inside(lo, hi, a, b):
    return a <= lo and hi <= b


def overlap(lo, hi, a, b):
    return lo < b and a < hi


def check(entries):
    """[(ruleset, message)]"""
    errs = []
    names = set()
    for e in entries:
        if e["name"] in names:
            errs.append(("PLATFORM", f"{e['name']}: listed twice"))
        names.add(e["name"])
        if e["kind"] == "file":
            if e["n"] % SECTOR or e["n"] == 0:
                errs.append(("PLATFORM", f"{e['name']}: n {e['n']:#x} is not whole 4 KiB sectors"))
        for lo, hi, label in spans(e):
            if lo % SECTOR:
                errs.append(("PLATFORM", f"{label}: {lo:#x} is not 4 KiB aligned"))
            if e["kind"] == "obj":
                if not (inside(lo, hi, DATA_LO, DATA_HI) or lo in PAIR_EXTRA):
                    errs.append(("PLATFORM", f"{label}: [{lo:#x}, {hi:#x}) outside the data area "
                                             f"[{DATA_LO:#x}, {DATA_HI:#x}) and Felucca's pairs"))
            elif not any(inside(lo, hi, a, b) for a, b, _ in FILE_WINDOWS):
                errs.append(("PLATFORM", f"{label}: [{lo:#x}, {hi:#x}) not inside one plat_data window"))
            for a, b, what in PLATFORM_FORBIDDEN:
                if overlap(lo, hi, a, b):
                    errs.append(("PLATFORM", f"{label}: [{lo:#x}, {hi:#x}) overlaps the {what} [{a:#x}, {b:#x})"))
            for a, b, what in UNIT_FORBIDDEN:
                if overlap(lo, hi, a, b):
                    errs.append(("UNIT_0xB36014", f"{label}: [{lo:#x}, {hi:#x}) overlaps this unit's {what} [{a:#x}, {b:#x})"))
            if not inside(lo, hi, *NPIQ_AREA):
                errs.append(("NPIQ", f"{label}: [{lo:#x}, {hi:#x}) outside the data area (npiq keeps to it)"))
    all_spans = [s for e in entries for s in spans(e)]
    for i, (lo, hi, la) in enumerate(all_spans):
        for lo2, hi2, lb in all_spans[i + 1:]:
            if overlap(lo, hi, lo2, hi2):
                errs.append(("PLATFORM", f"{la} [{lo:#x}, {hi:#x}) overlaps {lb} [{lo2:#x}, {hi2:#x})"))
    return errs


def report(entries, out=sys.stdout):
    errs = check(entries)
    for rs, msg in errs:
        print(f"FAIL [{rs}] {msg}", file=out)
    if not errs:
        used = sum(hi - lo for e in entries for lo, hi, _ in spans(e))
        print(f"store map ok: {len(entries)} entries, {used // SECTOR} sectors of "
              f"{(DATA_HI - DATA_LO) // SECTOR} in the data area; platform rules and UNIT_0xB36014 facts pass", file=out)
    return 1 if errs else 0


def self_test(entries):
    import io
    ok = report(entries, io.StringIO()) == 0
    print(f"self-test the real map passes: {'yes' if ok else 'NO'}")
    seeds = {
        "misaligned object": ({"kind": "obj", "name": "X", "a": 0xD0800}, "PLATFORM"),
        "object outside the data area": ({"kind": "obj", "name": "X", "a": 0x50000}, "PLATFORM"),
        "overlap with another entry": ({"kind": "obj", "name": "X", "a": 0x98000}, "PLATFORM"),
        "boot area": ({"kind": "file", "name": "X", "a": 0x0, "b": 0xD0000, "n": 0x1000}, "PLATFORM"),
        "app slot": ({"kind": "file", "name": "X", "a": 0x90000, "b": 0xD0000, "n": 0x1000}, "PLATFORM"),
        "update staging": ({"kind": "file", "name": "X", "a": 0xDF000, "b": 0xD0000, "n": 0x2000}, "PLATFORM"),
        "key_mac": ({"kind": "file", "name": "X", "a": 0xFE000, "b": 0xD0000, "n": 0x2000}, "PLATFORM"),
        "file not whole sectors": ({"kind": "file", "name": "X", "a": 0xD0000, "b": 0xD2000, "n": 0x1800}, "PLATFORM"),
        "this unit's factory voices (a platform window)": (
            {"kind": "file", "name": "X", "a": 0xF0000, "b": 0xD0000, "n": 0x1000}, "UNIT_0xB36014"),
        "this unit's factory settings sector": (
            {"kind": "file", "name": "X", "a": 0x93000, "b": 0xD0000, "n": 0x1000}, "UNIT_0xB36014"),
    }
    for what, (bad, ruleset) in seeds.items():
        errs = check(entries + [bad])
        caught = any(rs == ruleset for rs, _ in errs)
        print(f"self-test {what}: {'caught' if caught else 'MISSED'} ({ruleset})")
        ok = ok and caught
    print("self-test " + ("ok" if ok else "FAILED"))
    return 0 if ok else 1


def check_app_h(entries, path):
    """app.h's object enum and APP_STORE_MAP must be the map's obj rows, in order (OBJ_NOBJ ends the enum)."""
    import re
    text = open(path, encoding="utf-8").read()
    em = re.search(r"enum\s*\{([^}]*OBJ_NOBJ[^}]*)\}", text)
    mm = re.search(r"#define\s+APP_STORE_MAP\s*\{([^}]*)\}", text)
    if not em or not mm:
        print(f"FAIL {path}: no object enum with OBJ_NOBJ, or no APP_STORE_MAP")
        return 1
    names = [n.strip() for n in em.group(1).split(",") if n.strip() and n.strip() != "OBJ_NOBJ"]
    offs = [int(v.strip().rstrip("uU"), 16) for v in mm.group(1).split(",") if v.strip()]
    objs = [(e["name"], e["a"]) for e in entries if e["kind"] == "obj"]
    if list(zip(names, offs)) != objs or len(names) != len(offs):
        print(f"FAIL {path}: enum/APP_STORE_MAP {list(zip(names, [hex(o) for o in offs]))} != the map's objects "
              f"{[(n, hex(a)) for n, a in objs]}")
        return 1
    print(f"app.h ok: {len(objs)} objects in the map's order and offsets ({path})")
    return 0


def main(argv):
    if len(argv) == 3 and argv[0] == "--app-h":
        return check_app_h(parse(open(argv[2], encoding="utf-8").read()), argv[1])
    if len(argv) == 2 and argv[0] == "--self-test":
        return self_test(parse(open(argv[1], encoding="utf-8").read()))
    if len(argv) != 1:
        print("usage: check_store_map.py [--self-test | --app-h APP.H] docs/FLASH-MAP.md", file=sys.stderr)
        return 2
    return report(parse(open(argv[0], encoding="utf-8").read()))


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
