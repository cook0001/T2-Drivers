// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Daniel Cook (cook0001) and T2-Drivers contributors. All Rights Reserved.

#include "T2ShutdownFix.h"

STATIC EFI_GUID  mT2ShutdownFixProtocolGuid     = T2_SHUTDOWN_FIX_PROTOCOL_GUID;
STATIC EFI_GUID  mAppleSystemInfoProtocolGuid   = APPLE_T2_SYSTEM_INFO_PROTOCOL_GUID;
STATIC EFI_GUID  mEfiOSInfoProtocolGuid         = APPLE_T2_OS_INFO_PROTOCOL_GUID;
STATIC EFI_GUID  mAppleGebkProtocolGuid         = APPLE_T2_GEBK_PROTOCOL_GUID;
STATIC EFI_GUID  mAppleSmcIoProtocolGuid        = APPLE_T2_SMC_IO_PROTOCOL_GUID;
STATIC EFI_GUID  mAppleRtcRamProtocolGuid       = APPLE_T2_RTC_RAM_PROTOCOL_GUID;
STATIC EFI_GUID  mAppleDebugLogProtocolGuid     = APPLE_T2_DEBUG_LOG_PROTOCOL_GUID;
STATIC EFI_GUID  mAppleLoginWindowEnterGuid     = APPLE_EFI_LOGIN_WINDOW_ENTER_GUID;
STATIC EFI_GUID  mAppleLoginWindowExitGuid      = APPLE_EFI_LOGIN_WINDOW_EXIT_GUID;
STATIC EFI_GUID  mAppleBootInfoVariableGuid     = APPLE_BOOT_INFO_VARIABLE_GUID;
STATIC EFI_GUID  mAppleBootVariableGuid         = APPLE_BOOT_VARIABLE_GUID;

STATIC EFI_RESET_SYSTEM    mOrigResetSystem       = NULL;
STATIC EFI_EVENT           mExitBootServicesEvent = NULL;
STATIC EFI_EVENT           mVirtualAddressEvent   = NULL;
STATIC T2_SHUTDOWN_CONFIG  mConfig                = { T2_STEP_ALL, FALSE, FALSE };
STATIC BOOLEAN             mBootServicesExited    = FALSE;
STATIC BOOLEAN             mInShutdownHook        = FALSE;

