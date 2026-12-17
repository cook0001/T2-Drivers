#!/usr/bin/env python3
"""Static compatibility check between T2-Drivers and bridgepatcher/BridgePatcher.

Reads T2-Drivers sources/DSC/README and parses BridgePatcher's config.plist and
Python AST statically without importing or executing any BridgePatcher code.
"""

from __future__ import annotations

import argparse
import ast
import json
import plistlib
import re
import sys
from pathlib import Path

FLAG_RE = re.compile(r'T2TokenEqualsAscii\s*\([^,]+,[^,]+,\s*"(--[a-z0-9-]+|-v)"\s*\)')
README_SECTION_RE = re.compile(r"^###\s+`(T2[A-Za-z0-9_]+\.efi)`\s*$")
README_FLAG_RE = re.compile(r"\|\s*`(--[a-z0-9-]+)`")
INF_BASE_NAME_RE = re.compile(r"^\s*BASE_NAME\s*=\s*(\S+)\s*$", re.MULTILINE)
INF_MODULE_TYPE_RE = re.compile(r"^\s*MODULE_TYPE\s*=\s*(\S+)\s*$", re.MULTILINE)
DSC_INF_RE = re.compile(r"^\s*T2DriversPkg/(Drivers/[^\s]+\.inf)\s*$", re.MULTILINE)
T2_EFI_NAME_RE = re.compile(r"\b(T2[A-Za-z0-9_]+\.efi)\b")


def extract_readme_flags(readme_text: str) -> tuple[dict[str, set[str]], set[str]]:
    by_driver: dict[str, set[str]] = {}
    orphan: set[str] = set()
    current: str | None = None

    for line in readme_text.splitlines():
        m_sec = README_SECTION_RE.match(line.strip())
        if m_sec:
            current = m_sec.group(1)
            by_driver.setdefault(current, set())
            continue
        if line.startswith("## ") or line.startswith("### "):
            current = None
            continue
        for flag in README_FLAG_RE.findall(line):
            if current is not None:
                by_driver.setdefault(current, set()).add(flag)
            else:
                orphan.add(flag)

    return by_driver, orphan


def discover_drivers(root: Path) -> dict[str, dict[str, object]]:
    drivers: dict[str, dict[str, object]] = {}
    drivers_dir = root / "Drivers"
    if not drivers_dir.is_dir():
        return drivers

    for inf_path in sorted(drivers_dir.glob("*/*.inf")):
        text = inf_path.read_text(encoding="utf-8")
        m_name = INF_BASE_NAME_RE.search(text)
        m_type = INF_MODULE_TYPE_RE.search(text)
        if not m_name:
            continue
        base_name = m_name.group(1)
        efi_name = f"{base_name}.efi"
        c_texts = "\n".join(p.read_text(encoding="utf-8") for p in sorted(inf_path.parent.glob("*.c")))
        flags = set(FLAG_RE.findall(c_texts))
        drivers[efi_name] = {
            "base_name": base_name,
            "inf_rel": str(inf_path.relative_to(root).as_posix()),
            "module_type": m_type.group(1) if m_type else "",
            "c_text": c_texts,
            "flags": flags,
        }
    return drivers


def collect_py_string_literals(py_root: Path) -> list[tuple[str, str]]:
    found: list[tuple[str, str]] = []
    if not py_root.is_dir():
        return found
    for py_file in sorted(py_root.rglob("*.py")):
        try:
            tree = ast.parse(py_file.read_text(encoding="utf-8", errors="replace"), filename=str(py_file))
        except SyntaxError:
            continue
        rel = py_file.relative_to(py_root.parent).as_posix()
        for node in ast.walk(tree):
            if isinstance(node, ast.Constant) and isinstance(node.value, str):
                found.append((rel, node.value))
    return found


