// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Daniel Cook (cook0001) and T2-Drivers contributors. All Rights Reserved.

#include "T2MacBoot.h"

STATIC EFI_GUID  mT2MacBootProtocolGuid        = T2_MAC_BOOT_PROTOCOL_GUID;
STATIC EFI_GUID  mAppleSystemInfoProtocolGuid  = APPLE_T2_SYSTEM_INFO_PROTOCOL_GUID;
STATIC EFI_GUID  mAppleSmcIoProtocolGuid       = APPLE_T2_SMC_IO_PROTOCOL_GUID;
STATIC EFI_GUID  mAppleDebugLogProtocolGuid    = APPLE_T2_DEBUG_LOG_PROTOCOL_GUID;
STATIC EFI_GUID  mAppleApfsContainerInfoGuid   = APPLE_T2_APFS_CONTAINER_INFO_GUID;
STATIC EFI_GUID  mAppleApfsVolumeInfoGuid      = APPLE_T2_APFS_VOLUME_INFO_GUID;
STATIC CONST EFI_GUID  mAppleLocalRecoveryUuid = APPLE_T2_LOCAL_RECOVERY_UUID;

STATIC EFI_IMAGE_START     mOrigStartImage        = NULL;
STATIC EFI_EVENT           mExitBootServicesEvent = NULL;
STATIC T2_MAC_BOOT_CONFIG  mConfig                = { FALSE, FALSE, FALSE };
STATIC BOOLEAN             mBootServicesExited    = FALSE;
STATIC BOOLEAN             mInStartImageHook      = FALSE;

STATIC CONST CHAR8  mHexDigits[] = "0123456789ABCDEF";

#ifdef T2_HOST_TEST
VOID
T2MacBootResetDriverStateForTest (
  VOID
  )
{
  mOrigStartImage        = NULL;
  mExitBootServicesEvent = NULL;
  mConfig.FloorOnly      = FALSE;
  mConfig.DryRun         = FALSE;
  mConfig.Verbose        = FALSE;
  mBootServicesExited    = FALSE;
  mInStartImageHook      = FALSE;
}
#endif

