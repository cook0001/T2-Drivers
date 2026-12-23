// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Daniel Cook (cook0001) and T2-Drivers contributors. All Rights Reserved.

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "T2ShutdownFix.h"

EFI_BOOT_SERVICES     *gBS = NULL;
EFI_RUNTIME_SERVICES  *gRT = NULL;

EFI_GUID gEfiLoadedImageProtocolGuid =
  { 0x5B1B31A1, 0x9562, 0x11D2, { 0x8E, 0x3F, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B } };
EFI_GUID gEfiEventExitBootServicesGuid =
  { 0x27ABF055, 0xB1B8, 0x4C26, { 0x80, 0x48, 0x74, 0x8F, 0x37, 0xBA, 0xA2, 0xDF } };
EFI_GUID gEfiEventVirtualAddressChangeGuid =
  { 0x13FA7698, 0xC831, 0x49C7, { 0x87, 0xEA, 0x8F, 0x43, 0xFC, 0xC2, 0x51, 0x96 } };

static const EFI_GUID kMarkerGuid   = T2_SHUTDOWN_FIX_PROTOCOL_GUID;
static const EFI_GUID kSysInfoGuid  = APPLE_T2_SYSTEM_INFO_PROTOCOL_GUID;
static const EFI_GUID kOsInfoGuid   = APPLE_T2_OS_INFO_PROTOCOL_GUID;
static const EFI_GUID kGebkGuid     = APPLE_T2_GEBK_PROTOCOL_GUID;
static const EFI_GUID kSmcIoGuid    = APPLE_T2_SMC_IO_PROTOCOL_GUID;
static const EFI_GUID kRtcRamGuid   = APPLE_T2_RTC_RAM_PROTOCOL_GUID;
static const EFI_GUID kDebugLogGuid = APPLE_T2_DEBUG_LOG_PROTOCOL_GUID;
static const EFI_GUID kLwEnterGuid  = APPLE_EFI_LOGIN_WINDOW_ENTER_GUID;
static const EFI_GUID kLwExitGuid   = APPLE_EFI_LOGIN_WINDOW_EXIT_GUID;
static const EFI_GUID kBootInfoGuid = APPLE_BOOT_INFO_VARIABLE_GUID;
static const EFI_GUID kBootVarGuid  = APPLE_BOOT_VARIABLE_GUID;

static BOOLEAN
GuidEq (const EFI_GUID *A, const EFI_GUID *B)
{
  return memcmp (A, B, sizeof (EFI_GUID)) == 0;
}

#define MAX_EVENTS 64

typedef struct {
  char      Trace[MAX_EVENTS][64];
  int       TraceCount;

  BOOLEAN   HasSysInfo;
  BOOLEAN   SysInfoNullFn;
  BOOLEAN   IsGibraltar;
  VOID      *SysInfoPassedThis;

  BOOLEAN   MarkerInstalled;
  EFI_TPL   CurrentTpl;

  BOOLEAN   HasOsInfo;
  UINTN     OsInfoRevision;
  char      LastOsName[64];
  char      LastOsVendor[64];

  BOOLEAN   HasBootInfoPayload;
  BOOLEAN   HasBootNote;
  int       DeletedBootInfoPayload;
  int       DeletedBootNote;

  BOOLEAN   HasGebk;
  BOOLEAN   GebkHasHbkp;
  int       GebkEraseCalls;
  UINT32    GebkEraseKey;

  BOOLEAN   HasSmcIo;
  UINT8     SmcHbkp[32];
  int       SmcReadCalls;
  int       SmcWriteCalls;
  UINT8     SmcWrittenHbkp[32];

  BOOLEAN   HasRtcRam;
  int       RtcWriteCalls;
  UINTN     RtcWriteOffset;
  UINTN     RtcWriteSize;
  UINT8     RtcWritten[16];

  BOOLEAN   HasDebugLog;
  UINTN     DebugLogRevision;
  int       DebugLogPrintCalls;
  int       DebugLogWriteFilesCalls;

  EFI_EVENT_NOTIFY  ExitBsNotify;
  EFI_EVENT_NOTIFY  VacNotify;
  BOOLEAN           FailSecondCreateEvent;
  int               CreateEventCalls;
  int               CloseEventCalls;

  int             OrigResetCalls;
  EFI_RESET_TYPE  OrigResetType;
  EFI_STATUS      OrigResetStatus;
  UINTN           OrigResetDataSize;
  VOID            *OrigResetData;
  BOOLEAN         TriggerReentryOnReset;

  int             CrcCalls;
  int             ConvertPointerCalls;

  EFI_LOADED_IMAGE_PROTOCOL  LoadedImage;
} MOCK_STATE;