#ifdef T2_HOST_TEST
VOID
T2ResetDriverStateForTest (
  VOID
  )
{
  mOrigResetSystem       = NULL;
  mExitBootServicesEvent = NULL;
  mVirtualAddressEvent   = NULL;
  mConfig.StepMask       = T2_STEP_ALL;
  mConfig.DryRun         = FALSE;
  mConfig.Verbose        = FALSE;
  mBootServicesExited    = FALSE;
  mInShutdownHook        = FALSE;
}
#endif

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
VOID
T2LogTrace (
  IN CONST CHAR8  *Message
  )
{
  EFI_STATUS                   Status;
  APPLE_T2_DEBUG_LOG_PROTOCOL  *DebugLog;

  if (!mConfig.Verbose || gBS == NULL) {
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
T2ParseLoadOptions (
  IN  CONST CHAR16        *Options OPTIONAL,
  IN  UINTN               OptionsSizeBytes,
  OUT T2_SHUTDOWN_CONFIG  *Config
  )
{
  UINTN    MaxChars;
  UINTN    Pos;
  UINTN    Start;
  UINTN    Len;
  UINT32   ExplicitSteps;
  BOOLEAN  HasExplicitSteps;

  Config->StepMask = T2_STEP_ALL;
  Config->DryRun   = FALSE;
  Config->Verbose  = FALSE;

  if (Options == NULL || OptionsSizeBytes < sizeof (CHAR16)) {
    return;
  }

  MaxChars         = OptionsSizeBytes / sizeof (CHAR16);
  Pos              = 0;
  ExplicitSteps    = 0;
  HasExplicitSteps = FALSE;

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

    if (T2TokenEqualsAscii (&Options[Start], Len, "--all")) {
      ExplicitSteps    |= T2_STEP_ALL;
      HasExplicitSteps  = TRUE;
    } else if (T2TokenEqualsAscii (&Options[Start], Len, "--osinfo")) {
      ExplicitSteps    |= T2_STEP_OSINFO;
      HasExplicitSteps  = TRUE;
    } else if (T2TokenEqualsAscii (&Options[Start], Len, "--hbkp")) {
      ExplicitSteps    |= T2_STEP_HBKP;
      HasExplicitSteps  = TRUE;
    } else if (T2TokenEqualsAscii (&Options[Start], Len, "--lw-events")) {
      ExplicitSteps    |= T2_STEP_LW_EVENTS;
      HasExplicitSteps  = TRUE;
    } else if (T2TokenEqualsAscii (&Options[Start], Len, "--wlf")) {
      ExplicitSteps    |= T2_STEP_WLF;
      HasExplicitSteps  = TRUE;
    } else if (T2TokenEqualsAscii (&Options[Start], Len, "--debuglog")) {
      ExplicitSteps    |= T2_STEP_DEBUGLOG;
      HasExplicitSteps  = TRUE;
    } else if (T2TokenEqualsAscii (&Options[Start], Len, "--dry-run")) {
      Config->DryRun = TRUE;
    } else if (T2TokenEqualsAscii (&Options[Start], Len, "--verbose")
               || T2TokenEqualsAscii (&Options[Start], Len, "-v"))
    {
      Config->Verbose = TRUE;
    }
  }

  if (HasExplicitSteps) {
    Config->StepMask = ExplicitSteps;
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
T2SignalNamedEvent (
  IN EFI_GUID  *EventGuid
  )
{
  EFI_STATUS  Status;
  EFI_HANDLE  Handle;

  // Matches boot.efi EfiLibNamedEventSignal (0x2869f): install then immediately uninstall.
  Handle = NULL;
  Status = gBS->InstallProtocolInterface (
                  &Handle,
                  EventGuid,
                  EFI_NATIVE_INTERFACE,
                  NULL
                  );
  if (!EFI_ERROR (Status)) {
    gBS->UninstallProtocolInterface (Handle, EventGuid, NULL);
  }
}

STATIC
VOID
T2RunOsInfoStep (
  VOID
  )
{
  EFI_STATUS                 Status;
  APPLE_T2_OS_INFO_PROTOCOL  *OsInfo;

  OsInfo = NULL;
  Status = gBS->LocateProtocol (&mEfiOSInfoProtocolGuid, NULL, (VOID **)&OsInfo);
  if (EFI_ERROR (Status) || OsInfo == NULL) {
    return;
  }

  if (OsInfo->Revision >= 1 && OsInfo->OSName != NULL) {
    OsInfo->OSName ("macOS 11.0");
  }
  if (OsInfo->Revision >= 2 && OsInfo->OSVendor != NULL) {
    OsInfo->OSVendor ("Apple Inc.");
  }
}

STATIC
VOID
T2DeleteNvramIfPresent (
  IN CHAR16    *Name,
  IN EFI_GUID  *VendorGuid
  )
{
  EFI_STATUS  Status;
  UINTN       Size;
  UINT8       Probe;

  Size   = sizeof (Probe);
  Status = gRT->GetVariable (Name, VendorGuid, NULL, &Size, &Probe);
  if (!EFI_ERROR (Status) || Status == EFI_BUFFER_TOO_SMALL) {
    gRT->SetVariable (Name, VendorGuid, 0, 0, NULL);
  }
}

STATIC
VOID
T2RunHbkpCleanupStep (
  VOID
  )
{
  EFI_STATUS                Status;
  APPLE_T2_GEBK_PROTOCOL    *Gebk;
  APPLE_T2_SMC_IO_PROTOCOL  *SmcIo;
  UINT8                     KeyBuf[APPLE_SMC_HBKP_SIZE];
  UINTN                     KeySize;
  UINTN                     Index;
  BOOLEAN                   NonZero;
  CHAR16                    VarBootInfoPayload[] = L"boot-info-payload";
  CHAR16                    VarBootNote[]        = L"boot-note";

  T2DeleteNvramIfPresent (VarBootInfoPayload, &mAppleBootInfoVariableGuid);
  T2DeleteNvramIfPresent (VarBootNote, &mAppleBootVariableGuid);

  Gebk   = NULL;
  Status = gBS->LocateProtocol (&mAppleGebkProtocolGuid, NULL, (VOID **)&Gebk);
  if (!EFI_ERROR (Status) && Gebk != NULL && Gebk->GetKey != NULL && Gebk->EraseKey != NULL) {
    ZeroMem (KeyBuf, sizeof (KeyBuf));
    KeySize = sizeof (KeyBuf);
    Status  = Gebk->GetKey (Gebk, APPLE_SMC_KEY_HBKP, KeyBuf, &KeySize);
    T2SecureZeroMem (KeyBuf, sizeof (KeyBuf));
    if (!EFI_ERROR (Status) && KeySize == sizeof (KeyBuf)) {
      Gebk->EraseKey (Gebk, APPLE_SMC_KEY_HBKP);
      return;
    }
  }

  SmcIo  = NULL;
  Status = gBS->LocateProtocol (&mAppleSmcIoProtocolGuid, NULL, (VOID **)&SmcIo);
  if (!EFI_ERROR (Status) && SmcIo != NULL && SmcIo->SmcReadValue != NULL && SmcIo->SmcWriteValue != NULL) {
    ZeroMem (KeyBuf, sizeof (KeyBuf));
    Status = SmcIo->SmcReadValue (SmcIo, APPLE_SMC_KEY_HBKP, (UINT8)sizeof (KeyBuf), KeyBuf);
    if (!EFI_ERROR (Status)) {
      NonZero = FALSE;
      for (Index = 0; Index < sizeof (KeyBuf); ++Index) {
        if (KeyBuf[Index] != 0) {
          NonZero = TRUE;
          break;
        }
      }
      T2SecureZeroMem (KeyBuf, sizeof (KeyBuf));
      if (NonZero) {
        SmcIo->SmcWriteValue (SmcIo, APPLE_SMC_KEY_HBKP, (UINT8)sizeof (KeyBuf), KeyBuf);
      }
    }
  }
}

STATIC
VOID
T2RunLoginWindowEventsStep (
  VOID
  )
{
  T2SignalNamedEvent (&mAppleLoginWindowEnterGuid);
  T2SignalNamedEvent (&mAppleLoginWindowExitGuid);
}

STATIC
VOID
T2RunRtcWlfStep (
  VOID
  )
{
  EFI_STATUS                 Status;
  APPLE_T2_RTC_RAM_PROTOCOL  *RtcRam;
  // boot.efi EB.WL.WLF shutdown record: version 0x01, ResetSystem 0x40, LoginWindow shutdown 0x1E.
  CONST UINT8                WlfRecord[APPLE_RTC_WLF_SIZE] = { 0x01, 0x40, 0x1E, 0x00 };

  RtcRam = NULL;
  Status = gBS->LocateProtocol (&mAppleRtcRamProtocolGuid, NULL, (VOID **)&RtcRam);
  if (EFI_ERROR (Status) || RtcRam == NULL || RtcRam->WriteMemory == NULL) {
    return;
  }

  // Write via AppleRtcRam so firmware updates Apple's RTC CMOS checksums safely.
  RtcRam->WriteMemory (RtcRam, WlfRecord, sizeof (WlfRecord), APPLE_RTC_WLF_OFFSET);
}

STATIC
VOID
T2RunDebugLogFlushStep (
  VOID
  )
{
  EFI_STATUS                   Status;
  APPLE_T2_DEBUG_LOG_PROTOCOL  *DebugLog;

  DebugLog = NULL;
  Status   = gBS->LocateProtocol (&mAppleDebugLogProtocolGuid, NULL, (VOID **)&DebugLog);
  if (EFI_ERROR (Status)
      || DebugLog == NULL
      || DebugLog->Revision < APPLE_DEBUG_LOG_MIN_REVISION
      || DebugLog->WriteFiles == NULL)
  {
    return;
  }

  DebugLog->WriteFiles ();
}

STATIC
VOID
EFIAPI
T2WrapResetSystem (
  IN EFI_RESET_TYPE  ResetType,
  IN EFI_STATUS      ResetStatus,
  IN UINTN           DataSize,
  IN VOID            *ResetData OPTIONAL
  )
{
  if (ResetType == EfiResetShutdown
      && !mBootServicesExited
      && !mInShutdownHook
      && T2GetCurrentTpl () <= TPL_CALLBACK)
  {
    mInShutdownHook = TRUE;
    T2LogTrace ("T2SD: EfiResetShutdown hook active\n");

    if ((mConfig.StepMask & T2_STEP_OSINFO) != 0) {
      T2LogTrace ("T2SD: step=osinfo\n");
      T2RunOsInfoStep ();
    }
    if ((mConfig.StepMask & T2_STEP_HBKP) != 0) {
      T2LogTrace ("T2SD: step=hbkp\n");
      T2RunHbkpCleanupStep ();
    }
    if ((mConfig.StepMask & T2_STEP_LW_EVENTS) != 0) {
      T2LogTrace ("T2SD: step=lw-events\n");
      T2RunLoginWindowEventsStep ();
    }
    if ((mConfig.StepMask & T2_STEP_WLF) != 0) {
      T2LogTrace ("T2SD: step=wlf\n");
      T2RunRtcWlfStep ();
    }
    if ((mConfig.StepMask & T2_STEP_DEBUGLOG) != 0) {
      T2LogTrace ("T2SD: step=debuglog\n");
      T2RunDebugLogFlushStep ();
    }
  }

  mOrigResetSystem (ResetType, ResetStatus, DataSize, ResetData);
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

  // Unhook cleanly when loaded after OpenRuntime (normal order). If another
  // driver wrapped ResetSystem after us, stay passive via mBootServicesExited.
  if (gRT != NULL && gRT->ResetSystem == T2WrapResetSystem && mOrigResetSystem != NULL) {
    OldTpl           = gBS->RaiseTPL (TPL_HIGH_LEVEL);
    gRT->ResetSystem = mOrigResetSystem;
    gRT->Hdr.CRC32   = 0;
    gBS->CalculateCrc32 (gRT, gRT->Hdr.HeaderSize, &gRT->Hdr.CRC32);
    gBS->RestoreTPL (OldTpl);
  }
}

STATIC
VOID
EFIAPI
T2OnVirtualAddressChange (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  (VOID)Event;
  (VOID)Context;

  if (mOrigResetSystem != NULL) {
    gRT->ConvertPointer (0, (VOID **)&mOrigResetSystem);
  }
}

EFI_STATUS
EFIAPI
T2ShutdownFixEntryPoint (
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

  if (gBS == NULL || gRT == NULL || gRT->ResetSystem == NULL) {
    return EFI_UNSUPPORTED;
  }

  // Strictly gate to Apple T2 (Gibraltar) hardware at runtime.
  if (!T2IsGibraltarPlatform ()) {
    DEBUG ((DEBUG_INFO, "T2SD: Non-T2 platform detected, unloading\n"));
    return EFI_UNSUPPORTED;
  }

  Existing = NULL;
  Status   = gBS->LocateProtocol (&mT2ShutdownFixProtocolGuid, NULL, &Existing);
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
    T2ParseLoadOptions (
      (CONST CHAR16 *)LoadedImage->LoadOptions,
      LoadedImage->LoadOptionsSize,
      &mConfig
      );
  } else {
    T2ParseLoadOptions (NULL, 0, &mConfig);
  }

  DEBUG ((
    DEBUG_INFO,
    "T2SD: Gibraltar T2 detected (steps=0x%02x dryRun=%u verbose=%u)\n",
    mConfig.StepMask,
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

  Status = gBS->CreateEventEx (
                  EVT_NOTIFY_SIGNAL,
                  TPL_NOTIFY,
                  T2OnVirtualAddressChange,
                  NULL,
                  &gEfiEventVirtualAddressChangeGuid,
                  &mVirtualAddressEvent
                  );
  if (EFI_ERROR (Status)) {
    gBS->CloseEvent (mExitBootServicesEvent);
    mExitBootServicesEvent = NULL;
    return Status;
  }

  MarkerHandle = NULL;
  Status       = gBS->InstallProtocolInterface (
                        &MarkerHandle,
                        &mT2ShutdownFixProtocolGuid,
                        EFI_NATIVE_INTERFACE,
                        NULL
                        );
  if (EFI_ERROR (Status)) {
    gBS->CloseEvent (mVirtualAddressEvent);
    gBS->CloseEvent (mExitBootServicesEvent);
    mVirtualAddressEvent   = NULL;
    mExitBootServicesEvent = NULL;
    return Status;
  }

  OldTpl           = gBS->RaiseTPL (TPL_HIGH_LEVEL);
  mOrigResetSystem = gRT->ResetSystem;
  gRT->ResetSystem = T2WrapResetSystem;
  gRT->Hdr.CRC32   = 0;
  gBS->CalculateCrc32 (gRT, gRT->Hdr.HeaderSize, &gRT->Hdr.CRC32);
  gBS->RestoreTPL (OldTpl);

  return EFI_SUCCESS;
}