STATIC
VOID
T2LogTrace (
  IN CONST CHAR8  *Message
  )
{
  EFI_STATUS                   Status;
  APPLE_T2_DEBUG_LOG_PROTOCOL  *DebugLog;

  if (!mConfig.Verbose || gBS == NULL || Message == NULL) {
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
T2LogCommitResult (
  IN BOOLEAN  UsedFloor,
  IN UINT8    QueryEfms,
  IN BOOLEAN  RanQuery,
  IN UINT8    CommitEfms,
  IN BOOLEAN  HasBbifBefore,
  IN UINT8    BbifBefore,
  IN BOOLEAN  HasBbifAfter,
  IN UINT8    BbifAfter
  )
{
  CHAR8  Buf[96];
  UINTN  Pos;

  if (!mConfig.Verbose) {
    return;
  }

  Pos = 0;
  {
    STATIC CONST CHAR8  kPrefix[] = "T2MB: commit(";
    UINTN               Idx;
    for (Idx = 0; kPrefix[Idx] != '\0'; ++Idx) {
      Buf[Pos++] = kPrefix[Idx];
    }
  }
  {
    CONST CHAR8  *Mode = UsedFloor ? "floor" : "disk";
    UINTN        Idx;
    for (Idx = 0; Mode[Idx] != '\0'; ++Idx) {
      Buf[Pos++] = Mode[Idx];
    }
  }
  if (RanQuery) {
    STATIC CONST CHAR8  kQ[] = ") q=0x";
    UINTN               Idx;
    for (Idx = 0; kQ[Idx] != '\0'; ++Idx) {
      Buf[Pos++] = kQ[Idx];
    }
    Buf[Pos++] = mHexDigits[(QueryEfms >> 4) & 0x0FU];
    Buf[Pos++] = mHexDigits[QueryEfms & 0x0FU];
  } else {
    Buf[Pos++] = ')';
  }
  {
    STATIC CONST CHAR8  kC[] = " efms=0x";
    UINTN               Idx;
    for (Idx = 0; kC[Idx] != '\0'; ++Idx) {
      Buf[Pos++] = kC[Idx];
    }
    Buf[Pos++] = mHexDigits[(CommitEfms >> 4) & 0x0FU];
    Buf[Pos++] = mHexDigits[CommitEfms & 0x0FU];
  }
  if (HasBbifBefore && HasBbifAfter) {
    STATIC CONST CHAR8  kB[] = " bbif=0x";
    UINTN               Idx;
    for (Idx = 0; kB[Idx] != '\0'; ++Idx) {
      Buf[Pos++] = kB[Idx];
    }
    Buf[Pos++] = mHexDigits[(BbifBefore >> 4) & 0x0FU];
    Buf[Pos++] = mHexDigits[BbifBefore & 0x0FU];
    Buf[Pos++] = '-';
    Buf[Pos++] = '>';
    Buf[Pos++] = '0';
    Buf[Pos++] = 'x';
    Buf[Pos++] = mHexDigits[(BbifAfter >> 4) & 0x0FU];
    Buf[Pos++] = mHexDigits[BbifAfter & 0x0FU];
  }
  Buf[Pos++] = '\n';
  Buf[Pos]   = '\0';

  T2LogTrace (Buf);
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

VOID
T2MacBootParseLoadOptions (
  IN  CONST CHAR16        *Options OPTIONAL,
  IN  UINTN               OptionsSizeBytes,
  OUT T2_MAC_BOOT_CONFIG  *Config
  )
{
  UINTN  MaxChars;
  UINTN  Pos;
  UINTN  Start;
  UINTN  Len;

  Config->FloorOnly = FALSE;
  Config->DryRun    = FALSE;
  Config->Verbose   = FALSE;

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

    if (T2TokenEqualsAscii (&Options[Start], Len, "--floor-only")) {
      Config->FloorOnly = TRUE;
    } else if (T2TokenEqualsAscii (&Options[Start], Len, "--dry-run")) {
      Config->DryRun = TRUE;
    } else if (T2TokenEqualsAscii (&Options[Start], Len, "--verbose")
               || T2TokenEqualsAscii (&Options[Start], Len, "-v"))
    {
      Config->Verbose = TRUE;
    }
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
EFI_TPL
T2GetCurrentTpl (
  VOID
  )
{
  EFI_TPL  CurrentTpl;

  CurrentTpl = gBS->RaiseTPL (TPL_HIGH_LEVEL);
  gBS->RestoreTPL (CurrentTpl);
  return CurrentTpl;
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
BOOLEAN
T2HexNibble (
  IN  CHAR16  Ch,
  OUT UINT8   *Out
  )
{
  if (Ch >= L'0' && Ch <= L'9') {
    *Out = (UINT8)(Ch - L'0');
    return TRUE;
  }
  if (Ch >= L'a' && Ch <= L'f') {
    *Out = (UINT8)(10U + (UINT8)(Ch - L'a'));
    return TRUE;
  }
  if (Ch >= L'A' && Ch <= L'F') {
    *Out = (UINT8)(10U + (UINT8)(Ch - L'A'));
    return TRUE;
  }
  return FALSE;
}

STATIC
BOOLEAN
T2ParseHexValue (
  IN  CONST CHAR16  *Chars,
  IN  UINTN         Digits,
  OUT UINT32        *OutValue
  )
{
  UINTN   Idx;
  UINT32  Acc;

  Acc = 0;
  for (Idx = 0; Idx < Digits; ++Idx) {
    UINT8  Nibble;
    if (!T2HexNibble (Chars[Idx], &Nibble)) {
      return FALSE;
    }
    Acc = (Acc << 4) | (UINT32)Nibble;
  }

  *OutValue = Acc;
  return TRUE;
}

STATIC
BOOLEAN
T2ParseLeadingPathUuid (
  IN  CONST CHAR16  *Path,
  OUT EFI_GUID      *OutGuid
  )
{
  CONST CHAR16  *Str;
  UINTN         Len;
  UINT32        Val;
  UINTN         Idx;

  ZeroMem (OutGuid, sizeof (*OutGuid));
  if (Path == NULL) {
    return FALSE;
  }

  Str = Path;
  while (Str[0] == L'\\') {
    ++Str;
  }

  // Expect "XXXXXXXX-XXXX-XXXX-XXXX-XXXXXXXXXXXX\" (36 chars + path separator).
  for (Len = 0; Len < 37U; ++Len) {
    if (Str[Len] == L'\0') {
      return FALSE;
    }
  }
  if (Str[8] != L'-' || Str[13] != L'-' || Str[18] != L'-' || Str[23] != L'-' || Str[36] != L'\\') {
    return FALSE;
  }

  if (!T2ParseHexValue (&Str[0], 8U, &OutGuid->Data1)) {
    return FALSE;
  }
  if (!T2ParseHexValue (&Str[9], 4U, &Val)) {
    return FALSE;
  }
  OutGuid->Data2 = (UINT16)Val;

  if (!T2ParseHexValue (&Str[14], 4U, &Val)) {
    return FALSE;
  }
  OutGuid->Data3 = (UINT16)Val;

  if (!T2ParseHexValue (&Str[19], 2U, &Val)) {
    return FALSE;
  }
  OutGuid->Data4[0] = (UINT8)Val;

  if (!T2ParseHexValue (&Str[21], 2U, &Val)) {
    return FALSE;
  }
  OutGuid->Data4[1] = (UINT8)Val;

  for (Idx = 0; Idx < 6U; ++Idx) {
    if (!T2ParseHexValue (&Str[24U + Idx * 2U], 2U, &Val)) {
      return FALSE;
    }
    OutGuid->Data4[2U + Idx] = (UINT8)Val;
  }

  return TRUE;
}

STATIC
BOOLEAN
T2ExtractFilePath (
  IN  CONST EFI_DEVICE_PATH_PROTOCOL  *FilePath,
  OUT CHAR16                          *OutPath,
  IN  UINTN                           OutMaxChars
  )
{
  CONST EFI_DEVICE_PATH_PROTOCOL  *Node;
  UINTN                           NodeCount;
  UINTN                           OutLen;
  BOOLEAN                         FoundEnd;

  if (FilePath == NULL || OutPath == NULL || OutMaxChars < 2U) {
    return FALSE;
  }

  Node     = FilePath;
  OutLen   = 0;
  FoundEnd = FALSE;
  for (NodeCount = 0; NodeCount < T2_MAC_BOOT_MAX_DP_NODES; ++NodeCount) {
    UINTN  NodeLen;

    if (Node->Type == END_DEVICE_PATH_TYPE) {
      FoundEnd = TRUE;
      break;
    }

    NodeLen = (UINTN)Node->Length[0] | ((UINTN)Node->Length[1] << 8);
    if (NodeLen < sizeof (EFI_DEVICE_PATH_PROTOCOL)) {
      return FALSE;
    }

    if (Node->Type == MEDIA_DEVICE_PATH && Node->SubType == MEDIA_FILEPATH_DP) {
      CONST UINT8  *Payload;
      UINTN        MaxNodeChars;
      UINTN        Idx;
      BOOLEAN      FirstChar;

      Payload      = ((CONST UINT8 *)Node) + sizeof (EFI_DEVICE_PATH_PROTOCOL);
      MaxNodeChars = (NodeLen - sizeof (EFI_DEVICE_PATH_PROTOCOL)) / sizeof (CHAR16);
      FirstChar    = TRUE;

      for (Idx = 0; Idx < MaxNodeChars; ++Idx) {
        CHAR16  Ch;

        CopyMem (&Ch, Payload + Idx * sizeof (CHAR16), sizeof (CHAR16));
        if (Ch == L'\0') {
          break;
        }
        if (Ch == L'/') {
          Ch = L'\\';
        }

        if (FirstChar && OutLen > 0) {
          if (OutPath[OutLen - 1U] != L'\\' && Ch != L'\\') {
            if (OutLen + 1U >= OutMaxChars) {
              return FALSE;
            }
            OutPath[OutLen++] = L'\\';
          } else if (OutPath[OutLen - 1U] == L'\\' && Ch == L'\\') {
            FirstChar = FALSE;
            continue;
          }
        }
        FirstChar = FALSE;

        if (OutLen + 1U >= OutMaxChars) {
          return FALSE;
        }
        OutPath[OutLen++] = Ch;
      }
    }

    Node = (CONST EFI_DEVICE_PATH_PROTOCOL *)(((CONST UINT8 *)Node) + NodeLen);
  }

  OutPath[OutLen] = L'\0';
  return FoundEnd && OutLen > 0;
}

STATIC
BOOLEAN
T2IsBootEfiPath (
  IN  CONST CHAR16  *Path,
  OUT UINTN         *OutDirEnd
  )
{
  UINTN    Len;
  UINTN    LastSlash;
  BOOLEAN  HasSlash;
  UINTN    BaseStart;

  *OutDirEnd = 0;
  if (Path == NULL || Path[0] == L'\0') {
    return FALSE;
  }

  Len       = 0;
  LastSlash = 0;
  HasSlash  = FALSE;
  while (Path[Len] != L'\0') {
    if (Path[Len] == L'\\') {
      LastSlash = Len;
      HasSlash  = TRUE;
    }
    ++Len;
  }

  BaseStart = HasSlash ? (LastSlash + 1U) : 0U;
  if (!T2TokenEqualsAscii (&Path[BaseStart], Len - BaseStart, "boot.efi")) {
    return FALSE;
  }

  *OutDirEnd = BaseStart;
  return TRUE;
}

STATIC
BOOLEAN
T2ReadApfsContainerInfo (
  IN  EFI_FILE_PROTOCOL             *Root,
  OUT APPLE_T2_APFS_CONTAINER_INFO  *OutInfo
  )
{
  EFI_STATUS  Status;
  UINTN       Size;
  VOID        *Buf;

  ZeroMem (OutInfo, sizeof (*OutInfo));
  if (Root == NULL || Root->GetInfo == NULL || gBS->AllocatePool == NULL || gBS->FreePool == NULL) {
    return FALSE;
  }

  Size   = 0;
  Status = Root->GetInfo (Root, &mAppleApfsContainerInfoGuid, &Size, NULL);
  if (Status != EFI_BUFFER_TOO_SMALL || Size < sizeof (*OutInfo) || Size > 4096U) {
    return FALSE;
  }

  Buf    = NULL;
  Status = gBS->AllocatePool (EfiBootServicesData, Size, &Buf);
  if (EFI_ERROR (Status) || Buf == NULL) {
    return FALSE;
  }

  Status = Root->GetInfo (Root, &mAppleApfsContainerInfoGuid, &Size, Buf);
  if (EFI_ERROR (Status) || Size < sizeof (*OutInfo)) {
    gBS->FreePool (Buf);
    return FALSE;
  }

  CopyMem (OutInfo, Buf, sizeof (*OutInfo));
  gBS->FreePool (Buf);
  return TRUE;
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
T2ResolveApfsVolumeGroup (
  IN     CONST EFI_GUID  *ContainerUuid,
  IN     CONST EFI_GUID  *TargetUuid,
  IN OUT EFI_GUID        *EfmuGuid,
  IN OUT EFI_GUID        *EfroGuid
  )
{
  EFI_STATUS  Status;
  UINTN       HandleCount;
  EFI_HANDLE  *Handles;
  UINTN       Idx;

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

  // Matches J137 BdsDxe 0x1c870..0x1c9a0 and 0x1d6f9..0x1d748: locate the
  // System (Role == 1) volume in the same APFS container matching TargetUuid.
  for (Idx = 0; Idx < HandleCount; ++Idx) {
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  *Fs;
    EFI_FILE_PROTOCOL                *Root;
    APPLE_T2_APFS_CONTAINER_INFO     PeerContainer;
    APPLE_T2_APFS_VOLUME_INFO        PeerVol;
    BOOLEAN                          PeerHasV2;
    BOOLEAN                          Matched;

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

    Matched = FALSE;
    if (T2ReadApfsContainerInfo (Root, &PeerContainer)
        && CompareGuid (&PeerContainer.Uuid, ContainerUuid)
        && T2ReadApfsVolumeInfo (Root, &PeerVol, &PeerHasV2))
    {
      if (PeerHasV2) {
        if (PeerVol.Role == APPLE_T2_APFS_VOLUME_ROLE_SYSTEM
            && (CompareGuid (&PeerVol.VolumeGroupUuid, TargetUuid)
                || CompareGuid (&PeerVol.Uuid, TargetUuid)))
        {
          *EfmuGuid = PeerVol.Uuid;
          *EfroGuid = PeerVol.VolumeGroupUuid;
          Matched   = TRUE;
        }
      } else if (CompareGuid (&PeerVol.Uuid, TargetUuid)) {
        *EfmuGuid = PeerVol.Uuid;
        Matched   = TRUE;
      }
    }

    if (Root->Close != NULL) {
      Root->Close (Root);
    }
    if (Matched) {
      break;
    }
  }

  gBS->FreePool (Handles);
}

STATIC
BOOLEAN
T2ReadAdjacentBridgeVersion (
  IN     EFI_FILE_PROTOCOL  *Root,
  IN OUT CHAR16             *PathBuf,
  IN     UINTN              DirEnd,
  OUT    UINT8              OutEfmv[APPLE_SMC_BRIDGE_VERSION_SIZE]
  )
{
  STATIC CONST CHAR16  kBridgeVersionName[] = L"BridgeVersion.bin";
  UINTN                NameChars;
  UINTN                Idx;
  EFI_FILE_PROTOCOL    *File;
  EFI_STATUS           Status;
  UINTN                TotalRead;

  ZeroMem (OutEfmv, APPLE_SMC_BRIDGE_VERSION_SIZE);
  if (Root == NULL || Root->Open == NULL) {
    return FALSE;
  }

  NameChars = (sizeof (kBridgeVersionName) / sizeof (kBridgeVersionName[0])) - 1U;
  if (DirEnd + NameChars + 1U > T2_MAC_BOOT_MAX_PATH_CHARS) {
    return FALSE;
  }

  for (Idx = 0; Idx <= NameChars; ++Idx) {
    PathBuf[DirEnd + Idx] = kBridgeVersionName[Idx];
  }

  File   = NULL;
  Status = Root->Open (Root, &File, PathBuf, EFI_FILE_MODE_READ, 0);
  if (EFI_ERROR (Status) || File == NULL) {
    return FALSE;
  }

  TotalRead = 0;
  if (File->Read != NULL) {
    while (TotalRead < APPLE_SMC_BRIDGE_VERSION_SIZE) {
      UINTN  Expected = APPLE_SMC_BRIDGE_VERSION_SIZE - TotalRead;
      UINTN  Chunk    = Expected;
      Status = File->Read (File, &Chunk, &OutEfmv[TotalRead]);
      if (EFI_ERROR (Status) || Chunk == 0) {
        break;
      }
      if (Chunk > Expected) {
        Status = EFI_DEVICE_ERROR;
        break;
      }
      TotalRead += Chunk;
    }
  }

  if (File->Close != NULL) {
    File->Close (File);
  }

  return (!EFI_ERROR (Status) && TotalRead == APPLE_SMC_BRIDGE_VERSION_SIZE);
}

STATIC
EFI_STATUS
T2RunSmcMacBootHandshake (
  IN  APPLE_T2_SMC_IO_PROTOCOL  *SmcIo,
  IN  CONST UINT8               EfmuBe[APPLE_SMC_MACBOOT_UUID_SIZE],
  IN  CONST UINT8               EfroBe[APPLE_SMC_MACBOOT_UUID_SIZE],
  IN  CONST UINT8               Efmv[APPLE_SMC_BRIDGE_VERSION_SIZE],
  IN  UINT8                     EfbsCmd,
  OUT UINT8                     *OutEfms
  )
{
  EFI_STATUS  Status;
  UINT8       CurEfbs;
  UINT8       ByteVal;
  UINT8       EfmsVal;
  UINTN       Tick;

  *OutEfms = APPLE_SMC_EFMS_NOT_READY;

  Status = SmcIo->SmcWriteValue (SmcIo, APPLE_SMC_KEY_EFMU, APPLE_SMC_MACBOOT_UUID_SIZE, EfmuBe);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  // Matches J137 BdsDxe 0x1d241: EFRO write failure is non-fatal.
  (VOID)SmcIo->SmcWriteValue (SmcIo, APPLE_SMC_KEY_EFRO, APPLE_SMC_MACBOOT_UUID_SIZE, EfroBe);

  Status = SmcIo->SmcWriteValue (SmcIo, APPLE_SMC_KEY_EFMV, APPLE_SMC_BRIDGE_VERSION_SIZE, Efmv);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  // Guarantee a state transition on EFBS so bridgeOS multiboot wakes on the notification.
  CurEfbs = 0;
  if (!EFI_ERROR (SmcIo->SmcReadValue (SmcIo, APPLE_SMC_KEY_EFBS, 1U, &CurEfbs)) && CurEfbs == EfbsCmd) {
    ByteVal = APPLE_SMC_EFBS_BOOTER_OTHER;
    (VOID)SmcIo->SmcWriteValue (SmcIo, APPLE_SMC_KEY_EFBS, 1U, &ByteVal);
  }

  // multiboot ignores EFBS=0x10/0x11 unless EFMS is cleared to 0 beforehand.
  ByteVal = APPLE_SMC_EFMS_NOT_READY;
  Status  = SmcIo->SmcWriteValue (SmcIo, APPLE_SMC_KEY_EFMS, 1U, &ByteVal);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = SmcIo->SmcWriteValue (SmcIo, APPLE_SMC_KEY_EFBS, 1U, &EfbsCmd);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  EfmsVal = APPLE_SMC_EFMS_NOT_READY;
  for (Tick = 0; Tick < APPLE_T2_MACBOOT_POLL_MAX_MS; ++Tick) {
    Status = SmcIo->SmcReadValue (SmcIo, APPLE_SMC_KEY_EFMS, 1U, &EfmsVal);
    if (EFI_ERROR (Status)) {
      return Status;
    }
    if (EfmsVal != APPLE_SMC_EFMS_NOT_READY) {
      *OutEfms = EfmsVal;
      return EFI_SUCCESS;
    }
    if (gBS->Stall != NULL) {
      gBS->Stall (APPLE_T2_MACBOOT_POLL_STALL_US);
    }
  }

  return EFI_TIMEOUT;
}

STATIC
VOID
T2MaybeCommitMacBootForImage (
  IN EFI_HANDLE  ImageHandle
  )
{
  STATIC CONST UINT8               kFloorBridgeVersion[APPLE_SMC_BRIDGE_VERSION_SIZE] = APPLE_T2_BRIDGE_VERSION_FLOOR_INIT;
  EFI_STATUS                       Status;
  EFI_LOADED_IMAGE_PROTOCOL        *LoadedImage;
  CHAR16                           PathBuf[T2_MAC_BOOT_MAX_PATH_CHARS];
  UINTN                            DirEnd;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  *Fs;
  EFI_FILE_PROTOCOL                *Root;
  APPLE_T2_APFS_VOLUME_INFO        VolInfo;
  APPLE_T2_APFS_CONTAINER_INFO     ContainerInfo;
  BOOLEAN                          IsApfs;
  BOOLEAN                          HasV2;
  BOOLEAN                          HasPathUuid;
  BOOLEAN                          HasDiskBridgeVersion;
  EFI_GUID                         PathUuid;
  EFI_GUID                         EfmuGuid;
  EFI_GUID                         EfroGuid;
  UINT8                            DiskEfmv[APPLE_SMC_BRIDGE_VERSION_SIZE];
  UINT8                            EfmuBe[APPLE_SMC_MACBOOT_UUID_SIZE];
  UINT8                            EfroBe[APPLE_SMC_MACBOOT_UUID_SIZE];
  APPLE_T2_SMC_IO_PROTOCOL         *SmcIo;
  CONST UINT8                      *CommitEfmv;
  BOOLEAN                          UsedFloor;
  BOOLEAN                          RanQuery;
  UINT8                            QueryEfms;
  UINT8                            CommitEfms;
  UINT8                            BbifBefore;
  UINT8                            BbifAfter;
  BOOLEAN                          HasBbifBefore;
  BOOLEAN                          HasBbifAfter;
  UINT8                            BooterByte;

  if (ImageHandle == NULL || gBS->HandleProtocol == NULL) {
    return;
  }

  LoadedImage = NULL;
  Status      = gBS->HandleProtocol (ImageHandle, &gEfiLoadedImageProtocolGuid, (VOID **)&LoadedImage);
  if (EFI_ERROR (Status)
      || LoadedImage == NULL
      || LoadedImage->DeviceHandle == NULL
      || LoadedImage->FilePath == NULL)
  {
    return;
  }

  if (!T2ExtractFilePath (LoadedImage->FilePath, PathBuf, T2_MAC_BOOT_MAX_PATH_CHARS)) {
    return;
  }
  if (!T2IsBootEfiPath (PathBuf, &DirEnd)) {
    return;
  }

  Fs     = NULL;
  Status = gBS->HandleProtocol (LoadedImage->DeviceHandle, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs);
  if (EFI_ERROR (Status) || Fs == NULL || Fs->OpenVolume == NULL) {
    return;
  }

  Root   = NULL;
  Status = Fs->OpenVolume (Fs, &Root);
  if (EFI_ERROR (Status) || Root == NULL) {
    return;
  }

  HasPathUuid = T2ParseLeadingPathUuid (PathBuf, &PathUuid);
  IsApfs      = T2ReadApfsVolumeInfo (Root, &VolInfo, &HasV2);

  // Non-APFS volumes (such as HFS+ Recovery DMGs) must carry an adjacent 32-byte
  // BridgeVersion.bin so unrelated FAT32 boot.efi images are never treated as macOS.
  HasDiskBridgeVersion = FALSE;
  if (!IsApfs || !mConfig.FloorOnly) {
    HasDiskBridgeVersion = T2ReadAdjacentBridgeVersion (Root, PathBuf, DirEnd, DiskEfmv);
  }
  if (!IsApfs && !HasDiskBridgeVersion) {
    if (Root->Close != NULL) {
      Root->Close (Root);
    }
    return;
  }

  // Default to Apple's Local Recovery UUID (never all-zeros or Preboot/Recovery
  // volume UUIDs) so multiboot does not create a spurious T2 userdata slot.
  EfmuGuid = mAppleLocalRecoveryUuid;
  EfroGuid = mAppleApfsVolumeInfoGuid;
  if (IsApfs) {
    if (HasV2 && VolInfo.Role == APPLE_T2_APFS_VOLUME_ROLE_SYSTEM) {
      EfmuGuid = VolInfo.Uuid;
      EfroGuid = VolInfo.VolumeGroupUuid;
    } else if (HasPathUuid) {
      EfmuGuid = PathUuid;
      if (T2ReadApfsContainerInfo (Root, &ContainerInfo)) {
        T2ResolveApfsVolumeGroup (&ContainerInfo.Uuid, &PathUuid, &EfmuGuid, &EfroGuid);
      }
    } else if (!HasV2) {
      EfmuGuid = VolInfo.Uuid;
    }
  }

  if (Root->Close != NULL) {
    Root->Close (Root);
  }

  SmcIo  = NULL;
  Status = gBS->LocateProtocol (&mAppleSmcIoProtocolGuid, NULL, (VOID **)&SmcIo);
  if (EFI_ERROR (Status)
      || SmcIo == NULL
      || SmcIo->SmcReadValue == NULL
      || SmcIo->SmcWriteValue == NULL)
  {
    T2LogTrace ("T2MB: AppleSmcIo unavailable, skipping commit\n");
    return;
  }

  T2GuidToBigEndianBytes (&EfmuGuid, EfmuBe);
  T2GuidToBigEndianBytes (&EfroGuid, EfroBe);

  BbifBefore    = 0;
  BbifAfter     = 0;
  HasBbifBefore = !EFI_ERROR (SmcIo->SmcReadValue (SmcIo, APPLE_SMC_KEY_BBIF, 1U, &BbifBefore));

  CommitEfmv = kFloorBridgeVersion;
  UsedFloor  = TRUE;
  RanQuery   = FALSE;
  QueryEfms  = APPLE_SMC_EFMS_NOT_READY;

  // Query adjacent BridgeVersion.bin with EFBS=0x10 (#[MB:Q], no state side effects).
  // Fall back to the 15.16.0.0 floor whenever bridgeOS declines (Update/Reboot/Unknown).
  if (!mConfig.FloorOnly && HasDiskBridgeVersion) {
    RanQuery = TRUE;
    Status   = T2RunSmcMacBootHandshake (
                 SmcIo,
                 EfmuBe,
                 EfroBe,
                 DiskEfmv,
                 APPLE_SMC_EFBS_MACBOOT_QUERY,
                 &QueryEfms
                 );
    if (!EFI_ERROR (Status) && QueryEfms == APPLE_SMC_EFMS_OK) {
      CommitEfmv = DiskEfmv;
      UsedFloor  = FALSE;
    }
  }

  CommitEfms = APPLE_SMC_EFMS_NOT_READY;
  (VOID)T2RunSmcMacBootHandshake (
          SmcIo,
          EfmuBe,
          EfroBe,
          CommitEfmv,
          APPLE_SMC_EFBS_MACBOOT_COMMIT,
          &CommitEfms
          );

  // Restore EFBS to Apple booter launch state ('efib' = 0x0B) before boot.efi starts.
  BooterByte = APPLE_SMC_EFBS_BOOTER_APPLE;
  (VOID)SmcIo->SmcWriteValue (SmcIo, APPLE_SMC_KEY_EFBS, 1U, &BooterByte);

  HasBbifAfter = !EFI_ERROR (SmcIo->SmcReadValue (SmcIo, APPLE_SMC_KEY_BBIF, 1U, &BbifAfter));
  T2LogCommitResult (UsedFloor, QueryEfms, RanQuery, CommitEfms, HasBbifBefore, BbifBefore, HasBbifAfter, BbifAfter);
}

STATIC
EFI_STATUS
EFIAPI
T2WrapStartImage (
  IN  EFI_HANDLE  ImageHandle,
  OUT UINTN       *ExitDataSize,
  OUT CHAR16      **ExitData OPTIONAL
  )
{
  if (!mBootServicesExited
      && !mInStartImageHook
      && gBS != NULL
      && T2GetCurrentTpl () <= TPL_CALLBACK)
  {
    mInStartImageHook = TRUE;
    T2MaybeCommitMacBootForImage (ImageHandle);
    mInStartImageHook = FALSE;
  }

  return mOrigStartImage (ImageHandle, ExitDataSize, ExitData);
}

STATIC
VOID
EFIAPI
T2OnExitBootServices (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  EFI_TPL  OldTpl;

  (VOID)Event;
  (VOID)Context;

  mBootServicesExited = TRUE;

  if (gBS != NULL && gBS->StartImage == T2WrapStartImage && mOrigStartImage != NULL) {
    OldTpl          = gBS->RaiseTPL (TPL_HIGH_LEVEL);
    gBS->StartImage = mOrigStartImage;
    if (gBS->CalculateCrc32 != NULL && gBS->Hdr.HeaderSize != 0) {
      gBS->Hdr.CRC32 = 0;
      gBS->CalculateCrc32 (gBS, gBS->Hdr.HeaderSize, &gBS->Hdr.CRC32);
    }
    gBS->RestoreTPL (OldTpl);
  }
}

EFI_STATUS
EFIAPI
T2MacBootEntryPoint (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS                 Status;
  VOID                       *Existing;
  EFI_LOADED_IMAGE_PROTOCOL  *LoadedImage;
  EFI_HANDLE                 MarkerHandle;
  EFI_TPL                    OldTpl;

  (VOID)SystemTable;

  if (gBS == NULL
      || gBS->StartImage == NULL
      || gBS->RaiseTPL == NULL
      || gBS->RestoreTPL == NULL)
  {
    return EFI_UNSUPPORTED;
  }

  // Strictly gate to Apple T2 (Gibraltar) hardware at runtime.
  if (!T2IsGibraltarPlatform ()) {
    DEBUG ((DEBUG_INFO, "T2MB: Non-T2 platform detected, unloading\n"));
    return EFI_UNSUPPORTED;
  }

  Existing = NULL;
  Status   = gBS->LocateProtocol (&mT2MacBootProtocolGuid, NULL, &Existing);
  if (!EFI_ERROR (Status)) {
    return EFI_ALREADY_STARTED;
  }

  LoadedImage = NULL;
  Status      = gBS->HandleProtocol (
                       ImageHandle,
                       &gEfiLoadedImageProtocolGuid,
                       (VOID **)&LoadedImage
                       );
  if (!EFI_ERROR (Status) && LoadedImage != NULL) {
    T2MacBootParseLoadOptions (
      (CONST CHAR16 *)LoadedImage->LoadOptions,
      LoadedImage->LoadOptionsSize,
      &mConfig
      );
  } else {
    T2MacBootParseLoadOptions (NULL, 0, &mConfig);
  }

  DEBUG ((
    DEBUG_INFO,
    "T2MB: Gibraltar T2 detected (floorOnly=%u dryRun=%u verbose=%u)\n",
    mConfig.FloorOnly ? 1U : 0U,
    mConfig.DryRun ? 1U : 0U,
    mConfig.Verbose ? 1U : 0U
    ));

  if (mConfig.DryRun) {
    return EFI_SUCCESS;
  }

  Status = gBS->CreateEventEx (
                  EVT_NOTIFY_SIGNAL,
                  TPL_NOTIFY,
                  T2OnExitBootServices,
                  NULL,
                  &gEfiEventExitBootServicesGuid,
                  &mExitBootServicesEvent
                  );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  MarkerHandle = NULL;
  Status       = gBS->InstallProtocolInterface (
                        &MarkerHandle,
                        &mT2MacBootProtocolGuid,
                        EFI_NATIVE_INTERFACE,
                        NULL
                        );
  if (EFI_ERROR (Status)) {
    gBS->CloseEvent (mExitBootServicesEvent);
    mExitBootServicesEvent = NULL;
    return Status;
  }

  OldTpl          = gBS->RaiseTPL (TPL_HIGH_LEVEL);
  mOrigStartImage = gBS->StartImage;
  gBS->StartImage = T2WrapStartImage;
  if (gBS->CalculateCrc32 != NULL && gBS->Hdr.HeaderSize != 0) {
    gBS->Hdr.CRC32 = 0;
    gBS->CalculateCrc32 (gBS, gBS->Hdr.HeaderSize, &gBS->Hdr.CRC32);
  }
  gBS->RestoreTPL (OldTpl);

  return EFI_SUCCESS;
}