def run_checks(root: Path, bridgepatcher: Path) -> list[dict[str, str]]:
    problems: list[dict[str, str]] = []

    def add(rule: str, subject: str, message: str) -> None:
        problems.append({"rule": rule, "subject": subject, "message": message})

    drivers = discover_drivers(root)
    if not drivers:
        add("drivers-present", "Drivers/", "No UEFI driver .inf files found under Drivers/.")
        return problems

    dsc_path = root / "T2DriversPkg.dsc"
    if not dsc_path.is_file():
        add("dsc-missing", "T2DriversPkg.dsc", "Missing package descriptor T2DriversPkg.dsc.")
        return problems
    dsc_text = dsc_path.read_text(encoding="utf-8")
    dsc_infs = set(DSC_INF_RE.findall(dsc_text))

    readme_path = root / "README.md"
    readme_text = readme_path.read_text(encoding="utf-8") if readme_path.is_file() else ""
    readme_flags_by_driver, orphan_readme_flags = extract_readme_flags(readme_text)

    for efi_name, info in sorted(drivers.items()):
        inf_rel = str(info["inf_rel"])
        c_text = str(info["c_text"])
        flags = set(info["flags"])

        if inf_rel not in dsc_infs:
            add("dsc-component", efi_name, f"{inf_rel} is not listed under [Components] in T2DriversPkg.dsc.")

        if efi_name not in readme_text:
            add("readme-driver", efi_name, f"{efi_name} is not documented in README.md.")

        if "IsGibraltar" not in c_text:
            add(
                "t2-runtime-gate",
                efi_name,
                f"{efi_name} does not gate execution on APPLE_T2_SYSTEM_INFO_PROTOCOL::IsGibraltar.",
            )

        if info["module_type"] == "DXE_RUNTIME_DRIVER" and "0x1000" not in dsc_text and "4096" not in dsc_text:
            add(
                "runtime-alignment",
                efi_name,
                "T2DriversPkg.dsc is missing 4 KB DXE_RUNTIME_DRIVER section alignment flags.",
            )

        doc_flags = readme_flags_by_driver.get(efi_name, set())
        code_long_flags = {x for x in flags if x.startswith("--")}
        for f in sorted(doc_flags - code_long_flags):
            add("readme-flag-unknown", efi_name, f"README.md documents flag `{f}` not parsed in {efi_name}.")
        for f in sorted(code_long_flags - doc_flags):
            add("readme-flag-missing", efi_name, f"{efi_name} parses flag `{f}` that is undocumented in README.md.")

    for f in sorted(orphan_readme_flags):
        add("readme-flag-unknown", "README.md", f"README.md documents flag `{f}` outside a driver section.")

    # Inspect BridgePatcher config.plist statically
    cfg_path = bridgepatcher / "payloads" / "Config" / "config.plist"
    if not cfg_path.is_file():
        add("bridgepatcher-config", "payloads/Config/config.plist", "BridgePatcher config.plist template not found.")
        return problems

    cfg = plistlib.loads(cfg_path.read_bytes())
    oc_drivers = cfg.get("UEFI", {}).get("Drivers", [])
    open_runtime_idx = next(
        (i for i, d in enumerate(oc_drivers) if isinstance(d, dict) and d.get("Path") == "OpenRuntime.efi"),
        None,
    )

    for idx, entry in enumerate(oc_drivers):
        if not isinstance(entry, dict):
            continue
        path_val = str(entry.get("Path", ""))
        if not T2_EFI_NAME_RE.fullmatch(path_val):
            continue
        if path_val not in drivers:
            add(
                "bridgepatcher-unknown-driver",
                path_val,
                f"BridgePatcher config.plist references `{path_val}` which does not exist in T2-Drivers.",
            )
            continue
        if drivers[path_val]["module_type"] == "UEFI_APPLICATION":
            add(
                "bridgepatcher-tool-in-drivers",
                path_val,
                f"`{path_val}` is a UEFI_APPLICATION and belongs in Misc -> Tools, not UEFI -> Drivers.",
            )
        if entry.get("Enabled") is True:
            add(
                "bridgepatcher-template-enabled",
                path_val,
                f"`{path_val}` must be Enabled=false in BridgePatcher's shared config.plist template "
                "(only enabled dynamically on T2 builds).",
            )
        if open_runtime_idx is not None and idx < open_runtime_idx:
            add(
                "bridgepatcher-driver-order",
                path_val,
                f"`{path_val}` appears before OpenRuntime.efi in BridgePatcher config.plist; "
                "place T2 drivers after OpenRuntime.efi so ExitBootServices unhooks cleanly.",
            )
        arg_str = str(entry.get("Arguments", "")).strip()
        if arg_str:
            known_flags = set(drivers[path_val]["flags"])
            for tok in arg_str.split():
                if tok.startswith("-") and tok.lower() not in known_flags:
                    add(
                        "bridgepatcher-unknown-arg",
                        path_val,
                        f"BridgePatcher config.plist passes unknown argument `{tok}` to `{path_val}`.",
                    )

    for entry in cfg.get("Misc", {}).get("Tools", []):
        if not isinstance(entry, dict):
            continue
        path_val = str(entry.get("Path", ""))
        if not T2_EFI_NAME_RE.fullmatch(path_val):
            continue
        if path_val not in drivers:
            add(
                "bridgepatcher-unknown-driver",
                path_val,
                f"BridgePatcher config.plist Misc->Tools references `{path_val}` which does not exist in T2-Drivers.",
            )
            continue
        if entry.get("Enabled") is True:
            add(
                "bridgepatcher-template-enabled",
                path_val,
                f"`{path_val}` must be Enabled=false in BridgePatcher's shared config.plist template.",
            )
        arg_str = str(entry.get("Arguments", "")).strip()
        if arg_str:
            known_flags = set(drivers[path_val]["flags"])
            for tok in arg_str.split():
                if tok.startswith("-") and tok.lower() not in known_flags:
                    add(
                        "bridgepatcher-unknown-arg",
                        path_val,
                        f"BridgePatcher config.plist Misc->Tools passes unknown argument `{tok}` to `{path_val}`.",
                    )

    # Inspect BridgePatcher Python EFI builder and payload updater literals statically via AST
    for scan_dir in (bridgepatcher / "bridgepatcher", bridgepatcher / ".github" / "scripts"):
        for rel_file, literal in collect_py_string_literals(scan_dir):
            for match in T2_EFI_NAME_RE.findall(literal):
                if match not in drivers:
                    add(
                        "bridgepatcher-unknown-driver",
                        match,
                        f"BridgePatcher `{rel_file}` references `{match}` which does not exist in T2-Drivers.",
                    )

    return problems


