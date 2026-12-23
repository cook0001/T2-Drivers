#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026 Daniel Cook (cook0001) and T2-Drivers contributors. All Rights Reserved.

"""Verify built PE32+ x86-64 UEFI driver binaries and generate SHA256SUMS."""

from __future__ import annotations

import argparse
import hashlib
import struct
import sys
from pathlib import Path

IMAGE_FILE_MACHINE_AMD64 = 0x8664
IMAGE_FILE_RELOCS_STRIPPED = 0x0001
PE32_PLUS_MAGIC = 0x020B
EFI_APPLICATION = 10
EFI_BOOT_SERVICE_DRIVER = 11
EFI_RUNTIME_DRIVER = 12
REQUIRED_RUNTIME_ALIGNMENT = 0x1000
SUBSYSTEM_NAMES = {
    EFI_APPLICATION: "EFI_APPLICATION",
    EFI_BOOT_SERVICE_DRIVER: "EFI_BOOT_SERVICE_DRIVER",
    EFI_RUNTIME_DRIVER: "EFI_RUNTIME_DRIVER",
}


def parse_pe_info(path: Path) -> dict[str, object]:
    data = path.read_bytes()
    if len(data) < 0x100 or data[:2] != b"MZ":
        raise ValueError(f"{path.name}: missing DOS MZ header")

    pe_off = struct.unpack_from("<I", data, 0x3C)[0]
    if pe_off + 24 > len(data) or data[pe_off : pe_off + 4] != b"PE\x00\x00":
        raise ValueError(f"{path.name}: missing PE signature")

    machine, num_sections, _, _, _, opt_size, characteristics = struct.unpack_from("<HHIIIHH", data, pe_off + 4)
    if machine != IMAGE_FILE_MACHINE_AMD64:
        raise ValueError(f"{path.name}: expected AMD64 (0x8664), got 0x{machine:04x}")
    if characteristics & IMAGE_FILE_RELOCS_STRIPPED:
        raise ValueError(f"{path.name}: IMAGE_FILE_RELOCS_STRIPPED is set; UEFI images must remain relocatable")

    opt_off = pe_off + 24
    if opt_off + opt_size > len(data) or opt_size < 160:
        raise ValueError(f"{path.name}: truncated PE32+ optional header")

    magic = struct.unpack_from("<H", data, opt_off)[0]
    if magic != PE32_PLUS_MAGIC:
        raise ValueError(f"{path.name}: expected PE32+ magic (0x020b), got 0x{magic:04x}")

    section_align, file_align = struct.unpack_from("<II", data, opt_off + 32)
    subsystem = struct.unpack_from("<H", data, opt_off + 68)[0]
    if subsystem not in SUBSYSTEM_NAMES:
        raise ValueError(f"{path.name}: unexpected PE subsystem {subsystem} (expected 10, 11, or 12)")

    num_rva_and_sizes = struct.unpack_from("<I", data, opt_off + 108)[0]
    reloc_rva, reloc_size = (0, 0)
    if num_rva_and_sizes > 5:
        reloc_rva, reloc_size = struct.unpack_from("<II", data, opt_off + 112 + 5 * 8)

    sections: list[tuple[str, int, int, int]] = []
    sec_off = opt_off + opt_size
    for i in range(num_sections):
        off = sec_off + i * 40
        if off + 40 > len(data):
            raise ValueError(f"{path.name}: truncated section table")
        name = data[off : off + 8].rstrip(b"\x00").decode("ascii", errors="replace")
        vsize, vaddr, rsize = struct.unpack_from("<III", data, off + 8)
        sections.append((name, vsize, vaddr, rsize))

    sec_names = {s[0] for s in sections}
    if reloc_size > 0 and ".reloc" not in sec_names:
        raise ValueError(f"{path.name}: non-empty BaseRelocationTable (size={reloc_size}) without .reloc section")
    if reloc_size > 0 and reloc_rva == 0:
        raise ValueError(f"{path.name}: BaseRelocationTable has size={reloc_size} but RVA=0")

    if subsystem == EFI_RUNTIME_DRIVER and section_align < REQUIRED_RUNTIME_ALIGNMENT:
        raise ValueError(
            f"{path.name}: DXE_RUNTIME_DRIVER SectionAlignment is 0x{section_align:x}, "
            f"expected >= 0x{REQUIRED_RUNTIME_ALIGNMENT:x}"
        )

    return {
        "name": path.name,
        "size": len(data),
        "subsystem": subsystem,
        "subsystem_name": SUBSYSTEM_NAMES[subsystem],
        "section_align": section_align,
        "file_align": file_align,
        "reloc_size": reloc_size,
        "sections": [s[0] for s in sections],
        "sha256": hashlib.sha256(data).hexdigest(),
    }


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as fh:
        for chunk in iter(lambda: fh.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Verify built UEFI .efi drivers and write SHA256SUMS.txt.")
    parser.add_argument("--efi", action="append", default=[], help="Path to a built .efi file to verify")
    parser.add_argument("--asset", action="append", default=[], help="Additional archive/asset to include in SHA256SUMS")
    parser.add_argument("--checksums", type=Path, help="Output SHA256SUMS.txt path")
    parser.add_argument("--checksum-base", type=Path, help="Base directory for relative paths in SHA256SUMS.txt")
    parser.add_argument("--summary", type=Path, help="Append Markdown verification summary to this file")
    args = parser.parse_args(argv)

    if not args.efi:
        print("ERROR: at least one --efi path is required", file=sys.stderr)
        return 2

    infos: list[dict[str, object]] = []
    for raw in args.efi:
        p = Path(raw)
        if not p.is_file():
            print(f"ERROR: missing .efi file: {p}", file=sys.stderr)
            return 1
        info = parse_pe_info(p)
        info["path"] = p
        infos.append(info)
        print(
            f"OK: {p} ({info['subsystem_name']}, SectionAlignment=0x{info['section_align']:x}, "
            f"sections={','.join(info['sections'])}, sha256={info['sha256'][:12]}...)"
        )

    checksum_entries: list[tuple[str, str]] = []
    base = args.checksum_base.resolve() if args.checksum_base else None
    all_files = [Path(raw) for raw in args.efi] + [Path(raw) for raw in args.asset]
    for p in all_files:
        if not p.is_file():
            print(f"ERROR: missing checksum asset: {p}", file=sys.stderr)
            return 1
        digest = sha256_file(p)
        label = str(p.resolve().relative_to(base)) if base else p.name
        checksum_entries.append((digest, label))

    if args.checksums:
        args.checksums.parent.mkdir(parents=True, exist_ok=True)
        args.checksums.write_text(
            "".join(f"{digest}  {label}\n" for digest, label in checksum_entries),
            encoding="utf-8",
        )

    if args.summary:
        lines = [
            "## Built UEFI Driver Verification",
            "",
            "| Binary | Subsystem | SectionAlign | Size | SHA-256 |",
            "| :--- | :--- | :--- | ---: | :--- |",
        ]
        for info in infos:
            p = info["path"]
            rel = str(p.resolve().relative_to(base)) if base else p.name
            lines.append(
                f"| `{rel}` | `{info['subsystem_name']}` | `0x{info['section_align']:x}` "
                f"| {info['size']} B | `{info['sha256'][:16]}...` |"
            )
        lines.append("")
        with args.summary.open("a", encoding="utf-8") as fh:
            fh.write("\n".join(lines) + "\n")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