static MOCK_STATE gMock;

static void
RecordTrace (const char *Entry)
{
  assert (gMock.TraceCount < MAX_EVENTS);
  snprintf (gMock.Trace[gMock.TraceCount++], sizeof (gMock.Trace[0]), "%s", Entry);
}

static BOOLEAN EFIAPI
MockIsGibraltar (APPLE_T2_SYSTEM_INFO_PROTOCOL *This)
{
  gMock.SysInfoPassedThis = This;
  return gMock.IsGibraltar;
}

static VOID EFIAPI
MockOsName (CONST CHAR8 *Name)
{
  snprintf (gMock.LastOsName, sizeof (gMock.LastOsName), "%s", Name);
  RecordTrace ("osinfo:name");
}

static VOID EFIAPI
MockOsVendor (CONST CHAR8 *Vendor)
{
  snprintf (gMock.LastOsVendor, sizeof (gMock.LastOsVendor), "%s", Vendor);
  RecordTrace ("osinfo:vendor");
}

static EFI_STATUS EFIAPI
MockGebkGetKey (APPLE_T2_GEBK_PROTOCOL *This, UINT32 Key, VOID *Buf, UINTN *Size)
{
  (VOID)This;
  if (!gMock.GebkHasHbkp || Key != APPLE_SMC_KEY_HBKP || *Size < 32) {
    return EFI_NOT_FOUND;
  }
  memset (Buf, 0xA5, 32);
  *Size = 32;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockGebkEraseKey (APPLE_T2_GEBK_PROTOCOL *This, UINT32 Key)
{
  (VOID)This;
  gMock.GebkEraseCalls++;
  gMock.GebkEraseKey = Key;
  RecordTrace ("hbkp:gebk_erase");
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockSmcRead (APPLE_T2_SMC_IO_PROTOCOL *This, UINT32 Key, UINT8 Size, UINT8 *Value)
{
  (VOID)This;
  gMock.SmcReadCalls++;
  if (Key != APPLE_SMC_KEY_HBKP || Size != 32) {
    return EFI_NOT_FOUND;
  }
  memcpy (Value, gMock.SmcHbkp, 32);
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockSmcWrite (APPLE_T2_SMC_IO_PROTOCOL *This, UINT32 Key, UINT8 Size, CONST UINT8 *Value)
{
  (VOID)This;
  assert (Key == APPLE_SMC_KEY_HBKP && Size == 32);
  gMock.SmcWriteCalls++;
  memcpy (gMock.SmcWrittenHbkp, Value, 32);
  RecordTrace ("hbkp:smc_zero");
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockRtcWrite (APPLE_T2_RTC_RAM_PROTOCOL *This, CONST UINT8 *Buf, UINTN Size, UINTN Addr)
{
  (VOID)This;
  assert (Size <= sizeof (gMock.RtcWritten));
  gMock.RtcWriteCalls++;
  gMock.RtcWriteOffset = Addr;
  gMock.RtcWriteSize   = Size;
  memcpy (gMock.RtcWritten, Buf, Size);
  RecordTrace ("wlf:rtc_write");
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockDebugLogPrint (CONST CHAR8 *Msg)
{
  (VOID)Msg;
  gMock.DebugLogPrintCalls++;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockDebugLogWriteFiles (VOID)
{
  gMock.DebugLogWriteFilesCalls++;
  RecordTrace ("debuglog:write");
  return EFI_SUCCESS;
}

static APPLE_T2_SYSTEM_INFO_PROTOCOL  gSysInfoProto;
static APPLE_T2_OS_INFO_PROTOCOL      gOsInfoProto;
static APPLE_T2_GEBK_PROTOCOL         gGebkProto;
static APPLE_T2_SMC_IO_PROTOCOL       gSmcIoProto;
static APPLE_T2_RTC_RAM_PROTOCOL      gRtcRamProto;
static APPLE_T2_DEBUG_LOG_PROTOCOL    gDebugLogProto;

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
MockLocateProtocol (EFI_GUID *Protocol, VOID *Registration, VOID **Interface)
{
  (VOID)Registration;
  if (GuidEq (Protocol, &kMarkerGuid)) {
    if (gMock.MarkerInstalled) {
      *Interface = (VOID *)0x1234;
      return EFI_SUCCESS;
    }
    return EFI_NOT_FOUND;
  }
  if (GuidEq (Protocol, &kSysInfoGuid)) {
    if (!gMock.HasSysInfo) return EFI_NOT_FOUND;
    gSysInfoProto.Revision    = 1;
    gSysInfoProto.IsGibraltar = gMock.SysInfoNullFn ? NULL : MockIsGibraltar;
    *Interface                = &gSysInfoProto;
    return EFI_SUCCESS;
  }
  if (GuidEq (Protocol, &kOsInfoGuid)) {
    if (!gMock.HasOsInfo) return EFI_NOT_FOUND;
    gOsInfoProto.Revision = gMock.OsInfoRevision;
    gOsInfoProto.OSName   = MockOsName;
    gOsInfoProto.OSVendor = MockOsVendor;
    *Interface            = &gOsInfoProto;
    return EFI_SUCCESS;
  }
  if (GuidEq (Protocol, &kGebkGuid)) {
    if (!gMock.HasGebk) return EFI_NOT_FOUND;
    gGebkProto.Revision = 1;
    gGebkProto.GetKey   = MockGebkGetKey;
    gGebkProto.EraseKey = MockGebkEraseKey;
    *Interface          = &gGebkProto;
    return EFI_SUCCESS;
  }
  if (GuidEq (Protocol, &kSmcIoGuid)) {
    if (!gMock.HasSmcIo) return EFI_NOT_FOUND;
    gSmcIoProto.Revision      = 0x33;
    gSmcIoProto.SmcReadValue  = MockSmcRead;
    gSmcIoProto.SmcWriteValue = MockSmcWrite;
    *Interface                = &gSmcIoProto;
    return EFI_SUCCESS;
  }
  if (GuidEq (Protocol, &kRtcRamGuid)) {
    if (!gMock.HasRtcRam) return EFI_NOT_FOUND;
    gRtcRamProto.WriteMemory = MockRtcWrite;
    *Interface               = &gRtcRamProto;
    return EFI_SUCCESS;
  }
  if (GuidEq (Protocol, &kDebugLogGuid)) {
    if (!gMock.HasDebugLog) return EFI_NOT_FOUND;
    gDebugLogProto.Revision   = gMock.DebugLogRevision;
    gDebugLogProto.Print      = MockDebugLogPrint;
    gDebugLogProto.WriteFiles = MockDebugLogWriteFiles;
    *Interface                = &gDebugLogProto;
    return EFI_SUCCESS;
  }
  return EFI_NOT_FOUND;
}

static EFI_STATUS EFIAPI
MockHandleProtocol (EFI_HANDLE Handle, EFI_GUID *Protocol, VOID **Interface)
{
  (VOID)Handle;
  if (GuidEq (Protocol, &gEfiLoadedImageProtocolGuid)) {
    *Interface = &gMock.LoadedImage;
    return EFI_SUCCESS;
  }
  return EFI_NOT_FOUND;
}

static EFI_STATUS EFIAPI
MockInstallProtocolInterface (EFI_HANDLE *Handle, EFI_GUID *Protocol, UINT32 Type, VOID *Interface)
{
  (VOID)Type;
  (VOID)Interface;
  if (*Handle == NULL) {
    *Handle = (EFI_HANDLE)0xCAFE;
  }
  if (GuidEq (Protocol, &kMarkerGuid)) {
    gMock.MarkerInstalled = TRUE;
  } else if (GuidEq (Protocol, &kLwEnterGuid)) {
    RecordTrace ("lw:enter_install");
  } else if (GuidEq (Protocol, &kLwExitGuid)) {
    RecordTrace ("lw:exit_install");
  }
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockUninstallProtocolInterface (EFI_HANDLE Handle, EFI_GUID *Protocol, VOID *Interface)
{
  (VOID)Handle;
  (VOID)Interface;
  if (GuidEq (Protocol, &kLwEnterGuid)) {
    RecordTrace ("lw:enter_uninstall");
  } else if (GuidEq (Protocol, &kLwExitGuid)) {
    RecordTrace ("lw:exit_uninstall");
  }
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
  if (gMock.FailSecondCreateEvent && gMock.CreateEventCalls == 2) {
    return EFI_DEVICE_ERROR;
  }
  if (GuidEq (Group, &gEfiEventExitBootServicesGuid)) {
    gMock.ExitBsNotify = NotifyFn;
    *Event             = (EFI_EVENT)0x1001;
  } else if (GuidEq (Group, &gEfiEventVirtualAddressChangeGuid)) {
    gMock.VacNotify = NotifyFn;
    *Event          = (EFI_EVENT)0x1002;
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
MockCalculateCrc32 (VOID *Data, UINTN Size, UINT32 *Crc32)
{
  (VOID)Data;
  (VOID)Size;
  gMock.CrcCalls++;
  *Crc32 = 0xDEADBEEFU ^ (UINT32)gMock.CrcCalls;
  return EFI_SUCCESS;
}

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

static EFI_STATUS EFIAPI
MockGetVariable (CHAR16 *Name, EFI_GUID *Guid, UINT32 *Attr, UINTN *Size, VOID *Data)
{
  (VOID)Attr;
  (VOID)Data;
  if (GuidEq (Guid, &kBootInfoGuid) && Str16Eq (Name, L"boot-info-payload") && gMock.HasBootInfoPayload) {
    *Size = 64;
    return EFI_BUFFER_TOO_SMALL;
  }
  if (GuidEq (Guid, &kBootVarGuid) && Str16Eq (Name, L"boot-note") && gMock.HasBootNote) {
    *Size = 1;
    return EFI_SUCCESS;
  }
  return EFI_NOT_FOUND;
}

static EFI_STATUS EFIAPI
MockSetVariable (CHAR16 *Name, EFI_GUID *Guid, UINT32 Attr, UINTN Size, VOID *Data)
{
  (VOID)Attr;
  if (Size == 0 && Data == NULL) {
    if (GuidEq (Guid, &kBootInfoGuid) && Str16Eq (Name, L"boot-info-payload")) {
      gMock.DeletedBootInfoPayload++;
      gMock.HasBootInfoPayload = FALSE;
      RecordTrace ("nvram:del_boot_info_payload");
    } else if (GuidEq (Guid, &kBootVarGuid) && Str16Eq (Name, L"boot-note")) {
      gMock.DeletedBootNote++;
      gMock.HasBootNote = FALSE;
      RecordTrace ("nvram:del_boot_note");
    }
  }
  return EFI_SUCCESS;
}

static VOID EFIAPI
MockOrigResetSystem (EFI_RESET_TYPE ResetType, EFI_STATUS ResetStatus, UINTN DataSize, VOID *ResetData)
{
  gMock.OrigResetCalls++;
  gMock.OrigResetType     = ResetType;
  gMock.OrigResetStatus   = ResetStatus;
  gMock.OrigResetDataSize = DataSize;
  gMock.OrigResetData     = ResetData;
  RecordTrace ("orig:reset");

  if (gMock.TriggerReentryOnReset) {
    gMock.TriggerReentryOnReset = FALSE;
    gRT->ResetSystem (EfiResetShutdown, EFI_SUCCESS, 0, NULL);
  }
}

static VOID EFIAPI
MockConvertedResetSystem (EFI_RESET_TYPE ResetType, EFI_STATUS ResetStatus, UINTN DataSize, VOID *ResetData)
{
  gMock.OrigResetCalls++;
  gMock.OrigResetType     = ResetType;
  gMock.OrigResetStatus   = ResetStatus;
  gMock.OrigResetDataSize = DataSize;
  gMock.OrigResetData     = ResetData;
  RecordTrace ("converted:reset");
}

static EFI_STATUS EFIAPI
MockConvertPointer (UINTN DebugDisposition, VOID **Address)
{
  (VOID)DebugDisposition;
  gMock.ConvertPointerCalls++;
  if (*Address == (VOID *)MockOrigResetSystem) {
    *Address = (VOID *)MockConvertedResetSystem;
  }
  return EFI_SUCCESS;
}

static EFI_BOOT_SERVICES     gMockBS;
static EFI_RUNTIME_SERVICES  gMockRT;
static EFI_SYSTEM_TABLE      gMockST;

static void
ResetMockEnv (const CHAR16 *LoadOptions)
{
  memset (&gMock, 0, sizeof (gMock));
  T2ResetDriverStateForTest ();

  gMock.HasSysInfo        = TRUE;
  gMock.IsGibraltar       = TRUE;
  gMock.CurrentTpl        = TPL_APPLICATION;
  gMock.HasOsInfo         = TRUE;
  gMock.OsInfoRevision    = 3;
  gMock.HasGebk           = TRUE;
  gMock.GebkHasHbkp       = TRUE;
  gMock.HasSmcIo          = TRUE;
  gMock.HasRtcRam         = TRUE;
  gMock.HasDebugLog       = TRUE;
  gMock.DebugLogRevision  = 0x10000;

  if (LoadOptions != NULL) {
    UINTN Len = 0;
    while (LoadOptions[Len] != 0) ++Len;
    gMock.LoadedImage.LoadOptions     = (VOID *)(uintptr_t)LoadOptions;
    gMock.LoadedImage.LoadOptionsSize = (UINT32)((Len + 1) * sizeof (CHAR16));
  }

  gMockBS.RaiseTPL                 = MockRaiseTPL;
  gMockBS.RestoreTPL               = MockRestoreTPL;
  gMockBS.LocateProtocol           = MockLocateProtocol;
  gMockBS.HandleProtocol           = MockHandleProtocol;
  gMockBS.InstallProtocolInterface = MockInstallProtocolInterface;
  gMockBS.UninstallProtocolInterface = MockUninstallProtocolInterface;
  gMockBS.CreateEventEx            = MockCreateEventEx;
  gMockBS.CloseEvent               = MockCloseEvent;
  gMockBS.CalculateCrc32           = MockCalculateCrc32;

  gMockRT.Hdr.HeaderSize  = sizeof (EFI_RUNTIME_SERVICES);
  gMockRT.Hdr.CRC32       = 0;
  gMockRT.GetVariable     = MockGetVariable;
  gMockRT.SetVariable     = MockSetVariable;
  gMockRT.ResetSystem     = MockOrigResetSystem;
  gMockRT.ConvertPointer  = MockConvertPointer;

  gBS = &gMockBS;
  gRT = &gMockRT;
}

static void
TestNonT2Rejected (void)
{
  ResetMockEnv (NULL);
  gMock.HasSysInfo = FALSE;
  assert (T2ShutdownFixEntryPoint ((EFI_HANDLE)1, &gMockST) == EFI_UNSUPPORTED);
  assert (gRT->ResetSystem == MockOrigResetSystem);

  ResetMockEnv (NULL);
  gMock.IsGibraltar = FALSE;
  assert (T2ShutdownFixEntryPoint ((EFI_HANDLE)1, &gMockST) == EFI_UNSUPPORTED);
  assert (gMock.SysInfoPassedThis == &gSysInfoProto);
  assert (gRT->ResetSystem == MockOrigResetSystem);

  ResetMockEnv (NULL);
  gMock.SysInfoNullFn = TRUE;
  assert (T2ShutdownFixEntryPoint ((EFI_HANDLE)1, &gMockST) == EFI_UNSUPPORTED);
  assert (gRT->ResetSystem == MockOrigResetSystem);
}

static void
TestDuplicateAndEventFailureCleanup (void)
{
  ResetMockEnv (NULL);
  assert (T2ShutdownFixEntryPoint ((EFI_HANDLE)1, &gMockST) == EFI_SUCCESS);
  assert (gRT->ResetSystem != MockOrigResetSystem);
  assert (gMock.CrcCalls == 1);

  assert (T2ShutdownFixEntryPoint ((EFI_HANDLE)2, &gMockST) == EFI_ALREADY_STARTED);
  assert (gMock.CrcCalls == 1);

  ResetMockEnv (NULL);
  gMock.FailSecondCreateEvent = TRUE;
  assert (T2ShutdownFixEntryPoint ((EFI_HANDLE)1, &gMockST) == EFI_DEVICE_ERROR);
  assert (gMock.CloseEventCalls == 1);
  assert (gRT->ResetSystem == MockOrigResetSystem);
}

static void
TestFullShutdownSequenceAndOrder (void)
{
  const UINT8 ExpectedWlf[4] = { 0x01, 0x40, 0x1E, 0x00 };

  ResetMockEnv (L"--verbose");
  gMock.HasBootInfoPayload = TRUE;
  gMock.HasBootNote        = TRUE;

  assert (T2ShutdownFixEntryPoint ((EFI_HANDLE)1, &gMockST) == EFI_SUCCESS);
  gRT->ResetSystem (EfiResetShutdown, EFI_SUCCESS, 0, NULL);

  assert (strcmp (gMock.LastOsName, "macOS 11.0") == 0);
  assert (strcmp (gMock.LastOsVendor, "Apple Inc.") == 0);
  assert (gMock.DeletedBootInfoPayload == 1);
  assert (gMock.DeletedBootNote == 1);
  assert (gMock.GebkEraseCalls == 1);
  assert (gMock.GebkEraseKey == APPLE_SMC_KEY_HBKP);
  assert (gMock.SmcReadCalls == 0);
  assert (gMock.RtcWriteCalls == 1);
  assert (gMock.RtcWriteOffset == 0xB0);
  assert (gMock.RtcWriteSize == 4);
  assert (memcmp (gMock.RtcWritten, ExpectedWlf, 4) == 0);
  assert (gMock.DebugLogWriteFilesCalls == 1);
  assert (gMock.DebugLogPrintCalls >= 5);
  assert (gMock.OrigResetCalls == 1);
  assert (gMock.OrigResetType == EfiResetShutdown);

  const char *Expected[] = {
    "osinfo:name",
    "osinfo:vendor",
    "nvram:del_boot_info_payload",
    "nvram:del_boot_note",
    "hbkp:gebk_erase",
    "lw:enter_install",
    "lw:enter_uninstall",
    "lw:exit_install",
    "lw:exit_uninstall",
    "wlf:rtc_write",
    "debuglog:write",
    "orig:reset"
  };
  assert (gMock.TraceCount == (int)(sizeof (Expected) / sizeof (Expected[0])));
  for (int i = 0; i < gMock.TraceCount; ++i) {
    assert (strcmp (gMock.Trace[i], Expected[i]) == 0);
  }
}

static void
TestHbkpSmcFallbackAndZeroSkip (void)
{
  ResetMockEnv (L"--hbkp");
  gMock.HasGebk = FALSE;
  memset (gMock.SmcHbkp, 0x5A, 32);
  memset (gMock.SmcWrittenHbkp, 0xFF, 32);

  assert (T2ShutdownFixEntryPoint ((EFI_HANDLE)1, &gMockST) == EFI_SUCCESS);
  gRT->ResetSystem (EfiResetShutdown, EFI_SUCCESS, 0, NULL);

  assert (gMock.SmcReadCalls == 1);
  assert (gMock.SmcWriteCalls == 1);
  for (int i = 0; i < 32; ++i) {
    assert (gMock.SmcWrittenHbkp[i] == 0);
  }
  assert (gMock.RtcWriteCalls == 0);
  assert (gMock.DebugLogWriteFilesCalls == 0);

  ResetMockEnv (L"--hbkp");
  gMock.HasGebk = FALSE;
  memset (gMock.SmcHbkp, 0x00, 32);

  assert (T2ShutdownFixEntryPoint ((EFI_HANDLE)1, &gMockST) == EFI_SUCCESS);
  gRT->ResetSystem (EfiResetShutdown, EFI_SUCCESS, 0, NULL);

  assert (gMock.SmcReadCalls == 1);
  assert (gMock.SmcWriteCalls == 0);
}

static void
TestIndividualStepFlagsAndDryRun (void)
{
  T2_SHUTDOWN_CONFIG Cfg;

  T2ParseLoadOptions (NULL, 0, &Cfg);
  assert (Cfg.StepMask == T2_STEP_ALL && !Cfg.DryRun && !Cfg.Verbose);

  T2ParseLoadOptions (L"  --WLF\t--LW-EVENTS  ", sizeof (L"  --WLF\t--LW-EVENTS  "), &Cfg);
  assert (Cfg.StepMask == (T2_STEP_WLF | T2_STEP_LW_EVENTS));

  T2ParseLoadOptions (L"T2ShutdownFix.efi --osinfo --wlf", sizeof (L"T2ShutdownFix.efi --osinfo --wlf"), &Cfg);
  assert (Cfg.StepMask == (T2_STEP_OSINFO | T2_STEP_WLF));

  T2ParseLoadOptions (L"--dry-run -v", sizeof (L"--dry-run -v"), &Cfg);
  assert (Cfg.StepMask == T2_STEP_ALL && Cfg.DryRun && Cfg.Verbose);

  ResetMockEnv (L"--dry-run");
  assert (T2ShutdownFixEntryPoint ((EFI_HANDLE)1, &gMockST) == EFI_SUCCESS);
  assert (gRT->ResetSystem == MockOrigResetSystem);

  ResetMockEnv (L"--wlf");
  assert (T2ShutdownFixEntryPoint ((EFI_HANDLE)1, &gMockST) == EFI_SUCCESS);
  gRT->ResetSystem (EfiResetShutdown, EFI_SUCCESS, 0, NULL);
  assert (gMock.TraceCount == 2);
  assert (strcmp (gMock.Trace[0], "wlf:rtc_write") == 0);
  assert (strcmp (gMock.Trace[1], "orig:reset") == 0);
}

static void
TestNonShutdownResetReentryAndHighTpl (void)
{
  ResetMockEnv (NULL);
  assert (T2ShutdownFixEntryPoint ((EFI_HANDLE)1, &gMockST) == EFI_SUCCESS);
  gRT->ResetSystem (EfiResetCold, EFI_SUCCESS, 0, NULL);
  gRT->ResetSystem (EfiResetWarm, EFI_SUCCESS, 0, NULL);
  assert (gMock.TraceCount == 2);
  assert (strcmp (gMock.Trace[0], "orig:reset") == 0);
  assert (strcmp (gMock.Trace[1], "orig:reset") == 0);
  assert (gMock.RtcWriteCalls == 0);

  ResetMockEnv (NULL);
  assert (T2ShutdownFixEntryPoint ((EFI_HANDLE)1, &gMockST) == EFI_SUCCESS);
  gMock.CurrentTpl = TPL_NOTIFY;
  gRT->ResetSystem (EfiResetShutdown, EFI_SUCCESS, 0, NULL);
  assert (gMock.TraceCount == 1);
  assert (strcmp (gMock.Trace[0], "orig:reset") == 0);

  ResetMockEnv (L"--wlf");
  assert (T2ShutdownFixEntryPoint ((EFI_HANDLE)1, &gMockST) == EFI_SUCCESS);
  gMock.TriggerReentryOnReset = TRUE;
  gRT->ResetSystem (EfiResetShutdown, EFI_SUCCESS, 0, NULL);
  assert (gMock.RtcWriteCalls == 1);
  assert (gMock.OrigResetCalls == 2);
}

static void
TestExitBootServicesUnhookAndRuntimeConversion (void)
{
  ResetMockEnv (NULL);
  assert (T2ShutdownFixEntryPoint ((EFI_HANDLE)1, &gMockST) == EFI_SUCCESS);
  assert (gRT->ResetSystem != MockOrigResetSystem);
  assert (gMock.ExitBsNotify != NULL);
  gMock.ExitBsNotify ((EFI_EVENT)0x1001, NULL);
  assert (gRT->ResetSystem == MockOrigResetSystem);
  assert (gMock.CrcCalls == 2);

  ResetMockEnv (NULL);
  assert (T2ShutdownFixEntryPoint ((EFI_HANDLE)1, &gMockST) == EFI_SUCCESS);
  EFI_RESET_SYSTEM OurWrapper = gRT->ResetSystem;
  gRT->ResetSystem = MockOrigResetSystem;
  gMock.ExitBsNotify ((EFI_EVENT)0x1001, NULL);
  gMock.VacNotify ((EFI_EVENT)0x1002, NULL);
  assert (gMock.ConvertPointerCalls == 1);

  OurWrapper (EfiResetShutdown, EFI_SUCCESS, 0, NULL);
  assert (gMock.TraceCount == 1);
  assert (strcmp (gMock.Trace[0], "converted:reset") == 0);
  assert (gMock.RtcWriteCalls == 0);
}

int
main (void)
{
  TestNonT2Rejected ();
  TestDuplicateAndEventFailureCleanup ();
  TestFullShutdownSequenceAndOrder ();
  TestHbkpSmcFallbackAndZeroSkip ();
  TestIndividualStepFlagsAndDryRun ();
  TestNonShutdownResetReentryAndHighTpl ();
  TestExitBootServicesUnhookAndRuntimeConversion ();
  printf ("All 7 T2ShutdownFix test suites passed.\n");
  return 0;
}
