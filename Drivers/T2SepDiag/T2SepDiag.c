// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Daniel Cook (cook0001) and T2-Drivers contributors. All Rights Reserved.

#include "T2SepDiag.h"

STATIC EFI_GUID  mAppleSystemInfoProtocolGuid  = APPLE_T2_SYSTEM_INFO_PROTOCOL_GUID;
STATIC EFI_GUID  mAppleOsInfoProtocolGuid      = APPLE_T2_OS_INFO_PROTOCOL_GUID;
STATIC EFI_GUID  mAppleGebkProtocolGuid        = APPLE_T2_GEBK_PROTOCOL_GUID;
STATIC EFI_GUID  mAppleSmcIoProtocolGuid       = APPLE_T2_SMC_IO_PROTOCOL_GUID;
STATIC EFI_GUID  mAppleRtcRamProtocolGuid      = APPLE_T2_RTC_RAM_PROTOCOL_GUID;
STATIC EFI_GUID  mAppleDebugLogProtocolGuid    = APPLE_T2_DEBUG_LOG_PROTOCOL_GUID;
STATIC EFI_GUID  mAppleSepProtocolGuid         = APPLE_T2_SEP_PROTOCOL_GUID;
STATIC EFI_GUID  mAppleSecureBootProtocolGuid  = APPLE_T2_SECURE_BOOT_PROTOCOL_GUID;
STATIC EFI_GUID  mAppleImg4VerifyProtocolGuid  = APPLE_T2_IMG4_VERIFICATION_PROTOCOL_GUID;
STATIC EFI_GUID  mAppleDeviceCtrlProtocolGuid  = APPLE_T2_DEVICE_CONTROL_PROTOCOL_GUID;
STATIC EFI_GUID  mAppleRestartDataProtocolGuid = APPLE_T2_RESTART_DATA_PROTOCOL_GUID;
STATIC EFI_GUID  mAppleApfsUnlockProtocolGuid  = APPLE_T2_APFS_UNLOCK_PROTOCOL_GUID;
STATIC EFI_GUID  mAppleBootPolicyProtocolGuid  = APPLE_T2_BOOT_POLICY_PROTOCOL_GUID;
STATIC EFI_GUID  mAppleApfsVolumeInfoGuid      = APPLE_T2_APFS_VOLUME_INFO_GUID;
STATIC CONST EFI_GUID  mAppleLocalRecoveryUuid = APPLE_T2_LOCAL_RECOVERY_UUID;
STATIC EFI_GUID  mEfiSecurityArchProtocolGuid  = T2_EFI_SECURITY_ARCH_PROTOCOL_GUID;
STATIC EFI_GUID  mEfiSecurity2ArchProtocolGuid = T2_EFI_SECURITY2_ARCH_PROTOCOL_GUID;

STATIC CONST EFI_GUID  mGuidAppleBoot        = APPLE_BOOT_VARIABLE_GUID;
STATIC CONST EFI_GUID  mGuidAppleSecureBoot  = APPLE_SECURE_BOOT_VARIABLE_GUID;
STATIC CONST EFI_GUID  mGuidAppleFailedBoot  = APPLE_FAILED_BOOT_VARIABLE_GUID;
STATIC CONST EFI_GUID  mGuidAppleIgnition    = APPLE_IGNITION_VARIABLE_GUID;
STATIC CONST EFI_GUID  mGuidAppleBootInfo    = APPLE_BOOT_INFO_VARIABLE_GUID;
STATIC CONST EFI_GUID  mGuidAppleVendor      = APPLE_VENDOR_VARIABLE_GUID;
STATIC CONST EFI_GUID  mGuidOpenCore         = OPENCORE_VENDOR_VARIABLE_GUID;
STATIC CONST EFI_GUID  mGuidEfiGlobal        = UEFI_GLOBAL_VARIABLE_GUID_INIT;

typedef struct {
  CHAR8    *Data;
  UINTN    Size;
  UINTN    Capacity;
  BOOLEAN  Truncated;
} T2_REPORT_BUF;

typedef struct {
  BOOLEAN     Valid;
  BOOLEAN     AllOnes;
  BOOLEAN     Bar4Assigned;
  UINT8       BarIndex;
  UINT64      Bar4Addr;
  EFI_STATUS  ReadStatus;
  UINT32      InboxCtrl;
  UINT32      OutboxCtrl;
  UINT32      Status;
  UINT32      IntDisable;
  UINT32      IntEnable;
  UINT32      AkfCtrl0;
  UINT32      AkfCtrl1;
} T2_SEPM_BAR4_STATE;

typedef struct {
  UINT16   VendorId;
  UINT16   DeviceId;
  UINT16   Command;
  UINT16   Status;
  UINT8    RevisionId;
  UINT8    ClassCode[3];
  UINT8    HeaderType;
  UINT32   Bar[6];
  UINT16   SubsysVendor;
  UINT16   SubsysId;
  UINT8    PmCapOff;
  UINT16   PmCsr;
  UINT8    PcieCapOff;
  UINT32   PcieDevCap;
  UINT16   PcieDevCtl;
  UINT16   PcieDevSts;
  UINT16   PcieLinkSts;
} T2_PCI_INFO;

STATIC CONST CHAR8  mHexDigits[] = "0123456789ABCDEF";

STATIC
VOID
T2SecureZeroMem (
  OUT VOID   *Buffer,
  IN  UINTN  Length
  )
{
  volatile UINT8  *Ptr;
  UINTN           Index;

  Ptr = (volatile UINT8 *)Buffer;
  for (Index = 0; Index < Length; ++Index) {
    Ptr[Index] = 0;
  }
}

STATIC
BOOLEAN
T2IsSpace (
  IN CHAR16  Ch
  )
{
  return (Ch == L' ' || Ch == L'\t' || Ch == L'\r' || Ch == L'\n');
}

STATIC
CHAR16
T2ToLower (
  IN CHAR16  Ch
  )
{
  if (Ch >= L'A' && Ch <= L'Z') {
    return (CHAR16)(Ch + (L'a' - L'A'));
  }
  return Ch;
}

STATIC
BOOLEAN
T2TokenEqualsAscii (
  IN CONST CHAR16  *Token,
  IN UINTN         TokenLen,
  IN CONST CHAR8   *Expected
  )
{
  UINTN  Index;

  for (Index = 0; Index < TokenLen; ++Index) {
    if (Expected[Index] == '\0') {
      return FALSE;
    }
    if (T2ToLower (Token[Index]) != (CHAR16)(UINT8)Expected[Index]) {
      return FALSE;
    }
  }

  return Expected[TokenLen] == '\0';
}

STATIC
BOOLEAN
T2ContainsCaseInsensitiveAscii (
  IN CONST CHAR16  *Haystack,
  IN CONST CHAR8   *Needle
  )
{
  UINTN  Pos;
  UINTN  Match;

  if (Haystack == NULL || Needle == NULL || Needle[0] == '\0') {
    return FALSE;
  }

  for (Pos = 0; Haystack[Pos] != L'\0'; ++Pos) {
    Match = 0;
    while (Needle[Match] != '\0' && Haystack[Pos + Match] != L'\0') {
      if (T2ToLower (Haystack[Pos + Match]) != (CHAR16)(UINT8)Needle[Match]) {
        break;
      }
      ++Match;
    }
    if (Needle[Match] == '\0') {
      return TRUE;
    }
  }

  return FALSE;
}

VOID
T2SepDiagParseLoadOptions (
  IN  CONST CHAR16        *Options OPTIONAL,
  IN  UINTN               OptionsSizeBytes,
  OUT T2_SEP_DIAG_CONFIG  *Config
  )
{
  UINTN  MaxChars;
  UINTN  Pos;
  UINTN  Start;
  UINTN  Len;

  Config->ActionMask = 0;
  Config->DryRun     = FALSE;
  Config->NoFile     = FALSE;
  Config->NoPause    = FALSE;
  Config->Verbose    = FALSE;

  if (Options == NULL || OptionsSizeBytes < sizeof (CHAR16)) {
    return;
  }

  MaxChars = OptionsSizeBytes / sizeof (CHAR16);
  Pos      = 0;

  while (Pos < MaxChars && Options[Pos] != L'\0') {
    while (Pos < MaxChars && Options[Pos] != L'\0' && T2IsSpace (Options[Pos])) {
      ++Pos;
    }
    if (Pos >= MaxChars || Options[Pos] == L'\0') {
      break;
    }

    Start = Pos;
    while (Pos < MaxChars && Options[Pos] != L'\0' && !T2IsSpace (Options[Pos])) {
      ++Pos;
    }
    Len = Pos - Start;

    if (T2TokenEqualsAscii (&Options[Start], Len, "--drain-sep")) {
      Config->ActionMask |= T2_SEP_ACTION_DRAIN;
    } else if (T2TokenEqualsAscii (&Options[Start], Len, "--rearm-sep")) {
      Config->ActionMask |= T2_SEP_ACTION_REARM;
    } else if (T2TokenEqualsAscii (&Options[Start], Len, "--flr-sep")) {
      Config->ActionMask |= T2_SEP_ACTION_FLR;
    } else if (T2TokenEqualsAscii (&Options[Start], Len, "--ping-sep")) {
      Config->ActionMask |= T2_SEP_ACTION_PING;
    } else if (T2TokenEqualsAscii (&Options[Start], Len, "--probe-ep7")) {
      Config->ActionMask |= T2_SEP_ACTION_PROBE_EP7;
    } else if (T2TokenEqualsAscii (&Options[Start], Len, "--commit-macboot")) {
      Config->ActionMask |= T2_SEP_ACTION_COMMIT_MACBOOT;
    } else if (T2TokenEqualsAscii (&Options[Start], Len, "--dry-run")) {
      Config->DryRun = TRUE;
    } else if (T2TokenEqualsAscii (&Options[Start], Len, "--no-file")) {
      Config->NoFile = TRUE;
    } else if (T2TokenEqualsAscii (&Options[Start], Len, "--no-pause")) {
      Config->NoPause = TRUE;
    } else if (T2TokenEqualsAscii (&Options[Start], Len, "--verbose")
               || T2TokenEqualsAscii (&Options[Start], Len, "-v"))
    {
      Config->Verbose = TRUE;
    }
  }
}

BOOLEAN
T2SepDiagShouldRedactVar (
  IN CONST CHAR16  *Name
  )
{
  // Lowercase substrings for personal, auth, hardware-ID, and key material NVRAM values.
  STATIC CONST CHAR8 *CONST  kSensitiveNeedles[] = {
    "fmm-",
    "fm-",
    "mobileme",
    "icloud",
    "appleid",
    "good-samaritan",
    "bluetooth",
    "wifi",
    "network",
    "location",
    "token",
    "password",
    "passwd",
    "secret",
    "credential",
    "private",
    "efilogin",
    "login",
    "key",
    "hbkp",
    "boot-info-payload",
    "idinstaller",
    "apecid",
    "ecid",
    "serial",
    "srnm",
    "ssn",
    "battery-health",
    "mlb",
    "rom",
    "system-id"
  };

  UINTN  Index;

  if (Name == NULL || Name[0] == L'\0') {
    return TRUE;
  }

  for (Index = 0; Index < sizeof (kSensitiveNeedles) / sizeof (kSensitiveNeedles[0]); ++Index) {
    if (T2ContainsCaseInsensitiveAscii (Name, kSensitiveNeedles[Index])) {
      return TRUE;
    }
  }

  return FALSE;
}

STATIC
VOID
T2DebugLogPrint (
  IN BOOLEAN       Verbose,
  IN CONST CHAR8   *Message
  )
{
  EFI_STATUS                   Status;
  APPLE_T2_DEBUG_LOG_PROTOCOL  *DebugLog;

  if (!Verbose || gBS == NULL || Message == NULL) {
    return;
  }

  DebugLog = NULL;
  Status   = gBS->LocateProtocol (&mAppleDebugLogProtocolGuid, NULL, (VOID **)&DebugLog);
  if (!EFI_ERROR (Status)
      && DebugLog != NULL
      && DebugLog->Revision >= APPLE_DEBUG_LOG_MIN_REVISION
      && DebugLog->Print != NULL)
  {
    DebugLog->Print (Message);
  }
}

STATIC
VOID
T2ConPrintAscii (
  IN BOOLEAN      Verbose,
  IN CONST CHAR8  *Text
  )
{
  CHAR16  Chunk[128];
  UINTN   OutPos;
  UINTN   InPos;
  CHAR8   Ch;

  if (Text == NULL) {
    return;
  }

  T2DebugLogPrint (Verbose, Text);

  if (gST == NULL || gST->ConOut == NULL || gST->ConOut->OutputString == NULL) {
    return;
  }

  OutPos = 0;
  for (InPos = 0; Text[InPos] != '\0'; ++InPos) {
    Ch = Text[InPos];
    if (Ch == '\n') {
      if (OutPos + 2 >= (sizeof (Chunk) / sizeof (Chunk[0]))) {
        Chunk[OutPos] = L'\0';
        gST->ConOut->OutputString (gST->ConOut, Chunk);
        OutPos = 0;
      }
      Chunk[OutPos++] = L'\r';
      Chunk[OutPos++] = L'\n';
    } else {
      if (OutPos + 1 >= (sizeof (Chunk) / sizeof (Chunk[0]))) {
        Chunk[OutPos] = L'\0';
        gST->ConOut->OutputString (gST->ConOut, Chunk);
        OutPos = 0;
      }
      Chunk[OutPos++] = (CHAR16)(UINT8)Ch;
    }
  }

  if (OutPos > 0) {
    Chunk[OutPos] = L'\0';
    gST->ConOut->OutputString (gST->ConOut, Chunk);
  }
}

STATIC
VOID
T2BufInit (
  OUT T2_REPORT_BUF  *Buf,
  IN  CHAR8          *Storage,
  IN  UINTN          Capacity
  )
{
  Buf->Data      = Storage;
  Buf->Size      = 0;
  Buf->Capacity  = Capacity;
  Buf->Truncated = FALSE;
  if (Storage != NULL && Capacity > 0) {
    Storage[0] = '\0';
  }
}

STATIC
VOID
T2BufAppendChar (
  IN OUT T2_REPORT_BUF  *Buf,
  IN     CHAR8          Ch
  )
{
  if (Buf->Data == NULL || Buf->Capacity <= 1) {
    Buf->Truncated = TRUE;
    return;
  }
  if (Buf->Size + 1 >= Buf->Capacity) {
    Buf->Truncated = TRUE;
    return;
  }
  Buf->Data[Buf->Size++] = Ch;
  Buf->Data[Buf->Size]   = '\0';
}

STATIC
VOID
T2BufAppendAscii (
  IN OUT T2_REPORT_BUF  *Buf,
  IN     CONST CHAR8    *Str
  )
{
  UINTN  Index;

  if (Str == NULL) {
    return;
  }
  for (Index = 0; Str[Index] != '\0'; ++Index) {
    T2BufAppendChar (Buf, Str[Index]);
  }
}

STATIC
VOID
T2BufAppendChar16AsAscii (
  IN OUT T2_REPORT_BUF  *Buf,
  IN     CONST CHAR16   *Str
  )
{
  UINTN   Index;
  CHAR16  Ch;

  if (Str == NULL) {
    return;
  }
  for (Index = 0; Str[Index] != L'\0'; ++Index) {
    Ch = Str[Index];
    if (Ch >= 0x20 && Ch <= 0x7E) {
      T2BufAppendChar (Buf, (CHAR8)Ch);
    } else {
      T2BufAppendChar (Buf, '?');
    }
  }
}

STATIC
VOID
T2BufAppendHex (
  IN OUT T2_REPORT_BUF  *Buf,
  IN     UINT64         Value,
  IN     UINTN          Digits
  )
{
  UINTN  Shift;

  if (Digits == 0 || Digits > 16) {
    return;
  }

  for (Shift = Digits; Shift > 0; --Shift) {
    UINTN  Nibble = (UINTN)((Value >> ((Shift - 1U) * 4U)) & 0xFU);
    T2BufAppendChar (Buf, mHexDigits[Nibble]);
  }
}

STATIC
VOID
T2BufAppendDec (
  IN OUT T2_REPORT_BUF  *Buf,
  IN     UINT64         Value
  )
{
  CHAR8  Tmp[24];
  UINTN  Count;

  if (Value == 0) {
    T2BufAppendChar (Buf, '0');
    return;
  }

  Count = 0;
  while (Value > 0 && Count < sizeof (Tmp)) {
    Tmp[Count++] = (CHAR8)('0' + (Value % 10U));
    Value       /= 10U;
  }

  while (Count > 0) {
    T2BufAppendChar (Buf, Tmp[--Count]);
  }
}

STATIC
VOID
T2BufAppendSignedInt8 (
  IN OUT T2_REPORT_BUF  *Buf,
  IN     INT8           Value
  )
{
  UINT64  AbsVal;

  if (Value < 0) {
    T2BufAppendChar (Buf, '-');
    AbsVal = (UINT64)(-(INT16)Value);
  } else {
    AbsVal = (UINT64)(UINT8)Value;
  }
  T2BufAppendDec (Buf, AbsVal);
}

STATIC
VOID
T2BufAppendHexBytes (
  IN OUT T2_REPORT_BUF  *Buf,
  IN     CONST UINT8    *Bytes,
  IN     UINTN          Count
  )
{
  UINTN  Index;

  for (Index = 0; Index < Count; ++Index) {
    if (Index > 0) {
      T2BufAppendChar (Buf, ' ');
    }
    T2BufAppendHex (Buf, Bytes[Index], 2);
  }
}

STATIC
VOID
T2BufAppendGuid (
  IN OUT T2_REPORT_BUF   *Buf,
  IN     CONST EFI_GUID  *Guid
  )
{
  UINTN  Index;

  T2BufAppendHex (Buf, Guid->Data1, 8);
  T2BufAppendChar (Buf, '-');
  T2BufAppendHex (Buf, Guid->Data2, 4);
  T2BufAppendChar (Buf, '-');
  T2BufAppendHex (Buf, Guid->Data3, 4);
  T2BufAppendChar (Buf, '-');
  T2BufAppendHex (Buf, Guid->Data4[0], 2);
  T2BufAppendHex (Buf, Guid->Data4[1], 2);
  T2BufAppendChar (Buf, '-');
  for (Index = 2; Index < 8; ++Index) {
    T2BufAppendHex (Buf, Guid->Data4[Index], 2);
  }
}

STATIC
VOID
T2BufAppend4CC (
  IN OUT T2_REPORT_BUF  *Buf,
  IN     UINT32         Key
  )
{
  T2BufAppendChar (Buf, (CHAR8)((Key >> 24) & 0xFFU));
  T2BufAppendChar (Buf, (CHAR8)((Key >> 16) & 0xFFU));
  T2BufAppendChar (Buf, (CHAR8)((Key >> 8) & 0xFFU));
  T2BufAppendChar (Buf, (CHAR8)(Key & 0xFFU));
}

