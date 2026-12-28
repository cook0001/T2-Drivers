// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Daniel Cook (cook0001) and T2-Drivers contributors. All Rights Reserved.

#ifndef T2_MAC_BOOT_H
#define T2_MAC_BOOT_H

#include <AppleT2Protocols.h>

#ifndef T2_HOST_TEST
#include <Guid/EventGroup.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiDriverEntryPoint.h>
#include <Protocol/DevicePath.h>
#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleFileSystem.h>
#endif

#define T2_MAC_BOOT_MAX_PATH_CHARS  256U
#define T2_MAC_BOOT_MAX_DP_NODES    64U

// Private marker protocol GUID to guard against duplicate driver loads.
// 0105D5DD-9CD4-4B57-B5DC-19EB81448B85
#define T2_MAC_BOOT_PROTOCOL_GUID \
  { 0x0105D5DD, 0x9CD4, 0x4B57, { 0xB5, 0xDC, 0x19, 0xEB, 0x81, 0x44, 0x8B, 0x85 } }

typedef struct {
  BOOLEAN  FloorOnly;
  BOOLEAN  DryRun;
  BOOLEAN  Verbose;
} T2_MAC_BOOT_CONFIG;

VOID
T2MacBootParseLoadOptions (
  IN  CONST CHAR16        *Options OPTIONAL,
  IN  UINTN               OptionsSizeBytes,
  OUT T2_MAC_BOOT_CONFIG  *Config
  );

EFI_STATUS
EFIAPI
T2MacBootEntryPoint (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  );

#ifdef T2_HOST_TEST
VOID
T2MacBootResetDriverStateForTest (
  VOID
  );
#endif

#endif // T2_MAC_BOOT_H
