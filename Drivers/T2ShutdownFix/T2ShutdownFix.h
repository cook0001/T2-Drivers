// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Daniel Cook (cook0001) and T2-Drivers contributors. All Rights Reserved.

#ifndef T2_SHUTDOWN_FIX_H
#define T2_SHUTDOWN_FIX_H

#include <AppleT2Protocols.h>

#ifndef T2_HOST_TEST
#include <Guid/EventGroup.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiDriverEntryPoint.h>
#include <Library/UefiRuntimeServicesTableLib.h>
#include <Protocol/LoadedImage.h>
#endif

// Step bitmask for A/B isolation via config.plist UEFI -> Drivers -> Arguments.
#define T2_STEP_OSINFO    (1U << 0)
#define T2_STEP_HBKP      (1U << 1)
#define T2_STEP_LW_EVENTS (1U << 2)
#define T2_STEP_WLF       (1U << 3)
#define T2_STEP_DEBUGLOG  (1U << 4)
#define T2_STEP_ALL       (T2_STEP_OSINFO | T2_STEP_HBKP | T2_STEP_LW_EVENTS | T2_STEP_WLF | T2_STEP_DEBUGLOG)

// Private marker protocol GUID to guard against duplicate driver loads.
// 9B4E7C12-4A8D-4F31-9E20-5C1B8D6A3F01
#define T2_SHUTDOWN_FIX_PROTOCOL_GUID \
  { 0x9B4E7C12, 0x4A8D, 0x4F31, { 0x9E, 0x20, 0x5C, 0x1B, 0x8D, 0x6A, 0x3F, 0x01 } }

typedef struct {
  UINT32   StepMask;
  BOOLEAN  DryRun;
  BOOLEAN  Verbose;
} T2_SHUTDOWN_CONFIG;

VOID
T2ParseLoadOptions (
  IN  CONST CHAR16        *Options OPTIONAL,
  IN  UINTN               OptionsSizeBytes,
  OUT T2_SHUTDOWN_CONFIG  *Config
  );

EFI_STATUS
EFIAPI
T2ShutdownFixEntryPoint (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  );

#ifdef T2_HOST_TEST
VOID
T2ResetDriverStateForTest (
  VOID
  );
#endif

#endif // T2_SHUTDOWN_FIX_H