STATIC
CONST CHAR8 *
T2GuidLabel (
  IN CONST EFI_GUID  *Guid
  )
{
  if (CompareGuid (Guid, &mGuidAppleBoot)) {
    return "AppleBoot";
  }
  if (CompareGuid (Guid, &mGuidAppleSecureBoot)) {
    return "AppleSecureBoot";
  }
  if (CompareGuid (Guid, &mGuidAppleFailedBoot)) {
    return "AppleFailedBoot";
  }
  if (CompareGuid (Guid, &mGuidAppleIgnition)) {
    return "AppleIgnition";
  }
  if (CompareGuid (Guid, &mGuidAppleBootInfo)) {
    return "AppleBootInfo";
  }
  if (CompareGuid (Guid, &mGuidAppleVendor)) {
    return "AppleVendor";
  }
  if (CompareGuid (Guid, &mGuidOpenCore)) {
    return "OpenCore";
  }
  if (CompareGuid (Guid, &mGuidEfiGlobal)) {
    return "EfiGlobal";
  }
  if (CompareGuid (Guid, &mAppleSepProtocolGuid)) {
    return "AppleSepProtocol";
  }
  if (CompareGuid (Guid, &mAppleSecureBootProtocolGuid)) {
    return "AppleSecureBootProtocol";
  }
  if (CompareGuid (Guid, &mAppleImg4VerifyProtocolGuid)) {
    return "AppleImg4VerifyProtocol";
  }
  if (CompareGuid (Guid, &mAppleDeviceCtrlProtocolGuid)) {
    return "AppleDeviceControlProtocol";
  }
  if (CompareGuid (Guid, &mAppleRestartDataProtocolGuid)) {
    return "AppleRestartDataProtocol";
  }
  if (CompareGuid (Guid, &mAppleApfsUnlockProtocolGuid)) {
    return "ApfsVolumeUnlockProtocol";
  }
  if (CompareGuid (Guid, &mAppleBootPolicyProtocolGuid)) {
    return "AppleBootPolicyProtocol";
  }
  if (CompareGuid (Guid, &mAppleSystemInfoProtocolGuid)) {
    return "AppleSystemInfoProtocol";
  }
  if (CompareGuid (Guid, &mAppleOsInfoProtocolGuid)) {
    return "AppleOsInfoProtocol";
  }
  if (CompareGuid (Guid, &mAppleGebkProtocolGuid)) {
    return "AppleGebkProtocol";
  }
  if (CompareGuid (Guid, &mAppleSmcIoProtocolGuid)) {
    return "AppleSmcIoProtocol";
  }
  if (CompareGuid (Guid, &mAppleRtcRamProtocolGuid)) {
    return "AppleRtcRamProtocol";
  }
  if (CompareGuid (Guid, &mAppleDebugLogProtocolGuid)) {
    return "AppleDebugLogProtocol";
  }
  if (CompareGuid (Guid, &mEfiSecurityArchProtocolGuid)) {
    return "EfiSecurityArchProtocol";
  }
  if (CompareGuid (Guid, &mEfiSecurity2ArchProtocolGuid)) {
    return "EfiSecurity2ArchProtocol";
  }
  if (CompareGuid (Guid, &gEfiPciIoProtocolGuid)) {
    return "EfiPciIoProtocol";
  }
  return NULL;
}

STATIC
CONST CHAR8 *
T2ApplePciDeviceLabel (
  IN UINT16  DeviceId
  )
{
  switch (DeviceId) {
    case APPLE_T2_PCI_DEVICE_ANS2:
      return "ANS2 (T2 NVMe)";
    case APPLE_T2_PCI_DEVICE_BCE:
      return "BCE (Bridge Controller)";
    case APPLE_T2_PCI_DEVICE_SEPM:
      return "SEPM (AppleSEPIntelIOP)";
    case APPLE_T2_PCI_DEVICE_ADIO:
      return "ADIO (Bridge Audio)";
    default:
      return "Apple PCIe Function";
  }
}

STATIC
BOOLEAN
T2IsGibraltarPlatform (
  VOID
  )
{
  EFI_STATUS                     Status;
  APPLE_T2_SYSTEM_INFO_PROTOCOL  *SystemInfo;

  SystemInfo = NULL;
  Status = gBS->LocateProtocol (
                  &mAppleSystemInfoProtocolGuid,
                  NULL,
                  (VOID **)&SystemInfo
                  );
  if (EFI_ERROR (Status) || SystemInfo == NULL || SystemInfo->IsGibraltar == NULL) {
    return FALSE;
  }

  return SystemInfo->IsGibraltar (SystemInfo);
}

STATIC
VOID
T2DumpRtcAndSmc (
  IN OUT T2_REPORT_BUF  *Report,
  IN OUT T2_REPORT_BUF  *Summary
  )
{
  STATIC CONST struct {
    UINT32       Key;
    UINT8        Size;
    BOOLEAN      SignedInt8;
    CONST CHAR8  *Desc;
  } kSmcKeys[] = {
    { APPLE_SMC_KEY_MSSD, 1, TRUE,  "PrevShutdownCause"   },
    { APPLE_SMC_KEY_MSSP, 1, FALSE, "SleepWakeProgress"   },
    { APPLE_SMC_KEY_MSDW, 1, FALSE, "ShutdownImminent"    },
    { APPLE_SMC_KEY_EFBS, 1, FALSE, "EfiBootStatus"       },
    { APPLE_SMC_KEY_EFMS, 1, FALSE, "EfiMacBootStatus"    },
    { APPLE_SMC_KEY_BBIF, 1, FALSE, "BridgeBootInfoFlags" },
    { APPLE_SMC_KEY_LSSB, 2, FALSE, "SystemBootState"     },
    { APPLE_SMC_KEY_OSWD, 2, FALSE, "OsWatchdog"          }
  };

  EFI_STATUS                 Status;
  APPLE_T2_RTC_RAM_PROTOCOL  *RtcRam;
  APPLE_T2_GEBK_PROTOCOL     *Gebk;
  APPLE_T2_SMC_IO_PROTOCOL   *SmcIo;
  UINT8                      WlfBuf[APPLE_RTC_WLF_SIZE];
  UINT8                      KeyBuf[APPLE_SMC_HBKP_SIZE];
  UINTN                      KeySize;
  UINTN                      Idx;
  UINTN                      ByteIdx;
  BOOLEAN                    NonZero;

  T2BufAppendAscii (Report, "\n[RTC CMOS]\n");
  RtcRam = NULL;
  Status = gBS->LocateProtocol (&mAppleRtcRamProtocolGuid, NULL, (VOID **)&RtcRam);
  if (!EFI_ERROR (Status) && RtcRam != NULL && RtcRam->ReadMemory != NULL) {
    UINT8    HibMagic[APPLE_RTC_HIBERNATE_MAGIC_SIZE];
    BOOLEAN  HasAaplMagic;

    ZeroMem (WlfBuf, sizeof (WlfBuf));
    Status = RtcRam->ReadMemory (RtcRam, WlfBuf, sizeof (WlfBuf), APPLE_RTC_WLF_OFFSET);
    if (!EFI_ERROR (Status)) {
      T2BufAppendAscii (Report, "EB.WL.WLF (0xB0..0xB3): ");
      T2BufAppendHexBytes (Report, WlfBuf, sizeof (WlfBuf));
      T2BufAppendChar (Report, '\n');

      T2BufAppendAscii (Summary, "RTC WLF (0xB0): ");
      T2BufAppendHexBytes (Summary, WlfBuf, sizeof (WlfBuf));
      T2BufAppendChar (Summary, '\n');
    } else {
      T2BufAppendAscii (Report, "EB.WL.WLF read failed: status=0x");
      T2BufAppendHex (Report, (UINT64)Status, 16);
      T2BufAppendChar (Report, '\n');
    }

    // Check only the 4-byte hibernate signature at 0x80..0x83; never read key bytes at 0x84..0xAF.
    ZeroMem (HibMagic, sizeof (HibMagic));
    Status       = RtcRam->ReadMemory (RtcRam, HibMagic, sizeof (HibMagic), APPLE_RTC_HIBERNATE_MAGIC_OFFSET);
    HasAaplMagic = (!EFI_ERROR (Status)
                    && HibMagic[0] == 'A'
                    && HibMagic[1] == 'A'
                    && HibMagic[2] == 'P'
                    && HibMagic[3] == 'L');
    T2SecureZeroMem (HibMagic, sizeof (HibMagic));
    T2BufAppendAscii (Report, "Hibernate Magic (0x80..0x83): ");
    if (EFI_ERROR (Status)) {
      T2BufAppendAscii (Report, "status=0x");
      T2BufAppendHex (Report, (UINT64)Status, 16);
    } else {
      T2BufAppendAscii (Report, HasAaplMagic ? "present ('AAPL')" : "absent");
    }
    T2BufAppendChar (Report, '\n');
  } else {
    T2BufAppendAscii (Report, "AppleRtcRam protocol unavailable\n");
  }

  T2BufAppendAscii (Report, "\n[SMC & HBKP]\n");

  Gebk   = NULL;
  Status = gBS->LocateProtocol (&mAppleGebkProtocolGuid, NULL, (VOID **)&Gebk);
  if (!EFI_ERROR (Status) && Gebk != NULL && Gebk->GetKey != NULL) {
    ZeroMem (KeyBuf, sizeof (KeyBuf));
    KeySize = sizeof (KeyBuf);
    Status  = Gebk->GetKey (Gebk, APPLE_SMC_KEY_HBKP, KeyBuf, &KeySize);
    NonZero = FALSE;
    if (!EFI_ERROR (Status)) {
      for (ByteIdx = 0; ByteIdx < KeySize && ByteIdx < sizeof (KeyBuf); ++ByteIdx) {
        if (KeyBuf[ByteIdx] != 0) {
          NonZero = TRUE;
          break;
        }
      }
    }
    T2SecureZeroMem (KeyBuf, sizeof (KeyBuf));

    T2BufAppendAscii (Report, "GEBK HBKP: ");
    if (EFI_ERROR (Status)) {
      T2BufAppendAscii (Report, "status=0x");
      T2BufAppendHex (Report, (UINT64)Status, 16);
    } else {
      T2BufAppendAscii (Report, NonZero ? "present (nonzero, redacted)" : "present (all-zero)");
    }
    T2BufAppendChar (Report, '\n');
  } else {
    T2BufAppendAscii (Report, "GEBK protocol unavailable\n");
  }

  SmcIo  = NULL;
  Status = gBS->LocateProtocol (&mAppleSmcIoProtocolGuid, NULL, (VOID **)&SmcIo);
  if (EFI_ERROR (Status) || SmcIo == NULL || SmcIo->SmcReadValue == NULL) {
    T2BufAppendAscii (Report, "AppleSmcIo protocol unavailable\n");
    T2BufAppendAscii (Summary, "SMC: protocol unavailable\n");
    return;
  }

  // Check HBKP presence via SmcIo without logging key bytes.
  ZeroMem (KeyBuf, sizeof (KeyBuf));
  Status  = SmcIo->SmcReadValue (SmcIo, APPLE_SMC_KEY_HBKP, (UINT8)sizeof (KeyBuf), KeyBuf);
  NonZero = FALSE;
  if (!EFI_ERROR (Status)) {
    for (ByteIdx = 0; ByteIdx < sizeof (KeyBuf); ++ByteIdx) {
      if (KeyBuf[ByteIdx] != 0) {
        NonZero = TRUE;
        break;
      }
    }
  }
  T2SecureZeroMem (KeyBuf, sizeof (KeyBuf));

  T2BufAppendAscii (Report, "SMC  HBKP (32B): ");
  if (EFI_ERROR (Status)) {
    T2BufAppendAscii (Report, "status=0x");
    T2BufAppendHex (Report, (UINT64)Status, 16);
  } else {
    T2BufAppendAscii (Report, NonZero ? "nonzero (redacted)" : "all-zero");
  }
  T2BufAppendChar (Report, '\n');

  T2BufAppendAscii (Summary, "SMC: HBKP=");
  T2BufAppendAscii (Summary, EFI_ERROR (Status) ? "err" : (NonZero ? "nonzero" : "zero"));

  for (Idx = 0; Idx < sizeof (kSmcKeys) / sizeof (kSmcKeys[0]); ++Idx) {
    UINT8  Val[4];

    ZeroMem (Val, sizeof (Val));
    Status = SmcIo->SmcReadValue (SmcIo, kSmcKeys[Idx].Key, kSmcKeys[Idx].Size, Val);

    T2BufAppendAscii (Report, "SMC  ");
    T2BufAppend4CC (Report, kSmcKeys[Idx].Key);
    T2BufAppendAscii (Report, " (");
    T2BufAppendAscii (Report, kSmcKeys[Idx].Desc);
    T2BufAppendAscii (Report, "): ");
    if (EFI_ERROR (Status)) {
      T2BufAppendAscii (Report, "status=0x");
      T2BufAppendHex (Report, (UINT64)Status, 16);
    } else {
      T2BufAppendHexBytes (Report, Val, kSmcKeys[Idx].Size);
      if (kSmcKeys[Idx].SignedInt8) {
        T2BufAppendAscii (Report, " (signed=");
        T2BufAppendSignedInt8 (Report, (INT8)Val[0]);
        T2BufAppendChar (Report, ')');
      }
    }
    T2BufAppendChar (Report, '\n');

    if (!EFI_ERROR (Status) && (kSmcKeys[Idx].Key == APPLE_SMC_KEY_MSSD
                                || kSmcKeys[Idx].Key == APPLE_SMC_KEY_MSSP
                                || kSmcKeys[Idx].Key == APPLE_SMC_KEY_EFBS
                                || kSmcKeys[Idx].Key == APPLE_SMC_KEY_EFMS
                                || kSmcKeys[Idx].Key == APPLE_SMC_KEY_BBIF))
    {
      T2BufAppendChar (Summary, ' ');
      T2BufAppend4CC (Summary, kSmcKeys[Idx].Key);
      T2BufAppendAscii (Summary, "=0x");
      T2BufAppendHex (Summary, Val[0], 2);
      if (kSmcKeys[Idx].SignedInt8) {
        T2BufAppendChar (Summary, '(');
        T2BufAppendSignedInt8 (Summary, (INT8)Val[0]);
        T2BufAppendChar (Summary, ')');
      }
    }
  }
  T2BufAppendChar (Summary, '\n');
}

STATIC
BOOLEAN
T2ReadPciInfo (
  IN  EFI_PCI_IO_PROTOCOL  *PciIo,
  OUT T2_PCI_INFO          *Info
  )
{
  EFI_STATUS  Status;
  UINT32      IdReg;
  UINT32      CmdSts;
  UINT32      ClassRev;
  UINT32      Subsys;
  UINT8       CapPtr;
  UINT64      VisitedMask;
  UINTN       Hops;

  ZeroMem (Info, sizeof (*Info));

  Status = PciIo->Pci.Read (PciIo, EfiPciIoWidthUint32, 0x00, 1, &IdReg);
  if (EFI_ERROR (Status)) {
    return FALSE;
  }
  Info->VendorId = (UINT16)(IdReg & 0xFFFFU);
  Info->DeviceId = (UINT16)((IdReg >> 16) & 0xFFFFU);

  if (EFI_ERROR (PciIo->Pci.Read (PciIo, EfiPciIoWidthUint32, 0x04, 1, &CmdSts))) {
    return FALSE;
  }
  Info->Command = (UINT16)(CmdSts & 0xFFFFU);
  Info->Status  = (UINT16)((CmdSts >> 16) & 0xFFFFU);

  if (!EFI_ERROR (PciIo->Pci.Read (PciIo, EfiPciIoWidthUint32, 0x08, 1, &ClassRev))) {
    Info->RevisionId   = (UINT8)(ClassRev & 0xFFU);
    Info->ClassCode[0] = (UINT8)((ClassRev >> 8) & 0xFFU);
    Info->ClassCode[1] = (UINT8)((ClassRev >> 16) & 0xFFU);
    Info->ClassCode[2] = (UINT8)((ClassRev >> 24) & 0xFFU);
  }

  (VOID)PciIo->Pci.Read (PciIo, EfiPciIoWidthUint8, 0x0E, 1, &Info->HeaderType);

  if ((Info->HeaderType & 0x7FU) == 0) {
    (VOID)PciIo->Pci.Read (PciIo, EfiPciIoWidthUint32, 0x10, 6, Info->Bar);
    if (!EFI_ERROR (PciIo->Pci.Read (PciIo, EfiPciIoWidthUint32, 0x2C, 1, &Subsys))) {
      Info->SubsysVendor = (UINT16)(Subsys & 0xFFFFU);
      Info->SubsysId     = (UINT16)((Subsys >> 16) & 0xFFFFU);
    }

    if ((Info->Status & 0x0010U) != 0) {
      CapPtr = 0;
      if (!EFI_ERROR (PciIo->Pci.Read (PciIo, EfiPciIoWidthUint8, 0x34, 1, &CapPtr))) {
        CapPtr     &= 0xFCU;
        VisitedMask = 0;
        for (Hops = 0; Hops < T2_SEP_DIAG_MAX_CAP_HOPS && CapPtr >= 0x40U; ++Hops) {
          UINT16  CapHdr;
          UINT8   CapId;
          UINT8   NextPtr;
          UINT64  Bit;

          Bit = 1ULL << (CapPtr >> 2);
          if ((VisitedMask & Bit) != 0) {
            break;
          }
          VisitedMask |= Bit;

          CapHdr = 0;
          if (EFI_ERROR (PciIo->Pci.Read (PciIo, EfiPciIoWidthUint16, CapPtr, 1, &CapHdr))) {
            break;
          }
          CapId   = (UINT8)(CapHdr & 0xFFU);
          NextPtr = (UINT8)((CapHdr >> 8) & 0xFCU);

          if (CapId == 0x01U && Info->PmCapOff == 0 && (UINTN)CapPtr + 0x06U <= 0x100U) {
            Info->PmCapOff = CapPtr;
            (VOID)PciIo->Pci.Read (PciIo, EfiPciIoWidthUint16, (UINT32)CapPtr + 0x04U, 1, &Info->PmCsr);
          } else if (CapId == 0x10U && Info->PcieCapOff == 0 && (UINTN)CapPtr + 0x14U <= 0x100U) {
            Info->PcieCapOff = CapPtr;
            (VOID)PciIo->Pci.Read (PciIo, EfiPciIoWidthUint32, (UINT32)CapPtr + 0x04U, 1, &Info->PcieDevCap);
            (VOID)PciIo->Pci.Read (PciIo, EfiPciIoWidthUint16, (UINT32)CapPtr + 0x08U, 1, &Info->PcieDevCtl);
            (VOID)PciIo->Pci.Read (PciIo, EfiPciIoWidthUint16, (UINT32)CapPtr + 0x0AU, 1, &Info->PcieDevSts);
            (VOID)PciIo->Pci.Read (PciIo, EfiPciIoWidthUint16, (UINT32)CapPtr + 0x12U, 1, &Info->PcieLinkSts);
          }

          CapPtr = NextPtr;
        }
      }
    }
  }

  return TRUE;
}

STATIC
BOOLEAN
T2DecodeSepmBar4Addr (
  IN  CONST T2_PCI_INFO  *Info,
  OUT UINT64             *OutAddr
  )
{
  UINT32   Bar4Low;
  BOOLEAN  Is64Bit;
  UINT64   Addr;

  *OutAddr = 0;
  if ((Info->Command & 0x0002U) == 0) {
    return FALSE;
  }

  Bar4Low = Info->Bar[APPLE_T2_SEPM_BAR_INDEX];
  if ((Bar4Low & 0x00000001U) != 0) {
    // I/O space BAR, unexpected for SEPM MMIO.
    return FALSE;
  }

  Is64Bit = ((Bar4Low & 0x00000006U) == 0x00000004U);
  Addr    = (UINT64)(Bar4Low & ~0x0000000FU);
  if (Is64Bit) {
    Addr |= ((UINT64)Info->Bar[APPLE_T2_SEPM_BAR_INDEX + 1] << 32);
  }

  *OutAddr = Addr;
  return Addr != 0;
}

