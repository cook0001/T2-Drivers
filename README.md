# T2-Drivers

Standalone UEFI drivers for Apple T2 (`Gibraltar`) Intel Macs running OpenCore. Built against upstream `tianocore/edk2` (`MdePkg` only) so every driver drops into stock `OpenCorePkg` `EFI/OC/Drivers/` without maintaining an OpenCore fork.

## Drivers

| Driver | Module Type | Purpose |
| :--- | :--- | :--- |
| `T2ShutdownFix.efi` | `DXE_RUNTIME_DRIVER` | Intercepts `EfiResetShutdown` during UEFI Boot Services on verified T2 Macs to run `boot.efi`'s pre-shutdown steps before forwarding to `gRT->ResetSystem`. |

### `T2ShutdownFix.efi`

When OpenCore's picker triggers **Shut Down**, `OpenCanopy` calls `gRT->ResetSystem(EfiResetShutdown, EFI_SUCCESS, 0, NULL)` directly. On T2 Macs hitting post-unclean-shutdown `AppleKeyStore: sks request timeout` (`SEP EP 7`), bare UEFI `EfiResetShutdown` from OpenCore's picker does not clear the wedged state, while shutting down from macOS Sequoia's FileVault pre-boot screen (`boot.efi` `EfiLoginUI`) does.

Safety invariants:
- **T2-only runtime gate:** Checks `gAppleSystemInfoProtocolGuid->IsGibraltar(This)` at entry and returns `EFI_UNSUPPORTED` on any non-T2 Mac without hooking `gRT->ResetSystem`.
- **Boot-services-only hook:** Runs only for `ResetType == EfiResetShutdown` before `ExitBootServices`, with `TPL <= TPL_CALLBACK` and a re-entrancy guard. `EfiResetCold`, `EfiResetWarm`, and `EfiResetPlatformSpecific` pass through untouched.
- **Clean runtime teardown:** Restores `gRT->ResetSystem` and updates `gRT->Hdr.CRC32` on `EVT_SIGNAL_EXIT_BOOT_SERVICES` when loaded after `OpenRuntime.efi`, and converts `mOrigResetSystem` on `EVT_SIGNAL_VIRTUAL_ADDRESS_CHANGE` so it remains passive even if loaded before `OpenRuntime.efi`.
- **Checksum-safe RTC writes:** Writes `EB.WL.WLF` (`{0x01, 0x40, 0x1E, 0x00}` at offset `0xB0`) strictly through `gAppleRtcRamProtocolGuid->WriteMemory`.

Add `T2ShutdownFix.efi` to `EFI/OC/Drivers/` and list it **after `OpenRuntime.efi`** in `UEFI -> Drivers` on T2 Mac builds only:

```xml
<dict>
  <key>Arguments</key>
  <string></string>
  <key>Comment</key>
  <string>T2 clean S5 pre-shutdown hook</string>
  <key>Enabled</key>
  <true/>
  <key>LoadEarly</key>
  <false/>
  <key>Path</key>
  <string>T2ShutdownFix.efi</string>
</dict>
```

Optional `Arguments` flags for hardware A/B isolation:

| Flag | Action |
| :--- | :--- |
| `--all` | Run all five steps below (default when no step flags are passed). |
| `--osinfo` | Call `gEfiOSInfoProtocolGuid` `OSName("macOS 11.0")` and `OSVendor("Apple Inc.")`. |
| `--hbkp` | Delete stale `boot-info-payload`/`boot-note` NVRAM keys and erase active `'HBKP'` via `E87B4CCA-...` (`EB.CS.GEBK`) or `AppleSmcIo`. |
| `--lw-events` | Signal `gAppleEfiLoginWindowEnterGuid` then `gAppleEfiLoginWindowExitGuid`. |
| `--wlf` | Write `EB.WL.WLF` `{0x01, 0x40, 0x1E, 0x00}` to RTC CMOS `0xB0` via `AppleRtcRam->WriteMemory`. |
| `--debuglog` | Call `gAppleDebugLogProtocolGuid->WriteFiles()` if present. |
| `--dry-run` | Verify T2 detection and parse arguments without hooking `gRT->ResetSystem`. |
| `--verbose` / `-v` | Log step execution lines to `AppleDebugLog->Print`. |

## Adding New T2 Drivers

1. Add shared Apple T2 protocol definitions to `Include/AppleT2Protocols.h`.
2. Create `Drivers/<DriverName>/<DriverName>.{h,c,inf}` gated at runtime with `APPLE_T2_SYSTEM_INFO_PROTOCOL`.
3. Register `T2DriversPkg/Drivers/<DriverName>/<DriverName>.inf` under `[Components]` in `T2DriversPkg.dsc`.
4. Add host unit tests under `Tests/` and wire them into `Makefile`.

## Building & Testing

Run host ASan/UBSan unit tests, Clang Static Analyzer, and Python verification tests locally:

```sh
make test
make analyze
make test-scripts
```

GitHub Actions workflows:
- `build.yml`: Runs `make test`, `make test-scripts`, builds X64 `RELEASE` and `DEBUG` `.efi` binaries against `tianocore/edk2` (`CLANGPDB`, `-Wall -Wextra -Werror`, 4 KB `DXE_RUNTIME_DRIVER` section alignment), verifies PE headers via `scripts/verify_efi.py`, and generates `SHA256SUMS.txt`.
- `release.yml`: Validates `v*` release tags against `Makefile` `VERSION`, runs all tests/analyzer/builds, generates SLSA build provenance attestations, and publishes release archives.
- `analyze.yml` & `codeql.yml`: Clang Static Analyzer and CodeQL C/C++ analysis.
- `bridgepatcher-check.yml`: Weekly and per-PR static compatibility check against `bridgepatcher/BridgePatcher`'s `config.plist` template and EFI builder.
- `shutdown-panic-check.yml`: Static check of `T2ShutdownFix` for paths on which a forced power-off can still end in the `sks request timeout` panic, plus guards against the hook touching boot services at runtime. Keeps one tracking issue on `main`.
- `upstream-check.yml`: Weekly build check against the latest stable `tianocore/edk2` release.
- `workflow-lint.yml`: `actionlint`, `zizmor`, and issue-template YAML validation.
- `needs-logs-reply.yml`: Posts PatchCraft Diagnostics private encrypted upload instructions when an issue or PR is labeled `needs-logs`.
