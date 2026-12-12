#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 npiq FW-1 contributors
"""Read-only backup of an M-VAVE FM-1 over a USB cable, around a pinned MvaveFM1Unbricker.

This wrapper can only read. It starts the Unbricker for `backup` and `extract` and nothing
else, builds the Unbricker's command line itself and never forwards free-form arguments. It
refuses destinations inside a git repository or a synced cloud folder, keeps two copies on
two devices, and marks a session good (an `OK` file) only after every check has passed.

    backup_unit.py check   --unbricker DIR
    backup_unit.py package --unbricker DIR FM-1.fwsc
    backup_unit.py backup  --unbricker DIR --primary DIR --secondary DIR [--package FM-1.fwsc]
    backup_unit.py compare A.bin B.bin

A flash dump holds this unit's factory data (settings sector 0x93000, Bluetooth data 0xE9000,
key_mac 0xFF000 where present). It is private: never commit
it, never upload it to a public place, never restore it to another unit.
See docs/RECOVERY.md.
"""
import argparse
import datetime
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

WRAPPER_VERSION = "1.0.0"

# The Unbricker this wrapper was written and tested against (MIT, github.com/Quixotic7/MvaveFM1Unbricker).
UNBRICKER_COMMIT = "331f848c96842bd7e3d4ab4bcdc05604fe64f9a2"
UNBRICKER_SHA256 = "263df4278177a6707730227a9e88917f31f712a0a82efa0cf7911293de443ec7"   # fm1_unbrick.py

# The only Unbricker commands this wrapper ever starts.
ALLOWED_COMMANDS = frozenset({"backup", "extract"})
# Unbricker options that override a safety check or write; never passed.
FORBIDDEN_OPTIONS = frozenset({"--i-know", "--yes", "--force-write", "--include-unit-data",
                               "--other-head", "--image", "--plan-only", "--factory"})

FLASH_SIZE = 0x100000
EXPECTED_FLASH_ID = 0xB36014     # this unit's flash (UC25HQ80), read 2026-12-12
EXPECTED_CHIP_KEY = 0x980F

# Official M-VAVE packages (the Unbricker's own constants).
PACKAGES = {
    "db1642b2b6fa5c2cccb11ffd13878068bb28601678d3644049f99dc40e7edb8a": "V15 (FM-1_015)",
    "d017fb65e70aca97ee29d944470c3515a74581df5c0576bf70de917c7b2b61d5": "V16 (FM-1_016)",
}

# Flash map for comparing two dumps (Unbricker fm1_unbrick.py: firmware 0x4000.., stock V15 settings
# store "VM" 0x93000..0xE8FFF, Bluetooth data 0xE9000..0xE9FFF, factory voices 0xEA000..0xFBFFF,
# Felucca-family globals 0xFC000..0xFEFFF (erased at the factory), key_mac 0xFF000..0xFFFFF).
# "must_match": regions that use never changes; a difference there means a bad read or a changed
# firmware. Factory voices are not must_match: fm1t.py notes that V15 may rewrite them.
REGIONS = [
    ("boot",            0x00000, 0x04000, True),
    ("firmware",        0x04000, 0x93000, True),
    ("settings/v16-fw", 0x93000, 0xE9000, False),
    ("bluetooth-data",  0xE9000, 0xEA000, True),
    ("factory-voices",  0xEA000, 0xFC000, False),
    ("globals",         0xFC000, 0xFF000, False),
    ("key_mac",         0xFF000, 0x100000, True),
]

SYNC_FOLDER_NAMES = ("onedrive", "dropbox", "google drive", "googledrive", "my drive",
                     "icloud", "icloud drive", "icloud~", "mobile documents", "box sync", "pcloud")


class Refused(Exception):
    """A safety rule stopped the run before or after the Unbricker."""


def log(msg):
    print(msg, flush=True)


def sha256_file(path):
    h = hashlib.sha256()
    with open(str(path), "rb") as f:
        for chunk in iter(lambda: f.read(1 << 16), b""):
            h.update(chunk)
    return h.hexdigest()


def now():
    return datetime.datetime.now().astimezone().isoformat(timespec="seconds")


# ---------------------------------------------------------------------------------------------
# Rules
# ---------------------------------------------------------------------------------------------