STATIC
UINT8
T2FindSepmBarIndex (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN UINT64               Bar4Addr
  )
{
  // Probe canonical BAR4 index first, then 0..5 to handle UEFI implementations
  // that pack 64-bit BARs into sequential PciIo BarIndex slots (e.g. 0, 1, 2).
  STATIC CONST UINT8  kOrder[6] = { APPLE_T2_SEPM_BAR_INDEX, 0, 1, 2, 3, 5 };
  UINTN               Pos;

  if (PciIo == NULL || PciIo->GetBarAttributes == NULL || gBS == NULL || gBS->FreePool == NULL) {
    return APPLE_T2_SEPM_BAR_INDEX;
  }

  for (Pos = 0; Pos < sizeof (kOrder) / sizeof (kOrder[0]); ++Pos) {
    UINT8       Idx;
    VOID        *Resources;
    EFI_STATUS  Status;

    Idx       = kOrder[Pos];
    Resources = NULL;
    Status    = PciIo->GetBarAttributes (PciIo, Idx, NULL, &Resources);
    if (!EFI_ERROR (Status) && Resources != NULL) {
      CONST UINT8  *Desc = (CONST UINT8 *)Resources;
      // ACPI 2.0 QWORD Address Space Descriptor: tag 0x8A, len >= 43, ResType 0 (Memory).
      if (Desc[0] == 0x8AU) {
        UINT16  DescLen = (UINT16)((UINT16)Desc[1] | ((UINT16)Desc[2] << 8));
        if (DescLen >= 43U && Desc[3] == 0x00U) {
          UINT64  AddrMin = 0;
          UINT64  AddrLen = 0;

          CopyMem (&AddrMin, &Desc[14], sizeof (AddrMin));
          CopyMem (&AddrLen, &Desc[38], sizeof (AddrLen));
          if (AddrMin == Bar4Addr && AddrLen >= (APPLE_T2_SEPM_REG_AKF_CTRL1 + 4ULL)) {
            gBS->FreePool (Resources);
            return Idx;
          }
        }
      }
      gBS->FreePool (Resources);
    }
  }

  return APPLE_T2_SEPM_BAR_INDEX;
}

STATIC
VOID
T2ReadSepmBar4 (
  IN  EFI_PCI_IO_PROTOCOL  *PciIo,
  IN  CONST T2_PCI_INFO    *Info,
  OUT T2_SEPM_BAR4_STATE   *State
  )
{
  EFI_STATUS  S1;
  EFI_STATUS  S2;
  EFI_STATUS  S3;
  UINT8       BarIdx;

  ZeroMem (State, sizeof (*State));
  State->BarIndex     = APPLE_T2_SEPM_BAR_INDEX;
  State->Bar4Assigned = T2DecodeSepmBar4Addr (Info, &State->Bar4Addr);

  if (PciIo == NULL || PciIo->Mem.Read == NULL || !State->Bar4Assigned) {
    State->ReadStatus = EFI_NOT_READY;
    return;
  }

  BarIdx          = T2FindSepmBarIndex (PciIo, State->Bar4Addr);
  State->BarIndex = BarIdx;

  S1 = PciIo->Mem.Read (PciIo, EfiPciIoWidthUint32, BarIdx, APPLE_T2_SEPM_REG_INBOX_CTRL, 1, &State->InboxCtrl);
  S2 = PciIo->Mem.Read (PciIo, EfiPciIoWidthUint32, BarIdx, APPLE_T2_SEPM_REG_OUTBOX_CTRL, 1, &State->OutboxCtrl);
  S3 = PciIo->Mem.Read (PciIo, EfiPciIoWidthUint32, BarIdx, APPLE_T2_SEPM_REG_STATUS, 1, &State->Status);
  (VOID)PciIo->Mem.Read (PciIo, EfiPciIoWidthUint32, BarIdx, APPLE_T2_SEPM_REG_INT_DISABLE, 1, &State->IntDisable);
  (VOID)PciIo->Mem.Read (PciIo, EfiPciIoWidthUint32, BarIdx, APPLE_T2_SEPM_REG_INT_ENABLE, 1, &State->IntEnable);
  (VOID)PciIo->Mem.Read (PciIo, EfiPciIoWidthUint32, BarIdx, APPLE_T2_SEPM_REG_AKF_CTRL0, 1, &State->AkfCtrl0);
  (VOID)PciIo->Mem.Read (PciIo, EfiPciIoWidthUint32, BarIdx, APPLE_T2_SEPM_REG_AKF_CTRL1, 1, &State->AkfCtrl1);

  if (EFI_ERROR (S1) || EFI_ERROR (S2) || EFI_ERROR (S3)) {
    State->ReadStatus = EFI_ERROR (S1) ? S1 : (EFI_ERROR (S2) ? S2 : S3);
    return;
  }

  State->ReadStatus = EFI_SUCCESS;
  State->Valid      = TRUE;
  if (State->InboxCtrl == 0xFFFFFFFFU
      && State->OutboxCtrl == 0xFFFFFFFFU
      && State->Status == 0xFFFFFFFFU)
  {
    State->AllOnes = TRUE;
  }
}

STATIC
VOID
T2LogSepmBar4 (
  IN OUT T2_REPORT_BUF             *Buf,
  IN     CONST CHAR8               *Label,
  IN     CONST T2_SEPM_BAR4_STATE  *State
  )
{
  T2BufAppendAscii (Buf, "  SEPM BAR4 (");
  T2BufAppendAscii (Buf, Label);
  T2BufAppendAscii (Buf, "): ");

  if (!State->Valid) {
    if (!State->Bar4Assigned) {
      T2BufAppendAscii (Buf, "unavailable (MSE off or BAR4 unassigned)\n");
    } else {
      T2BufAppendAscii (Buf, "unavailable (BAR4=0x");
      T2BufAppendHex (Buf, State->Bar4Addr, 16);
      T2BufAppendAscii (Buf, " idx=");
      T2BufAppendDec (Buf, State->BarIndex);
      T2BufAppendAscii (Buf, " Mem.Read=0x");
      T2BufAppendHex (Buf, (UINT64)State->ReadStatus, 16);
      T2BufAppendAscii (Buf, ")\n");
    }
    return;
  }

  if (State->AllOnes) {
    T2BufAppendAscii (Buf, "ALL_ONES (0xFFFFFFFF - endpoint in D3 or link down)\n");
    return;
  }

  T2BufAppendAscii (Buf, "INBOX_CTRL=0x");
  T2BufAppendHex (Buf, State->InboxCtrl, 8);
  T2BufAppendAscii (Buf, ((State->InboxCtrl & APPLE_T2_SEPM_INBOX_EMPTY_BIT) != 0) ? "(empty)" : "(PENDING)");
  T2BufAppendAscii (Buf, " OUTBOX_CTRL=0x");
  T2BufAppendHex (Buf, State->OutboxCtrl, 8);
  T2BufAppendAscii (Buf, ((State->OutboxCtrl & APPLE_T2_SEPM_OUTBOX_FULL_BIT) != 0) ? "(FULL)" : "(ready)");
  T2BufAppendAscii (Buf, " STATUS=0x");
  T2BufAppendHex (Buf, State->Status, 8);
  T2BufAppendAscii (Buf, " INT_DIS=0x");
  T2BufAppendHex (Buf, State->IntDisable, 8);
  T2BufAppendAscii (Buf, " INT_EN=0x");
  T2BufAppendHex (Buf, State->IntEnable, 8);
  T2BufAppendAscii (Buf, " AKF0=0x");
  T2BufAppendHex (Buf, State->AkfCtrl0, 8);
  T2BufAppendAscii (Buf, " AKF1=0x");
  T2BufAppendHex (Buf, State->AkfCtrl1, 8);
  T2BufAppendChar (Buf, '\n');
}

STATIC
UINTN
T2DrainSepmInbox (
  IN     EFI_PCI_IO_PROTOCOL  *PciIo,
  IN     UINT8                BarIndex,
  IN OUT T2_REPORT_BUF        *Report
  )
{
  UINTN       Drained;
  EFI_STATUS  Status;
  UINT32      InboxCtrl;
  UINT32      Words[4];

  Drained = 0;
  while (Drained < T2_SEP_DIAG_MAX_DRAIN_MSGS) {
    InboxCtrl = 0;
    Status    = PciIo->Mem.Read (
                             PciIo,
                             EfiPciIoWidthUint32,
                             BarIndex,
                             APPLE_T2_SEPM_REG_INBOX_CTRL,
                             1,
                             &InboxCtrl
                             );
    if (EFI_ERROR (Status)
        || InboxCtrl == 0xFFFFFFFFU
        || (InboxCtrl & APPLE_T2_SEPM_INBOX_EMPTY_BIT) != 0)
    {
      break;
    }

    ZeroMem (Words, sizeof (Words));
    (VOID)PciIo->Mem.Read (PciIo, EfiPciIoWidthUint32, BarIndex, APPLE_T2_SEPM_REG_INBOX_MSG0, 1, &Words[0]);
    (VOID)PciIo->Mem.Read (PciIo, EfiPciIoWidthUint32, BarIndex, APPLE_T2_SEPM_REG_INBOX_MSG1, 1, &Words[1]);
    (VOID)PciIo->Mem.Read (PciIo, EfiPciIoWidthUint32, BarIndex, APPLE_T2_SEPM_REG_INBOX_MSG2, 1, &Words[2]);
    (VOID)PciIo->Mem.Read (PciIo, EfiPciIoWidthUint32, BarIndex, APPLE_T2_SEPM_REG_INBOX_MSG3, 1, &Words[3]);

    ++Drained;
    T2BufAppendAscii (Report, "  [drain #");
    T2BufAppendDec (Report, Drained);
    T2BufAppendAscii (Report, "] 0x");
    T2BufAppendHex (Report, Words[0], 8);
    T2BufAppendAscii (Report, " 0x");
    T2BufAppendHex (Report, Words[1], 8);
    T2BufAppendAscii (Report, " 0x");
    T2BufAppendHex (Report, Words[2], 8);
    T2BufAppendAscii (Report, " 0x");
    T2BufAppendHex (Report, Words[3], 8);
    T2BufAppendChar (Report, '\n');
  }

  return Drained;
}

STATIC
VOID
T2RunFlrOnSepm (
  IN     EFI_PCI_IO_PROTOCOL  *PciIo,
  IN     CONST T2_PCI_INFO    *BeforeInfo,
  IN OUT T2_REPORT_BUF        *Report,
  IN OUT T2_REPORT_BUF        *Summary
  )
{
  UINT16      SavedCmd;
  UINT32      CurBar[6];
  UINT16      DevCtl;
  UINT16      VendorId;
  UINT16      CurCmd;
  UINTN       BarIdx;
  UINTN       Poll;
  EFI_STATUS  Status;

  if (BeforeInfo->PcieCapOff == 0 || (BeforeInfo->PcieDevCap & (1U << 28)) == 0) {
    T2BufAppendAscii (Report, "  [--flr-sep] Skipped: device does not advertise PCIe FLR capability\n");
    T2BufAppendAscii (Summary, "Action --flr-sep: unsupported by PCIe DevCap\n");
    return;
  }

  if (PciIo->Pci.Write == NULL) {
    T2BufAppendAscii (Report, "  [--flr-sep] Skipped: PciIo->Pci.Write unavailable\n");
    return;
  }

  SavedCmd = BeforeInfo->Command;

  DevCtl = (UINT16)(BeforeInfo->PcieDevCtl | 0x8000U);
  Status = PciIo->Pci.Write (
                        PciIo,
                        EfiPciIoWidthUint16,
                        (UINT32)BeforeInfo->PcieCapOff + 0x08U,
                        1,
                        &DevCtl
                        );
  if (EFI_ERROR (Status)) {
    T2BufAppendAscii (Report, "  [--flr-sep] Failed to write DevCtl FLR bit: status=0x");
    T2BufAppendHex (Report, (UINT64)Status, 16);
    T2BufAppendChar (Report, '\n');
    return;
  }

  if (gBS->Stall != NULL) {
    gBS->Stall (150000U);
  }

  VendorId = 0xFFFFU;
  for (Poll = 0; Poll < 10U; ++Poll) {
    if (!EFI_ERROR (PciIo->Pci.Read (PciIo, EfiPciIoWidthUint16, 0x00, 1, &VendorId))
        && VendorId == APPLE_PCI_VENDOR_ID)
    {
      break;
    }
    if (gBS->Stall != NULL) {
      gBS->Stall (50000U);
    }
  }

  if (VendorId != APPLE_PCI_VENDOR_ID) {
    T2BufAppendAscii (Report, "  [--flr-sep] WARNING: VendorID=0x");
    T2BufAppendHex (Report, VendorId, 4);
    T2BufAppendAscii (Report, " after FLR; skipping BAR restore\n");
    T2BufAppendAscii (Summary, "Action --flr-sep: WARNING endpoint did not return 0x106B\n");
    return;
  }

  ZeroMem (CurBar, sizeof (CurBar));
  CurCmd = 0;
  (VOID)PciIo->Pci.Read (PciIo, EfiPciIoWidthUint32, 0x10, 6, CurBar);
  (VOID)PciIo->Pci.Read (PciIo, EfiPciIoWidthUint16, 0x04, 1, &CurCmd);

  // Restore any BAR cleared by FLR (handling both 32-bit and 64-bit memory BARs).
  for (BarIdx = 0; BarIdx < 6U; ++BarIdx) {
    UINT32   SavedLow  = BeforeInfo->Bar[BarIdx];
    BOOLEAN  IsMemBar  = ((SavedLow & 0x00000001U) == 0);
    BOOLEAN  Is64Bit   = IsMemBar && ((SavedLow & 0x00000006U) == 0x00000004U) && (BarIdx + 1U < 6U);

    if (Is64Bit) {
      UINT64  SavedAddr = ((UINT64)BeforeInfo->Bar[BarIdx + 1U] << 32) | (UINT64)(SavedLow & ~0x0000000FU);
      UINT64  CurAddr   = ((UINT64)CurBar[BarIdx + 1U] << 32) | (UINT64)(CurBar[BarIdx] & ~0x0000000FU);
      if (SavedAddr != 0 && CurAddr != SavedAddr) {
        UINT32  LowVal  = BeforeInfo->Bar[BarIdx];
        UINT32  HighVal = BeforeInfo->Bar[BarIdx + 1U];
        (VOID)PciIo->Pci.Write (PciIo, EfiPciIoWidthUint32, (UINT32)(0x10U + BarIdx * 4U), 1, &LowVal);
        (VOID)PciIo->Pci.Write (PciIo, EfiPciIoWidthUint32, (UINT32)(0x10U + (BarIdx + 1U) * 4U), 1, &HighVal);
      }
      ++BarIdx;
    } else {
      UINT32  Mask = IsMemBar ? ~0x0000000FU : ~0x00000003U;
      if ((SavedLow & Mask) != 0 && (CurBar[BarIdx] & Mask) != (SavedLow & Mask)) {
        UINT32  LowVal = SavedLow;
        (VOID)PciIo->Pci.Write (PciIo, EfiPciIoWidthUint32, (UINT32)(0x10U + BarIdx * 4U), 1, &LowVal);
      }
    }
  }

  if ((CurCmd & 0x0006U) != (SavedCmd & 0x0006U)) {
    (VOID)PciIo->Pci.Write (PciIo, EfiPciIoWidthUint16, 0x04, 1, &SavedCmd);
  }

  if (gBS->Stall != NULL) {
    gBS->Stall (10000U);
  }

  T2BufAppendAscii (Report, "  [--flr-sep] Issued PCIe FLR (VendorID recovered, BARs/Cmd verified)\n");
  T2BufAppendAscii (Summary, "Action --flr-sep: completed\n");
}

STATIC
VOID
T2RunSepPingAction (
  IN OUT T2_REPORT_BUF  *Report,
  IN OUT T2_REPORT_BUF  *Summary
  )
{
  EFI_STATUS             Status;
  EFI_STATUS             LastRecvStatus;
  APPLE_T2_SEP_PROTOCOL  *Sep;
  UINT64                 TxMsg;
  UINT64                 RxMsg;
  UINT64                 LastRxMsg;
  UINTN                  ReplyIdx;

  Sep    = NULL;
  Status = gBS->LocateProtocol (&mAppleSepProtocolGuid, NULL, (VOID **)&Sep);
  if (EFI_ERROR (Status) || Sep == NULL) {
    T2BufAppendAscii (Report, "  [--ping-sep] Skipped: EFI_SEP_PROTOCOL unavailable (status=0x");
    T2BufAppendHex (Report, (UINT64)Status, 16);
    T2BufAppendAscii (Report, ")\n");
    T2BufAppendAscii (Summary, "Action --ping-sep: EFI_SEP_PROTOCOL unavailable\n");
    return;
  }

  if (Sep->SendMessage == NULL || Sep->ReceiveMessage == NULL) {
    T2BufAppendAscii (Report, "  [--ping-sep] Skipped: SendMessage or ReceiveMessage is NULL\n");
    T2BufAppendAscii (Summary, "Action --ping-sep: skipped (NULL fn)\n");
    return;
  }

  TxMsg  = APPLE_T2_SEP_NOP_MSG;
  Status = Sep->SendMessage (Sep, &TxMsg, T2_SEP_DIAG_PING_TIMEOUT_MS);
  T2BufAppendAscii (Report, "  [--ping-sep] SendMessage(EP0 NOP=0x");
  T2BufAppendHex (Report, TxMsg, 16);
  T2BufAppendAscii (Report, ", ");
  T2BufAppendDec (Report, T2_SEP_DIAG_PING_TIMEOUT_MS);
  T2BufAppendAscii (Report, "ms): status=0x");
  T2BufAppendHex (Report, (UINT64)Status, 16);
  T2BufAppendChar (Report, '\n');

  if (EFI_ERROR (Status)) {
    T2BufAppendAscii (Summary, "Action --ping-sep: send err=0x");
    T2BufAppendHex (Summary, (UINT64)Status, 16);
    T2BufAppendChar (Summary, '\n');
    return;
  }

  LastRecvStatus = EFI_TIMEOUT;
  LastRxMsg      = 0;
  for (ReplyIdx = 0; ReplyIdx < T2_SEP_DIAG_MAX_PING_REPLIES; ++ReplyIdx) {
    UINT8  ReplyEp;
    UINT8  ReplyTag;
    UINT8  ReplyOp;

    RxMsg          = 0;
    Status         = Sep->ReceiveMessage (Sep, &RxMsg, APPLE_T2_SEP_EP_CONTROL, T2_SEP_DIAG_PING_TIMEOUT_MS);
    LastRecvStatus = Status;
    LastRxMsg      = RxMsg;

    T2BufAppendAscii (Report, "  [--ping-sep] ReceiveMessage[");
    T2BufAppendDec (Report, ReplyIdx);
    T2BufAppendAscii (Report, "](EP0, ");
    T2BufAppendDec (Report, T2_SEP_DIAG_PING_TIMEOUT_MS);
    T2BufAppendAscii (Report, "ms): status=0x");
    T2BufAppendHex (Report, (UINT64)Status, 16);
    T2BufAppendAscii (Report, " reply=0x");
    T2BufAppendHex (Report, RxMsg, 16);

    if (EFI_ERROR (Status)) {
      T2BufAppendChar (Report, '\n');
      break;
    }

    ReplyEp  = (UINT8)(RxMsg & 0xFFU);
    ReplyTag = (UINT8)((RxMsg >> 8) & 0xFFU);
    ReplyOp  = (UINT8)((RxMsg >> 16) & 0xFFU);
    T2BufAppendAscii (Report, " (ep=0x");
    T2BufAppendHex (Report, ReplyEp, 2);
    T2BufAppendAscii (Report, " tag=0x");
    T2BufAppendHex (Report, ReplyTag, 2);
    T2BufAppendAscii (Report, " op=0x");
    T2BufAppendHex (Report, ReplyOp, 2);
    T2BufAppendAscii (Report, ")\n");

    if (ReplyEp == APPLE_T2_SEP_EP_CONTROL && ReplyTag == 1U) {
      break;
    }
  }

  T2BufAppendAscii (Summary, "Action --ping-sep: recv=0x");
  T2BufAppendHex (Summary, (UINT64)LastRecvStatus, 16);
  T2BufAppendAscii (Summary, " reply=0x");
  T2BufAppendHex (Summary, LastRxMsg, 16);
  T2BufAppendChar (Summary, '\n');
}

