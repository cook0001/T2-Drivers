// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Daniel Cook (cook0001) and T2-Drivers contributors. All Rights Reserved.

#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "T2MacBoot.h"

_Static_assert (offsetof (APPLE_T2_APFS_CONTAINER_INFO, Uuid) == 0x04U, "Container Uuid offset");
_Static_assert (sizeof (APPLE_T2_APFS_CONTAINER_INFO) == 0x14U, "Container info size");
_Static_assert (offsetof (APPLE_T2_APFS_VOLUME_INFO, Uuid) == 0x04U, "Volume Uuid offset");
_Static_assert (offsetof (APPLE_T2_APFS_VOLUME_INFO, Role) == 0x14U, "Volume Role offset");
_Static_assert (offsetof (APPLE_T2_APFS_VOLUME_INFO, VolumeGroupUuid) == 0x18U, "VolumeGroupUuid offset");
_Static_assert (sizeof (APPLE_T2_APFS_VOLUME_INFO) == 0x28U, "Volume info size");

EFI_BOOT_SERVICES  *gBS = NULL;

EFI_GUID gEfiLoadedImageProtocolGuid =
  { 0x5B1B31A1, 0x9562, 0x11D2, { 0x8E, 0x3F, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B } };
EFI_GUID gEfiEventExitBootServicesGuid =
  { 0x27ABF055, 0xB1B8, 0x4C26, { 0x80, 0x48, 0x74, 0x8F, 0x37, 0xBA, 0xA2, 0xDF } };
EFI_GUID gEfiSimpleFileSystemProtocolGuid =
  { 0x964E5B22, 0x6459, 0x11D2, { 0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B } };

static const EFI_GUID kMarkerGuid       = T2_MAC_BOOT_PROTOCOL_GUID;
static const EFI_GUID kSysInfoGuid      = APPLE_T2_SYSTEM_INFO_PROTOCOL_GUID;
static const EFI_GUID kSmcIoGuid        = APPLE_T2_SMC_IO_PROTOCOL_GUID;
static const EFI_GUID kDebugLogGuid     = APPLE_T2_DEBUG_LOG_PROTOCOL_GUID;
static const EFI_GUID kApfsContInfoGuid = APPLE_T2_APFS_CONTAINER_INFO_GUID;
static const EFI_GUID kApfsVolInfoGuid  = APPLE_T2_APFS_VOLUME_INFO_GUID;

static const UINT8 kFloorBv[32] = APPLE_T2_BRIDGE_VERSION_FLOOR_INIT;
static const UINT8 kDiskBv[32] = {
  0x01, 0x01, 0x00, 0x00, 0x18, 0x00, 0x00, 0x00,
  0x10, 0x00, 0x00, 0x00, 0x7A, 0x17, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};
static const UINT8 kSentinelEfroBe[16] = {
  0x90, 0x0C, 0x76, 0x93, 0x8C, 0x14, 0x58, 0xBA,
  0xB4, 0x4E, 0x97, 0x45, 0x15, 0xD2, 0x7C, 0x78
};
static const UINT8 kLocalRecoveryBe[16] = {
  0xAF, 0x67, 0x70, 0x42, 0x93, 0x46, 0x11, 0xE7,
  0x9F, 0x13, 0x72, 0x00, 0x00, 0x2B, 0xCC, 0x50
};

#define MAX_MOCK_VOLS    8
#define MAX_MOCK_IMAGES  8
#define MAX_SMC_EVENTS   32

typedef struct {
  EFI_HANDLE                       Handle;
  BOOLEAN                          IsApfs;
  BOOLEAN                          IsV2;
  EFI_GUID                         ContainerUuid;
  APPLE_T2_APFS_VOLUME_INFO        VolInfo;
  BOOLEAN                          HasBridgeVersion;
  CHAR16                           BridgeVersionPath[128];
  UINT8                            BridgeVersionBytes[32];
  UINTN                            BridgeVersionLen;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  FsProto;
  EFI_FILE_PROTOCOL                RootProto;
  EFI_FILE_PROTOCOL                FileProto;
  UINTN                            ReadOffset;
} MOCK_VOL;

typedef struct {
  EFI_HANDLE                 Handle;
  EFI_LOADED_IMAGE_PROTOCOL  LoadedImage;
  UINT8                      DpBuf[512];
} MOCK_IMAGE;

typedef struct {
  BOOLEAN  HasSysInfo;
  BOOLEAN  SysInfoNullFn;
  BOOLEAN  IsGibraltar;
  VOID     *SysInfoPassedThis;

  BOOLEAN  MarkerInstalled;
  BOOLEAN  FailInstallMarker;
  EFI_TPL  CurrentTpl;

  EFI_EVENT_NOTIFY  ExitBsNotify;
  int               CreateEventCalls;
  int               CloseEventCalls;
  int               CrcCalls;

  BOOLEAN  HasSmcIo;
  UINT8    SmcBbif;
  UINT8    SmcEfbs;
  UINT8    SmcEfms;
  UINT8    QueryReplyEfms;
  UINT8    CommitReplyEfms;
  UINT8    CommitBbifAfter;
  int      PollDelayTicks;
  int      PollTicksLeft;
  BOOLEAN  ForceEfmsTimeout;
  BOOLEAN  TriggerReentryOnSmcWrite;

  int      SmcWriteCalls;
  int      SmcQueryCount;
  int      SmcCommitCount;
  UINT8    SmcEfbsSeq[MAX_SMC_EVENTS];
  int      SmcEfbsSeqCount;
  UINT8    LastWrittenEfmu[16];
  UINT8    LastWrittenEfro[16];
  UINT8    LastWrittenEfmv[32];
  UINT8    CommitEfmu[16];
  UINT8    CommitEfro[16];
  UINT8    CommitEfmv[32];

  BOOLEAN  HasDebugLog;
  char     LastDebugMsg[128];
  int      DebugPrintCalls;

  int         VolCount;
  MOCK_VOL    Vols[MAX_MOCK_VOLS];
  int         ImageCount;
  MOCK_IMAGE  Images[MAX_MOCK_IMAGES];
  int         FsOpenCalls;

  int         OrigStartCalls;
  EFI_HANDLE  LastStartedImage;
  EFI_HANDLE  NestedStartImage;
  EFI_STATUS  OrigStartReturn;

  UINT64  TotalStallUs;
  int     PoolAllocCount;
  int     PoolFreeCount;
} MOCK_ENV;

static MOCK_ENV                        gMock;
static APPLE_T2_SYSTEM_INFO_PROTOCOL   gSysInfoProto;
static APPLE_T2_SMC_IO_PROTOCOL        gSmcIoProto;
static APPLE_T2_DEBUG_LOG_PROTOCOL     gDebugLogProto;
static EFI_BOOT_SERVICES               gMockBS;
static EFI_SYSTEM_TABLE                gMockST;

