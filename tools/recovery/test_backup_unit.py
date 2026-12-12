#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 npiq FW-1 contributors
"""Tests for backup_unit.py. Every run of the Unbricker here uses its MOCK device (--dry-run):
run_backup() asserts it before starting anything. No test opens hardware.

    python3 -I tools/recovery/test_backup_unit.py

The pinned Unbricker checkout: $NPIQ_UNBRICKER, else ~/npiq-private/tools/MvaveFM1Unbricker.
"""
import hashlib
import json
import os
import random
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
WRAPPER = HERE / "backup_unit.py"
UNBRICKER = Path(os.environ.get("NPIQ_UNBRICKER",
                                str(Path.home() / "npiq-private" / "tools" / "MvaveFM1Unbricker")))
MOCK_FLASH_ID = "0x856014"      # the Unbricker mock's flash ID (the older part)

sys.path.insert(0, str(HERE))
import backup_unit  # noqa: E402


def run_wrapper(args, cwd=None):
    r = subprocess.run([sys.executable, "-I", str(WRAPPER)] + args, cwd=cwd,
                       capture_output=True, text=True)
    return r.returncode, r.stdout + r.stderr


def run_backup(args, cwd=None):
    """The only way these tests start a backup: always the mock device."""
    args = list(args)
    if "--dry-run" not in args:
        args.append("--dry-run")
    assert "--dry-run" in args, "tests must never reach hardware"
    return run_wrapper(["backup", "--unbricker", str(UNBRICKER)] + args, cwd=cwd)


def mock_image(path, seed=1):
    rnd = random.Random(seed)
    data = bytearray(rnd.getrandbits(8) for _ in range(backup_unit.FLASH_SIZE))
    Path(path).write_bytes(bytes(data))
    return bytes(data)


def second_device_dir(tmp):
    """A folder on another device than tmp, when the machine has one (/dev/shm)."""
    shm = Path("/dev/shm")
    if shm.is_dir() and os.access(str(shm), os.W_OK) and \
            os.stat(str(shm)).st_dev != os.stat(str(tmp)).st_dev:
        return Path(tempfile.mkdtemp(prefix="npiq-test-", dir=str(shm)))
    return None


class Rules(unittest.TestCase):
    """The allowlist and forbidden options, with nothing started."""

    def test_only_backup_and_extract(self):
        for cmd in ("restore", "full-restore", "repair-settings", "softkey", "setup", "info", "find"):
            with self.assertRaises(backup_unit.Refused, msg=cmd):
                backup_unit.unbricker_argv("/x", cmd, [])
        for cmd in ("backup", "extract"):
            backup_unit.unbricker_argv("/x", cmd, [])

    def test_forbidden_options(self):
        for opt in ("--i-know", "--yes", "--force-write", "--include-unit-data", "--image=x.bin"):
            with self.assertRaises(backup_unit.Refused, msg=opt):
                backup_unit.unbricker_argv("/x", "backup", ["d", opt])

    def test_cli_has_no_write_commands(self):
        for cmd in ("restore", "full-restore", "repair-settings", "softkey", "setup"):
            code, _ = run_wrapper([cmd])
            self.assertNotEqual(code, 0, cmd)

    def test_cli_rejects_override_flags(self):
        for flag in ("--i-know", "--yes", "--force-write"):
            code, out = run_wrapper(["backup", "--unbricker", "x", "--primary", "a", "--secondary", "b", flag])
            self.assertNotEqual(code, 0, flag)

    def test_mock_options_need_dry_run(self):
        with tempfile.TemporaryDirectory() as t:
            code, out = run_wrapper(["backup", "--unbricker", str(UNBRICKER), "--primary", t + "/p",
                                     "--secondary", t + "/s", "--same-device-ok", "--mock-flaky", "read"])
            self.assertNotEqual(code, 0)
            self.assertFalse(Path(t, "p").exists() and any(Path(t, "p").glob("fm1-recovery-*")))