STATIC
UINT32
T2ReadU32Le (
  IN CONST UINT8  *Bytes
  )
{
  return (UINT32)Bytes[0]
         | ((UINT32)Bytes[1] << 8)
         | ((UINT32)Bytes[2] << 16)
         | ((UINT32)Bytes[3] << 24);
}

STATIC
UINT64
T2ReadU64Le (
  IN CONST UINT8  *Bytes
  )
{
  return (UINT64)T2ReadU32Le (Bytes)
         | ((UINT64)T2ReadU32Le (Bytes + 4) << 32);
}

STATIC
VOID
T2RunSepProbeEp7Action (
  IN OUT T2_REPORT_BUF  *Report,
  IN OUT T2_REPORT_BUF  *Summary
  )
{
  // Read-only SKS EP 7 IPC_GET_CAPABILITIES (cmd=0x4D, header_version=1, query=1) wire payload.
  // Verified against macOS 26.7.3 apfs.efi (0x8646e..0x86534) and AppleKeyStore (__ipc_get_capabilities).
  STATIC CONST UINT8  kSksGetCapWire[APPLE_T2_SEP_SKS_GET_CAP_WIRE_LEN] = {
    0x48U, 0x00U, 0x00U, 0x00U,
    0x35U, 0xC6U, 0xC3U, 0x40U, 0xDDU, 0xADU, 0x95U, 0xA8U,
    0x6DU, 0xE2U, 0x52U, 0x55U, 0xE4U, 0x5DU, 0xCAU, 0xFAU,
    0x01U, 0x00U, 0x00U, 0x00U,
    0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U,
    0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U,
    0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U,
    0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U,
    0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U,
    0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U,
    0x00U, 0x00U, 0x00U, 0x00U,
    0x00U, 0x00U, 0x00U, 0x00U,
    0x01U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U,
    0x00U, 0x00U, 0x00U, 0x00U
  };

  EFI_STATUS             Status;
  EFI_STATUS             LastRecvStatus;
  APPLE_T2_SEP_PROTOCOL  *Sep;
  EFI_PCI_IO_PROTOCOL    *SepPciIo;
  VOID                   *SendBuf;
  VOID                   *RecvBuf;
  UINT64                 TxMsg;
  UINT64                 RxMsg;
  UINT64                 LastRxMsg;
  UINTN                  ReplyIdx;
  BOOLEAN                MatchedReply;
  UINT16                 MatchedLen;

  Sep    = NULL;
  Status = gBS->LocateProtocol (&mAppleSepProtocolGuid, NULL, (VOID **)&Sep);
  if (EFI_ERROR (Status) || Sep == NULL) {
    T2BufAppendAscii (Report, "  [--probe-ep7] Skipped: EFI_SEP_PROTOCOL unavailable (status=0x");
    T2BufAppendHex (Report, (UINT64)Status, 16);
    T2BufAppendAscii (Report, ")\n");
    T2BufAppendAscii (Summary, "Action --probe-ep7: EFI_SEP_PROTOCOL unavailable\n");
    return;
  }

  SepPciIo = (EFI_PCI_IO_PROTOCOL *)Sep->PciIo;
  if (SepPciIo == NULL
      || SepPciIo->AllocateBuffer == NULL
      || SepPciIo->FreeBuffer == NULL
      || Sep->SetOolSendBuffer == NULL
      || Sep->SetOolReceiveBuffer == NULL
      || Sep->SendMessage == NULL
      || Sep->ReceiveMessage == NULL)
  {
    T2BufAppendAscii (Report, "  [--probe-ep7] Skipped: SEP PciIo or method pointer is NULL\n");
    T2BufAppendAscii (Summary, "Action --probe-ep7: skipped (NULL fn/PciIo)\n");
    return;
  }

  SendBuf = NULL;
  RecvBuf = NULL;
  Status  = SepPciIo->AllocateBuffer (
                        SepPciIo,
                        AllocateAnyPages,
                        EfiBootServicesData,
                        APPLE_T2_SEP_SKS_OOL_PAGES,
                        &SendBuf,
                        0
                        );
  if (EFI_ERROR (Status) || SendBuf == NULL) {
    T2BufAppendAscii (Report, "  [--probe-ep7] AllocateBuffer(Send, 4 pages) failed: status=0x");
    T2BufAppendHex (Report, (UINT64)Status, 16);
    T2BufAppendChar (Report, '\n');
    T2BufAppendAscii (Summary, "Action --probe-ep7: alloc-send err=0x");
    T2BufAppendHex (Summary, (UINT64)Status, 16);
    T2BufAppendChar (Summary, '\n');
    return;
  }

  Status = SepPciIo->AllocateBuffer (
                       SepPciIo,
                       AllocateAnyPages,
                       EfiBootServicesData,
                       APPLE_T2_SEP_SKS_OOL_PAGES,
                       &RecvBuf,
                       0
                       );
  if (EFI_ERROR (Status) || RecvBuf == NULL) {
    T2BufAppendAscii (Report, "  [--probe-ep7] AllocateBuffer(Recv, 4 pages) failed: status=0x");
    T2BufAppendHex (Report, (UINT64)Status, 16);
    T2BufAppendChar (Report, '\n');
    T2BufAppendAscii (Summary, "Action --probe-ep7: alloc-recv err=0x");
    T2BufAppendHex (Summary, (UINT64)Status, 16);
    T2BufAppendChar (Summary, '\n');
    (VOID)SepPciIo->FreeBuffer (SepPciIo, APPLE_T2_SEP_SKS_OOL_PAGES, SendBuf);
    return;
  }

  ZeroMem (SendBuf, APPLE_T2_SEP_SKS_OOL_SIZE);
  ZeroMem (RecvBuf, APPLE_T2_SEP_SKS_OOL_SIZE);
  CopyMem (SendBuf, kSksGetCapWire, sizeof (kSksGetCapWire));

  Status = Sep->SetOolSendBuffer (Sep, SendBuf, APPLE_T2_SEP_SKS_OOL_SIZE, APPLE_T2_SEP_EP_SKS);
  T2BufAppendAscii (Report, "  [--probe-ep7] SetOolSendBuffer(EP7, 0x4000): status=0x");
  T2BufAppendHex (Report, (UINT64)Status, 16);
  T2BufAppendChar (Report, '\n');
  if (EFI_ERROR (Status)) {
    T2BufAppendAscii (Summary, "Action --probe-ep7: set-ool-send err=0x");
    T2BufAppendHex (Summary, (UINT64)Status, 16);
    T2BufAppendChar (Summary, '\n');
    goto Cleanup;
  }

  Status = Sep->SetOolReceiveBuffer (Sep, RecvBuf, APPLE_T2_SEP_SKS_OOL_SIZE, APPLE_T2_SEP_EP_SKS);
  T2BufAppendAscii (Report, "  [--probe-ep7] SetOolReceiveBuffer(EP7, 0x4000): status=0x");
  T2BufAppendHex (Report, (UINT64)Status, 16);
  T2BufAppendChar (Report, '\n');
  if (EFI_ERROR (Status)) {
    T2BufAppendAscii (Summary, "Action --probe-ep7: set-ool-recv err=0x");
    T2BufAppendHex (Summary, (UINT64)Status, 16);
    T2BufAppendChar (Summary, '\n');
    goto Cleanup;
  }

  TxMsg  = APPLE_T2_SEP_SKS_GET_CAP_MSG;
  Status = Sep->SendMessage (Sep, &TxMsg, T2_SEP_DIAG_EP7_TIMEOUT_MS);
  T2BufAppendAscii (Report, "  [--probe-ep7] SendMessage(EP7 GET_CAP=0x");
  T2BufAppendHex (Report, TxMsg, 16);
  T2BufAppendAscii (Report, ", ");
  T2BufAppendDec (Report, T2_SEP_DIAG_EP7_TIMEOUT_MS);
  T2BufAppendAscii (Report, "ms): status=0x");
  T2BufAppendHex (Report, (UINT64)Status, 16);
  T2BufAppendChar (Report, '\n');
  if (EFI_ERROR (Status)) {
    T2BufAppendAscii (Summary, "Action --probe-ep7: send err=0x");
    T2BufAppendHex (Summary, (UINT64)Status, 16);
    T2BufAppendChar (Summary, '\n');
    goto Cleanup;
  }

  LastRecvStatus = EFI_TIMEOUT;
  LastRxMsg      = 0;
  MatchedReply   = FALSE;
  MatchedLen     = 0;
  for (ReplyIdx = 0; ReplyIdx < T2_SEP_DIAG_MAX_PING_REPLIES; ++ReplyIdx) {
    UINT8    ReplyEp;
    UINT8    ReplyByte1;
    UINT8    ReplyCmd;
    UINT8    ReplyMsgNo;
    UINT16   ReplyLen;
    BOOLEAN  IsReply;

    RxMsg          = 0;
    Status         = Sep->ReceiveMessage (Sep, &RxMsg, APPLE_T2_SEP_EP_SKS, T2_SEP_DIAG_EP7_TIMEOUT_MS);
    LastRecvStatus = Status;
    LastRxMsg      = RxMsg;

    T2BufAppendAscii (Report, "  [--probe-ep7] ReceiveMessage[");
    T2BufAppendDec (Report, ReplyIdx);
    T2BufAppendAscii (Report, "](EP7, ");
    T2BufAppendDec (Report, T2_SEP_DIAG_EP7_TIMEOUT_MS);
    T2BufAppendAscii (Report, "ms): status=0x");
    T2BufAppendHex (Report, (UINT64)Status, 16);
    T2BufAppendAscii (Report, " reply=0x");
    T2BufAppendHex (Report, RxMsg, 16);

    if (EFI_ERROR (Status)) {
      T2BufAppendChar (Report, '\n');
      break;
    }

    ReplyEp    = (UINT8)(RxMsg & 0xFFU);
    ReplyByte1 = (UINT8)((RxMsg >> 8) & 0xFFU);
    ReplyCmd   = (UINT8)(ReplyByte1 & 0x7FU);
    IsReply    = (BOOLEAN)((ReplyByte1 & 0x80U) != 0U);
    ReplyMsgNo = (UINT8)((RxMsg >> 16) & 0xFFU);
    ReplyLen   = (UINT16)((RxMsg >> 48) & 0xFFFFU);

    T2BufAppendAscii (Report, " (ep=0x");
    T2BufAppendHex (Report, ReplyEp, 2);
    T2BufAppendAscii (Report, " cmd=0x");
    T2BufAppendHex (Report, ReplyCmd, 2);
    T2BufAppendAscii (Report, " is_reply=");
    T2BufAppendDec (Report, IsReply ? 1U : 0U);
    T2BufAppendAscii (Report, " msgno=0x");
    T2BufAppendHex (Report, ReplyMsgNo, 2);
    T2BufAppendAscii (Report, " len=0x");
    T2BufAppendHex (Report, ReplyLen, 4);
    T2BufAppendAscii (Report, ")\n");

    if (ReplyEp == APPLE_T2_SEP_EP_SKS && IsReply) {
      MatchedReply = TRUE;
      MatchedLen   = ReplyLen;
      break;
    }
  }

  if (MatchedReply) {
    CONST UINT8  *RecvBytes;
    UINTN        DumpLen;
    UINT32       HdrLen;

    RecvBytes = (CONST UINT8 *)RecvBuf;
    DumpLen   = (MatchedLen == 0U || MatchedLen > 96U) ? 96U : (UINTN)MatchedLen;
    T2BufAppendAscii (Report, "  [--probe-ep7] RecvBuf[0..");
    T2BufAppendDec (Report, DumpLen);
    T2BufAppendAscii (Report, "): ");
    T2BufAppendHexBytes (Report, RecvBytes, DumpLen);
    T2BufAppendChar (Report, '\n');

    HdrLen = T2ReadU32Le (RecvBytes);
    if ((HdrLen == 0x48U || HdrLen == 0x50U)
        && ((UINTN)HdrLen + 16U) <= (UINTN)MatchedLen
        && ((UINTN)HdrLen + 16U) <= APPLE_T2_SEP_SKS_OOL_SIZE)
    {
      UINTN   BodyOff;
      UINT32  SksStatus;
      UINT64  SksCaps;

      BodyOff   = 4U + (UINTN)HdrLen;
      SksStatus = T2ReadU32Le (RecvBytes + BodyOff);
      SksCaps   = T2ReadU64Le (RecvBytes + BodyOff + 4U);
      T2BufAppendAscii (Report, "  [--probe-ep7] SKS reply: hdr_len=0x");
      T2BufAppendHex (Report, HdrLen, 2);
      T2BufAppendAscii (Report, " sks_status=0x");
      T2BufAppendHex (Report, SksStatus, 8);
      T2BufAppendAscii (Report, " caps=0x");
      T2BufAppendHex (Report, SksCaps, 16);
      T2BufAppendChar (Report, '\n');
    }
  }

  T2BufAppendAscii (Summary, "Action --probe-ep7: recv=0x");
  T2BufAppendHex (Summary, (UINT64)LastRecvStatus, 16);
  T2BufAppendAscii (Summary, " reply=0x");
  T2BufAppendHex (Summary, LastRxMsg, 16);
  T2BufAppendChar (Summary, '\n');

Cleanup:
  T2SecureZeroMem (SendBuf, APPLE_T2_SEP_SKS_OOL_SIZE);
  T2SecureZeroMem (RecvBuf, APPLE_T2_SEP_SKS_OOL_SIZE);
  (VOID)SepPciIo->FreeBuffer (SepPciIo, APPLE_T2_SEP_SKS_OOL_PAGES, SendBuf);
  (VOID)SepPciIo->FreeBuffer (SepPciIo, APPLE_T2_SEP_SKS_OOL_PAGES, RecvBuf);
}

STATIC
VOID
T2GuidToBigEndianBytes (
  IN  CONST EFI_GUID  *Guid,
  OUT UINT8           Out[APPLE_SMC_MACBOOT_UUID_SIZE]
  )
{
  Out[0] = (UINT8)((Guid->Data1 >> 24) & 0xFFU);
  Out[1] = (UINT8)((Guid->Data1 >> 16) & 0xFFU);
  Out[2] = (UINT8)((Guid->Data1 >> 8) & 0xFFU);
  Out[3] = (UINT8)(Guid->Data1 & 0xFFU);
  Out[4] = (UINT8)((Guid->Data2 >> 8) & 0xFFU);
  Out[5] = (UINT8)(Guid->Data2 & 0xFFU);
  Out[6] = (UINT8)((Guid->Data3 >> 8) & 0xFFU);
  Out[7] = (UINT8)(Guid->Data3 & 0xFFU);
  CopyMem (&Out[8], Guid->Data4, 8U);
}

STATIC
CONST CHAR8 *
T2EfmsLabel (
  IN UINT8  Efms
  )
{
  switch (Efms) {
    case APPLE_SMC_EFMS_NOT_READY:
      return "NotReady/Timeout";
    case APPLE_SMC_EFMS_OK:
      return "BootPolicyOk";
    case APPLE_SMC_EFMS_UPDATE:
      return "BootPolicyUpdate";
    case APPLE_SMC_EFMS_REBOOT:
      return "BootPolicyReboot";
    case APPLE_SMC_EFMS_UNKNOWN:
      return "BootPolicyUnknown";
    default:
      return "Other";
  }
}

STATIC
BOOLEAN
T2ReadApfsVolumeInfo (
  IN  EFI_FILE_PROTOCOL          *Root,
  OUT APPLE_T2_APFS_VOLUME_INFO  *OutInfo,
  OUT BOOLEAN                    *OutHasV2
  )
{
  EFI_STATUS  Status;
  UINTN       Size;
  VOID        *Buf;

  ZeroMem (OutInfo, sizeof (*OutInfo));
  *OutHasV2 = FALSE;

  if (Root == NULL || Root->GetInfo == NULL || gBS->AllocatePool == NULL || gBS->FreePool == NULL) {
    return FALSE;
  }

  Size   = 0;
  Status = Root->GetInfo (Root, &mAppleApfsVolumeInfoGuid, &Size, NULL);
  if (Status != EFI_BUFFER_TOO_SMALL || Size < APPLE_T2_APFS_VOLUME_INFO_MIN_SIZE || Size > 4096U) {
    return FALSE;
  }

  Buf    = NULL;
  Status = gBS->AllocatePool (EfiBootServicesData, Size, &Buf);
  if (EFI_ERROR (Status) || Buf == NULL) {
    return FALSE;
  }

  Status = Root->GetInfo (Root, &mAppleApfsVolumeInfoGuid, &Size, Buf);
  if (EFI_ERROR (Status) || Size < APPLE_T2_APFS_VOLUME_INFO_MIN_SIZE) {
    gBS->FreePool (Buf);
    return FALSE;
  }

  CopyMem (OutInfo, Buf, (Size >= sizeof (*OutInfo)) ? sizeof (*OutInfo) : APPLE_T2_APFS_VOLUME_INFO_MIN_SIZE);
  if (OutInfo->Revision >= APPLE_T2_APFS_VOLUME_INFO_REV_V2 && Size >= APPLE_T2_APFS_VOLUME_INFO_V2_SIZE) {
    *OutHasV2 = TRUE;
  }

  gBS->FreePool (Buf);
  return TRUE;
}

