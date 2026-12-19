## Summary & Root Cause

Describe the problem being solved, the underlying root cause, and what this PR changes.

## Invariants & Firmware Safety Impact

List which drivers, protocols, and safety invariants this change touches (for example: `IsGibraltar` T2-only runtime gate, `T2SepDiag` read-only default and BAR4 `INBOX_MSG` FIFO avoidance, opt-in experimental probe flags, `ExitBootServices`/`SetVirtualAddressMap` runtime teardown, `AppleRtcRam` checksum-safe RTC writes, secret/PII redaction, or `MdePkg`-only EDK2 compatibility) and explain how those invariants remain intact.

## Verification

Check every command you ran locally and summarize the real output:

- [ ] `make test`
- [ ] `make analyze`
- [ ] `make test-scripts`
- [ ] `python3 -I .github/scripts/check_agent_policy.py --root .`
- [ ] EDK2 X64 `CLANGPDB` build + `scripts/verify_efi.py`
- [ ] `actionlint` / `zizmor` (if `.github/` was touched)

**Not verified locally:** (Explicitly state what could not be verified, such as full EDK2 `.efi` build or untested real Intel T2 hardware.)

**Hardware testing (if applicable):** If claiming verification on a real Intel T2 Mac, describe the exact Mac model, OpenCore/macOS version, and attach redacted `T2SepDiag` output or pre-boot logs with zero personal or hardware identifiers.

## AI Assistance Disclosure

State honestly whether an AI coding agent was used to draft, analyze, or modify any part of this PR. If yes, note which parts it assisted with and confirm that you reviewed and understand every changed line.

## Pre-Merge Checklist

- [ ] `VERSION` and `EDK2_TAG` in `Makefile` are unchanged (unless explicitly requested).
- [ ] `AGENTS.md`, `CLAUDE.md`, `.github/copilot-instructions.md`, and `.github/CODEOWNERS` are intact.
- [ ] No proprietary Apple firmware/EFI binaries or unredacted hardware identifiers/secrets are included.
- [ ] Host unit tests under `Tests/` were added or updated for behavioral changes.
