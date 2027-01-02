# T2-Drivers

> [!CAUTION]
> **Experimental software — do not use this repository to replace any existing driver, EFI binary, OpenCore component, or macOS/firmware file unless you were explicitly instructed to test a specific build.**
>
> This is an experimental R&D repository containing low-level UEFI runtime drivers that hook firmware reset services and interact directly with Apple T2 (`Gibraltar`) protocols, NVRAM, SMC, and RTC CMOS state. Using or substituting these binaries on an active installation without explicit guidance **can and will damage your macOS installation, corrupt NVRAM/RTC/boot state, cause kernel panics or an unbootable system, or result in data loss**. Always maintain a full backup and a separate known-good recovery EFI on external USB media before testing.

Standalone UEFI drivers for Apple T2 (`Gibraltar`) Intel Macs running OpenCore. Built against upstream `tianocore/edk2` (`MdePkg` only) so every driver drops into stock `OpenCorePkg` `EFI/OC/Drivers/` without maintaining an OpenCore fork.

Overview and release downloads: [t2oclp.patchcraft.dev/t2-drivers.html](https://t2oclp.patchcraft.dev/t2-drivers.html)

## Drivers

| Binary | Module Type | Purpose |
| :--- | :--- | :--- |
| `T2ShutdownFix.efi` | `DXE_RUNTIME_DRIVER` | Intercepts `EfiResetShutdown` during UEFI Boot Services on verified T2 Macs to run `boot.efi`'s pre-shutdown steps before forwarding to `gRT->ResetSystem`. |
| `T2MacBoot.efi` | `UEFI_DRIVER` | Boot-Services-only `gBS->StartImage` hook on verified T2 Macs that performs the deferred `MacBoot` SMC commit (`EFBS=0x11`) when OpenCore launches macOS `boot.efi`, waking T2 SEP SKS (`EP 7`) without placing `BridgeVersion.bin` on FAT32 ESPs. |
| `T2SepDiag.efi` | `UEFI_APPLICATION` | OpenCore `Misc -> Tools` diagnostic tool for T2 Macs. Read-only by default; captures redacted multi-GUID NVRAM, SMC/RTC boot keys, and `106b:*` / `SEPM` (`106b:1802`) BAR4 mailbox registers to the ESP, with opt-in experimental SEP recovery flags. |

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

### `T2MacBoot.efi`

When Apple's firmware (`BdsDxe`) boots OpenCore from a FAT32 ESP that has no `BridgeVersion.bin`, `BdsDxe` sends the fallback `EFMV=0xFE` payload during early `MacBoot`, which skips starting versioned SEP apps (`EP 7` SKS). Placing `BridgeVersion.bin` directly on a FAT32 ESP works around cold boot on a single volume, but causes `bridgeOS` `multiboot` to return `EFMS=3` (`BootPolicyReboot`, triggering `EFBS=0x15` full T2 + x86 reboot) when switching volumes in Apple's Option-boot picker.

`T2MacBoot.efi` defers the `MacBoot` SMC commit (`EFMU`, `EFRO`, `EFMV`, `EFMS=0`, `EFBS=0x11`) until OpenCore calls `gBS->StartImage` for a macOS `boot.efi` image, leaving FAT32 ESPs free of `BridgeVersion.bin`.

Safety invariants:

- **T2-only runtime gate:** Checks `gAppleSystemInfoProtocolGuid->IsGibraltar(This)` at entry and returns `EFI_UNSUPPORTED` on any non-T2 Mac without hooking `gBS->StartImage`.
- **Boot-services-only driver:** Built as `UEFI_DRIVER` (`EFI_BOOT_SERVICE_DRIVER`) with zero runtime services footprint; restores `gBS->StartImage` and updates `gBS->Hdr.CRC32` on `EVT_SIGNAL_EXIT_BOOT_SERVICES`.
- **macOS `boot.efi` targeting only:** Short-circuits immediately on non-`boot.efi` images (OpenCore tools, Windows, Linux, UEFI shells). Requires either an APFS volume (`gAppleApfsVolumeInfoGuid`) or an adjacent 32-byte `BridgeVersion.bin` (HFS+ Recovery DMG), resolving APFS Preboot paths (`\<UUID>\...`) to the matching APFS System volume (`EFMU`) and VolumeGroup (`EFRO`) in RFC 4122 big-endian byte order.
- **Non-destructive version fallback:** Queries adjacent `BridgeVersion.bin` with `EFBS=0x10` (`#[MB:Q]`) first and falls back to the `15.16.0.0` floor payload whenever `bridgeOS` returns `EFMS != 1`, then commits with `EFBS=0x11` and restores `EFBS=0x0B` (`'efib'`). Always forwards to `mOrigStartImage` even if SMC is unavailable or `EFMS` times out.

Requires `UEFI -> ProtocolOverrides -> AppleSmcIo = false` (to preserve Apple's native T2 `AppleSmcIo` protocol), `Booter -> Quirks -> ProtectUefiServices = false`, and `LoadEarly = false` (so `T2MacBoot.efi` loads after `OcImageLoaderInit` and intercepts both firmware-loaded and OpenCore-loaded `boot.efi` images). Add `T2MacBoot.efi` to `EFI/OC/Drivers/` and list it **after `OpenRuntime.efi`** in `UEFI -> Drivers` on T2 Mac builds only:

```xml
<dict>
  <key>Arguments</key>
  <string></string>
  <key>Comment</key>
  <string>T2 deferred MacBoot SMC commit hook</string>
  <key>Enabled</key>
  <true/>
  <key>LoadEarly</key>
  <false/>
  <key>Path</key>
  <string>T2MacBoot.efi</string>
</dict>
```

Optional `Arguments` flags:

| Flag | Action |
| :--- | :--- |
| `--floor-only` | Skip reading adjacent `BridgeVersion.bin` and skip `EFBS=0x10` (`#[MB:Q]`), committing directly with the `15.16.0.0` floor payload. |
| `--dry-run` | Verify T2 detection and parse arguments without hooking `gBS->StartImage`. |
| `--verbose` / `-v` | Log commit mode, `EFMS` result, and `BBIF` before/after values to `AppleDebugLog->Print`. |

### `T2SepDiag.efi`

OpenCore `Misc -> Tools` UEFI application for investigating Apple T2 `AppleKeyStore: sks request timeout` / `SEP Panic: :SEPD/MDMA` boot wedges. Default mode (no action flags) performs zero hardware writes and saves a redacted text report to `\EFI\T2SepDiag-YYYYMMDD-HHMMSS.txt` (falling back to `\EFI\T2SepDiag.txt` if UEFI RTC time is unavailable) on the launch ESP.

What it captures in read-only mode:

- **UEFI System & Configuration Tables:** `FirmwareVendor`, `FirmwareRevision`, UEFI spec revision, and all `ConfigurationTable` GUIDs.
- **RTC CMOS & SMC:** `EB.WL.WLF` (`0xB0..0xB3`), RTC hibernate signature presence at `0x80..0x83` (`'AAPL'` vs `absent`; key bytes `0x84..0xAF` are never read), `HBKP` presence (`nonzero` vs `all-zero`, key bytes never printed), and verified `AppleSMC` keys (`MSSD`, `MSSP`, `MSDW`, `EFBS`, `EFMS`, `BBIF`, `LSSB`, `OSWD`).
- **Apple Pre-Boot Protocols:** `EFI_SEP_PROTOCOL` (`307F4965-33E3-4ABA-9A1A-0010D0ABA328`) revision, `PciIo` handle match against `106b:1802`, and method pointers; `APPLE_SECURE_BOOT_PROTOCOL` (`24B73556-2197-4702-82A8-3E1337DAFBF2`) read-only policy and failure-reason queries; plus presence/handle counts for `Img4Verification`, `RestartData`, `ApfsVolumeUnlock`, `AppleBootPolicy`, `AppleOsInfo`, `AppleSystemInfo`, `AppleDebugLog`, `EfiSecurityArch`, and `EfiSecurity2Arch`.
- **Apple PCIe (`106b:*`) & `SEPM` (`106b:1802`) BAR4 MMIO:** BDF, Command/Status, BAR0..BAR5, PMCSR power state (`D0`–`D3hot`), PCIe Device Capabilities/Control/Status, all UEFI protocol GUIDs attached to each `106b:*` handle (`ProtocolsPerHandle`), full 256-byte PCI config dumps for `BCE` (`106b:1801`) and `SEPM` (`106b:1802`), and read-only `106b:1802` BAR4 mailbox registers (`0x0108` `INBOX_CTRL`, `0x010C` `OUTBOX_CTRL`, `0x8020` status, `0x8024`/`0x8028` interrupt masks, `0x8040`/`0x8048` `AKF_CTRL`). Never reads `0x0810..0x081C` (`INBOX_MSG`) in read-only mode so FIFO state is untouched.
- **Apple Debug Log Buffer:** Extracts pre-boot firmware log lines via `AppleDebugLog->ExtractBuffer` (capped at 128 KB; requires `UEFI -> ProtocolOverrides -> AppleDebugLog = false` in OpenCore so Apple's native protocol is preserved).
- **All-GUID NVRAM (redacted):** Enumerates every UEFI NVRAM variable across all GUIDs (`AppleBoot`, `AppleSecureBoot`, `AppleFailedBoot`, `AppleIgnition`, `AppleBootInfo`, `AppleVendor`, `OpenCore`, `EfiGlobal`, and custom GUIDs). Non-sensitive text variables up to 4 KB (such as `BridgeOSNVRAMDiags`) are dumped in full and binary values up to 512 bytes. Personal, authentication, hardware-ID, and key variables (`fmm-*`, `mobileme`, `bluetooth*`, `good-samaritan*`, `IDInstaller*`, `ApECID`, `SrNm`, `SSN`, `battery-health`, `boot-info-payload`, `HBKP`, tokens, credentials, keys) are length-probed without copying payload bytes and emitted as `[REDACTED N bytes]`.

Place `T2SepDiag.efi` in `EFI/OC/Tools/` and add an entry under `Misc -> Tools` in `config.plist`:

```xml
<dict>
  <key>Arguments</key>
  <string></string>
  <key>Auxiliary</key>
  <true/>
  <key>Comment</key>
  <string>T2 SEP read-only UEFI diagnostics</string>
  <key>Enabled</key>
  <true/>
  <key>Flavour</key>
  <string>Auto</string>
  <key>FullNvramAccess</key>
  <true/>
  <key>Name</key>
  <string>T2SepDiag</string>
  <key>Path</key>
  <string>T2SepDiag.efi</string>
  <key>RealPath</key>
  <true/>
  <key>TextMode</key>
  <true/>
</dict>
```

Setting `RealPath` to `true` passes the launch ESP handle directly; if `RealPath` is `false`, `T2SepDiag.efi` automatically scans mounted FAT ESPs (preferring the volume containing `\EFI\OC\Tools\T2SepDiag.efi`).

Optional `Arguments` flags (leave empty for read-only snapshot):

| Flag | Action |
| :--- | :--- |
| `--drain-sep` | Experimental: after capturing BEFORE state, pop up to 64 unread 128-bit messages from `106b:1802` BAR4 `0x0810..0x081C` while `INBOX_CTRL` bit 17 is clear, then re-capture AFTER state. |
| `--rearm-sep` | Experimental: mirror `AppleSEPIntelIOP::_startCPUGated` (`INT_DISABLE=5`, drain unread inbox messages, `AKF_CTRL0=0`, `AKF_CTRL1=1`, `INT_ENABLE=5`), then re-capture AFTER state. |
| `--flr-sep` | Experimental: issue a PCIe Function Level Reset (`DevCtl` bit 15) on `106b:1802` if `DevCap` bit 28 is advertised, wait for `0x106B` recovery, restore any cleared BARs/Command, and re-capture AFTER state. |
| `--ping-sep` | Experimental: send a single EP 0 Control `NOP` (`0x0000000000000100`, 2s timeout) via `EFI_SEP_PROTOCOL` (`307F4965-...`), log the reply/status, and re-capture `SEPM BAR4` AFTER state. |
| `--probe-ep7` | Experimental: mirror `apfs.efi`'s `EFI_SEP_PROTOCOL` SKS setup (`PciIo->AllocateBuffer`, `SetOolSendBuffer(EP7)`, `SetOolReceiveBuffer(EP7)`, and a read-only `EP 7` `IPC_GET_CAPABILITIES` query with 5s timeout), log each status and reply, zero/free buffers, and re-capture `SEPM BAR4` AFTER state. |
| `--commit-macboot` | Experimental: run a deferred T2 `MacBoot` SMC commit (`EFMU`, `EFRO`, `15.16.0.0` `EFMV`, `EFMS=0`, `EFBS=0x11`, poll `EFMS` up to 10s, restore `EFBS`) before any other SEP actions, logging `BBIF` and `EFBS` before/after so `--commit-macboot --probe-ep7` can test cold-boot SEP `EP 7` wake-up in a single run. |
| `--dry-run` | Verify T2 detection and parse arguments without accessing PCI, SMC, RTC, NVRAM, or the ESP. |
| `--no-file` | Skip writing the report file to the ESP (console output only). |
| `--no-pause` | Exit immediately without waiting for a keypress. |
| `--verbose` / `-v` | Print the full report to console and mirror output to `AppleDebugLog->Print` if present. |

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

Prebuilt X64 `RELEASE` and `DEBUG` `.efi` binaries with `SHA256SUMS.txt` are built against `tianocore/edk2` and published on [GitHub Releases](https://github.com/cook0001/T2-Drivers/releases).

## Support

Support T2 R&D via [GitHub Sponsors](https://github.com/sponsors/cook0001) or [Ko-fi](https://ko-fi.com/patchcraft).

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