STATIC
VOID
T2DiscoverMacBootTargetGuids (
  OUT EFI_GUID     *OutEfmu,
  OUT EFI_GUID     *OutEfro,
  OUT CONST CHAR8  **OutSource
  )
{
  EFI_STATUS  Status;
  UINTN       HandleCount;
  EFI_HANDLE  *Handles;
  UINTN       Idx;

  // Fall back to Apple's Local Recovery UUID (never all-zeros or Preboot) so
  // multiboot wakes SEP without creating a junk T2 userdata partition slot.
  *OutEfmu   = mAppleLocalRecoveryUuid;
  *OutEfro   = mAppleApfsVolumeInfoGuid;
  *OutSource = "local-recovery";

  if (gBS->LocateHandleBuffer == NULL || gBS->HandleProtocol == NULL || gBS->FreePool == NULL) {
    return;
  }

  HandleCount = 0;
  Handles     = NULL;
  Status      = gBS->LocateHandleBuffer (
                       ByProtocol,
                       &gEfiSimpleFileSystemProtocolGuid,
                       NULL,
                       &HandleCount,
                       &Handles
                       );
  if (EFI_ERROR (Status) || Handles == NULL) {
    if (Handles != NULL) {
      gBS->FreePool (Handles);
    }
    return;
  }

  for (Idx = 0; Idx < HandleCount; ++Idx) {
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  *Fs;
    EFI_FILE_PROTOCOL                *Root;
    APPLE_T2_APFS_VOLUME_INFO        VolInfo;
    BOOLEAN                          HasV2;

    Fs     = NULL;
    Status = gBS->HandleProtocol (Handles[Idx], &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs);
    if (EFI_ERROR (Status) || Fs == NULL || Fs->OpenVolume == NULL) {
      continue;
    }

    Root   = NULL;
    Status = Fs->OpenVolume (Fs, &Root);
    if (EFI_ERROR (Status) || Root == NULL) {
      continue;
    }

    if (T2ReadApfsVolumeInfo (Root, &VolInfo, &HasV2)
        && HasV2
        && VolInfo.Role == APPLE_T2_APFS_VOLUME_ROLE_SYSTEM)
    {
      *OutEfmu   = VolInfo.Uuid;
      *OutEfro   = VolInfo.VolumeGroupUuid;
      *OutSource = "apfs-system";
      if (Root->Close != NULL) {
        Root->Close (Root);
      }
      gBS->FreePool (Handles);
      return;
    }

    if (Root->Close != NULL) {
      Root->Close (Root);
    }
  }

  gBS->FreePool (Handles);
}

STATIC
VOID
T2RunCommitMacBootAction (
  IN OUT T2_REPORT_BUF  *Report,
  IN OUT T2_REPORT_BUF  *Summary
  )
{
  STATIC CONST UINT8        kFloorBridgeVersion[APPLE_SMC_BRIDGE_VERSION_SIZE] = APPLE_T2_BRIDGE_VERSION_FLOOR_INIT;
  EFI_STATUS                Status;
  APPLE_T2_SMC_IO_PROTOCOL  *SmcIo;
  EFI_GUID                  EfmuGuid;
  EFI_GUID                  EfroGuid;
  CONST CHAR8               *Source;
  UINT8                     EfmuBe[APPLE_SMC_MACBOOT_UUID_SIZE];
  UINT8                     EfroBe[APPLE_SMC_MACBOOT_UUID_SIZE];
  UINT8                     BbifBefore;
  UINT8                     BbifAfter;
  UINT8                     EfbsBefore;
  UINT8                     EfbsAfter;
  UINT8                     EfmsVal;
  UINT8                     ByteVal;
  UINT8                     RestoreEfbs;
  BOOLEAN                   HasBbifBefore;
  BOOLEAN                   HasBbifAfter;
  BOOLEAN                   HasEfbsBefore;
  BOOLEAN                   HasEfbsAfter;
  UINTN                     ElapsedMs;
  EFI_STATUS                PollStatus;

  SmcIo  = NULL;
  Status = gBS->LocateProtocol (&mAppleSmcIoProtocolGuid, NULL, (VOID **)&SmcIo);
  if (EFI_ERROR (Status)
      || SmcIo == NULL
      || SmcIo->SmcReadValue == NULL
      || SmcIo->SmcWriteValue == NULL)
  {
    T2BufAppendAscii (Report, "  [--commit-macboot] Skipped: AppleSmcIo protocol unavailable or incomplete\n");
    T2BufAppendAscii (Summary, "Action --commit-macboot: skipped (AppleSmcIo unavailable)\n");
    return;
  }

  BbifBefore    = 0;
  BbifAfter     = 0;
  EfbsBefore    = 0;
  EfbsAfter     = 0;
  HasBbifBefore = !EFI_ERROR (SmcIo->SmcReadValue (SmcIo, APPLE_SMC_KEY_BBIF, 1U, &BbifBefore));
  HasEfbsBefore = !EFI_ERROR (SmcIo->SmcReadValue (SmcIo, APPLE_SMC_KEY_EFBS, 1U, &EfbsBefore));

  T2DiscoverMacBootTargetGuids (&EfmuGuid, &EfroGuid, &Source);
  T2GuidToBigEndianBytes (&EfmuGuid, EfmuBe);
  T2GuidToBigEndianBytes (&EfroGuid, EfroBe);

  T2BufAppendAscii (Report, "  [--commit-macboot] target=");
  T2BufAppendAscii (Report, Source);
  T2BufAppendAscii (Report, " EFMV=15.16.0.0-floor EFMU=");
  T2BufAppendGuid (Report, &EfmuGuid);
  T2BufAppendAscii (Report, " EFRO=");
  T2BufAppendGuid (Report, &EfroGuid);
  T2BufAppendChar (Report, '\n');

  T2BufAppendAscii (Report, "  [--commit-macboot] BEFORE: BBIF=");
  if (HasBbifBefore) {
    T2BufAppendAscii (Report, "0x");
    T2BufAppendHex (Report, BbifBefore, 2);
  } else {
    T2BufAppendAscii (Report, "err");
  }
  T2BufAppendAscii (Report, " EFBS=");
  if (HasEfbsBefore) {
    T2BufAppendAscii (Report, "0x");
    T2BufAppendHex (Report, EfbsBefore, 2);
  } else {
    T2BufAppendAscii (Report, "err");
  }
  T2BufAppendChar (Report, '\n');

  Status = SmcIo->SmcWriteValue (SmcIo, APPLE_SMC_KEY_EFMU, APPLE_SMC_MACBOOT_UUID_SIZE, EfmuBe);
  if (EFI_ERROR (Status)) {
    T2BufAppendAscii (Report, "  [--commit-macboot] Write EFMU failed: status=0x");
    T2BufAppendHex (Report, (UINT64)Status, 16);
    T2BufAppendChar (Report, '\n');
    T2BufAppendAscii (Summary, "Action --commit-macboot: write EFMU err=0x");
    T2BufAppendHex (Summary, (UINT64)Status, 16);
    T2BufAppendChar (Summary, '\n');
    return;
  }

  // Matches J137 BdsDxe 0x1d241: EFRO write is non-fatal if SMC rejects it.
  (VOID)SmcIo->SmcWriteValue (SmcIo, APPLE_SMC_KEY_EFRO, APPLE_SMC_MACBOOT_UUID_SIZE, EfroBe);

  Status = SmcIo->SmcWriteValue (SmcIo, APPLE_SMC_KEY_EFMV, APPLE_SMC_BRIDGE_VERSION_SIZE, kFloorBridgeVersion);
  if (EFI_ERROR (Status)) {
    T2BufAppendAscii (Report, "  [--commit-macboot] Write EFMV failed: status=0x");
    T2BufAppendHex (Report, (UINT64)Status, 16);
    T2BufAppendChar (Report, '\n');
    T2BufAppendAscii (Summary, "Action --commit-macboot: write EFMV err=0x");
    T2BufAppendHex (Summary, (UINT64)Status, 16);
    T2BufAppendChar (Summary, '\n');
    return;
  }

  // Guarantee a state transition on EFBS so bridgeOS multiboot receives the SMC notification.
  if (HasEfbsBefore && EfbsBefore == APPLE_SMC_EFBS_MACBOOT_COMMIT) {
    ByteVal = APPLE_SMC_EFBS_BOOTER_OTHER;
    (VOID)SmcIo->SmcWriteValue (SmcIo, APPLE_SMC_KEY_EFBS, 1U, &ByteVal);
  }

  // multiboot ignores EFBS=0x11 unless EFMS is cleared to 0 beforehand.
  ByteVal = APPLE_SMC_EFMS_NOT_READY;
  Status  = SmcIo->SmcWriteValue (SmcIo, APPLE_SMC_KEY_EFMS, 1U, &ByteVal);
  if (EFI_ERROR (Status)) {
    T2BufAppendAscii (Report, "  [--commit-macboot] Write EFMS=0 failed: status=0x");
    T2BufAppendHex (Report, (UINT64)Status, 16);
    T2BufAppendChar (Report, '\n');
    T2BufAppendAscii (Summary, "Action --commit-macboot: write EFMS err=0x");
    T2BufAppendHex (Summary, (UINT64)Status, 16);
    T2BufAppendChar (Summary, '\n');
    return;
  }

  ByteVal = APPLE_SMC_EFBS_MACBOOT_COMMIT;
  Status  = SmcIo->SmcWriteValue (SmcIo, APPLE_SMC_KEY_EFBS, 1U, &ByteVal);
  if (EFI_ERROR (Status)) {
    T2BufAppendAscii (Report, "  [--commit-macboot] Write EFBS=0x11 failed: status=0x");
    T2BufAppendHex (Report, (UINT64)Status, 16);
    T2BufAppendChar (Report, '\n');
    T2BufAppendAscii (Summary, "Action --commit-macboot: write EFBS err=0x");
    T2BufAppendHex (Summary, (UINT64)Status, 16);
    T2BufAppendChar (Summary, '\n');
    return;
  }

  EfmsVal    = APPLE_SMC_EFMS_NOT_READY;
  PollStatus = EFI_TIMEOUT;
  for (ElapsedMs = 0; ElapsedMs < APPLE_T2_MACBOOT_POLL_MAX_MS; ++ElapsedMs) {
    PollStatus = SmcIo->SmcReadValue (SmcIo, APPLE_SMC_KEY_EFMS, 1U, &EfmsVal);
    if (EFI_ERROR (PollStatus) || EfmsVal != APPLE_SMC_EFMS_NOT_READY) {
      break;
    }
    if (gBS->Stall != NULL) {
      gBS->Stall (APPLE_T2_MACBOOT_POLL_STALL_US);
    }
  }
  if (!EFI_ERROR (PollStatus) && EfmsVal == APPLE_SMC_EFMS_NOT_READY) {
    PollStatus = EFI_TIMEOUT;
  }

  RestoreEfbs  = (HasEfbsBefore && EfbsBefore != APPLE_SMC_EFBS_MACBOOT_COMMIT)
                 ? EfbsBefore
                 : APPLE_SMC_EFBS_BOOTER_OTHER;
  Status       = SmcIo->SmcWriteValue (SmcIo, APPLE_SMC_KEY_EFBS, 1U, &RestoreEfbs);
  HasBbifAfter = !EFI_ERROR (SmcIo->SmcReadValue (SmcIo, APPLE_SMC_KEY_BBIF, 1U, &BbifAfter));
  HasEfbsAfter = !EFI_ERROR (SmcIo->SmcReadValue (SmcIo, APPLE_SMC_KEY_EFBS, 1U, &EfbsAfter));

  T2BufAppendAscii (Report, "  [--commit-macboot] Poll EFMS: status=0x");
  T2BufAppendHex (Report, (UINT64)PollStatus, 16);
  T2BufAppendAscii (Report, " val=0x");
  T2BufAppendHex (Report, EfmsVal, 2);
  T2BufAppendAscii (Report, " (");
  T2BufAppendAscii (Report, T2EfmsLabel (EfmsVal));
  T2BufAppendAscii (Report, ") elapsed=");
  T2BufAppendDec (Report, ElapsedMs);
  T2BufAppendAscii (Report, "ms\n");

  T2BufAppendAscii (Report, "  [--commit-macboot] AFTER:  BBIF=");
  if (HasBbifAfter) {
    T2BufAppendAscii (Report, "0x");
    T2BufAppendHex (Report, BbifAfter, 2);
  } else {
    T2BufAppendAscii (Report, "err");
  }
  T2BufAppendAscii (Report, " EFBS=");
  if (HasEfbsAfter) {
    T2BufAppendAscii (Report, "0x");
    T2BufAppendHex (Report, EfbsAfter, 2);
  } else {
    T2BufAppendAscii (Report, "err");
  }
  T2BufAppendAscii (Report, " (restore=0x");
  T2BufAppendHex (Report, RestoreEfbs, 2);
  T2BufAppendAscii (Report, " status=0x");
  T2BufAppendHex (Report, (UINT64)Status, 16);
  T2BufAppendAscii (Report, ")\n");

  T2BufAppendAscii (Summary, "Action --commit-macboot: efms=0x");
  T2BufAppendHex (Summary, EfmsVal, 2);
  T2BufAppendAscii (Summary, "(");
  T2BufAppendAscii (Summary, T2EfmsLabel (EfmsVal));
  T2BufAppendAscii (Summary, ") bbif=");
  if (HasBbifBefore) {
    T2BufAppendAscii (Summary, "0x");
    T2BufAppendHex (Summary, BbifBefore, 2);
  } else {
    T2BufAppendAscii (Summary, "err");
  }
  T2BufAppendAscii (Summary, "->");
  if (HasBbifAfter) {
    T2BufAppendAscii (Summary, "0x");
    T2BufAppendHex (Summary, BbifAfter, 2);
  } else {
    T2BufAppendAscii (Summary, "err");
  }
  T2BufAppendAscii (Summary, " (");
  T2BufAppendDec (Summary, ElapsedMs);
  T2BufAppendAscii (Summary, "ms)\n");
}

STATIC
VOID
T2RunExperimentalSepActions (
  IN     EFI_PCI_IO_PROTOCOL       *PciIo,
  IN     CONST T2_PCI_INFO         *InitialInfo,
  IN     CONST T2_SEPM_BAR4_STATE  *InitialBar4,
  IN     UINT32                    ActionMask,
  IN OUT T2_REPORT_BUF             *Report,
  IN OUT T2_REPORT_BUF             *Summary
  )
{
  T2_PCI_INFO         CurInfo;
  T2_SEPM_BAR4_STATE  CurBar4;
  UINTN               Drained;
  UINT32              Val;

  if (ActionMask == 0) {
    return;
  }

  T2BufAppendAscii (Report, "  [EXPERIMENTAL SEP ACTIONS]\n");
  CurInfo = *InitialInfo;
  CurBar4 = *InitialBar4;

  if ((ActionMask & T2_SEP_ACTION_COMMIT_MACBOOT) != 0) {
    T2RunCommitMacBootAction (Report, Summary);
  }

  if ((ActionMask & T2_SEP_ACTION_FLR) != 0) {
    T2RunFlrOnSepm (PciIo, &CurInfo, Report, Summary);
    if (T2ReadPciInfo (PciIo, &CurInfo)) {
      T2ReadSepmBar4 (PciIo, &CurInfo, &CurBar4);
      T2LogSepmBar4 (Report, "after-flr", &CurBar4);
    }
  }

  if ((ActionMask & T2_SEP_ACTION_REARM) != 0) {
    if (!CurBar4.Valid || CurBar4.AllOnes || PciIo->Mem.Write == NULL) {
      T2BufAppendAscii (Report, "  [--rearm-sep] Skipped: BAR4 MMIO unavailable or ALL_ONES\n");
      T2BufAppendAscii (Summary, "Action --rearm-sep: skipped (BAR4 unavailable)\n");
    } else {
      Val = APPLE_T2_SEPM_INT_MASK;
      (VOID)PciIo->Mem.Write (PciIo, EfiPciIoWidthUint32, CurBar4.BarIndex, APPLE_T2_SEPM_REG_INT_DISABLE, 1, &Val);
      Drained = T2DrainSepmInbox (PciIo, CurBar4.BarIndex, Report);
      Val     = 0U;
      (VOID)PciIo->Mem.Write (PciIo, EfiPciIoWidthUint32, CurBar4.BarIndex, APPLE_T2_SEPM_REG_AKF_CTRL0, 1, &Val);
      Val     = 1U;
      (VOID)PciIo->Mem.Write (PciIo, EfiPciIoWidthUint32, CurBar4.BarIndex, APPLE_T2_SEPM_REG_AKF_CTRL1, 1, &Val);
      Val     = APPLE_T2_SEPM_INT_MASK;
      (VOID)PciIo->Mem.Write (PciIo, EfiPciIoWidthUint32, CurBar4.BarIndex, APPLE_T2_SEPM_REG_INT_ENABLE, 1, &Val);
      if (gBS->Stall != NULL) {
        gBS->Stall (50000U);
      }

      T2BufAppendAscii (Report, "  [--rearm-sep] Wrote INT_DISABLE=5, drained ");
      T2BufAppendDec (Report, Drained);
      T2BufAppendAscii (Report, " msg(s), wrote AKF0=0, AKF1=1, INT_ENABLE=5\n");

      T2BufAppendAscii (Summary, "Action --rearm-sep: drained=");
      T2BufAppendDec (Summary, Drained);
      T2BufAppendChar (Summary, '\n');
    }
  } else if ((ActionMask & T2_SEP_ACTION_DRAIN) != 0) {
    if (!CurBar4.Valid || CurBar4.AllOnes) {
      T2BufAppendAscii (Report, "  [--drain-sep] Skipped: BAR4 MMIO unavailable or ALL_ONES\n");
      T2BufAppendAscii (Summary, "Action --drain-sep: skipped (BAR4 unavailable)\n");
    } else {
      Drained = T2DrainSepmInbox (PciIo, CurBar4.BarIndex, Report);
      T2BufAppendAscii (Report, "  [--drain-sep] Drained ");
      T2BufAppendDec (Report, Drained);
      T2BufAppendAscii (Report, " unread inbox message(s)\n");

      T2BufAppendAscii (Summary, "Action --drain-sep: drained=");
      T2BufAppendDec (Summary, Drained);
      T2BufAppendChar (Summary, '\n');
    }
  }

  if ((ActionMask & T2_SEP_ACTION_PING) != 0) {
    T2RunSepPingAction (Report, Summary);
  }

  if ((ActionMask & T2_SEP_ACTION_PROBE_EP7) != 0) {
    T2RunSepProbeEp7Action (Report, Summary);
  }

  if (T2ReadPciInfo (PciIo, &CurInfo)) {
    T2ReadSepmBar4 (PciIo, &CurInfo, &CurBar4);
    T2LogSepmBar4 (Report, "AFTER", &CurBar4);
    T2LogSepmBar4 (Summary, "AFTER", &CurBar4);
  }
}

STATIC
VOID
T2DumpHandleProtocols (
  IN     EFI_HANDLE     Handle,
  IN OUT T2_REPORT_BUF  *Report
  )
{
  EFI_STATUS  Status;
  EFI_GUID    **ProtoGuids;
  UINTN       ProtoCount;
  UINTN       Idx;

  if (gBS->ProtocolsPerHandle == NULL || gBS->FreePool == NULL) {
    return;
  }

  ProtoGuids = NULL;
  ProtoCount = 0;
  Status     = gBS->ProtocolsPerHandle (Handle, &ProtoGuids, &ProtoCount);
  if (EFI_ERROR (Status) || ProtoGuids == NULL) {
    T2BufAppendAscii (Report, "  Protocols: unavailable (status=0x");
    T2BufAppendHex (Report, (UINT64)Status, 16);
    T2BufAppendAscii (Report, ")\n");
    return;
  }

  T2BufAppendAscii (Report, "  Protocols (");
  T2BufAppendDec (Report, ProtoCount);
  T2BufAppendAscii (Report, "):\n");
  for (Idx = 0; Idx < ProtoCount; ++Idx) {
    CONST CHAR8  *Label;

    if (ProtoGuids[Idx] == NULL) {
      continue;
    }
    T2BufAppendAscii (Report, "    - ");
    T2BufAppendGuid (Report, ProtoGuids[Idx]);
    Label = T2GuidLabel (ProtoGuids[Idx]);
    if (Label != NULL) {
      T2BufAppendAscii (Report, " (");
      T2BufAppendAscii (Report, Label);
      T2BufAppendChar (Report, ')');
    }
    T2BufAppendChar (Report, '\n');
  }

  gBS->FreePool (ProtoGuids);
}