def unbricker_argv(unbricker, command, args):
    """The Unbricker's command line. The single place one is built: allowlist and forbidden
    options are enforced here."""
    if command not in ALLOWED_COMMANDS:
        raise Refused("Unbricker command %r is not allowed (read-only wrapper: %s)"
                      % (command, ", ".join(sorted(ALLOWED_COMMANDS))))
    bad = [a for a in args if a.split("=", 1)[0] in FORBIDDEN_OPTIONS]
    if bad:
        raise Refused("Unbricker option(s) %s are not allowed" % ", ".join(bad))
    return [sys.executable, str(Path(unbricker) / "fm1_unbrick.py"), command] + list(args)


def check_pin(unbricker):
    """The Unbricker checkout is the pinned commit and its script the pinned file."""
    d = Path(unbricker)
    script = d / "fm1_unbrick.py"
    if not script.is_file():
        raise Refused("%s: no fm1_unbrick.py" % d)
    if not (d / ".git").exists():
        raise Refused("%s is not a git checkout; clone it and check out %s" % (d, UNBRICKER_COMMIT))
    r = subprocess.run(["git", "-C", str(d), "rev-parse", "HEAD"], capture_output=True, text=True)
    head = r.stdout.strip()
    if r.returncode or head != UNBRICKER_COMMIT:
        raise Refused("Unbricker at %s is at %r, pinned %s" % (d, head or r.stderr.strip(), UNBRICKER_COMMIT))
    got = sha256_file(script)
    if got != UNBRICKER_SHA256:
        raise Refused("fm1_unbrick.py sha256 %s, pinned %s (local changes?)" % (got, UNBRICKER_SHA256))
    return {"commit": head, "fm1_unbrick_sha256": got}


def inside_git_repo(path):
    p = Path(path).resolve()
    for d in [p] + list(p.parents):
        if (d / ".git").exists():
            return d
    return None


def inside_sync_folder(path):
    for part in Path(path).resolve().parts:
        low = part.lower()
        if any(low == n or low.startswith(n) for n in SYNC_FOLDER_NAMES):
            return part
    return None


def check_destination(path, label):
    repo = inside_git_repo(path)
    if repo:
        raise Refused("%s destination %s is inside the git repository %s: dumps never go into git"
                      % (label, path, repo))
    sync = inside_sync_folder(path)
    if sync:
        raise Refused("%s destination %s is inside a synced folder (%r): a dump must not be uploaded"
                      % (label, path, sync))


def check_destinations(primary, secondary, same_device_ok):
    p, s = Path(primary).resolve(), Path(secondary).resolve()
    if p == s or p in s.parents or s in p.parents:
        raise Refused("primary and secondary must be two separate folders, neither inside the other")
    check_destination(p, "primary")
    check_destination(s, "secondary")
    p.mkdir(parents=True, exist_ok=True)
    s.mkdir(parents=True, exist_ok=True)
    same = os.stat(str(p)).st_dev == os.stat(str(s)).st_dev
    if same and not same_device_ok:
        raise Refused("primary and secondary are on the same device: two copies on one disk are one "
                      "failure away from none. Use another disk or a USB stick (or --same-device-ok, "
                      "which is recorded as a risk)")
    return p, s, same


# ---------------------------------------------------------------------------------------------
# Commands
# ---------------------------------------------------------------------------------------------

def cmd_check(a):
    pin = check_pin(a.unbricker)
    log("Unbricker   %s (pinned)" % pin["commit"])
    log("fm1_unbrick sha256 %s (pinned)" % pin["fm1_unbrick_sha256"])
    log("Python      %s" % sys.version.split()[0])
    return 0


def cmd_package(a):
    check_pin(a.unbricker)
    digest = sha256_file(a.package)
    kind = PACKAGES.get(digest)
    log("Package     %s" % a.package)
    log("  sha256    %s" % digest)
    if not kind:
        log("NOT an official M-VAVE package this wrapper knows (V15 or V16). Stop: download it again "
            "from m-vave.com.")
        return 1
    log("  official  %s" % kind)
    if kind.startswith("V15"):
        with tempfile.TemporaryDirectory() as tmp:
            argv = unbricker_argv(a.unbricker, "extract",
                                  [str(Path(a.package).resolve()), str(Path(tmp) / "app_v15.bin"),
                                   "--verify-v15", "--log-dir", str(Path(tmp) / "logs")])
            r = subprocess.run(argv, cwd=tmp)
            if r.returncode:
                log("extract --verify-v15 failed (exit %d)" % r.returncode)
                return 1
    return 0


def write_sums(folder):
    lines = []
    for f in sorted(p for p in folder.rglob("*") if p.is_file() and p.name not in ("SHA256SUMS", "OK")):
        lines.append("%s  %s" % (sha256_file(f), f.relative_to(folder).as_posix()))
    (folder / "SHA256SUMS").write_text("\n".join(lines) + "\n")
    return lines


