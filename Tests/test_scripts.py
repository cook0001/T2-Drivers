# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026 Daniel Cook (cook0001) and T2-Drivers contributors. All Rights Reserved.

"""Unit tests for scripts/verify_efi.py and .github/scripts/check_bridgepatcher.py."""

from __future__ import annotations

import importlib.util
import plistlib
import shutil
import struct
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent


def load_module(name: str, path: Path):
    spec = importlib.util.spec_from_file_location(name, path)
    assert spec and spec.loader
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


verify_efi = load_module("verify_efi", REPO_ROOT / "scripts" / "verify_efi.py")
check_bp = load_module("check_bridgepatcher", REPO_ROOT / ".github" / "scripts" / "check_bridgepatcher.py")


def build_synthetic_pe(
    *,
    machine: int = 0x8664,
    magic: int = 0x020B,
    section_align: int = 0x1000,
    subsystem: int = 12,
    characteristics: int = 0x2022,
    reloc_rva: int = 0x3000,
    reloc_size: int = 0x10,
    sections: tuple[str, ...] = (".text", ".data", ".reloc"),
) -> bytes:
    buf = bytearray(0x400)
    buf[0:2] = b"MZ"
    pe_off = 0x80
    struct.pack_into("<I", buf, 0x3C, pe_off)
    buf[pe_off : pe_off + 4] = b"PE\x00\x00"
    opt_size = 0xF0
    struct.pack_into("<HHIIIHH", buf, pe_off + 4, machine, len(sections), 0, 0, 0, opt_size, characteristics)
    opt_off = pe_off + 24
    struct.pack_into("<H", buf, opt_off, magic)
    struct.pack_into("<II", buf, opt_off + 32, section_align, 0x200)
    struct.pack_into("<H", buf, opt_off + 68, subsystem)
    struct.pack_into("<I", buf, opt_off + 108, 16)
    struct.pack_into("<II", buf, opt_off + 112 + 5 * 8, reloc_rva, reloc_size)
    sec_off = opt_off + opt_size
    for idx, name in enumerate(sections):
        off = sec_off + idx * 40
        raw_name = name.encode("ascii")[:8].ljust(8, b"\x00")
        buf[off : off + 8] = raw_name
        struct.pack_into("<III", buf, off + 8, 0x200, 0x1000 * (idx + 1), 0x200)
    return bytes(buf)