STATIC
VOID
T2DumpPciConfigSpace (
  IN     EFI_PCI_IO_PROTOCOL  *PciIo,
  IN OUT T2_REPORT_BUF        *Report
  )
{
  UINT32       Cfg32[64];
  CONST UINT8  *CfgBytes;
  UINT32       Row;

  if (PciIo == NULL || PciIo->Pci.Read == NULL) {
    return;
  }

  ZeroMem (Cfg32, sizeof (Cfg32));
  if (EFI_ERROR (PciIo->Pci.Read (PciIo, EfiPciIoWidthUint32, 0x00, 64U, Cfg32))) {
    T2BufAppendAscii (Report, "  PCI Config (0x00..0xFF): read failed\n");
    return;
  }

  CfgBytes = (CONST UINT8 *)Cfg32;
  T2BufAppendAscii (Report, "  PCI Config (0x00..0xFF):\n");
  for (Row = 0; Row < 256U; Row += 16U) {
    T2BufAppendAscii (Report, "    0x");
    T2BufAppendHex (Report, Row, 2);
    T2BufAppendAscii (Report, ": ");
    T2BufAppendHexBytes (Report, &CfgBytes[Row], 16U);
    T2BufAppendChar (Report, '\n');
  }
}

STATIC
VOID
T2DumpApplePciAndSepm (
  IN     UINT32                ActionMask,
  OUT    EFI_PCI_IO_PROTOCOL   **OutSepmPciIo,
  IN OUT T2_REPORT_BUF         *Report,
  IN OUT T2_REPORT_BUF         *Summary
  )
{
  EFI_STATUS  Status;
  UINTN       HandleCount;
  EFI_HANDLE  *Handles;
  UINTN       Idx;
  UINTN       AppleCount;
  BOOLEAN     FoundSepm;

  if (OutSepmPciIo != NULL) {
    *OutSepmPciIo = NULL;
  }
  T2BufAppendAscii (Report, "\n[APPLE PCIe DEVICES (Vendor 0x106B)]\n");

  if (gBS->LocateHandleBuffer == NULL || gBS->FreePool == NULL) {
    T2BufAppendAscii (Report, "LocateHandleBuffer unavailable\n");
    if ((ActionMask & T2_SEP_ACTION_COMMIT_MACBOOT) != 0) {
      T2BufAppendAscii (Report, "  [EXPERIMENTAL SEP ACTIONS]\n");
      T2RunCommitMacBootAction (Report, Summary);
    }
    return;
  }

  HandleCount = 0;
  Handles     = NULL;
  Status      = gBS->LocateHandleBuffer (
                       ByProtocol,
                       &gEfiPciIoProtocolGuid,
                       NULL,
                       &HandleCount,
                       &Handles
                       );
  if (EFI_ERROR (Status) || Handles == NULL) {
    T2BufAppendAscii (Report, "No EFI_PCI_IO_PROTOCOL handles found: status=0x");
    T2BufAppendHex (Report, (UINT64)Status, 16);
    T2BufAppendChar (Report, '\n');
    if ((ActionMask & T2_SEP_ACTION_COMMIT_MACBOOT) != 0) {
      T2BufAppendAscii (Report, "  [EXPERIMENTAL SEP ACTIONS]\n");
      T2RunCommitMacBootAction (Report, Summary);
    }
    return;
  }

  AppleCount = 0;
  FoundSepm  = FALSE;

  for (Idx = 0; Idx < HandleCount; ++Idx) {
    EFI_PCI_IO_PROTOCOL  *PciIo;
    T2_PCI_INFO          Info;
    UINTN                Seg;
    UINTN                Bus;
    UINTN                Dev;
    UINTN                Func;
    UINTN                BarIdx;

    PciIo  = NULL;
    Status = gBS->HandleProtocol (Handles[Idx], &gEfiPciIoProtocolGuid, (VOID **)&PciIo);
    if (EFI_ERROR (Status) || PciIo == NULL || PciIo->Pci.Read == NULL) {
      continue;
    }

    if (!T2ReadPciInfo (PciIo, &Info) || Info.VendorId != APPLE_PCI_VENDOR_ID) {
      continue;
    }

    ++AppleCount;
    Seg  = 0;
    Bus  = 0;
    Dev  = 0;
    Func = 0;
    if (PciIo->GetLocation != NULL) {
      (VOID)PciIo->GetLocation (PciIo, &Seg, &Bus, &Dev, &Func);
    }

    T2BufAppendAscii (Report, "PCI ");
    T2BufAppendHex (Report, Seg, 4);
    T2BufAppendChar (Report, ':');
    T2BufAppendHex (Report, Bus, 2);
    T2BufAppendChar (Report, ':');
    T2BufAppendHex (Report, Dev, 2);
    T2BufAppendChar (Report, '.');
    T2BufAppendHex (Report, Func, 1);
    T2BufAppendAscii (Report, " [106B:");
    T2BufAppendHex (Report, Info.DeviceId, 4);
    T2BufAppendAscii (Report, "] ");
    T2BufAppendAscii (Report, T2ApplePciDeviceLabel (Info.DeviceId));
    T2BufAppendAscii (Report, " rev=0x");
    T2BufAppendHex (Report, Info.RevisionId, 2);
    T2BufAppendAscii (Report, " class=0x");
    T2BufAppendHex (Report, Info.ClassCode[2], 2);
    T2BufAppendHex (Report, Info.ClassCode[1], 2);
    T2BufAppendHex (Report, Info.ClassCode[0], 2);
    T2BufAppendAscii (Report, " cmd=0x");
    T2BufAppendHex (Report, Info.Command, 4);
    T2BufAppendAscii (Report, " sts=0x");
    T2BufAppendHex (Report, Info.Status, 4);
    T2BufAppendAscii (Report, " subsys=");
    T2BufAppendHex (Report, Info.SubsysVendor, 4);
    T2BufAppendChar (Report, ':');
    T2BufAppendHex (Report, Info.SubsysId, 4);
    T2BufAppendChar (Report, '\n');

    T2BufAppendAscii (Report, "  BARs:");
    for (BarIdx = 0; BarIdx < 6U; ++BarIdx) {
      T2BufAppendAscii (Report, " [");
      T2BufAppendDec (Report, BarIdx);
      T2BufAppendAscii (Report, "]=0x");
      T2BufAppendHex (Report, Info.Bar[BarIdx], 8);
    }
    T2BufAppendChar (Report, '\n');

    if (Info.PmCapOff != 0 || Info.PcieCapOff != 0) {
      T2BufAppendAscii (Report, "  Caps:");
      if (Info.PmCapOff != 0) {
        T2BufAppendAscii (Report, " PM@0x");
        T2BufAppendHex (Report, Info.PmCapOff, 2);
        T2BufAppendAscii (Report, "(D");
        T2BufAppendDec (Report, (UINT64)(Info.PmCsr & 0x3U));
        T2BufAppendAscii (Report, ",PMCSR=0x");
        T2BufAppendHex (Report, Info.PmCsr, 4);
        T2BufAppendChar (Report, ')');
      }
      if (Info.PcieCapOff != 0) {
        T2BufAppendAscii (Report, " PCIe@0x");
        T2BufAppendHex (Report, Info.PcieCapOff, 2);
        T2BufAppendAscii (Report, "(DevCap=0x");
        T2BufAppendHex (Report, Info.PcieDevCap, 8);
        T2BufAppendAscii (Report, ",FLR=");
        T2BufAppendAscii (Report, ((Info.PcieDevCap & (1U << 28)) != 0) ? "yes" : "no");
        T2BufAppendAscii (Report, ",DevCtl=0x");
        T2BufAppendHex (Report, Info.PcieDevCtl, 4);
        T2BufAppendAscii (Report, ",DevSts=0x");
        T2BufAppendHex (Report, Info.PcieDevSts, 4);
        T2BufAppendAscii (Report, ",LinkSts=0x");
        T2BufAppendHex (Report, Info.PcieLinkSts, 4);
        T2BufAppendChar (Report, ')');
      }
      T2BufAppendChar (Report, '\n');
    }

    T2DumpHandleProtocols (Handles[Idx], Report);

    if (Info.DeviceId == APPLE_T2_PCI_DEVICE_BCE || Info.DeviceId == APPLE_T2_PCI_DEVICE_SEPM) {
      T2DumpPciConfigSpace (PciIo, Report);
    }

    if (Info.DeviceId == APPLE_T2_PCI_DEVICE_SEPM) {
      T2_SEPM_BAR4_STATE  Bar4State;

      FoundSepm = TRUE;
      if (OutSepmPciIo != NULL) {
        *OutSepmPciIo = PciIo;
      }
      T2ReadSepmBar4 (PciIo, &Info, &Bar4State);
      T2LogSepmBar4 (Report, "BEFORE", &Bar4State);

      T2BufAppendAscii (Summary, "PCI SEPM 106B:1802 at ");
      T2BufAppendHex (Summary, Bus, 2);
      T2BufAppendChar (Summary, ':');
      T2BufAppendHex (Summary, Dev, 2);
      T2BufAppendChar (Summary, '.');
      T2BufAppendHex (Summary, Func, 1);
      T2BufAppendAscii (Summary, " cmd=0x");
      T2BufAppendHex (Summary, Info.Command, 4);
      if (Info.PmCapOff != 0) {
        T2BufAppendAscii (Summary, " PM=D");
        T2BufAppendDec (Summary, (UINT64)(Info.PmCsr & 0x3U));
      }
      T2BufAppendChar (Summary, '\n');
      T2BufAppendAscii (Summary, "  SEPM BARs:");
      for (BarIdx = 0; BarIdx < 6U; ++BarIdx) {
        T2BufAppendAscii (Summary, " [");
        T2BufAppendDec (Summary, BarIdx);
        T2BufAppendAscii (Summary, "]=0x");
        T2BufAppendHex (Summary, Info.Bar[BarIdx], 8);
      }
      T2BufAppendChar (Summary, '\n');
      T2LogSepmBar4 (Summary, "BEFORE", &Bar4State);

      if (ActionMask != 0) {
        T2RunExperimentalSepActions (PciIo, &Info, &Bar4State, ActionMask, Report, Summary);
      }
    }
  }

  gBS->FreePool (Handles);

  if (AppleCount == 0) {
    T2BufAppendAscii (Report, "No Apple (0x106B) PCIe devices found\n");
    T2BufAppendAscii (Summary, "PCI: no 106B:* devices found\n");
  } else if (!FoundSepm) {
    T2BufAppendAscii (Report, "WARNING: T2 SEPM (106B:1802) not enumerated on PCIe bus\n");
    T2BufAppendAscii (Summary, "PCI: WARNING 106B:1802 (SEPM) not found\n");
  }

  if (!FoundSepm && (ActionMask & T2_SEP_ACTION_COMMIT_MACBOOT) != 0) {
    T2BufAppendAscii (Report, "  [EXPERIMENTAL SEP ACTIONS]\n");
    T2RunCommitMacBootAction (Report, Summary);
  }
}

STATIC
VOID
T2DumpSystemAndConfigTables (
  IN OUT T2_REPORT_BUF  *Report
  )
{
  UINTN  Idx;
  UINTN  Count;

  T2BufAppendAscii (Report, "\n[UEFI SYSTEM & CONFIGURATION TABLES]\n");
  if (gST == NULL) {
    T2BufAppendAscii (Report, "gST unavailable\n");
    return;
  }

  T2BufAppendAscii (Report, "UEFI Hdr.Revision: 0x");
  T2BufAppendHex (Report, gST->Hdr.Revision, 8);
  T2BufAppendAscii (Report, " FirmwareRevision: 0x");
  T2BufAppendHex (Report, gST->FirmwareRevision, 8);
  T2BufAppendAscii (Report, " FirmwareVendor: ");
  if (gST->FirmwareVendor != NULL) {
    T2BufAppendChar16AsAscii (Report, gST->FirmwareVendor);
  } else {
    T2BufAppendAscii (Report, "(null)");
  }
  T2BufAppendChar (Report, '\n');

  Count = gST->NumberOfTableEntries;
  T2BufAppendAscii (Report, "ConfigurationTables (");
  T2BufAppendDec (Report, Count);
  T2BufAppendAscii (Report, "):\n");

  if (gST->ConfigurationTable == NULL || Count == 0) {
    return;
  }

  if (Count > 256U) {
    Count = 256U;
  }
  for (Idx = 0; Idx < Count; ++Idx) {
    CONST CHAR8  *Label;

    T2BufAppendAscii (Report, "  [");
    T2BufAppendDec (Report, Idx);
    T2BufAppendAscii (Report, "] ");
    T2BufAppendGuid (Report, &gST->ConfigurationTable[Idx].VendorGuid);
    Label = T2GuidLabel (&gST->ConfigurationTable[Idx].VendorGuid);
    if (Label != NULL) {
      T2BufAppendAscii (Report, " (");
      T2BufAppendAscii (Report, Label);
      T2BufAppendChar (Report, ')');
    }
    T2BufAppendAscii (Report, " ptr=0x");
    T2BufAppendHex (Report, (UINT64)(UINTN)gST->ConfigurationTable[Idx].VendorTable, 16);
    T2BufAppendChar (Report, '\n');
  }
}

STATIC
UINTN
T2CountProtocolHandles (
  IN EFI_GUID  *Guid
  )
{
  EFI_STATUS  Status;
  UINTN       HandleCount;
  EFI_HANDLE  *Handles;

  if (gBS->LocateHandleBuffer == NULL || gBS->FreePool == NULL) {
    return 0;
  }

  HandleCount = 0;
  Handles     = NULL;
  Status      = gBS->LocateHandleBuffer (ByProtocol, Guid, NULL, &HandleCount, &Handles);
  if (Handles != NULL) {
    gBS->FreePool (Handles);
  }
  return EFI_ERROR (Status) ? 0 : HandleCount;
}

STATIC
VOID
T2LogSbUint8Query (
  IN OUT T2_REPORT_BUF                  *Report,
  IN     CONST CHAR8                    *Name,
  IN     APPLE_T2_SECURE_BOOT_PROTOCOL  *Sb,
  IN     APPLE_T2_SB_GET_UINT8          Fn,
  OUT    EFI_STATUS                     *OutStatus,
  OUT    UINT8                          *OutVal
  )
{
  EFI_STATUS  Status;
  UINT8       Val;

  Val = 0;
  if (Fn == NULL) {
    Status = EFI_UNSUPPORTED;
  } else {
    Status = Fn (Sb, &Val);
  }

  T2BufAppendAscii (Report, "  ");
  T2BufAppendAscii (Report, Name);
  T2BufAppendAscii (Report, ": status=0x");
  T2BufAppendHex (Report, (UINT64)Status, 16);
  if (!EFI_ERROR (Status)) {
    T2BufAppendAscii (Report, " val=0x");
    T2BufAppendHex (Report, Val, 2);
  }
  T2BufAppendChar (Report, '\n');

  if (OutStatus != NULL) {
    *OutStatus = Status;
  }
  if (OutVal != NULL) {
    *OutVal = Val;
  }
}

STATIC
VOID
T2LogSimpleProtocolProbe (
  IN OUT T2_REPORT_BUF  *Report,
  IN     CONST CHAR8    *Name,
  IN     EFI_GUID       *Guid,
  IN     BOOLEAN        ReadFirstQwordAsRev
  )
{
  EFI_STATUS  Status;
  VOID        *Proto;
  UINTN       Handles;

  Proto   = NULL;
  Status  = gBS->LocateProtocol (Guid, NULL, &Proto);
  Handles = T2CountProtocolHandles (Guid);

  T2BufAppendAscii (Report, Name);
  T2BufAppendAscii (Report, " (");
  T2BufAppendGuid (Report, Guid);
  T2BufAppendAscii (Report, "): ");
  if (EFI_ERROR (Status) || Proto == NULL) {
    T2BufAppendAscii (Report, "absent (status=0x");
    T2BufAppendHex (Report, (UINT64)Status, 16);
    T2BufAppendAscii (Report, " handles=");
    T2BufAppendDec (Report, Handles);
    T2BufAppendAscii (Report, ")\n");
    return;
  }

  T2BufAppendAscii (Report, "present ptr=0x");
  T2BufAppendHex (Report, (UINT64)(UINTN)Proto, 16);
  T2BufAppendAscii (Report, " handles=");
  T2BufAppendDec (Report, Handles);
  if (ReadFirstQwordAsRev) {
    UINTN  Rev = 0;
    CopyMem (&Rev, Proto, sizeof (Rev));
    T2BufAppendAscii (Report, " rev=0x");
    T2BufAppendHex (Report, (UINT64)Rev, 16);
  }
  T2BufAppendChar (Report, '\n');
}