def mark_failed(folder):
    if folder and folder.exists():
        dest = folder.with_name(folder.name + "-FAILED")
        n = 1
        while dest.exists():
            n += 1
            dest = folder.with_name("%s-FAILED%d" % (folder.name, n))
        folder.rename(dest)
        log("Marked FAILED: %s" % dest)


def cmd_backup(a):
    record = {"wrapper": WRAPPER_VERSION, "started": now(), "argv": sys.argv, "checks": {}}
    pin = check_pin(a.unbricker)
    record["unbricker"] = pin
    primary, secondary, same = check_destinations(a.primary, a.secondary, a.same_device_ok)
    record["same_device"] = same
    if same:
        log("WARNING: both copies are on the same device (--same-device-ok): recorded as a risk")
    expect_fid = a.expect_flash_id
    expect_key = a.expect_chip_key
    if expect_fid != EXPECTED_FLASH_ID or expect_key != EXPECTED_CHIP_KEY:
        log("NOTE: expecting flash ID 0x%06X / chip key 0x%04X instead of this unit's 0x%06X / 0x%04X"
            % (expect_fid, expect_key, EXPECTED_FLASH_ID, EXPECTED_CHIP_KEY))
    record["expected"] = {"flash_id": "0x%06x" % expect_fid, "chip_key": "0x%04x" % expect_key}

    args = [str(primary), "--log-dir", str(primary / "logs")]
    if a.package:
        args += ["--package", str(Path(a.package).resolve())]
    if a.dry_run:
        args.append("--dry-run")
        if a.mock_image:
            args += ["--mock-image", str(Path(a.mock_image).resolve())]
        if a.mock_flaky:
            args += ["--mock-flaky", a.mock_flaky]
    elif a.mock_image or a.mock_flaky:
        raise Refused("--mock-image / --mock-flaky only with --dry-run")
    record["dry_run"] = bool(a.dry_run)
    argv = unbricker_argv(a.unbricker, "backup", args)
    record["unbricker_argv"] = argv[1:]

    before = {p.name for p in primary.glob("fm1-recovery-*")}
    log("Running     %s" % " ".join(argv[2:]))
    r = subprocess.run(argv, cwd=str(primary))
    record["unbricker_exit"] = r.returncode
    new = sorted(p for p in primary.glob("fm1-recovery-*") if p.name not in before and p.is_dir())
    session = new[-1] if new else None
    copy = None
    try:
        if r.returncode:
            raise Refused("the Unbricker's backup failed (exit %d): see its messages above" % r.returncode)
        if not session:
            raise Refused("no session folder appeared under %s" % primary)
        record["session"] = session.name
        report = json.loads((session / "backup.json").read_text())
        dump = session / report["full_backup"]
        size = dump.stat().st_size
        digest = sha256_file(dump)
        record["checks"]["size"] = size
        if size != FLASH_SIZE:
            raise Refused("dump is %d bytes, expected %d" % (size, FLASH_SIZE))
        record["checks"]["sha256"] = digest
        if digest != report["backup_sha256"]:
            raise Refused("dump sha256 %s does not match backup.json %s" % (digest, report["backup_sha256"]))
        fid, key = int(report["flash_id"], 16), int(report["chip_key"], 16)
        record["checks"]["flash_id"], record["checks"]["chip_key"] = report["flash_id"], report["chip_key"]
        if fid != expect_fid:
            raise Refused("flash ID %s, expected 0x%06X" % (report["flash_id"], expect_fid))
        if key != expect_key:
            raise Refused("chip key %s, expected 0x%04X" % (report["chip_key"], expect_key))
        record["packages"] = report.get("packages", [])
        if (primary / "logs").is_dir():          # the Unbricker's log for this run, kept with the session
            for f in (primary / "logs").iterdir():
                if f.is_file() and not (session / "logs" / f.name).exists():
                    (session / "logs").mkdir(exist_ok=True)
                    shutil.copy2(str(f), str(session / "logs" / f.name))
        record["finished"] = now()
        (session / "wrapper.json").write_text(json.dumps(record, indent=2) + "\n")
        sums = write_sums(session)
        copy = secondary / session.name
        if copy.exists():
            raise Refused("%s already exists" % copy)
        shutil.copytree(str(session), str(copy))
        for folder in (session, copy):
            again = []
            for line in (folder / "SHA256SUMS").read_text().splitlines():
                want, name = line.split("  ", 1)
                if sha256_file(folder / name) != want:
                    raise Refused("%s: %s does not read back with its sha256" % (folder, name))
                again.append(line)
            if again != sums:
                raise Refused("%s: SHA256SUMS differs from the primary's" % folder)
        for folder in (session, copy):
            (folder / "OK").write_text("all checks passed %s\n" % now())
    except (Refused, OSError, ValueError, KeyError) as e:
        log("FAILED: %s" % e)
        record["failed"] = str(e)
        if session and session.exists():
            try:
                (session / "wrapper.json").write_text(json.dumps(record, indent=2) + "\n")
            except OSError:
                pass
        mark_failed(session)
        mark_failed(copy)
        return 1

    log("")
    log("Backup OK (%s)" % ("DRY RUN, mock device" if a.dry_run else "real device"))
    log("  flash ID  %s   chip key %s" % (report["flash_id"], report["chip_key"]))
    log("  sha256    %s" % digest)
    for p in record["packages"]:
        log("  package   %s %s: %d application sectors differ"
            % (p.get("product"), p.get("kind"), p.get("application_sectors_differ", -1)))
    log("  primary   %s" % session)
    log("  secondary %s" % copy)
    log("This dump is private (this unit's factory and Bluetooth data): never commit, upload or restore it to another unit.")
    return 0