static BOOLEAN
Str16Eq (const CHAR16 *A, const CHAR16 *B)
{
  while (*A != 0 && *B != 0) {
    if (*A != *B) return FALSE;
    ++A;
    ++B;
  }
  return *A == *B;
}

static UINTN
Str16Len (const CHAR16 *S)
{
  UINTN N = 0;
  while (S[N] != L'\0') ++N;
  return N;
}

static void
CopyStr16 (CHAR16 *Dst, UINTN MaxChars, const CHAR16 *Src)
{
  UINTN i = 0;
  while (Src[i] != L'\0' && i + 1U < MaxChars) {
    Dst[i] = Src[i];
    ++i;
  }
  Dst[i] = L'\0';
}

static UINT8 *
DpAppendNode (UINT8 *Cursor, UINT8 Type, UINT8 SubType, const void *Payload, UINTN PayloadSize)
{
  UINTN Len = 4U + PayloadSize;
  Cursor[0] = Type;
  Cursor[1] = SubType;
  Cursor[2] = (UINT8)(Len & 0xFFU);
  Cursor[3] = (UINT8)((Len >> 8) & 0xFFU);
  if (PayloadSize > 0) {
    memcpy (Cursor + 4U, Payload, PayloadSize);
  }
  return Cursor + Len;
}

static UINT8 *
DpAppendFilePath (UINT8 *Cursor, const CHAR16 *Path)
{
  UINTN Bytes = (Str16Len (Path) + 1U) * sizeof (CHAR16);
  return DpAppendNode (Cursor, MEDIA_DEVICE_PATH, MEDIA_FILEPATH_DP, Path, Bytes);
}

static void
DpAppendEnd (UINT8 *Cursor)
{
  DpAppendNode (Cursor, END_DEVICE_PATH_TYPE, END_ENTIRE_DEVICE_PATH_SUBTYPE, NULL, 0);
}

static MOCK_VOL *
VolFromFs (EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs)
{
  for (int i = 0; i < gMock.VolCount; ++i) {
    if (&gMock.Vols[i].FsProto == Fs) return &gMock.Vols[i];
  }
  return NULL;
}

static MOCK_VOL *
VolFromRoot (EFI_FILE_PROTOCOL *Root)
{
  for (int i = 0; i < gMock.VolCount; ++i) {
    if (&gMock.Vols[i].RootProto == Root) return &gMock.Vols[i];
  }
  return NULL;
}

static MOCK_VOL *
VolFromFile (EFI_FILE_PROTOCOL *File)
{
  for (int i = 0; i < gMock.VolCount; ++i) {
    if (&gMock.Vols[i].FileProto == File) return &gMock.Vols[i];
  }
  return NULL;
}