STATIC
VOID
T2DumpAppleProtocols (
  IN     EFI_PCI_IO_PROTOCOL  *SepmPciIo,
  IN OUT T2_REPORT_BUF        *Report,
  IN OUT T2_REPORT_BUF        *Summary
  )
{
  EFI_STATUS                     Status;
  APPLE_T2_SEP_PROTOCOL          *Sep;
  APPLE_T2_SECURE_BOOT_PROTOCOL  *Sb;
  UINTN                          SepHandles;

  T2BufAppendAscii (Report, "\n[APPLE PRE-BOOT PROTOCOLS]\n");

  // 1. EFI_SEP_PROTOCOL (307F4965-33E3-4ABA-9A1A-0010D0ABA328)
  Sep        = NULL;
  Status     = gBS->LocateProtocol (&mAppleSepProtocolGuid, NULL, (VOID **)&Sep);
  SepHandles = T2CountProtocolHandles (&mAppleSepProtocolGuid);
  if (EFI_ERROR (Status) || Sep == NULL) {
    T2BufAppendAscii (Report, "EFI_SEP_PROTOCOL (307F4965-...): absent (status=0x");
    T2BufAppendHex (Report, (UINT64)Status, 16);
    T2BufAppendAscii (Report, " handles=");
    T2BufAppendDec (Report, SepHandles);
    T2BufAppendAscii (Report, ")\n");
    T2BufAppendAscii (Summary, "EFI_SEP_PROTOCOL: absent\n");
  } else {
    CONST CHAR8  *PciMatch;

    if (SepmPciIo == NULL) {
      PciMatch = "SEPM-N/A";
    } else if (Sep->PciIo == (VOID *)SepmPciIo) {
      PciMatch = "matches-SEPM";
    } else {
      PciMatch = "DIFFERS-from-SEPM";
    }

    T2BufAppendAscii (Report, "EFI_SEP_PROTOCOL (307F4965-...): present ptr=0x");
    T2BufAppendHex (Report, (UINT64)(UINTN)Sep, 16);
    T2BufAppendAscii (Report, " handles=");
    T2BufAppendDec (Report, SepHandles);
    T2BufAppendChar (Report, '\n');
    T2BufAppendAscii (Report, "  +0x00 Revision:    0x");
    T2BufAppendHex (Report, Sep->Revision, 16);
    T2BufAppendAscii (Report, "\n  +0x08 PciIo:       0x");
    T2BufAppendHex (Report, (UINT64)(UINTN)Sep->PciIo, 16);
    T2BufAppendAscii (Report, " (");
    T2BufAppendAscii (Report, PciMatch);
    T2BufAppendAscii (Report, ")\n  +0x10 Reserved10:  0x");
    T2BufAppendHex (Report, (UINT64)(UINTN)Sep->Reserved10, 16);
    T2BufAppendAscii (Report, "\n  +0x18 SetOolRecv:  0x");
    T2BufAppendHex (Report, (UINT64)(UINTN)Sep->SetOolReceiveBuffer, 16);
    T2BufAppendAscii (Report, "\n  +0x20 SetOolSend:  0x");
    T2BufAppendHex (Report, (UINT64)(UINTN)Sep->SetOolSendBuffer, 16);
    T2BufAppendAscii (Report, "\n  +0x28 SendMsg:     0x");
    T2BufAppendHex (Report, (UINT64)(UINTN)Sep->SendMessage, 16);
    T2BufAppendAscii (Report, "\n  +0x30 RecvMsg:     0x");
    T2BufAppendHex (Report, (UINT64)(UINTN)Sep->ReceiveMessage, 16);
    T2BufAppendChar (Report, '\n');

    T2BufAppendAscii (Summary, "EFI_SEP_PROTOCOL: present rev=0x");
    T2BufAppendHex (Summary, Sep->Revision, 8);
    T2BufAppendAscii (Summary, " pciIo=");
    T2BufAppendAscii (Summary, PciMatch);
    T2BufAppendChar (Summary, '\n');
  }

  // 2. APPLE_SECURE_BOOT_PROTOCOL (24B73556-2197-4702-82A8-3E1337DAFBF2)
  Sb     = NULL;
  Status = gBS->LocateProtocol (&mAppleSecureBootProtocolGuid, NULL, (VOID **)&Sb);
  if (EFI_ERROR (Status) || Sb == NULL) {
    T2BufAppendAscii (Report, "APPLE_SECURE_BOOT_PROTOCOL: absent (status=0x");
    T2BufAppendHex (Report, (UINT64)Status, 16);
    T2BufAppendAscii (Report, ")\n");
    T2BufAppendAscii (Summary, "AppleSecureBoot: absent\n");
  } else {
    EFI_STATUS  PolSt;
    EFI_STATUS  FailSt;
    EFI_STATUS  KFailSt;
    UINT8       Pol;
    UINT8       Fail;
    UINT8       KFail;

    T2BufAppendAscii (Report, "APPLE_SECURE_BOOT_PROTOCOL: present ptr=0x");
    T2BufAppendHex (Report, (UINT64)(UINTN)Sb, 16);
    T2BufAppendAscii (Report, " rev=0x");
    T2BufAppendHex (Report, (UINT64)Sb->Revision, 16);
    T2BufAppendChar (Report, '\n');

    PolSt   = EFI_UNSUPPORTED;
    FailSt  = EFI_UNSUPPORTED;
    KFailSt = EFI_UNSUPPORTED;
    Pol     = 0;
    Fail    = 0;
    KFail   = 0;

    if (Sb->Revision >= APPLE_SECURE_BOOT_MIN_BASE_REVISION) {
      T2LogSbUint8Query (Report, "GetPolicy", Sb, Sb->GetPolicy, &PolSt, &Pol);
      T2LogSbUint8Query (Report, "GetFailureReason", Sb, Sb->GetFailureReason, &FailSt, &Fail);
      T2LogSbUint8Query (Report, "GetKernelFailureReason", Sb, Sb->GetKernelFailureReason, &KFailSt, &KFail);
    } else {
      T2BufAppendAscii (Report, "  Base queries skipped (rev < 1)\n");
    }
    if (Sb->Revision >= APPLE_SECURE_BOOT_MIN_WINDOWS_REVISION) {
      T2LogSbUint8Query (Report, "GetWindowsPolicy", Sb, Sb->GetWindowsPolicy, NULL, NULL);
      T2LogSbUint8Query (Report, "GetWindowsFailureReason", Sb, Sb->GetWindowsFailureReason, NULL, NULL);
    } else {
      T2BufAppendAscii (Report, "  Windows queries skipped (rev < 4)\n");
    }

    T2BufAppendAscii (Summary, "AppleSecureBoot: pol=");
    if (EFI_ERROR (PolSt)) {
      T2BufAppendAscii (Summary, "err");
    } else {
      T2BufAppendAscii (Summary, "0x");
      T2BufAppendHex (Summary, Pol, 2);
    }
    T2BufAppendAscii (Summary, " fail=");
    if (EFI_ERROR (FailSt)) {
      T2BufAppendAscii (Summary, "err");
    } else {
      T2BufAppendAscii (Summary, "0x");
      T2BufAppendHex (Summary, Fail, 2);
    }
    T2BufAppendAscii (Summary, " kfail=");
    if (EFI_ERROR (KFailSt)) {
      T2BufAppendAscii (Summary, "err");
    } else {
      T2BufAppendAscii (Summary, "0x");
      T2BufAppendHex (Summary, KFail, 2);
    }
    T2BufAppendChar (Summary, '\n');
  }

  // 3. Remaining pre-boot Apple / UEFI security & storage protocols
  T2LogSimpleProtocolProbe (Report, "APPLE_IMG4_VERIFICATION", &mAppleImg4VerifyProtocolGuid, TRUE);
  T2LogSimpleProtocolProbe (Report, "APPLE_DEVICE_CONTROL", &mAppleDeviceCtrlProtocolGuid, TRUE);
  T2LogSimpleProtocolProbe (Report, "APPLE_RESTART_DATA", &mAppleRestartDataProtocolGuid, FALSE);
  T2LogSimpleProtocolProbe (Report, "APFS_VOLUME_UNLOCK", &mAppleApfsUnlockProtocolGuid, FALSE);
  T2LogSimpleProtocolProbe (Report, "APPLE_BOOT_POLICY", &mAppleBootPolicyProtocolGuid, TRUE);
  T2LogSimpleProtocolProbe (Report, "APPLE_OS_INFO", &mAppleOsInfoProtocolGuid, TRUE);
  T2LogSimpleProtocolProbe (Report, "APPLE_SYSTEM_INFO", &mAppleSystemInfoProtocolGuid, TRUE);
  T2LogSimpleProtocolProbe (Report, "APPLE_DEBUG_LOG", &mAppleDebugLogProtocolGuid, TRUE);
  T2LogSimpleProtocolProbe (Report, "EFI_SECURITY_ARCH", &mEfiSecurityArchProtocolGuid, FALSE);
  T2LogSimpleProtocolProbe (Report, "EFI_SECURITY2_ARCH", &mEfiSecurity2ArchProtocolGuid, FALSE);
}

STATIC
VOID
T2DumpAppleDebugLog (
  IN OUT T2_REPORT_BUF  *Report,
  IN OUT T2_REPORT_BUF  *Summary
  )
{
  EFI_STATUS                   Status;
  APPLE_T2_DEBUG_LOG_PROTOCOL  *DebugLog;
  CHAR8                        *Chunk;
  UINT32                       Pos;
  UINT32                       TotalLost;
  UINTN                        TotalExtracted;
  UINTN                        Iter;

  T2BufAppendAscii (Report, "\n[APPLE DEBUG LOG BUFFER]\n");

  DebugLog = NULL;
  Status   = gBS->LocateProtocol (&mAppleDebugLogProtocolGuid, NULL, (VOID **)&DebugLog);
  if (EFI_ERROR (Status)
      || DebugLog == NULL
      || DebugLog->Revision < APPLE_DEBUG_LOG_MIN_REVISION
      || DebugLog->ExtractBuffer == NULL)
  {
    T2BufAppendAscii (Report, "AppleDebugLog->ExtractBuffer unavailable\n");
    return;
  }

  Chunk = NULL;
  if (EFI_ERROR (gBS->AllocatePool (EfiBootServicesData, 4096U, (VOID **)&Chunk)) || Chunk == NULL) {
    T2BufAppendAscii (Report, "Out of memory allocating debug log chunk buffer\n");
    return;
  }

  Pos            = 0;
  TotalLost      = 0;
  TotalExtracted = 0;

  for (Iter = 0; Iter < 64U && TotalExtracted < T2_SEP_DIAG_DEBUG_LOG_CAP; ++Iter) {
    UINT32  PrevPos;
    UINTN   ChunkSize;
    UINT32  Lost;
    UINTN   Idx;

    PrevPos   = Pos;
    ChunkSize = 4096U;
    if (T2_SEP_DIAG_DEBUG_LOG_CAP - TotalExtracted < ChunkSize) {
      ChunkSize = T2_SEP_DIAG_DEBUG_LOG_CAP - TotalExtracted;
    }
    Lost   = 0;
    Status = DebugLog->ExtractBuffer (&Pos, &ChunkSize, Chunk, &Lost);
    if (Lost > TotalLost) {
      TotalLost = Lost;
    }
    if (EFI_ERROR (Status) || ChunkSize == 0) {
      break;
    }
    if (ChunkSize > 4096U) {
      ChunkSize = 4096U;
    }

    for (Idx = 0; Idx < ChunkSize; ++Idx) {
      UINT8  B = (UINT8)Chunk[Idx];
      if (B == '\r') {
        continue;
      }
      if (B == '\n' || B == '\t' || (B >= 0x20U && B <= 0x7EU)) {
        T2BufAppendChar (Report, (CHAR8)B);
      } else {
        T2BufAppendChar (Report, '.');
      }
    }
    TotalExtracted += ChunkSize;

    if (Pos == PrevPos) {
      break;
    }
  }

  gBS->FreePool (Chunk);

  if (TotalExtracted == 0) {
    T2BufAppendAscii (Report, "(empty, status=0x");
    T2BufAppendHex (Report, (UINT64)Status, 16);
    T2BufAppendAscii (Report, ")\n");
  } else {
    T2BufAppendAscii (Report, "\n[END APPLE DEBUG LOG: extracted=");
    T2BufAppendDec (Report, TotalExtracted);
    T2BufAppendAscii (Report, " bytes, lost=");
    T2BufAppendDec (Report, TotalLost);
    T2BufAppendAscii (Report, "]\n");
  }

  T2BufAppendAscii (Summary, "DebugLog: ");
  T2BufAppendDec (Summary, TotalExtracted);
  T2BufAppendAscii (Summary, " bytes (lost=");
  T2BufAppendDec (Summary, TotalLost);
  T2BufAppendAscii (Summary, ")\n");
}

STATIC
UINTN
T2TrimmedPrintableAsciiLen (
  IN CONST UINT8  *Data,
  IN UINTN        Size,
  IN BOOLEAN      AllowMultiline
  )
{
  UINTN  EffectiveLen;
  UINTN  Index;

  if (Size == 0) {
    return 0;
  }

  EffectiveLen = Size;
  while (EffectiveLen > 0 && Data[EffectiveLen - 1] == 0) {
    --EffectiveLen;
  }
  if (EffectiveLen == 0) {
    return 0;
  }
  // Reject short scalar integers that happen to be NUL-padded to 4 or 8 bytes.
  if ((Size - EffectiveLen) > 1U && EffectiveLen < 3U) {
    return 0;
  }

  for (Index = 0; Index < EffectiveLen; ++Index) {
    UINT8  B = Data[Index];
    if (B >= 0x20U && B <= 0x7EU) {
      continue;
    }
    if (AllowMultiline && (B == '\r' || B == '\n' || B == '\t')) {
      continue;
    }
    return 0;
  }
  return EffectiveLen;
}

STATIC
VOID
T2DumpNvramAllGuids (
  IN OUT T2_REPORT_BUF  *Report,
  IN OUT T2_REPORT_BUF  *Summary
  )
{
  EFI_STATUS  Status;
  UINTN       NameCap;
  CHAR16      *NameBuf;
  UINTN       DataCap;
  UINT8       *DataBuf;
  EFI_GUID    Guid;
  UINTN       TotalVars;
  UINTN       RedactedVars;

  T2BufAppendAscii (Report, "\n[UEFI NVRAM (ALL GUIDS, SENSITIVE VALUES REDACTED)]\n");

  if (gRT == NULL
      || gRT->GetNextVariableName == NULL
      || gRT->GetVariable == NULL
      || gBS->AllocatePool == NULL
      || gBS->FreePool == NULL)
  {
    T2BufAppendAscii (Report, "Runtime NVRAM services unavailable\n");
    return;
  }

  NameCap = 512U;
  DataCap = 4096U;
  NameBuf = NULL;
  DataBuf = NULL;

  if (EFI_ERROR (gBS->AllocatePool (EfiBootServicesData, NameCap, (VOID **)&NameBuf))
      || NameBuf == NULL)
  {
    T2BufAppendAscii (Report, "Out of memory allocating NVRAM name buffer\n");
    return;
  }
  if (EFI_ERROR (gBS->AllocatePool (EfiBootServicesData, DataCap, (VOID **)&DataBuf))
      || DataBuf == NULL)
  {
    gBS->FreePool (NameBuf);
    T2BufAppendAscii (Report, "Out of memory allocating NVRAM data buffer\n");
    return;
  }

  ZeroMem (NameBuf, NameCap);
  ZeroMem (&Guid, sizeof (Guid));
  TotalVars    = 0;
  RedactedVars = 0;

  while (TotalVars < T2_SEP_DIAG_MAX_NVRAM_VARS) {
    UINTN   NameSize;
    UINTN   DataSize;
    UINT32  Attrs;

    NameSize = NameCap;
    Status   = gRT->GetNextVariableName (&NameSize, NameBuf, &Guid);
    if (Status == EFI_BUFFER_TOO_SMALL) {
      CHAR16  *NewNameBuf;
      UINTN   NewCap;

      if (NameSize <= NameCap || NameSize > 8192U) {
        T2BufAppendAscii (Report, "NVRAM enumeration stopped: unreasonable name size\n");
        break;
      }
      NewCap     = (NameSize + 1U) & ~(UINTN)1U;
      NewNameBuf = NULL;
      if (EFI_ERROR (gBS->AllocatePool (EfiBootServicesData, NewCap, (VOID **)&NewNameBuf))
          || NewNameBuf == NULL)
      {
        T2BufAppendAscii (Report, "NVRAM enumeration stopped: out of memory\n");
        break;
      }
      ZeroMem (NewNameBuf, NewCap);
      CopyMem (NewNameBuf, NameBuf, NameCap);
      gBS->FreePool (NameBuf);
      NameBuf  = NewNameBuf;
      NameCap  = NewCap;
      NameSize = NameCap;
      Status   = gRT->GetNextVariableName (&NameSize, NameBuf, &Guid);
    }

    if (Status == EFI_NOT_FOUND) {
      break;
    }
    if (EFI_ERROR (Status)) {
      T2BufAppendAscii (Report, "GetNextVariableName stopped: status=0x");
      T2BufAppendHex (Report, (UINT64)Status, 16);
      T2BufAppendChar (Report, '\n');
      break;
    }

    // Defensive NUL termination in case firmware omitted it.
    NameBuf[(NameCap / sizeof (CHAR16)) - 1U] = L'\0';
    ++TotalVars;

    {
      CONST CHAR8  *Label;
      BOOLEAN      ShouldRedact;

      ShouldRedact = T2SepDiagShouldRedactVar (NameBuf);
      Attrs        = 0;

      if (ShouldRedact) {
        // Probe length and attributes without copying sensitive payload bytes into RAM.
        DataSize = 0;
        Status   = gRT->GetVariable (NameBuf, &Guid, &Attrs, &DataSize, NULL);
        if (Status == EFI_BUFFER_TOO_SMALL) {
          Status = EFI_SUCCESS;
        }
      } else {
        DataSize = DataCap;
        Status   = gRT->GetVariable (NameBuf, &Guid, &Attrs, &DataSize, DataBuf);
        if (Status == EFI_BUFFER_TOO_SMALL && DataSize <= 65536U) {
          UINT8  *NewDataBuf;

          NewDataBuf = NULL;
          if (!EFI_ERROR (gBS->AllocatePool (EfiBootServicesData, DataSize, (VOID **)&NewDataBuf))
              && NewDataBuf != NULL)
          {
            T2SecureZeroMem (DataBuf, DataCap);
            gBS->FreePool (DataBuf);
            DataBuf = NewDataBuf;
            DataCap = DataSize;
            Status  = gRT->GetVariable (NameBuf, &Guid, &Attrs, &DataSize, DataBuf);
          }
        }
      }

      T2BufAppendGuid (Report, &Guid);
      Label = T2GuidLabel (&Guid);
      if (Label != NULL) {
        T2BufAppendAscii (Report, " (");
        T2BufAppendAscii (Report, Label);
        T2BufAppendChar (Report, ')');
      }
      T2BufAppendChar (Report, ':');
      T2BufAppendChar16AsAscii (Report, NameBuf);
      T2BufAppendAscii (Report, " [attr=0x");
      T2BufAppendHex (Report, Attrs, 2);
      T2BufAppendAscii (Report, " len=");
      T2BufAppendDec (Report, DataSize);
      T2BufAppendAscii (Report, "] = ");

      if (ShouldRedact) {
        ++RedactedVars;
        if (EFI_ERROR (Status)) {
          T2BufAppendAscii (Report, "[REDACTED, status=0x");
          T2BufAppendHex (Report, (UINT64)Status, 16);
          T2BufAppendAscii (Report, "]\n");
        } else {
          T2BufAppendAscii (Report, "[REDACTED ");
          T2BufAppendDec (Report, DataSize);
          T2BufAppendAscii (Report, " bytes]\n");
        }
      } else if (Status == EFI_BUFFER_TOO_SMALL) {
        T2BufAppendAscii (Report, "[skipped >64KB]\n");
      } else if (EFI_ERROR (Status)) {
        T2BufAppendAscii (Report, "[GetVariable status=0x");
        T2BufAppendHex (Report, (UINT64)Status, 16);
        T2BufAppendAscii (Report, "]\n");
      } else if (DataSize > 128U
                 && DataSize <= 4096U
                 && T2TrimmedPrintableAsciiLen (DataBuf, DataSize, TRUE) > 0)
      {
        UINTN  AsciiLen = T2TrimmedPrintableAsciiLen (DataBuf, DataSize, TRUE);
        UINTN  CharIdx;
        T2BufAppendAscii (Report, "(full ASCII, ");
        T2BufAppendDec (Report, AsciiLen);
        T2BufAppendAscii (Report, " bytes)\n    ");
        for (CharIdx = 0; CharIdx < AsciiLen; ++CharIdx) {
          CHAR8  Ch = (CHAR8)DataBuf[CharIdx];
          if (Ch == '\r') {
            continue;
          }
          T2BufAppendChar (Report, Ch);
          if (Ch == '\n' && (CharIdx + 1U) < AsciiLen) {
            T2BufAppendAscii (Report, "    ");
          }
        }
        T2BufAppendChar (Report, '\n');
      } else {
        UINTN  ShowLen  = (DataSize > 512U) ? 512U : DataSize;
        UINTN  AsciiLen = (DataSize <= 128U) ? T2TrimmedPrintableAsciiLen (DataBuf, DataSize, FALSE) : 0;
        T2BufAppendHexBytes (Report, DataBuf, ShowLen);
        if (DataSize > ShowLen) {
          T2BufAppendAscii (Report, " ...");
        }
        if (AsciiLen > 0) {
          UINTN  CharIdx;
          T2BufAppendAscii (Report, " \"");
          for (CharIdx = 0; CharIdx < AsciiLen; ++CharIdx) {
            T2BufAppendChar (Report, (CHAR8)DataBuf[CharIdx]);
          }
          T2BufAppendChar (Report, '"');
        }
        T2BufAppendChar (Report, '\n');
      }
    }
  }

  T2SecureZeroMem (DataBuf, DataCap);
  gBS->FreePool (NameBuf);
  gBS->FreePool (DataBuf);

  T2BufAppendAscii (Summary, "NVRAM: ");
  T2BufAppendDec (Summary, TotalVars);
  T2BufAppendAscii (Summary, " vars scanned (");
  T2BufAppendDec (Summary, RedactedVars);
  T2BufAppendAscii (Summary, " redacted)\n");
}

