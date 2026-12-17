# T2-Drivers

> [!CAUTION]
> **Experimental software — do not use this repository to replace any existing driver, EFI binary, OpenCore component, or macOS/firmware file unless you were explicitly instructed to test a specific build.**
>
> This is an experimental R&D repository containing low-level UEFI runtime drivers that hook firmware reset services and interact directly with Apple T2 (`Gibraltar`) protocols, NVRAM, SMC, and RTC CMOS state. Using or substituting these binaries on an active installation without explicit guidance **can and will damage your macOS installation, corrupt NVRAM/RTC/boot state, cause kernel panics or an unbootable system, or result in data loss**. Always maintain a full backup and a separate known-good recovery EFI on external USB media before testing.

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
- `upstream-check.yml`: Weekly build check against the latest stable `tianocore/edk2` release.
- `workflow-lint.yml`: `actionlint`, `zizmor`, and issue-template YAML validation.
- `needs-logs-reply.yml`: Posts PatchCraft Diagnostics private encrypted upload instructions when an issue or PR is labeled `needs-logs`.

## Legal & Disclaimers

### Experimental Status & No Drop-In Replacement
All code, prebuilt `.efi` binaries, and release artifacts in this repository are experimental and intended for targeted hardware testing and development only. Do **not** drop these drivers into an existing OpenCore, BridgePatcher, or macOS configuration to replace shipped components unless explicitly directed to test a specific build for an active issue or pull request.

### Assumption of Risk
UEFI runtime drivers execute with full firmware privilege prior to OS boot and persist across `ExitBootServices`. Misconfiguration, firmware version differences, bridgeOS/T2 state mismatches, or bugs in experimental code can render a machine unbootable, damage an existing OS installation, require a secondary Mac for Apple Configurator DFU Revive/Restore, or cause permanent data loss. By downloading, building, or running anything from this repository, you assume sole responsibility and all associated risks.

### Warranty & Liability Disclaimer
This project is licensed under the [BSD 3-Clause License](LICENSE).

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE, AND NON-INFRINGEMENT ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; DAMAGED OR UNBOOTABLE SYSTEMS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

### Trademarks & Non-Affiliation
This is an independent community project and is not affiliated with, endorsed by, sponsored by, or supported by Apple Inc., Acidanthera, or Dortania. Apple, Mac, macOS, FileVault, and Apple T2 are trademarks or registered trademarks of Apple Inc., registered in the U.S. and other countries. All other trademarks belong to their respective owners.