@unittest.skipUnless((UNBRICKER / "fm1_unbrick.py").is_file(), "pinned Unbricker not found")
class WithUnbricker(unittest.TestCase):

    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.tmp = Path(self._tmp.name)
        self.image = self.tmp / "mock-image.bin"
        self.data = mock_image(self.image)
        self.other = second_device_dir(self.tmp)

    def tearDown(self):
        self._tmp.cleanup()
        if self.other:
            subprocess.run(["rm", "-rf", "--", str(self.other)])

    def test_pin(self):
        code, out = run_wrapper(["check", "--unbricker", str(UNBRICKER)])
        self.assertEqual(code, 0, out)

    def test_pin_mismatch(self):
        fake = self.tmp / "fake"
        fake.mkdir()
        (fake / "fm1_unbrick.py").write_text("print('not the pinned one')\n")
        subprocess.run(["git", "init", "-q", str(fake)], check=True)
        code, out = run_wrapper(["check", "--unbricker", str(fake)])
        self.assertEqual(code, 2, out)
        self.assertIn("pinned", out)

    def _happy(self, secondary, extra=()):
        cwd = self.tmp / "cwd"
        cwd.mkdir()
        code, out = run_backup(["--primary", str(self.tmp / "primary"), "--secondary", str(secondary),
                                "--mock-image", str(self.image), "--expect-flash-id", MOCK_FLASH_ID]
                               + list(extra), cwd=str(cwd))
        self.assertEqual(code, 0, out)
        self.assertEqual(list(cwd.iterdir()), [], "nothing may be created in the caller's folder")
        p = list((self.tmp / "primary").glob("fm1-recovery-*"))
        s = list(Path(secondary).glob("fm1-recovery-*"))
        self.assertEqual(len(p), 1, out)
        self.assertEqual(len(s), 1, out)
        for d in (p[0], s[0]):
            self.assertTrue((d / "OK").is_file())
            self.assertEqual((d / "full-flash-before.bin").read_bytes(), self.data)
            w = json.loads((d / "wrapper.json").read_text())
            self.assertTrue(w["dry_run"])
            self.assertEqual(w["checks"]["sha256"], hashlib.sha256(self.data).hexdigest())
        self.assertEqual((p[0] / "SHA256SUMS").read_text(), (s[0] / "SHA256SUMS").read_text())
        return out

    def test_happy_path_two_devices(self):
        if not self.other:
            self.skipTest("no second device (/dev/shm) on this machine")
        self._happy(self.other / "secondary")

    def test_happy_path_same_device_ok(self):
        out = self._happy(self.tmp / "secondary", ["--same-device-ok"])
        self.assertIn("same device", out)

    def test_same_device_refused(self):
        code, out = run_backup(["--primary", str(self.tmp / "p"), "--secondary", str(self.tmp / "s"),
                                "--mock-image", str(self.image), "--expect-flash-id", MOCK_FLASH_ID])
        self.assertEqual(code, 2, out)
        self.assertIn("same device", out)
        self.assertEqual(list((self.tmp / "p").glob("fm1-recovery-*")), [])

    def test_inside_git_repo_refused(self):
        repo = self.tmp / "repo"
        (repo / ".git").mkdir(parents=True)
        code, out = run_backup(["--primary", str(repo / "backups"), "--secondary", str(self.tmp / "s"),
                                "--same-device-ok", "--mock-image", str(self.image)])
        self.assertEqual(code, 2, out)
        self.assertIn("git repository", out)

    def test_sync_folder_refused(self):
        code, out = run_backup(["--primary", str(self.tmp / "p"),
                                "--secondary", str(self.tmp / "OneDrive" / "fm1"),
                                "--same-device-ok", "--mock-image", str(self.image)])
        self.assertEqual(code, 2, out)
        self.assertIn("synced folder", out)

    def test_nested_destinations_refused(self):
        code, out = run_backup(["--primary", str(self.tmp / "p"), "--secondary", str(self.tmp / "p" / "s"),
                                "--same-device-ok", "--mock-image", str(self.image)])
        self.assertEqual(code, 2, out)

    def test_flaky_read_fails_and_marks(self):
        code, out = run_backup(["--primary", str(self.tmp / "p"), "--secondary", str(self.tmp / "s"),
                                "--same-device-ok", "--mock-image", str(self.image),
                                "--expect-flash-id", MOCK_FLASH_ID, "--mock-flaky", "read"])
        self.assertEqual(code, 1, out)
        self.assertEqual([d for d in (self.tmp / "p").glob("fm1-recovery-*") if not d.name.endswith(
            tuple("-FAILED" + s for s in ("", "2", "3")))], [], "no session may look good")
        self.assertEqual(list((self.tmp / "p").glob("*/OK")), [])
        self.assertFalse(any((self.tmp / "s").glob("fm1-recovery-*")), "nothing copied after a failure")

    def test_wrong_flash_id_fails_and_marks(self):
        code, out = run_backup(["--primary", str(self.tmp / "p"), "--secondary", str(self.tmp / "s"),
                                "--same-device-ok", "--mock-image", str(self.image)])   # expects 0xB36014
        self.assertEqual(code, 1, out)
        self.assertIn("flash ID", out)
        self.assertTrue(any((self.tmp / "p").glob("*-FAILED")))
        self.assertEqual(list((self.tmp / "p").glob("*/OK")), [])

    def test_backup_writes_nothing_to_the_device(self):
        """In process: the Unbricker's backup on its mock records no erase and no write."""
        sys.path.insert(0, str(UNBRICKER))
        try:
            import fm1_unbrick as fu
        finally:
            sys.path.pop(0)
        args = fu.build_parser().parse_args(["backup", str(self.tmp / "inproc"), "--dry-run",
                                             "--mock-image", str(self.image),
                                             "--log-dir", str(self.tmp / "inproc-logs")])
        dev = fu.mock_device(args)
        fu.setup_logging("backup", Path(args.log_dir))
        try:
            self.assertEqual(fu.cmd_backup(args, dev), fu.EXIT_OK)
        finally:
            fu.close_logging()
        self.assertEqual(dev.ldr.ops, [], "backup must not erase or write")


class Compare(unittest.TestCase):

    def test_regions(self):
        with tempfile.TemporaryDirectory() as t:
            a = mock_image(Path(t) / "a.bin", seed=2)
            b = bytearray(a)
            b[0xFC010] ^= 0xFF                         # settings: allowed to differ
            Path(t, "b.bin").write_bytes(bytes(b))
            code, out = run_wrapper(["compare", t + "/a.bin", t + "/b.bin"])
            self.assertEqual(code, 0, out)
            self.assertIn("consistent", out)
            b[0xFF004] ^= 0xFF                         # key_mac: must match
            Path(t, "b.bin").write_bytes(bytes(b))
            code, out = run_wrapper(["compare", t + "/a.bin", t + "/b.bin"])
            self.assertEqual(code, 1, out)
            self.assertIn("INCONSISTENT", out)


if __name__ == "__main__":
    unittest.main(verbosity=2)