def cmd_compare(a):
    blobs = []
    for f in (a.a, a.b):
        data = Path(f).read_bytes()
        if len(data) != FLASH_SIZE:
            log("%s is %d bytes, expected %d" % (f, len(data), FLASH_SIZE))
            return 1
        blobs.append(data)
    ok = True
    log("%-16s %-17s %s" % ("region", "range", "result"))
    for name, lo, hi, must in REGIONS:
        same = blobs[0][lo:hi] == blobs[1][lo:hi]
        if not same:
            n = sum(1 for i in range(lo, hi) if blobs[0][i] != blobs[1][i])
            result = "DIFFER (%d bytes)%s" % (n, "  <- must match" if must else "")
            ok = ok and not must
        else:
            result = "same"
        log("%-16s 0x%05X-0x%05X %s" % (name, lo, hi - 1, result))
    log("A sha256 %s" % hashlib.sha256(blobs[0]).hexdigest())
    log("B sha256 %s" % hashlib.sha256(blobs[1]).hexdigest())
    log("RESULT: %s" % ("consistent" if ok else "INCONSISTENT: a region that must match differs"))
    return 0 if ok else 1


def int0(s):
    return int(s, 0)


def parser():
    ap = argparse.ArgumentParser(prog="backup_unit.py", description=__doc__.split("\n\n")[0])
    ap.add_argument("--version", action="version", version=WRAPPER_VERSION)
    sub = ap.add_subparsers(dest="command", metavar="COMMAND")
    sub.required = True
    p = sub.add_parser("check", help="check the pinned Unbricker")
    p.add_argument("--unbricker", required=True)
    p = sub.add_parser("package", help="check an official package's sha256 (and V15's firmware)")
    p.add_argument("--unbricker", required=True)
    p.add_argument("package")
    p = sub.add_parser("backup", help="read the whole flash twice, keep two verified copies")
    p.add_argument("--unbricker", required=True)
    p.add_argument("--primary", required=True)
    p.add_argument("--secondary", required=True)
    p.add_argument("--package", help="official FM-1.fwsc to compare the firmware against")
    p.add_argument("--same-device-ok", action="store_true", help="allow both copies on one device (a risk)")
    p.add_argument("--expect-flash-id", type=int0, default=EXPECTED_FLASH_ID)
    p.add_argument("--expect-chip-key", type=int0, default=EXPECTED_CHIP_KEY)
    p.add_argument("--dry-run", action="store_true", help="the Unbricker's MOCK device; no hardware")
    p.add_argument("--mock-image", help=argparse.SUPPRESS)
    p.add_argument("--mock-flaky", choices=["read"], help=argparse.SUPPRESS)
    p = sub.add_parser("compare", help="compare two dumps region by region (reads files only)")
    p.add_argument("a")
    p.add_argument("b")
    return ap


def main(argv=None):
    a = parser().parse_args(argv)
    try:
        return {"check": cmd_check, "package": cmd_package, "backup": cmd_backup,
                "compare": cmd_compare}[a.command](a)
    except Refused as e:
        log("REFUSED: %s" % e)
        return 2


if __name__ == "__main__":
    sys.exit(main())
