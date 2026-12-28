// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Daniel Cook (cook0001) and T2-Drivers contributors. All Rights Reserved.

#ifndef T2_SEP_DIAG_H
#define T2_SEP_DIAG_H

#include <AppleT2Protocols.h>

#ifndef T2_HOST_TEST
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/UefiApplicationEntryPoint.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>
#include <Protocol/LoadedImage.h>
#include <Protocol/PciIo.h>
#include <Protocol/SimpleFileSystem.h>
#endif

// Opt-in experimental SEP probe/recovery actions (all OFF by default; default mode is read-only).
#define T2_SEP_ACTION_DRAIN           (1U << 0)
#define T2_SEP_ACTION_REARM           (1U << 1)
#define T2_SEP_ACTION_FLR             (1U << 2)
#define T2_SEP_ACTION_PING            (1U << 3)
#define T2_SEP_ACTION_PROBE_EP7       (1U << 4)
#define T2_SEP_ACTION_COMMIT_MACBOOT  (1U << 5)

#define T2_SEP_DIAG_REPORT_CAPACITY   (512U * 1024U)
#define T2_SEP_DIAG_SUMMARY_CAPACITY  2048U
#define T2_SEP_DIAG_DEBUG_LOG_CAP     (128U * 1024U)
#define T2_SEP_DIAG_PING_TIMEOUT_MS   2000U
#define T2_SEP_DIAG_EP7_TIMEOUT_MS    5000U
#define T2_SEP_DIAG_MAX_PING_REPLIES  4U
#define T2_SEP_DIAG_MAX_DRAIN_MSGS    64U
#define T2_SEP_DIAG_MAX_NVRAM_VARS   1024U
#define T2_SEP_DIAG_MAX_CAP_HOPS     48U

typedef struct {
  UINT32   ActionMask;
  BOOLEAN  DryRun;
  BOOLEAN  NoFile;
  BOOLEAN  NoPause;
  BOOLEAN  Verbose;
} T2_SEP_DIAG_CONFIG;

VOID
T2SepDiagParseLoadOptions (
  IN  CONST CHAR16        *Options OPTIONAL,
  IN  UINTN               OptionsSizeBytes,
  OUT T2_SEP_DIAG_CONFIG  *Config
  );

BOOLEAN
T2SepDiagShouldRedactVar (
  IN CONST CHAR16  *Name
  );

EFI_STATUS
EFIAPI
T2SepDiagEntryPoint (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  );

#endif // T2_SEP_DIAG_H