def write_summary(
    path: Path,
    bp_ref: str,
    new_problems: list[dict[str, str]],
    baseline_problems: list[dict[str, str]],
    fatal: str | None,
) -> None:
    lines = [f"## BridgePatcher Compatibility Check (BridgePatcher `{bp_ref}`)", ""]
    if fatal:
        lines += [f"Fatal error: `{fatal}`", ""]
    elif not new_problems and not baseline_problems:
        lines += ["All T2-Drivers <-> BridgePatcher compatibility checks passed.", ""]
    else:
        if new_problems:
            lines += [
                f"### {len(new_problems)} problem(s)",
                "",
                "| Rule | Where | Problem |",
                "| :--- | :--- | :--- |",
            ]
            for p in new_problems:
                lines.append(f"| `{p['rule']}` | `{p['subject']}` | {p['message']} |")
            lines.append("")
        if baseline_problems:
            lines += [
                f"### {len(baseline_problems)} pre-existing baseline problem(s)",
                "",
                "| Rule | Where | Problem |",
                "| :--- | :--- | :--- |",
            ]
            for p in baseline_problems:
                lines.append(f"| `{p['rule']}` | `{p['subject']}` | {p['message']} |")
            lines.append("")
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("\n".join(lines), encoding="utf-8")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Check T2-Drivers compatibility against BridgePatcher.")
    parser.add_argument("--root", type=Path, required=True, help="T2-Drivers checkout to check")
    parser.add_argument("--baseline", type=Path, help="Optional baseline T2-Drivers checkout (for PR diffing)")
    parser.add_argument("--bridgepatcher", type=Path, required=True, help="BridgePatcher checkout path")
    parser.add_argument("--bridgepatcher-ref", default="unknown", help="Short commit hash of BridgePatcher checkout")
    parser.add_argument("--json", dest="json_out", type=Path, help="Write JSON result to this path")
    parser.add_argument("--summary", type=Path, help="Write Markdown summary to this path")
    args = parser.parse_args(argv)

    fatal: str | None = None
    new_problems: list[dict[str, str]] = []
    baseline_only: list[dict[str, str]] = []

    try:
        current = run_checks(args.root, args.bridgepatcher)
        if args.baseline:
            base = run_checks(args.baseline, args.bridgepatcher)
            base_keys = {(p["rule"], p["subject"], p["message"]) for p in base}
            for p in current:
                if (p["rule"], p["subject"], p["message"]) in base_keys:
                    baseline_only.append(p)
                else:
                    new_problems.append(p)
        else:
            new_problems = current
    except Exception as exc:  # noqa: BLE001
        fatal = f"{type(exc).__name__}: {exc}"

    payload = {
        "bridgepatcher_ref": args.bridgepatcher_ref,
        "fatal": fatal,
        "new": new_problems,
        "baseline": baseline_only,
    }
    if args.json_out:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")
    if args.summary:
        write_summary(args.summary, args.bridgepatcher_ref, new_problems, baseline_only, fatal)

    if fatal:
        print(f"FATAL: {fatal}", file=sys.stderr)
        return 2
    if new_problems:
        for p in new_problems:
            print(f"FAIL [{p['rule']}] {p['subject']}: {p['message']}", file=sys.stderr)
        return 1
    print(f"OK: T2-Drivers matches BridgePatcher ({args.bridgepatcher_ref}).")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