class TestVerifyEfi(unittest.TestCase):
    def test_valid_runtime_driver_passes_and_writes_checksums(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            efi = root / "T2ShutdownFix.efi"
            efi.write_bytes(build_synthetic_pe(section_align=0x1000, subsystem=12))
            sums = root / "SHA256SUMS.txt"
            summary = root / "summary.md"
            rc = verify_efi.main(
                ["--efi", str(efi), "--checksum-base", str(root), "--checksums", str(sums), "--summary", str(summary)]
            )
            self.assertEqual(rc, 0)
            self.assertIn("T2ShutdownFix.efi", sums.read_text(encoding="utf-8"))
            self.assertIn("EFI_RUNTIME_DRIVER", summary.read_text(encoding="utf-8"))

    def test_rejects_unaligned_runtime_driver(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            efi = Path(td) / "BadAlign.efi"
            efi.write_bytes(build_synthetic_pe(section_align=0x20, subsystem=12))
            with self.assertRaisesRegex(ValueError, "SectionAlignment"):
                verify_efi.parse_pe_info(efi)

    def test_accepts_zero_reloc_pic_runtime_driver(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            efi = Path(td) / "PurePic.efi"
            efi.write_bytes(
                build_synthetic_pe(
                    section_align=0x1000,
                    subsystem=12,
                    characteristics=0x2022,
                    reloc_rva=0,
                    reloc_size=0,
                    sections=(".text", ".data"),
                )
            )
            info = verify_efi.parse_pe_info(efi)
            self.assertEqual(info["reloc_size"], 0)

    def test_rejects_stripped_relocs_and_missing_reloc_section(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            stripped = Path(td) / "Stripped.efi"
            stripped.write_bytes(build_synthetic_pe(characteristics=0x2023))
            with self.assertRaisesRegex(ValueError, "RELOCS_STRIPPED"):
                verify_efi.parse_pe_info(stripped)

            efi = Path(td) / "NoReloc.efi"
            efi.write_bytes(build_synthetic_pe(reloc_rva=0x3000, reloc_size=0x10, sections=(".text", ".data")))
            with self.assertRaisesRegex(ValueError, r"\.reloc"):
                verify_efi.parse_pe_info(efi)

    def test_accepts_efi_application_and_rejects_wrong_architecture_and_subsystem(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            app = Path(td) / "T2SepDiag.efi"
            app.write_bytes(build_synthetic_pe(section_align=0x20, subsystem=10))
            info = verify_efi.parse_pe_info(app)
            self.assertEqual(info["subsystem"], 10)
            self.assertEqual(info["subsystem_name"], "EFI_APPLICATION")

            bs_drv = Path(td) / "T2MacBoot.efi"
            bs_drv.write_bytes(build_synthetic_pe(section_align=0x20, subsystem=11))
            bs_info = verify_efi.parse_pe_info(bs_drv)
            self.assertEqual(bs_info["subsystem"], 11)
            self.assertEqual(bs_info["subsystem_name"], "EFI_BOOT_SERVICE_DRIVER")

            efi = Path(td) / "Arm64.efi"
            efi.write_bytes(build_synthetic_pe(machine=0xAA64))
            with self.assertRaisesRegex(ValueError, "AMD64"):
                verify_efi.parse_pe_info(efi)

            win = Path(td) / "WinConsole.efi"
            win.write_bytes(build_synthetic_pe(subsystem=3))
            with self.assertRaisesRegex(ValueError, "subsystem"):
                verify_efi.parse_pe_info(win)


class TestCheckBridgePatcher(unittest.TestCase):
    def _make_bp(
        self,
        td: Path,
        drivers_plist: list[dict],
        py_snippet: str = "",
        tools_plist: list[dict] | None = None,
    ) -> Path:
        bp = td / "bridgepatcher"
        (bp / "payloads" / "Config").mkdir(parents=True)
        (bp / "bridgepatcher" / "efi_builder").mkdir(parents=True)
        cfg: dict[str, object] = {"UEFI": {"Drivers": drivers_plist}}
        if tools_plist is not None:
            cfg["Misc"] = {"Tools": tools_plist}
        (bp / "payloads" / "Config" / "config.plist").write_bytes(plistlib.dumps(cfg))
        (bp / "bridgepatcher" / "efi_builder" / "build.py").write_text(py_snippet, encoding="utf-8")
        return bp

    def test_clean_repo_passes_with_and_without_bridgepatcher_reference(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            bp = self._make_bp(
                Path(td),
                [
                    {"Path": "OpenRuntime.efi", "Enabled": False, "Arguments": ""},
                    {"Path": "T2ShutdownFix.efi", "Enabled": False, "Arguments": "--osinfo --wlf"},
                    {"Path": "T2MacBoot.efi", "Enabled": False, "Arguments": "--floor-only"},
                ],
                py_snippet='DRIVER = "T2ShutdownFix.efi"\nBOOT = "T2MacBoot.efi"\nTOOL = "T2SepDiag.efi"\n',
                tools_plist=[
                    {"Path": "T2SepDiag.efi", "Enabled": False, "Arguments": "--commit-macboot --no-pause"},
                ],
            )
            problems = check_bp.run_checks(REPO_ROOT, bp)
            self.assertEqual(problems, [])

    def test_catches_enabled_in_template_order_unknown_arg_and_unknown_driver(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            bp = self._make_bp(
                Path(td),
                [
                    {"Path": "T2ShutdownFix.efi", "Enabled": True, "Arguments": "--bogus-flag"},
                    {"Path": "OpenRuntime.efi", "Enabled": False, "Arguments": ""},
                    {"Path": "T2SepDiag.efi", "Enabled": False, "Arguments": ""},
                    {"Path": "T2NonExistent.efi", "Enabled": False, "Arguments": ""},
                ],
                py_snippet='OLD = "T2TypoDriver.efi"\n',
                tools_plist=[
                    {"Path": "T2SepDiag.efi", "Enabled": False, "Arguments": "--bad-tool-arg"},
                ],
            )
            problems = check_bp.run_checks(REPO_ROOT, bp)
            rules = {p["rule"] for p in problems}
            self.assertIn("bridgepatcher-template-enabled", rules)
            self.assertIn("bridgepatcher-driver-order", rules)
            self.assertIn("bridgepatcher-tool-in-drivers", rules)
            self.assertIn("bridgepatcher-unknown-arg", rules)
            self.assertIn("bridgepatcher-unknown-driver", rules)

    def test_catches_missing_t2_gate_and_readme_flag_drift(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            td_path = Path(td)
            fake_root = td_path / "repo"
            shutil.copytree(REPO_ROOT / "Drivers", fake_root / "Drivers")
            shutil.copy2(REPO_ROOT / "T2DriversPkg.dsc", fake_root / "T2DriversPkg.dsc")
            shutil.copy2(REPO_ROOT / "README.md", fake_root / "README.md")

            # Remove IsGibraltar check and add undocumented flag to README
            c_path = fake_root / "Drivers" / "T2ShutdownFix" / "T2ShutdownFix.c"
            c_path.write_text(c_path.read_text(encoding="utf-8").replace("IsGibraltar", "AlwaysTrue"), encoding="utf-8")
            rm_path = fake_root / "README.md"
            rm_path.write_text(rm_path.read_text(encoding="utf-8") + "\n| `--ghost-flag` | Missing |\n", encoding="utf-8")

            bp = self._make_bp(td_path, [{"Path": "OpenRuntime.efi", "Enabled": False}])
            problems = check_bp.run_checks(fake_root, bp)
            rules = {p["rule"] for p in problems}
            self.assertIn("t2-runtime-gate", rules)
            self.assertIn("readme-flag-unknown", rules)


if __name__ == "__main__":
    unittest.main()