static EFI_STATUS EFIAPI
MockFileClose (EFI_FILE_PROTOCOL *This)
{
  (VOID)This;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockFileRead (EFI_FILE_PROTOCOL *This, UINTN *BufferSize, VOID *Buffer)
{
  MOCK_VOL *V = VolFromFile (This);
  assert (V != NULL);
  if (V->ReadOffset >= V->BridgeVersionLen) {
    *BufferSize = 0;
    return EFI_SUCCESS;
  }
  UINTN Rem  = V->BridgeVersionLen - V->ReadOffset;
  UINTN Take = (*BufferSize < Rem) ? *BufferSize : Rem;
  if (Take > 16U) {
    Take = 16U; // Exercise multi-chunk reads
  }
  memcpy (Buffer, &V->BridgeVersionBytes[V->ReadOffset], Take);
  V->ReadOffset += Take;
  *BufferSize    = Take;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockRootOpen (EFI_FILE_PROTOCOL *This, EFI_FILE_PROTOCOL **NewHandle, CHAR16 *FileName, UINT64 OpenMode, UINT64 Attrs)
{
  MOCK_VOL *V = VolFromRoot (This);
  assert (V != NULL);
  (VOID)Attrs;
  gMock.FsOpenCalls++;
  if (OpenMode != EFI_FILE_MODE_READ || !V->HasBridgeVersion) {
    return EFI_NOT_FOUND;
  }
  if (!Str16Eq (FileName, V->BridgeVersionPath)) {
    return EFI_NOT_FOUND;
  }
  V->ReadOffset = 0;
  *NewHandle    = &V->FileProto;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockRootGetInfo (EFI_FILE_PROTOCOL *This, EFI_GUID *InfoType, UINTN *BufferSize, VOID *Buffer)
{
  MOCK_VOL *V = VolFromRoot (This);
  assert (V != NULL);
  if (!V->IsApfs) {
    return EFI_UNSUPPORTED;
  }
  if (CompareGuid (InfoType, &kApfsContInfoGuid)) {
    APPLE_T2_APFS_CONTAINER_INFO Info;
    Info.Always1 = 1U;
    Info.Uuid    = V->ContainerUuid;
    if (*BufferSize < sizeof (Info) || Buffer == NULL) {
      *BufferSize = sizeof (Info);
      return EFI_BUFFER_TOO_SMALL;
    }
    memcpy (Buffer, &Info, sizeof (Info));
    *BufferSize = sizeof (Info);
    return EFI_SUCCESS;
  }
  if (CompareGuid (InfoType, &kApfsVolInfoGuid)) {
    // Include extra trailing name bytes to test dynamic allocation sizing.
    UINTN FullSize = (V->IsV2 ? APPLE_T2_APFS_VOLUME_INFO_V2_SIZE : APPLE_T2_APFS_VOLUME_INFO_MIN_SIZE) + 16U;
    if (*BufferSize < FullSize || Buffer == NULL) {
      *BufferSize = FullSize;
      return EFI_BUFFER_TOO_SMALL;
    }
    memset (Buffer, 0, FullSize);
    memcpy (Buffer, &V->VolInfo, V->IsV2 ? sizeof (V->VolInfo) : APPLE_T2_APFS_VOLUME_INFO_MIN_SIZE);
    *BufferSize = FullSize;
    return EFI_SUCCESS;
  }
  return EFI_UNSUPPORTED;
}

static EFI_STATUS EFIAPI
MockOpenVolume (EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *This, EFI_FILE_PROTOCOL **Root)
{
  MOCK_VOL *V = VolFromFs (This);
  assert (V != NULL);
  *Root = &V->RootProto;
  return EFI_SUCCESS;
}

static MOCK_VOL *
AddMockVol (EFI_HANDLE Handle, BOOLEAN IsApfs, BOOLEAN IsV2)
{
  assert (gMock.VolCount < MAX_MOCK_VOLS);
  MOCK_VOL *V = &gMock.Vols[gMock.VolCount++];
  memset (V, 0, sizeof (*V));
  V->Handle             = Handle;
  V->IsApfs             = IsApfs;
  V->IsV2               = IsV2;
  V->VolInfo.Revision   = IsV2 ? APPLE_T2_APFS_VOLUME_INFO_REV_V2 : 0x00010000U;
  V->FsProto.Revision   = 0x10000;
  V->FsProto.OpenVolume = MockOpenVolume;
  V->RootProto.Open     = MockRootOpen;
  V->RootProto.Close    = MockFileClose;
  V->RootProto.GetInfo  = MockRootGetInfo;
  V->FileProto.Read     = MockFileRead;
  V->FileProto.Close    = MockFileClose;
  return V;
}

static MOCK_IMAGE *
AddMockImage (EFI_HANDLE Handle, EFI_HANDLE DevHandle, const CHAR16 *LoadOptions)
{
  assert (gMock.ImageCount < MAX_MOCK_IMAGES);
  MOCK_IMAGE *Img = &gMock.Images[gMock.ImageCount++];
  memset (Img, 0, sizeof (*Img));
  Img->Handle                   = Handle;
  Img->LoadedImage.DeviceHandle = DevHandle;
  if (LoadOptions != NULL) {
    UINTN Len = Str16Len (LoadOptions);
    Img->LoadedImage.LoadOptions     = (VOID *)(uintptr_t)LoadOptions;
    Img->LoadedImage.LoadOptionsSize = (UINT32)((Len + 1U) * sizeof (CHAR16));
  }
  return Img;
}

static BOOLEAN EFIAPI
MockIsGibraltar (APPLE_T2_SYSTEM_INFO_PROTOCOL *This)
{
  gMock.SysInfoPassedThis = This;
  return gMock.IsGibraltar;
}

static EFI_STATUS EFIAPI
MockSmcRead (APPLE_T2_SMC_IO_PROTOCOL *This, UINT32 Key, UINT8 Size, UINT8 *Value)
{
  (VOID)This;
  if (Key == APPLE_SMC_KEY_BBIF && Size == 1U) {
    Value[0] = gMock.SmcBbif;
    return EFI_SUCCESS;
  }
  if (Key == APPLE_SMC_KEY_EFBS && Size == 1U) {
    Value[0] = gMock.SmcEfbs;
    return EFI_SUCCESS;
  }
  if (Key == APPLE_SMC_KEY_EFMS && Size == 1U) {
    if (gMock.ForceEfmsTimeout) {
      Value[0] = APPLE_SMC_EFMS_NOT_READY;
      return EFI_SUCCESS;
    }
    if (gMock.PollTicksLeft > 0) {
      gMock.PollTicksLeft--;
      Value[0] = APPLE_SMC_EFMS_NOT_READY;
      return EFI_SUCCESS;
    }
    Value[0] = gMock.SmcEfms;
    return EFI_SUCCESS;
  }
  return EFI_NOT_FOUND;
}

static EFI_STATUS EFIAPI
MockSmcWrite (APPLE_T2_SMC_IO_PROTOCOL *This, UINT32 Key, UINT8 Size, CONST UINT8 *Value)
{
  (VOID)This;
  gMock.SmcWriteCalls++;
  if (Key == APPLE_SMC_KEY_EFMU && Size == APPLE_SMC_MACBOOT_UUID_SIZE) {
    memcpy (gMock.LastWrittenEfmu, Value, Size);
    if (gMock.TriggerReentryOnSmcWrite) {
      gMock.TriggerReentryOnSmcWrite = FALSE;
      UINTN ExitSize = 0;
      gBS->StartImage ((EFI_HANDLE)0x1002, &ExitSize, NULL);
    }
    return EFI_SUCCESS;
  }
  if (Key == APPLE_SMC_KEY_EFRO && Size == APPLE_SMC_MACBOOT_UUID_SIZE) {
    memcpy (gMock.LastWrittenEfro, Value, Size);
    return EFI_SUCCESS;
  }
  if (Key == APPLE_SMC_KEY_EFMV && Size == APPLE_SMC_BRIDGE_VERSION_SIZE) {
    memcpy (gMock.LastWrittenEfmv, Value, Size);
    return EFI_SUCCESS;
  }
  if (Key == APPLE_SMC_KEY_EFMS && Size == 1U) {
    gMock.SmcEfms = Value[0];
    return EFI_SUCCESS;
  }
  if (Key == APPLE_SMC_KEY_EFBS && Size == 1U) {
    UINT8 Prev = gMock.SmcEfbs;
    gMock.SmcEfbs = Value[0];
    if (gMock.SmcEfbsSeqCount < MAX_SMC_EVENTS) {
      gMock.SmcEfbsSeq[gMock.SmcEfbsSeqCount++] = Value[0];
    }
    if (Value[0] == APPLE_SMC_EFBS_MACBOOT_QUERY) {
      assert (Prev != APPLE_SMC_EFBS_MACBOOT_QUERY);
      assert (gMock.SmcEfms == APPLE_SMC_EFMS_NOT_READY);
      gMock.SmcQueryCount++;
      gMock.PollTicksLeft = gMock.PollDelayTicks;
      gMock.SmcEfms       = gMock.QueryReplyEfms;
    } else if (Value[0] == APPLE_SMC_EFBS_MACBOOT_COMMIT) {
      assert (Prev != APPLE_SMC_EFBS_MACBOOT_COMMIT);
      assert (gMock.SmcEfms == APPLE_SMC_EFMS_NOT_READY);
      gMock.SmcCommitCount++;
      memcpy (gMock.CommitEfmu, gMock.LastWrittenEfmu, 16);
      memcpy (gMock.CommitEfro, gMock.LastWrittenEfro, 16);
      memcpy (gMock.CommitEfmv, gMock.LastWrittenEfmv, 32);
      gMock.PollTicksLeft = gMock.PollDelayTicks;
      gMock.SmcEfms       = gMock.CommitReplyEfms;
      if (gMock.CommitReplyEfms == APPLE_SMC_EFMS_OK) {
        gMock.SmcBbif = gMock.CommitBbifAfter;
      }
    }
    return EFI_SUCCESS;
  }
  return EFI_UNSUPPORTED;
}

static EFI_STATUS EFIAPI
MockDebugLogPrint (CONST CHAR8 *Msg)
{
  gMock.DebugPrintCalls++;
  snprintf (gMock.LastDebugMsg, sizeof (gMock.LastDebugMsg), "%s", Msg);
  return EFI_SUCCESS;
}

static EFI_TPL EFIAPI
MockRaiseTPL (EFI_TPL NewTpl)
{
  EFI_TPL Old = gMock.CurrentTpl;
  gMock.CurrentTpl = NewTpl;
  return Old;
}

static VOID EFIAPI
MockRestoreTPL (EFI_TPL OldTpl)
{
  gMock.CurrentTpl = OldTpl;
}

static EFI_STATUS EFIAPI
MockAllocatePool (EFI_MEMORY_TYPE Type, UINTN Size, VOID **Buffer)
{
  (VOID)Type;
  *Buffer = malloc (Size);
  if (*Buffer == NULL) return EFI_OUT_OF_RESOURCES;
  gMock.PoolAllocCount++;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockFreePool (VOID *Buffer)
{
  free (Buffer);
  gMock.PoolFreeCount++;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockLocateProtocol (EFI_GUID *Protocol, VOID *Reg, VOID **Interface)
{
  (VOID)Reg;
  if (CompareGuid (Protocol, &kMarkerGuid)) {
    if (gMock.MarkerInstalled) {
      *Interface = (VOID *)0x1234;
      return EFI_SUCCESS;
    }
    return EFI_NOT_FOUND;
  }
  if (CompareGuid (Protocol, &kSysInfoGuid)) {
    if (!gMock.HasSysInfo) return EFI_NOT_FOUND;
    gSysInfoProto.Revision    = 1;
    gSysInfoProto.IsGibraltar = gMock.SysInfoNullFn ? NULL : MockIsGibraltar;
    *Interface                = &gSysInfoProto;
    return EFI_SUCCESS;
  }
  if (CompareGuid (Protocol, &kSmcIoGuid)) {
    if (!gMock.HasSmcIo) return EFI_NOT_FOUND;
    gSmcIoProto.Revision      = 0x33;
    gSmcIoProto.SmcReadValue  = MockSmcRead;
    gSmcIoProto.SmcWriteValue = MockSmcWrite;
    *Interface                = &gSmcIoProto;
    return EFI_SUCCESS;
  }
  if (CompareGuid (Protocol, &kDebugLogGuid)) {
    if (!gMock.HasDebugLog) return EFI_NOT_FOUND;
    gDebugLogProto.Revision = APPLE_DEBUG_LOG_MIN_REVISION;
    gDebugLogProto.Print    = MockDebugLogPrint;
    *Interface              = &gDebugLogProto;
    return EFI_SUCCESS;
  }
  return EFI_NOT_FOUND;
}

static EFI_STATUS EFIAPI
MockLocateHandleBuffer (EFI_LOCATE_SEARCH_TYPE Type, EFI_GUID *Protocol, VOID *Key, UINTN *NoHandles, EFI_HANDLE **Buffer)
{
  (VOID)Type;
  (VOID)Key;
  if (CompareGuid (Protocol, &gEfiSimpleFileSystemProtocolGuid)) {
    if (gMock.VolCount == 0) return EFI_NOT_FOUND;
    EFI_HANDLE *Arr = NULL;
    EFI_STATUS St = MockAllocatePool (EfiBootServicesData, (UINTN)gMock.VolCount * sizeof (EFI_HANDLE), (VOID **)&Arr);
    if (EFI_ERROR (St)) return St;
    for (int i = 0; i < gMock.VolCount; ++i) {
      Arr[i] = gMock.Vols[i].Handle;
    }
    *NoHandles = (UINTN)gMock.VolCount;
    *Buffer    = Arr;
    return EFI_SUCCESS;
  }
  return EFI_NOT_FOUND;
}

static EFI_STATUS EFIAPI
MockHandleProtocol (EFI_HANDLE Handle, EFI_GUID *Protocol, VOID **Interface)
{
  if (CompareGuid (Protocol, &gEfiLoadedImageProtocolGuid)) {
    for (int i = 0; i < gMock.ImageCount; ++i) {
      if (gMock.Images[i].Handle == Handle) {
        *Interface = &gMock.Images[i].LoadedImage;
        return EFI_SUCCESS;
      }
    }
    return EFI_NOT_FOUND;
  }
  if (CompareGuid (Protocol, &gEfiSimpleFileSystemProtocolGuid)) {
    for (int i = 0; i < gMock.VolCount; ++i) {
      if (gMock.Vols[i].Handle == Handle) {
        *Interface = &gMock.Vols[i].FsProto;
        return EFI_SUCCESS;
      }
    }
    return EFI_NOT_FOUND;
  }
  return EFI_NOT_FOUND;
}

static EFI_STATUS EFIAPI
MockInstallProtocolInterface (EFI_HANDLE *Handle, EFI_GUID *Protocol, UINT32 Type, VOID *Interface)
{
  (VOID)Type;
  (VOID)Interface;
  if (CompareGuid (Protocol, &kMarkerGuid)) {
    if (gMock.FailInstallMarker) return EFI_OUT_OF_RESOURCES;
    gMock.MarkerInstalled = TRUE;
  }
  if (*Handle == NULL) *Handle = (EFI_HANDLE)0xCAFE;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockCreateEventEx (
  UINT32 Type, EFI_TPL NotifyTpl, EFI_EVENT_NOTIFY NotifyFn,
  CONST VOID *Ctx, CONST EFI_GUID *Group, EFI_EVENT *Event
  )
{
  (VOID)Type;
  (VOID)NotifyTpl;
  (VOID)Ctx;
  gMock.CreateEventCalls++;
  if (CompareGuid (Group, &gEfiEventExitBootServicesGuid)) {
    gMock.ExitBsNotify = NotifyFn;
    *Event             = (EFI_EVENT)0x2001;
  }
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockCloseEvent (EFI_EVENT Event)
{
  (VOID)Event;
  gMock.CloseEventCalls++;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockStall (UINTN Microseconds)
{
  gMock.TotalStallUs += Microseconds;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockCalculateCrc32 (VOID *Data, UINTN Size, UINT32 *Crc32)
{
  (VOID)Data;
  (VOID)Size;
  gMock.CrcCalls++;
  *Crc32 = 0x12345678U ^ (UINT32)gMock.CrcCalls;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockOrigStartImage (EFI_HANDLE ImageHandle, UINTN *ExitDataSize, CHAR16 **ExitData)
{
  gMock.OrigStartCalls++;
  gMock.LastStartedImage = ImageHandle;
  if (ExitDataSize != NULL) *ExitDataSize = 42U;
  if (ExitData != NULL) *ExitData = NULL;

  if (gMock.NestedStartImage != NULL) {
    EFI_HANDLE Nested = gMock.NestedStartImage;
    gMock.NestedStartImage = NULL;
    UINTN InnerSize = 0;
    (VOID)gBS->StartImage (Nested, &InnerSize, NULL);
  }
  return gMock.OrigStartReturn;
}

static void
ResetMockEnv (const CHAR16 *DriverArgs)
{
  memset (&gMock, 0, sizeof (gMock));
  T2MacBootResetDriverStateForTest ();

  gMock.HasSysInfo      = TRUE;
  gMock.IsGibraltar     = TRUE;
  gMock.CurrentTpl      = TPL_APPLICATION;
  gMock.HasSmcIo        = TRUE;
  gMock.SmcBbif         = 0x4AU;
  gMock.SmcEfbs         = APPLE_SMC_EFBS_BOOTER_OTHER;
  gMock.SmcEfms         = APPLE_SMC_EFMS_NOT_READY;
  gMock.QueryReplyEfms  = APPLE_SMC_EFMS_OK;
  gMock.CommitReplyEfms = APPLE_SMC_EFMS_OK;
  gMock.CommitBbifAfter = 0x0EU;
  gMock.HasDebugLog     = TRUE;
  gMock.OrigStartReturn = EFI_SUCCESS;

  AddMockImage ((EFI_HANDLE)0x1, NULL, DriverArgs);

  memset (&gMockBS, 0, sizeof (gMockBS));
  gMockBS.Hdr.HeaderSize           = sizeof (EFI_BOOT_SERVICES);
  gMockBS.RaiseTPL                 = MockRaiseTPL;
  gMockBS.RestoreTPL               = MockRestoreTPL;
  gMockBS.AllocatePool             = MockAllocatePool;
  gMockBS.FreePool                 = MockFreePool;
  gMockBS.LocateProtocol           = MockLocateProtocol;
  gMockBS.LocateHandleBuffer       = MockLocateHandleBuffer;
  gMockBS.HandleProtocol           = MockHandleProtocol;
  gMockBS.InstallProtocolInterface = MockInstallProtocolInterface;
  gMockBS.CreateEventEx            = MockCreateEventEx;
  gMockBS.CloseEvent               = MockCloseEvent;
  gMockBS.Stall                    = MockStall;
  gMockBS.StartImage               = MockOrigStartImage;
  gMockBS.CalculateCrc32           = MockCalculateCrc32;

  gBS = &gMockBS;
}

static void
TestNonT2Rejected (void)
{
  ResetMockEnv (NULL);
  gMock.HasSysInfo = FALSE;
  assert (T2MacBootEntryPoint ((EFI_HANDLE)0x1, &gMockST) == EFI_UNSUPPORTED);
  assert (gBS->StartImage == MockOrigStartImage);

  ResetMockEnv (NULL);
  gMock.IsGibraltar = FALSE;
  assert (T2MacBootEntryPoint ((EFI_HANDLE)0x1, &gMockST) == EFI_UNSUPPORTED);
  assert (gMock.SysInfoPassedThis == &gSysInfoProto);
  assert (gBS->StartImage == MockOrigStartImage);

  ResetMockEnv (NULL);
  gMock.SysInfoNullFn = TRUE;
  assert (T2MacBootEntryPoint ((EFI_HANDLE)0x1, &gMockST) == EFI_UNSUPPORTED);
  assert (gBS->StartImage == MockOrigStartImage);

  printf ("PASS: TestNonT2Rejected\n");
}

static void
TestParseDuplicateDryRunAndEventCleanup (void)
{
  T2_MAC_BOOT_CONFIG Cfg;

  T2MacBootParseLoadOptions (NULL, 0, &Cfg);
  assert (!Cfg.FloorOnly && !Cfg.DryRun && !Cfg.Verbose);

  const CHAR16 Opts1[] = L"T2MacBoot.efi --FLOOR-ONLY --verbose --unknown";
  T2MacBootParseLoadOptions (Opts1, sizeof (Opts1), &Cfg);
  assert (Cfg.FloorOnly && !Cfg.DryRun && Cfg.Verbose);

  const CHAR16 Opts2[12] = { L'-', L'-', L'd', L'r', L'y', L'-', L'r', L'u', L'n', L' ', L'-', L'v' };
  T2MacBootParseLoadOptions (Opts2, sizeof (Opts2), &Cfg);
  assert (!Cfg.FloorOnly && Cfg.DryRun && Cfg.Verbose);

  ResetMockEnv (L"--dry-run");
  assert (T2MacBootEntryPoint ((EFI_HANDLE)0x1, &gMockST) == EFI_SUCCESS);
  assert (gBS->StartImage == MockOrigStartImage);

  ResetMockEnv (NULL);
  assert (T2MacBootEntryPoint ((EFI_HANDLE)0x1, &gMockST) == EFI_SUCCESS);
  assert (gBS->StartImage != MockOrigStartImage);
  assert (gMock.CrcCalls == 1);
  assert (T2MacBootEntryPoint ((EFI_HANDLE)0x1, &gMockST) == EFI_ALREADY_STARTED);
  assert (gMock.CrcCalls == 1);

  ResetMockEnv (NULL);
  gMock.FailInstallMarker = TRUE;
  assert (T2MacBootEntryPoint ((EFI_HANDLE)0x1, &gMockST) == EFI_OUT_OF_RESOURCES);
  assert (gMock.CloseEventCalls == 1);
  assert (gBS->StartImage == MockOrigStartImage);

  printf ("PASS: TestParseDuplicateDryRunAndEventCleanup\n");
}

static void
TestNonMacOsImagesPassThrough (void)
{
  ResetMockEnv (NULL);
  assert (T2MacBootEntryPoint ((EFI_HANDLE)0x1, &gMockST) == EFI_SUCCESS);

  // FAT32 ESP with no APFS info and no BridgeVersion.bin
  AddMockVol ((EFI_HANDLE)0xE001, FALSE, FALSE);

  // 1. OpenShell.efi
  MOCK_IMAGE *Shell = AddMockImage ((EFI_HANDLE)0x1001, (EFI_HANDLE)0xE001, NULL);
  DpAppendEnd (DpAppendFilePath (Shell->DpBuf, L"\\EFI\\OC\\Tools\\OpenShell.efi"));
  Shell->LoadedImage.FilePath = (EFI_DEVICE_PATH_PROTOCOL *)Shell->DpBuf;

  // 2. Windows bootmgfw.efi
  MOCK_IMAGE *Win = AddMockImage ((EFI_HANDLE)0x1002, (EFI_HANDLE)0xE001, NULL);
  DpAppendEnd (DpAppendFilePath (Win->DpBuf, L"\\EFI\\Microsoft\\Boot\\bootmgfw.efi"));
  Win->LoadedImage.FilePath = (EFI_DEVICE_PATH_PROTOCOL *)Win->DpBuf;

  // 3. Unrelated FAT32 \boot.efi without BridgeVersion.bin
  MOCK_IMAGE *FatBoot = AddMockImage ((EFI_HANDLE)0x1003, (EFI_HANDLE)0xE001, NULL);
  DpAppendEnd (DpAppendFilePath (FatBoot->DpBuf, L"\\EFI\\Custom\\boot.efi"));
  FatBoot->LoadedImage.FilePath = (EFI_DEVICE_PATH_PROTOCOL *)FatBoot->DpBuf;

  // 4. Malformed zero-length device path node
  MOCK_IMAGE *BadDp = AddMockImage ((EFI_HANDLE)0x1004, (EFI_HANDLE)0xE001, NULL);
  BadDp->DpBuf[0] = MEDIA_DEVICE_PATH;
  BadDp->DpBuf[1] = MEDIA_FILEPATH_DP;
  BadDp->DpBuf[2] = 0;
  BadDp->DpBuf[3] = 0;
  BadDp->LoadedImage.FilePath = (EFI_DEVICE_PATH_PROTOCOL *)BadDp->DpBuf;

  UINTN ExitSize = 0;
  gMock.OrigStartReturn = EFI_NOT_READY;
  assert (gBS->StartImage ((EFI_HANDLE)0x1001, &ExitSize, NULL) == EFI_NOT_READY);
  assert (ExitSize == 42U);
  assert (gMock.FsOpenCalls == 0);
  assert (gBS->StartImage ((EFI_HANDLE)0x1002, &ExitSize, NULL) == EFI_NOT_READY);
  assert (gMock.FsOpenCalls == 0);
  assert (gBS->StartImage ((EFI_HANDLE)0x1003, &ExitSize, NULL) == EFI_NOT_READY);
  assert (gBS->StartImage ((EFI_HANDLE)0x1004, &ExitSize, NULL) == EFI_NOT_READY);
  assert (gMock.SmcWriteCalls == 0);
  assert (gMock.OrigStartCalls == 4);
  assert (gMock.PoolAllocCount == gMock.PoolFreeCount);

  printf ("PASS: TestNonMacOsImagesPassThrough\n");
}

static void
TestApfsPrebootVolumeGroupAndDiskBridgeVersion (void)
{
  const EFI_GUID ContA     = { 0x11111111, 0x2222, 0x3333, { 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xAA, 0xBB } };
  const EFI_GUID ContOther = { 0x99999999, 0x8888, 0x7777, { 0x66, 0x55, 0x44, 0x33, 0x22, 0x11, 0x00, 0xFF } };
  const EFI_GUID PrebootId = { 0xAAAAAAAA, 0xBBBB, 0xCCCC, { 0xDD, 0xEE, 0xFF, 0x00, 0x11, 0x22, 0x33, 0x44 } };
  const EFI_GUID GroupId   = { 0x12345678, 0x9ABC, 0xDEF0, { 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88 } };
  const EFI_GUID SysVolId  = { 0xA1B2C3D4, 0xE5F6, 0x0718, { 0x29, 0x3A, 0x4B, 0x5C, 0x6D, 0x7E, 0x8F, 0x90 } };
  const EFI_GUID WrongSys  = { 0xDEADBEEF, 0xCAFE, 0xBABE, { 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08 } };

  const UINT8 ExpectedEfmuBe[16] = {
    0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0xF6, 0x07, 0x18,
    0x29, 0x3A, 0x4B, 0x5C, 0x6D, 0x7E, 0x8F, 0x90
  };
  const UINT8 ExpectedEfroBe[16] = {
    0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC, 0xDE, 0xF0,
    0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88
  };

  ResetMockEnv (L"--verbose");
  gMock.PollDelayTicks = 3;
  assert (T2MacBootEntryPoint ((EFI_HANDLE)0x1, &gMockST) == EFI_SUCCESS);

  // Volume in a DIFFERENT APFS container with matching VolumeGroupUuid (must be ignored!)
  MOCK_VOL *OtherSys = AddMockVol ((EFI_HANDLE)0xA001, TRUE, TRUE);
  OtherSys->ContainerUuid           = ContOther;
  OtherSys->VolInfo.Uuid            = WrongSys;
  OtherSys->VolInfo.Role            = APPLE_T2_APFS_VOLUME_ROLE_SYSTEM;
  OtherSys->VolInfo.VolumeGroupUuid = GroupId;

  // Target Preboot volume in ContA
  MOCK_VOL *Preboot = AddMockVol ((EFI_HANDLE)0xA002, TRUE, TRUE);
  Preboot->ContainerUuid       = ContA;
  Preboot->VolInfo.Uuid        = PrebootId;
  Preboot->VolInfo.Role        = APPLE_T2_APFS_VOLUME_ROLE_PREBOOT;
  Preboot->HasBridgeVersion    = TRUE;
  CopyStr16 (Preboot->BridgeVersionPath, 128, L"\\12345678-9ABC-DEF0-1122-334455667788\\System\\Library\\CoreServices\\BridgeVersion.bin");
  memcpy (Preboot->BridgeVersionBytes, kDiskBv, sizeof (kDiskBv));
  Preboot->BridgeVersionLen    = sizeof (kDiskBv);

  // Target System volume in ContA
  MOCK_VOL *SysVol = AddMockVol ((EFI_HANDLE)0xA003, TRUE, TRUE);
  SysVol->ContainerUuid           = ContA;
  SysVol->VolInfo.Uuid            = SysVolId;
  SysVol->VolInfo.Role            = APPLE_T2_APFS_VOLUME_ROLE_SYSTEM;
  SysVol->VolInfo.VolumeGroupUuid = GroupId;

  // Device path: non-filepath prefix node + 2 split FILEPATH_DEVICE_PATH nodes
  MOCK_IMAGE *BootImg = AddMockImage ((EFI_HANDLE)0x1002, (EFI_HANDLE)0xA002, NULL);
  UINT8 DummyHd[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
  UINT8 *P = BootImg->DpBuf;
  P = DpAppendNode (P, 0x04U, 0x01U, DummyHd, sizeof (DummyHd));
  P = DpAppendFilePath (P, L"\\12345678-9ABC-DEF0-1122-334455667788");
  P = DpAppendFilePath (P, L"System\\Library\\CoreServices\\BOOT.EFI");
  DpAppendEnd (P);
  BootImg->LoadedImage.FilePath = (EFI_DEVICE_PATH_PROTOCOL *)BootImg->DpBuf;

  UINTN ExitSize = 0;
  assert (gBS->StartImage ((EFI_HANDLE)0x1002, &ExitSize, NULL) == EFI_SUCCESS);

  assert (gMock.SmcQueryCount == 1);
  assert (gMock.SmcCommitCount == 1);
  assert (memcmp (gMock.CommitEfmu, ExpectedEfmuBe, 16) == 0);
  assert (memcmp (gMock.CommitEfro, ExpectedEfroBe, 16) == 0);
  assert (memcmp (gMock.CommitEfmv, kDiskBv, 32) == 0);
  assert (gMock.SmcEfbsSeqCount == 3);
  assert (gMock.SmcEfbsSeq[0] == APPLE_SMC_EFBS_MACBOOT_QUERY);
  assert (gMock.SmcEfbsSeq[1] == APPLE_SMC_EFBS_MACBOOT_COMMIT);
  assert (gMock.SmcEfbsSeq[2] == APPLE_SMC_EFBS_BOOTER_APPLE);
  assert (gMock.SmcBbif == 0x0EU);
  assert (gMock.TotalStallUs == 6000ULL); // 3 ticks for query + 3 ticks for commit
  assert (gMock.DebugPrintCalls == 1);
  assert (strstr (gMock.LastDebugMsg, "commit(disk) q=0x01 efms=0x01 bbif=0x4A->0x0E") != NULL);
  assert (gMock.PoolAllocCount == gMock.PoolFreeCount);

  printf ("PASS: TestApfsPrebootVolumeGroupAndDiskBridgeVersion\n");
}

static void
TestDiskBridgeVersionDeclinedFallsBackToFloor (void)
{
  const EFI_GUID SysId = { 0x01020304, 0x0506, 0x0708, { 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10 } };
  const EFI_GUID GrpId = { 0xF0E0D0C0, 0xB0A0, 0x9080, { 0x70, 0x60, 0x50, 0x40, 0x30, 0x20, 0x10, 0x00 } };

  // Both EFMS=2 (BootPolicyUpdate) and EFMS=3 (BootPolicyReboot) on query must fall back to 15.16.0.0 floor.
  const UINT8 DeclineCodes[2] = { APPLE_SMC_EFMS_UPDATE, APPLE_SMC_EFMS_REBOOT };
  for (int Case = 0; Case < 2; ++Case) {
    ResetMockEnv (L"-v");
    gMock.QueryReplyEfms  = DeclineCodes[Case];
    gMock.CommitReplyEfms = APPLE_SMC_EFMS_OK;
    assert (T2MacBootEntryPoint ((EFI_HANDLE)0x1, &gMockST) == EFI_SUCCESS);

    MOCK_VOL *Sys = AddMockVol ((EFI_HANDLE)0xA010, TRUE, TRUE);
    Sys->VolInfo.Uuid            = SysId;
    Sys->VolInfo.Role            = APPLE_T2_APFS_VOLUME_ROLE_SYSTEM;
    Sys->VolInfo.VolumeGroupUuid = GrpId;
    Sys->HasBridgeVersion        = TRUE;
    CopyStr16 (Sys->BridgeVersionPath, 128, L"\\System\\Library\\CoreServices\\BridgeVersion.bin");
    memcpy (Sys->BridgeVersionBytes, kDiskBv, sizeof (kDiskBv));
    Sys->BridgeVersionLen        = sizeof (kDiskBv);

    MOCK_IMAGE *Img = AddMockImage ((EFI_HANDLE)0x1010, (EFI_HANDLE)0xA010, NULL);
    DpAppendEnd (DpAppendFilePath (Img->DpBuf, L"\\System\\Library\\CoreServices\\boot.efi"));
    Img->LoadedImage.FilePath = (EFI_DEVICE_PATH_PROTOCOL *)Img->DpBuf;

    UINTN ExitSize = 0;
    assert (gBS->StartImage ((EFI_HANDLE)0x1010, &ExitSize, NULL) == EFI_SUCCESS);
    assert (gMock.SmcQueryCount == 1);
    assert (gMock.SmcCommitCount == 1);
    assert (memcmp (gMock.CommitEfmv, kFloorBv, 32) == 0);
    assert (gMock.SmcEfbs == APPLE_SMC_EFBS_BOOTER_APPLE);
    assert (strstr (gMock.LastDebugMsg, "commit(floor)") != NULL);
    assert (gMock.PoolAllocCount == gMock.PoolFreeCount);
  }

  printf ("PASS: TestDiskBridgeVersionDeclinedFallsBackToFloor\n");
}

static void
TestFloorOnlyEdgeResetAndHfsRecoveryDmg (void)
{
  // Case A: --floor-only skips BridgeVersion.bin and #[MB:Q], edge-resets EFBS=0x11 -> 0x0C -> 0x11
  ResetMockEnv (L"--floor-only");
  gMock.SmcEfbs = APPLE_SMC_EFBS_MACBOOT_COMMIT;
  assert (T2MacBootEntryPoint ((EFI_HANDLE)0x1, &gMockST) == EFI_SUCCESS);

  MOCK_VOL *ApfsV1 = AddMockVol ((EFI_HANDLE)0xA020, TRUE, FALSE);
  ApfsV1->VolInfo.Uuid.Data1 = 0xCAFEBABEU;
  ApfsV1->HasBridgeVersion   = TRUE;
  CopyStr16 (ApfsV1->BridgeVersionPath, 128, L"\\System\\Library\\CoreServices\\BridgeVersion.bin");
  memcpy (ApfsV1->BridgeVersionBytes, kDiskBv, sizeof (kDiskBv));
  ApfsV1->BridgeVersionLen   = sizeof (kDiskBv);

  MOCK_IMAGE *Img = AddMockImage ((EFI_HANDLE)0x1020, (EFI_HANDLE)0xA020, NULL);
  DpAppendEnd (DpAppendFilePath (Img->DpBuf, L"\\System\\Library\\CoreServices\\boot.efi"));
  Img->LoadedImage.FilePath = (EFI_DEVICE_PATH_PROTOCOL *)Img->DpBuf;

  UINTN ExitSize = 0;
  assert (gBS->StartImage ((EFI_HANDLE)0x1020, &ExitSize, NULL) == EFI_SUCCESS);
  assert (gMock.FsOpenCalls == 0);
  assert (gMock.SmcQueryCount == 0);
  assert (gMock.SmcCommitCount == 1);
  assert (memcmp (gMock.CommitEfmv, kFloorBv, 32) == 0);
  assert (memcmp (gMock.CommitEfro, kSentinelEfroBe, 16) == 0);
  assert (gMock.SmcEfbsSeqCount == 3);
  assert (gMock.SmcEfbsSeq[0] == APPLE_SMC_EFBS_BOOTER_OTHER);
  assert (gMock.SmcEfbsSeq[1] == APPLE_SMC_EFBS_MACBOOT_COMMIT);
  assert (gMock.SmcEfbsSeq[2] == APPLE_SMC_EFBS_BOOTER_APPLE);
  assert (gMock.PoolAllocCount == gMock.PoolFreeCount);

  // Case B: Non-APFS HFS+ BaseSystem.dmg Recovery with adjacent BridgeVersion.bin
  ResetMockEnv (NULL);
  assert (T2MacBootEntryPoint ((EFI_HANDLE)0x1, &gMockST) == EFI_SUCCESS);

  MOCK_VOL *HfsDmg = AddMockVol ((EFI_HANDLE)0xA021, FALSE, FALSE);
  HfsDmg->HasBridgeVersion = TRUE;
  CopyStr16 (HfsDmg->BridgeVersionPath, 128, L"\\com.apple.recovery.boot\\BridgeVersion.bin");
  memcpy (HfsDmg->BridgeVersionBytes, kDiskBv, sizeof (kDiskBv));
  HfsDmg->BridgeVersionLen = sizeof (kDiskBv);

  MOCK_IMAGE *DmgBoot = AddMockImage ((EFI_HANDLE)0x1021, (EFI_HANDLE)0xA021, NULL);
  DpAppendEnd (DpAppendFilePath (DmgBoot->DpBuf, L"\\com.apple.recovery.boot\\boot.efi"));
  DmgBoot->LoadedImage.FilePath = (EFI_DEVICE_PATH_PROTOCOL *)DmgBoot->DpBuf;

  assert (gBS->StartImage ((EFI_HANDLE)0x1021, &ExitSize, NULL) == EFI_SUCCESS);
  assert (gMock.SmcQueryCount == 1);
  assert (gMock.SmcCommitCount == 1);
  assert (memcmp (gMock.CommitEfmv, kDiskBv, 32) == 0);
  assert (memcmp (gMock.CommitEfro, kSentinelEfroBe, 16) == 0);
  assert (memcmp (gMock.CommitEfmu, kLocalRecoveryBe, 16) == 0);
  assert (gMock.PoolAllocCount == gMock.PoolFreeCount);

  printf ("PASS: TestFloorOnlyEdgeResetAndHfsRecoveryDmg\n");
}

static void
TestNestedStartReentrancyHighTplTimeoutAndExitBs (void)
{
  // Case A: Non-macOS OpenShell calling nested StartImage(boot.efi) MUST still commit boot.efi
  ResetMockEnv (NULL);
  assert (T2MacBootEntryPoint ((EFI_HANDLE)0x1, &gMockST) == EFI_SUCCESS);

  AddMockVol ((EFI_HANDLE)0xE001, FALSE, FALSE);
  MOCK_VOL *Preboot = AddMockVol ((EFI_HANDLE)0xA030, TRUE, TRUE);
  Preboot->VolInfo.Role = APPLE_T2_APFS_VOLUME_ROLE_PREBOOT;

  MOCK_IMAGE *Shell = AddMockImage ((EFI_HANDLE)0x1001, (EFI_HANDLE)0xE001, NULL);
  DpAppendEnd (DpAppendFilePath (Shell->DpBuf, L"\\EFI\\OC\\Tools\\OpenShell.efi"));
  Shell->LoadedImage.FilePath = (EFI_DEVICE_PATH_PROTOCOL *)Shell->DpBuf;

  MOCK_IMAGE *Boot = AddMockImage ((EFI_HANDLE)0x1002, (EFI_HANDLE)0xA030, NULL);
  DpAppendEnd (DpAppendFilePath (Boot->DpBuf, L"\\11111111-2222-3333-4444-555555555555\\System\\Library\\CoreServices\\boot.efi"));
  Boot->LoadedImage.FilePath = (EFI_DEVICE_PATH_PROTOCOL *)Boot->DpBuf;

  gMock.NestedStartImage = (EFI_HANDLE)0x1002;
  UINTN ExitSize = 0;
  assert (gBS->StartImage ((EFI_HANDLE)0x1001, &ExitSize, NULL) == EFI_SUCCESS);
  assert (gMock.OrigStartCalls == 2);
  assert (gMock.SmcCommitCount == 1);
  // Preboot UUID fallback when peer System volume is absent
  const UINT8 ExpectedPathUuidBe[16] = {
    0x11, 0x11, 0x11, 0x11, 0x22, 0x22, 0x33, 0x33,
    0x44, 0x44, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55
  };
  assert (memcmp (gMock.CommitEfmu, ExpectedPathUuidBe, 16) == 0);
  assert (memcmp (gMock.CommitEfro, kSentinelEfroBe, 16) == 0);

  // Case B: Re-entrancy triggered mid-SMC-write skips inner hook safely
  gMock.SmcCommitCount           = 0;
  gMock.OrigStartCalls           = 0;
  gMock.TriggerReentryOnSmcWrite = TRUE;
  assert (gBS->StartImage ((EFI_HANDLE)0x1002, &ExitSize, NULL) == EFI_SUCCESS);
  assert (gMock.SmcCommitCount == 1);
  assert (gMock.OrigStartCalls == 2);

  // Case C: TPL > TPL_CALLBACK skips hook safely
  gMock.SmcCommitCount = 0;
  gMock.CurrentTpl     = TPL_NOTIFY;
  assert (gBS->StartImage ((EFI_HANDLE)0x1002, &ExitSize, NULL) == EFI_SUCCESS);
  assert (gMock.SmcCommitCount == 0);
  gMock.CurrentTpl = TPL_APPLICATION;

  // Case D: EFMS timeout or missing SMC never blocks boot.efi StartImage
  gMock.ForceEfmsTimeout = TRUE;
  gMock.TotalStallUs     = 0;
  assert (gBS->StartImage ((EFI_HANDLE)0x1002, &ExitSize, NULL) == EFI_SUCCESS);
  assert (gMock.TotalStallUs == (UINT64)APPLE_T2_MACBOOT_POLL_MAX_MS * APPLE_T2_MACBOOT_POLL_STALL_US);
  assert (gMock.SmcEfbs == APPLE_SMC_EFBS_BOOTER_APPLE);

  gMock.ForceEfmsTimeout = FALSE;
  gMock.HasSmcIo         = FALSE;
  gMock.SmcCommitCount   = 0;
  assert (gBS->StartImage ((EFI_HANDLE)0x1002, &ExitSize, NULL) == EFI_SUCCESS);
  assert (gMock.SmcCommitCount == 0);

  // Case E: ExitBootServices restores gBS->StartImage and updates gBS->Hdr.CRC32
  assert (gBS->StartImage != MockOrigStartImage);
  assert (gMock.ExitBsNotify != NULL);
  gMock.ExitBsNotify ((EFI_EVENT)0x2001, NULL);
  assert (gBS->StartImage == MockOrigStartImage);
  assert (gMock.CrcCalls == 2);
  assert (gMock.PoolAllocCount == gMock.PoolFreeCount);

  printf ("PASS: TestNestedStartReentrancyHighTplTimeoutAndExitBs\n");
}

int
main (void)
{
  TestNonT2Rejected ();
  TestParseDuplicateDryRunAndEventCleanup ();
  TestNonMacOsImagesPassThrough ();
  TestApfsPrebootVolumeGroupAndDiskBridgeVersion ();
  TestDiskBridgeVersionDeclinedFallsBackToFloor ();
  TestFloorOnlyEdgeResetAndHfsRecoveryDmg ();
  TestNestedStartReentrancyHighTplTimeoutAndExitBs ();
  printf ("All 7 T2MacBoot test suites passed.\n");
  return 0;
}
