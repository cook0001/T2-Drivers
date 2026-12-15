#!/usr/bin/env python3
"""check_shutdown_panic.py: find ways a forced power-off can still end in a kernel panic.

Holding the power button (or a panic that halts instead of rebooting) leaves the
T2's SEP keystore wedged. The next macOS boot then panics with
"AppleKeyStore: sks request timeout". T2ShutdownFix.efi clears that state by
running boot.efi's pre-shutdown steps before gRT->ResetSystem(EfiResetShutdown).

This script reads Drivers/T2ShutdownFix/T2ShutdownFix.c statically (nothing is
compiled or run) and reports:

  Coverage gaps - paths after a forced power-off on which the cleanup never runs:
    cleanup-only-on-picker-shutdown  the steps are only called from the
                                     ResetSystem hook, so a Mac that boots
                                     straight into macOS after a forced
                                     power-off (picker timeout, ShowPicker=false,
                                     the reboot after the sks panic itself)
                                     never gets the cleanup.
    restart-not-covered              the hook only fires for EfiResetShutdown;
                                     choosing Restart in the picker reboots
                                     without the cleanup.

  Regression guards - things that would make the driver itself crash a shutdown:
    runtime-boot-services            the hook must stay passive once
                                     ExitBootServices ran (gBS is gone then;
                                     macOS's own shutdown goes through it).
    missing-vam-convert              mOrigResetSystem must be converted on
                                     SetVirtualAddressMap, or macOS's shutdown
                                     jumps to a physical address.
    step-not-run                     every step in T2_STEP_ALL must be run by
                                     the hook.

Usage:
  check_shutdown_panic.py --root DIR [--baseline DIR] [--json OUT] [--summary OUT.md]

Exit code: 0 = OK, 1 = new problems found, 2 = the check could not run.
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

DRIVER_C = Path("Drivers/T2ShutdownFix/T2ShutdownFix.c")
DRIVER_H = Path("Drivers/T2ShutdownFix/T2ShutdownFix.h")

HOOK_FN = "T2WrapResetSystem"
EBS_FN = "T2OnExitBootServices"
VAM_FN = "T2OnVirtualAddressChange"
STEP_CALL_RE = re.compile(r"\b(T2Run[A-Za-z0-9]+Step)\s*\(")
STEP_ALL_RE = re.compile(r"#define\s+T2_STEP_ALL\s+\(([^)]*)\)")
FUNC_HEAD_RE = re.compile(r"\b([A-Za-z_][A-Za-z0-9_]*)\s*\(([^;{}]*)\)\s*\{", re.DOTALL)
# Boot services calls that must never run after ExitBootServices.
BOOT_SERVICES_RE = re.compile(r"\bgBS\s*->|\bT2GetCurrentTpl\s*\(|\bT2LogTrace\s*\(")


def strip_comments(text: str) -> str:
    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.DOTALL)
    return re.sub(r"//[^\n]*", "", text)


def function_bodies(text: str) -> dict[str, str]:
    """Map each function definition name to its body (between the outer braces)."""
    bodies: dict[str, str] = {}
    for m in FUNC_HEAD_RE.finditer(text):
        name = m.group(1)
        if name in ("if", "for", "while", "switch", "return", "sizeof"):
            continue
        depth, i = 1, m.end()
        while i < len(text) and depth:
            if text[i] == "{":
                depth += 1
            elif text[i] == "}":
                depth -= 1
            i += 1
        bodies.setdefault(name, text[m.end():i - 1])
    return bodies


def run_checks(root: Path) -> list[dict[str, str]]:
    problems: list[dict[str, str]] = []

    def add(rule: str, subject: str, message: str) -> None:
        problems.append({"rule": rule, "subject": subject, "message": message})

    c_path, h_path = root / DRIVER_C, root / DRIVER_H
    if not c_path.is_file():
        raise FileNotFoundError(f"{DRIVER_C} not found")
    src = strip_comments(c_path.read_text(encoding="utf-8"))
    hdr = strip_comments(h_path.read_text(encoding="utf-8")) if h_path.is_file() else ""
    bodies = function_bodies(src)

    hook = bodies.get(HOOK_FN)
    if hook is None:
        raise ValueError(f"{HOOK_FN}() not found in {DRIVER_C}")

    # Where is each step called from?
    callers: dict[str, set[str]] = {}
    for fn, body in bodies.items():
        for step in STEP_CALL_RE.findall(body):
            callers.setdefault(step, set()).add(fn)
    steps = sorted(s for s in callers if s in bodies)

    # Coverage gap 1: nothing outside the ResetSystem hook runs a step.
    if steps and all(callers[s] == {HOOK_FN} for s in steps):
        add(
            "cleanup-only-on-picker-shutdown",
            HOOK_FN,
            "The cleanup steps (" + ", ".join(f"`{s}`" for s in steps) + f") only run from `{HOOK_FN}`, i.e. only "
            "when Shut Down is chosen in OpenCore's picker. After a forced power-off, a Mac that boots straight "
            "into macOS (picker timeout, ShowPicker=false, or the automatic reboot after the sks panic) never "
            "gets the cleanup and keeps panicking with `AppleKeyStore: sks request timeout` until the user "
            "shuts down from the picker by hand.",
        )

    # Coverage gap 2: Restart in the picker skips the cleanup.
    gate = hook.split("{", 1)[0]
    if re.search(r"ResetType\s*==\s*EfiResetShutdown", gate) and not re.search(
        r"EfiReset(Cold|Warm)", gate
    ):
        add(
            "restart-not-covered",
            HOOK_FN,
            f"`{HOOK_FN}` only runs the cleanup for `EfiResetShutdown`. Choosing Restart in the picker after a "
            "forced power-off (`EfiResetCold`/`EfiResetWarm`) reboots without it, so the next boot can still "
            "hit the sks timeout panic. Whether the steps also clear the SEP state before a warm/cold reset "
            "has not been tested on hardware.",
        )

    # Guard: the hook must not touch boot services after ExitBootServices.
    if BOOT_SERVICES_RE.search(hook):
        guarded = re.search(r"!\s*mBootServicesExited", gate) is not None
        first_bs = BOOT_SERVICES_RE.search(hook).start()
        guard_pos = hook.find("mBootServicesExited")
        if not guarded or guard_pos < 0 or guard_pos > first_bs:
            add(
                "runtime-boot-services",
                HOOK_FN,
                f"`{HOOK_FN}` can call boot services (gBS, TPL helpers, debug log) without first checking "
                "`!mBootServicesExited`. macOS's own shutdown calls ResetSystem at runtime, where gBS is gone, "
                "so this would crash the shutdown and leave the SEP in exactly the state this driver fixes.",
            )
    ebs = bodies.get(EBS_FN, "")
    if "mBootServicesExited" not in ebs or not re.search(r"mBootServicesExited\s*=\s*TRUE", ebs):
        add(
            "runtime-boot-services",
            EBS_FN,
            f"`{EBS_FN}` doesn't set `mBootServicesExited = TRUE`, so the hook can't tell it is running at runtime.",
        )

    # Guard: mOrigResetSystem converted on SetVirtualAddressMap.
    vam = bodies.get(VAM_FN, "")
    if not re.search(r"ConvertPointer\s*\([^;]*mOrigResetSystem", vam):
        add(
            "missing-vam-convert",
            VAM_FN,
            "`mOrigResetSystem` isn't converted with `gRT->ConvertPointer` on SetVirtualAddressMap. If another "
            "driver keeps `T2WrapResetSystem` in the ResetSystem chain, macOS's shutdown would jump to a "
            "physical address and fault.",
        )

    # Guard: every step in T2_STEP_ALL is run by the hook.
    m = STEP_ALL_RE.search(hdr)
    if m:
        for flag in re.findall(r"T2_STEP_[A-Z_]+", m.group(1)):
            if not re.search(rf"StepMask\s*&\s*{flag}\b", hook):
                add(
                    "step-not-run",
                    flag,
                    f"`{flag}` is part of `T2_STEP_ALL`, but `{HOOK_FN}` never checks it, so that step "
                    "silently stops running on shutdown.",
                )

    return problems


def _key(p: dict[str, str]) -> tuple[str, str]:
    return (p["rule"], p["subject"])


def write_summary(path: Path, new: list[dict[str, str]], known: list[dict[str, str]], fatal: str | None) -> None:
    lines = ["## Forced power-off panic check (T2ShutdownFix)", ""]
    if fatal:
        lines += [f"The check could not run: `{fatal}`", ""]
    elif not new and not known:
        lines += ["No path found on which a forced power-off can still lead to a kernel panic.", ""]
    for title, items in ((f"{len(new)} problem(s)", new), (f"{len(known)} already on the base branch", known)):
        if not items:
            continue
        lines += [f"### {title}", "", "| Rule | Where | Problem |", "| :--- | :--- | :--- |"]
        lines += [f"| `{p['rule']}` | `{p['subject']}` | {p['message']} |" for p in items]
        lines.append("")
    lines += [
        ("<sub>Static check of the driver source. It can't prove that a step clears the SEP state on real "
         "hardware, only that the code reaches it.</sub>"),
        "",
    ]
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("\n".join(lines), encoding="utf-8")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("--root", type=Path, required=True, help="T2-Drivers tree to check")
    parser.add_argument("--baseline", type=Path, help="base branch tree; its problems don't fail the run")
    parser.add_argument("--json", dest="json_out", type=Path)
    parser.add_argument("--summary", type=Path)
    args = parser.parse_args(argv)

    fatal: str | None = None
    new: list[dict[str, str]] = []
    known: list[dict[str, str]] = []
    try:
        current = run_checks(args.root)
        base_keys: set[tuple[str, str]] = set()
        if args.baseline:
            try:
                base_keys = {_key(p) for p in run_checks(args.baseline)}
            except (OSError, ValueError) as exc:
                print(f"::notice::baseline not checked ({exc})", file=sys.stderr)
        for p in current:
            (known if _key(p) in base_keys else new).append(p)
    except (OSError, ValueError) as exc:
        fatal = f"{type(exc).__name__}: {exc}"

    if args.json_out:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(json.dumps({"fatal": fatal, "new": new, "baseline": known}, indent=2) + "\n",
                                 encoding="utf-8")
    if args.summary:
        write_summary(args.summary, new, known, fatal)

    if fatal:
        print(f"FATAL: {fatal}", file=sys.stderr)
        return 2
    for p in new:
        print(f"FAIL [{p['rule']}] {p['subject']}: {p['message']}", file=sys.stderr)
    for p in known:
        print(f"KNOWN [{p['rule']}] {p['subject']}", file=sys.stderr)
    if new:
        return 1
    print("OK: no new forced power-off panic path")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