STATIC
VOID
T2FormatTwoDigits16 (
  OUT CHAR16  *Dest,
  IN  UINTN   Value
  )
{
  Dest[0] = (CHAR16)(L'0' + ((Value / 10U) % 10U));
  Dest[1] = (CHAR16)(L'0' + (Value % 10U));
}

STATIC
VOID
T2BuildReportFilename (
  OUT CHAR16  *FileName,
  IN  UINTN   MaxChars
  )
{
  STATIC CONST CHAR16  kFallback[] = L"T2SepDiag.txt";
  EFI_TIME             Now;
  EFI_STATUS           Status;
  UINTN                Idx;

  if (MaxChars < 32U) {
    if (MaxChars > 0) {
      FileName[0] = L'\0';
    }
    return;
  }

  ZeroMem (&Now, sizeof (Now));
  Status = EFI_UNSUPPORTED;
  if (gRT != NULL && gRT->GetTime != NULL) {
    Status = gRT->GetTime (&Now, NULL);
  }

  if (!EFI_ERROR (Status)
      && Now.Year >= 2000U && Now.Year <= 2099U
      && Now.Month >= 1U && Now.Month <= 12U
      && Now.Day >= 1U && Now.Day <= 31U
      && Now.Hour <= 23U && Now.Minute <= 59U && Now.Second <= 59U)
  {
    // "T2SepDiag-YYYYMMDD-HHMMSS.txt" (29 chars + NUL)
    STATIC CONST CHAR16  kPrefix[] = L"T2SepDiag-";
    STATIC CONST CHAR16  kSuffix[] = L".txt";
    UINTN                Pos       = 0;

    for (Idx = 0; kPrefix[Idx] != L'\0'; ++Idx) {
      FileName[Pos++] = kPrefix[Idx];
    }
    FileName[Pos++] = (CHAR16)(L'0' + ((Now.Year / 1000U) % 10U));
    FileName[Pos++] = (CHAR16)(L'0' + ((Now.Year / 100U) % 10U));
    FileName[Pos++] = (CHAR16)(L'0' + ((Now.Year / 10U) % 10U));
    FileName[Pos++] = (CHAR16)(L'0' + (Now.Year % 10U));
    T2FormatTwoDigits16 (&FileName[Pos], Now.Month);
    Pos += 2;
    T2FormatTwoDigits16 (&FileName[Pos], Now.Day);
    Pos += 2;
    FileName[Pos++] = L'-';
    T2FormatTwoDigits16 (&FileName[Pos], Now.Hour);
    Pos += 2;
    T2FormatTwoDigits16 (&FileName[Pos], Now.Minute);
    Pos += 2;
    T2FormatTwoDigits16 (&FileName[Pos], Now.Second);
    Pos += 2;
    for (Idx = 0; kSuffix[Idx] != L'\0'; ++Idx) {
      FileName[Pos++] = kSuffix[Idx];
    }
    FileName[Pos] = L'\0';
    return;
  }

  for (Idx = 0; kFallback[Idx] != L'\0'; ++Idx) {
    FileName[Idx] = kFallback[Idx];
  }
  FileName[Idx] = L'\0';
}

STATIC
BOOLEAN
T2PathExistsReadOnly (
  IN EFI_FILE_PROTOCOL  *Root,
  IN CONST CHAR16       *Path
  )
{
  CHAR16             PathBuf[64];
  UINTN              Idx;
  EFI_FILE_PROTOCOL  *Probe;
  EFI_STATUS         Status;

  if (Root == NULL || Root->Open == NULL || Path == NULL) {
    return FALSE;
  }

  for (Idx = 0; Idx + 1U < (sizeof (PathBuf) / sizeof (PathBuf[0])) && Path[Idx] != L'\0'; ++Idx) {
    PathBuf[Idx] = Path[Idx];
  }
  PathBuf[Idx] = L'\0';

  Probe  = NULL;
  Status = Root->Open (Root, &Probe, PathBuf, EFI_FILE_MODE_READ, 0);
  if (!EFI_ERROR (Status) && Probe != NULL) {
    if (Probe->Close != NULL) {
      Probe->Close (Probe);
    }
    return TRUE;
  }
  return FALSE;
}

STATIC
UINTN
T2ProbeEspPriority (
  IN EFI_HANDLE  FsHandle
  )
{
  EFI_STATUS                       Status;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  *Fs;
  EFI_FILE_PROTOCOL                *Root;
  UINTN                            Priority;

  if (FsHandle == NULL) {
    return 0;
  }

  Fs     = NULL;
  Status = gBS->HandleProtocol (FsHandle, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs);
  if (EFI_ERROR (Status) || Fs == NULL || Fs->OpenVolume == NULL) {
    return 0;
  }

  Root   = NULL;
  Status = Fs->OpenVolume (Fs, &Root);
  if (EFI_ERROR (Status) || Root == NULL) {
    return 0;
  }

  Priority = 0;
  if (T2PathExistsReadOnly (Root, L"EFI\\OC\\Tools\\T2SepDiag.efi")) {
    Priority = 3U;
  } else if (T2PathExistsReadOnly (Root, L"EFI\\OC\\OpenCore.efi")) {
    Priority = 2U;
  } else if (T2PathExistsReadOnly (Root, L"EFI")) {
    Priority = 1U;
  }

  if (Root->Close != NULL) {
    Root->Close (Root);
  }
  return Priority;
}

STATIC
EFI_STATUS
T2WriteReportToFsHandle (
  IN  EFI_HANDLE           FsHandle,
  IN  CONST T2_REPORT_BUF  *Report,
  OUT CHAR16               *SavedName,
  IN  UINTN                SavedNameMaxChars
  )
{
  EFI_STATUS                       Status;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  *Fs;
  EFI_FILE_PROTOCOL                *Root;
  EFI_FILE_PROTOCOL                *EfiDir;
  EFI_FILE_PROTOCOL                *Existing;
  EFI_FILE_PROTOCOL                *File;
  CHAR16                           DirName[4];
  UINTN                            Written;

  if (FsHandle == NULL || Report->Data == NULL) {
    return EFI_UNSUPPORTED;
  }

  Fs     = NULL;
  Status = gBS->HandleProtocol (FsHandle, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs);
  if (EFI_ERROR (Status) || Fs == NULL || Fs->OpenVolume == NULL) {
    return EFI_ERROR (Status) ? Status : EFI_UNSUPPORTED;
  }

  Root   = NULL;
  Status = Fs->OpenVolume (Fs, &Root);
  if (EFI_ERROR (Status) || Root == NULL) {
    return EFI_ERROR (Status) ? Status : EFI_DEVICE_ERROR;
  }

  DirName[0] = L'E';
  DirName[1] = L'F';
  DirName[2] = L'I';
  DirName[3] = L'\0';

  EfiDir = NULL;
  Status = Root->Open (
                   Root,
                   &EfiDir,
                   DirName,
                   EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE,
                   EFI_FILE_DIRECTORY
                   );
  if (EFI_ERROR (Status) || EfiDir == NULL) {
    Root->Close (Root);
    return EFI_ERROR (Status) ? Status : EFI_DEVICE_ERROR;
  }

  T2BuildReportFilename (SavedName, SavedNameMaxChars);

  // Remove any pre-existing file with the same name (e.g. fallback T2SepDiag.txt)
  // so shorter reports never leave trailing bytes from an older run.
  Existing = NULL;
  Status   = EfiDir->Open (
                       EfiDir,
                       &Existing,
                       SavedName,
                       EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE,
                       0
                       );
  if (!EFI_ERROR (Status) && Existing != NULL) {
    if (Existing->Delete != NULL) {
      (VOID)Existing->Delete (Existing);
    } else {
      Existing->Close (Existing);
    }
  }

  File   = NULL;
  Status = EfiDir->Open (
                     EfiDir,
                     &File,
                     SavedName,
                     EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE,
                     0
                     );
  if (EFI_ERROR (Status) || File == NULL) {
    EfiDir->Close (EfiDir);
    Root->Close (Root);
    return EFI_ERROR (Status) ? Status : EFI_DEVICE_ERROR;
  }

  Written = 0;
  Status  = EFI_SUCCESS;
  while (Written < Report->Size) {
    UINTN  Chunk = Report->Size - Written;
    Status = File->Write (File, &Chunk, (VOID *)(Report->Data + Written));
    if (EFI_ERROR (Status) || Chunk == 0) {
      if (!EFI_ERROR (Status)) {
        Status = EFI_DEVICE_ERROR;
      }
      break;
    }
    Written += Chunk;
  }

  if (!EFI_ERROR (Status) && File->Flush != NULL) {
    (VOID)File->Flush (File);
  }

  File->Close (File);
  EfiDir->Close (EfiDir);
  Root->Close (Root);
  return Status;
}

STATIC
EFI_STATUS
T2WriteReportToEsp (
  IN  EFI_HANDLE           DeviceHandle,
  IN  CONST T2_REPORT_BUF  *Report,
  OUT CHAR16               *SavedName,
  IN  UINTN                SavedNameMaxChars
  )
{
  EFI_STATUS  DirectStatus;
  EFI_STATUS  Status;
  EFI_STATUS  LastStatus;
  UINTN       HandleCount;
  EFI_HANDLE  *Handles;
  UINTN       TargetPrio;
  UINTN       Idx;

  if (Report->Data == NULL) {
    return EFI_UNSUPPORTED;
  }

  DirectStatus = EFI_UNSUPPORTED;
  if (DeviceHandle != NULL) {
    DirectStatus = T2WriteReportToFsHandle (DeviceHandle, Report, SavedName, SavedNameMaxChars);
    if (!EFI_ERROR (DirectStatus)) {
      return EFI_SUCCESS;
    }
  }

  // OpenCore Misc -> Tools with RealPath = false loads tools from memory, so
  // LoadedImage->DeviceHandle has no SimpleFileSystem protocol. Fall back to
  // scanning mounted ESPs, preferring the volume containing T2SepDiag.efi.
  if (gBS->LocateHandleBuffer == NULL || gBS->FreePool == NULL) {
    return DirectStatus;
  }

  HandleCount = 0;
  Handles     = NULL;
  Status      = gBS->LocateHandleBuffer (
                       ByProtocol,
                       &gEfiSimpleFileSystemProtocolGuid,
                       NULL,
                       &HandleCount,
                       &Handles
                       );
  if (EFI_ERROR (Status) || Handles == NULL || HandleCount == 0) {
    if (Handles != NULL) {
      gBS->FreePool (Handles);
    }
    return DirectStatus;
  }

  LastStatus = DirectStatus;
  for (TargetPrio = 3U; TargetPrio >= 1U; --TargetPrio) {
    for (Idx = 0; Idx < HandleCount; ++Idx) {
      if (Handles[Idx] == DeviceHandle) {
        continue;
      }
      if (T2ProbeEspPriority (Handles[Idx]) != TargetPrio) {
        continue;
      }
      Status = T2WriteReportToFsHandle (Handles[Idx], Report, SavedName, SavedNameMaxChars);
      if (!EFI_ERROR (Status)) {
        gBS->FreePool (Handles);
        return EFI_SUCCESS;
      }
      LastStatus = Status;
    }
  }

  gBS->FreePool (Handles);
  return LastStatus;
}

STATIC
VOID
T2WaitForAnyKey (
  IN BOOLEAN  Verbose
  )
{
  EFI_INPUT_KEY  Key;
  UINTN          EventIndex;

  if (gST == NULL || gST->ConIn == NULL) {
    return;
  }

  T2ConPrintAscii (Verbose, "\nPress any key to return to OpenCore...\n");
  if (gST->ConIn->Reset != NULL) {
    (VOID)gST->ConIn->Reset (gST->ConIn, FALSE);
  }
  if (gBS->WaitForEvent != NULL && gST->ConIn->WaitForKey != NULL) {
    EventIndex = 0;
    (VOID)gBS->WaitForEvent (1, &gST->ConIn->WaitForKey, &EventIndex);
  }
  if (gST->ConIn->ReadKeyStroke != NULL) {
    (VOID)gST->ConIn->ReadKeyStroke (gST->ConIn, &Key);
  }
}

EFI_STATUS
EFIAPI
T2SepDiagEntryPoint (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS                 Status;
  EFI_LOADED_IMAGE_PROTOCOL  *LoadedImage;
  T2_SEP_DIAG_CONFIG         Config;
  CHAR8                      *ReportMem;
  CHAR8                      *SummaryMem;
  T2_REPORT_BUF              Report;
  T2_REPORT_BUF              Summary;
  EFI_PCI_IO_PROTOCOL        *SepmPciIo;
  CHAR16                     SavedName[40];

  (VOID)SystemTable;

  if (gBS == NULL || gRT == NULL) {
    return EFI_UNSUPPORTED;
  }

  // Strictly gate to Apple T2 (Gibraltar) hardware at runtime.
  if (!T2IsGibraltarPlatform ()) {
    DEBUG ((DEBUG_INFO, "T2SepDiag: Non-T2 platform detected, exiting\n"));
    T2ConPrintAscii (FALSE, "T2SepDiag: Non-T2 platform detected, exiting.\n");
    return EFI_UNSUPPORTED;
  }

  LoadedImage = NULL;
  Status      = gBS->HandleProtocol (
                       ImageHandle,
                       &gEfiLoadedImageProtocolGuid,
                       (VOID **)&LoadedImage
                       );
  if (!EFI_ERROR (Status) && LoadedImage != NULL) {
    T2SepDiagParseLoadOptions (
      (CONST CHAR16 *)LoadedImage->LoadOptions,
      LoadedImage->LoadOptionsSize,
      &Config
      );
  } else {
    T2SepDiagParseLoadOptions (NULL, 0, &Config);
  }

  if (Config.DryRun) {
    T2ConPrintAscii (Config.Verbose, "T2SepDiag: Gibraltar T2 detected (dry-run, no hardware accessed).\n");
    return EFI_SUCCESS;
  }

  if (gBS->AllocatePool == NULL || gBS->FreePool == NULL) {
    return EFI_UNSUPPORTED;
  }

  ReportMem = NULL;
  Status    = gBS->AllocatePool (
                     EfiBootServicesData,
                     T2_SEP_DIAG_REPORT_CAPACITY + T2_SEP_DIAG_SUMMARY_CAPACITY,
                     (VOID **)&ReportMem
                     );
  if (EFI_ERROR (Status) || ReportMem == NULL) {
    T2ConPrintAscii (Config.Verbose, "T2SepDiag: Out of memory.\n");
    return EFI_OUT_OF_RESOURCES;
  }

  SummaryMem = ReportMem + T2_SEP_DIAG_REPORT_CAPACITY;
  T2BufInit (&Report, ReportMem, T2_SEP_DIAG_REPORT_CAPACITY);
  T2BufInit (&Summary, SummaryMem, T2_SEP_DIAG_SUMMARY_CAPACITY);

  T2BufAppendAscii (&Report, "T2SepDiag v0.1.4 - Apple T2 (Gibraltar) UEFI Diagnostic Report\n");
  T2BufAppendAscii (&Report, "Mode: ");
  if (Config.ActionMask == 0) {
    T2BufAppendAscii (&Report, "READ-ONLY\n");
  } else {
    T2BufAppendAscii (&Report, "EXPERIMENTAL");
    if ((Config.ActionMask & T2_SEP_ACTION_COMMIT_MACBOOT) != 0) {
      T2BufAppendAscii (&Report, " --commit-macboot");
    }
    if ((Config.ActionMask & T2_SEP_ACTION_FLR) != 0) {
      T2BufAppendAscii (&Report, " --flr-sep");
    }
    if ((Config.ActionMask & T2_SEP_ACTION_REARM) != 0) {
      T2BufAppendAscii (&Report, " --rearm-sep");
    }
    if ((Config.ActionMask & T2_SEP_ACTION_DRAIN) != 0) {
      T2BufAppendAscii (&Report, " --drain-sep");
    }
    if ((Config.ActionMask & T2_SEP_ACTION_PING) != 0) {
      T2BufAppendAscii (&Report, " --ping-sep");
    }
    if ((Config.ActionMask & T2_SEP_ACTION_PROBE_EP7) != 0) {
      T2BufAppendAscii (&Report, " --probe-ep7");
    }
    T2BufAppendChar (&Report, '\n');
  }

  T2BufAppendAscii (&Summary, "T2SepDiag v0.1.4 (Gibraltar T2)\n");
  T2BufAppendAscii (&Summary, (Config.ActionMask == 0) ? "Mode: READ-ONLY\n" : "Mode: EXPERIMENTAL SEP PROBE/RECOVERY\n");

  SepmPciIo = NULL;
  T2DumpSystemAndConfigTables (&Report);
  T2DumpRtcAndSmc (&Report, &Summary);
  T2DumpApplePciAndSepm (Config.ActionMask, &SepmPciIo, &Report, &Summary);
  T2DumpAppleProtocols (SepmPciIo, &Report, &Summary);
  T2DumpAppleDebugLog (&Report, &Summary);
  T2DumpNvramAllGuids (&Report, &Summary);

  if (Report.Truncated) {
    T2BufAppendAscii (&Summary, "NOTE: Report reached 512KB cap and was truncated.\n");
  }

  if (!Config.NoFile) {
    ZeroMem (SavedName, sizeof (SavedName));
    Status = T2WriteReportToEsp (
               (LoadedImage != NULL) ? LoadedImage->DeviceHandle : NULL,
               &Report,
               SavedName,
               sizeof (SavedName) / sizeof (SavedName[0])
               );
    if (!EFI_ERROR (Status)) {
      T2BufAppendAscii (&Summary, "Saved: \\EFI\\");
      T2BufAppendChar16AsAscii (&Summary, SavedName);
      T2BufAppendAscii (&Summary, " (");
      T2BufAppendDec (&Summary, Report.Size);
      T2BufAppendAscii (&Summary, " bytes)\n");
    } else {
      T2BufAppendAscii (&Summary, "ESP write skipped/failed (status=0x");
      T2BufAppendHex (&Summary, (UINT64)Status, 16);
      T2BufAppendAscii (&Summary, ")\n");
    }
  } else {
    T2BufAppendAscii (&Summary, "File write disabled (--no-file).\n");
  }

  if (Config.Verbose) {
    T2ConPrintAscii (TRUE, Report.Data);
    T2ConPrintAscii (TRUE, "\n");
  }
  T2ConPrintAscii (Config.Verbose, Summary.Data);

  gBS->FreePool (ReportMem);

  if (!Config.NoPause) {
    T2WaitForAnyKey (Config.Verbose);
  }

  return EFI_SUCCESS;
}
