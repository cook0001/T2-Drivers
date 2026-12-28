// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Daniel Cook (cook0001) and T2-Drivers contributors. All Rights Reserved.

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "T2SepDiag.h"

EFI_BOOT_SERVICES     *gBS = NULL;
EFI_RUNTIME_SERVICES  *gRT = NULL;
EFI_SYSTEM_TABLE      *gST = NULL;

EFI_GUID gEfiLoadedImageProtocolGuid =
  { 0x5B1B31A1, 0x9562, 0x11D2, { 0x8E, 0x3F, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B } };
EFI_GUID gEfiEventExitBootServicesGuid =
  { 0x27ABF055, 0xB1B8, 0x4C26, { 0x80, 0x48, 0x74, 0x8F, 0x37, 0xBA, 0xA2, 0xDF } };
EFI_GUID gEfiEventVirtualAddressChangeGuid =
  { 0x13FA7698, 0xC831, 0x49C7, { 0x87, 0xEA, 0x8F, 0x43, 0xFC, 0xC2, 0x51, 0x96 } };
EFI_GUID gEfiPciIoProtocolGuid =
  { 0x4CF5B200, 0x68B8, 0x4CA5, { 0x9E, 0xEC, 0xB2, 0x3E, 0x3F, 0x50, 0x02, 0x9A } };
EFI_GUID gEfiSimpleFileSystemProtocolGuid =
  { 0x964E5B22, 0x6459, 0x11D2, { 0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B } };

static const EFI_GUID kSysInfoGuid    = APPLE_T2_SYSTEM_INFO_PROTOCOL_GUID;
static const EFI_GUID kOsInfoGuid     = APPLE_T2_OS_INFO_PROTOCOL_GUID;
static const EFI_GUID kGebkGuid       = APPLE_T2_GEBK_PROTOCOL_GUID;
static const EFI_GUID kSmcIoGuid      = APPLE_T2_SMC_IO_PROTOCOL_GUID;
static const EFI_GUID kRtcRamGuid     = APPLE_T2_RTC_RAM_PROTOCOL_GUID;
static const EFI_GUID kDebugLogGuid   = APPLE_T2_DEBUG_LOG_PROTOCOL_GUID;
static const EFI_GUID kSepProtoGuid   = APPLE_T2_SEP_PROTOCOL_GUID;
static const EFI_GUID kSecureBootGuid = APPLE_T2_SECURE_BOOT_PROTOCOL_GUID;
static const EFI_GUID kImg4VerifyGuid = APPLE_T2_IMG4_VERIFICATION_PROTOCOL_GUID;
static const EFI_GUID kDevCtrlGuid    = APPLE_T2_DEVICE_CONTROL_PROTOCOL_GUID;
static const EFI_GUID kRestartDataGuid = APPLE_T2_RESTART_DATA_PROTOCOL_GUID;
static const EFI_GUID kApfsUnlockGuid = APPLE_T2_APFS_UNLOCK_PROTOCOL_GUID;
static const EFI_GUID kBootPolicyGuid = APPLE_T2_BOOT_POLICY_PROTOCOL_GUID;
static const EFI_GUID kApfsVolInfoGuid = APPLE_T2_APFS_VOLUME_INFO_GUID;
static const EFI_GUID kSecArchGuid    = T2_EFI_SECURITY_ARCH_PROTOCOL_GUID;
static const EFI_GUID kSec2ArchGuid   = T2_EFI_SECURITY2_ARCH_PROTOCOL_GUID;

static const EFI_GUID kAppleBootGuid       = APPLE_BOOT_VARIABLE_GUID;
static const EFI_GUID kAppleSecureBootGuid = APPLE_SECURE_BOOT_VARIABLE_GUID;
static const EFI_GUID kAppleFailedBootGuid = APPLE_FAILED_BOOT_VARIABLE_GUID;
static const EFI_GUID kOpenCoreGuid        = OPENCORE_VENDOR_VARIABLE_GUID;

#define MAX_PCI_DEVS     8
#define MAX_NVRAM_ITEMS  16
#define MAX_FIFO_MSGS    8
#define MAX_MMIO_TRACE   128

typedef struct {
  UINTN   Seg, Bus, Dev, Func;
  UINT8   Cfg[256];
  BOOLEAN SimulateFlrClear;
  int     FlrCrsPollsLeft;

  BOOLEAN    Bar4AllOnes;
  UINT8      ActiveBarIndex;
  EFI_STATUS MemReadForceStatus;
  BOOLEAN    ExposeBarAttributes;
  UINT32     InboxCtrl;
  UINT32  OutboxCtrl;
  UINT32  StatusReg;
  UINT32  IntDisable;
  UINT32  IntEnable;
  UINT32  AkfCtrl0;
  UINT32  AkfCtrl1;

  BOOLEAN StuckInboxNotEmpty;
  UINT32  Fifo[MAX_FIFO_MSGS][4];
  int     FifoHead;
  int     FifoCount;

  int     Bar4ReadCalls;
  int     Bar4MsgReadCalls;
  int     Bar4WriteCalls;
  int     PciWriteCalls;

  EFI_PCI_IO_PROTOCOL Proto;
} MOCK_PCI_DEV;

typedef struct {
  EFI_GUID     Guid;
  CHAR16       Name[64];
  UINT32       Attrs;
  UINT8        Data[1024];
  UINTN        DataSize;
  BOOLEAN      IsSensitive;
} MOCK_NVRAM_ITEM;

typedef struct {
  BOOLEAN  HasSysInfo;
  BOOLEAN  IsGibraltar;
  BOOLEAN  HasGebk;
  BOOLEAN  GebkNonZero;
  BOOLEAN  HasSmcIo;
  BOOLEAN  SmcHbkpNonZero;
  INT8     SmcMssd;
  UINT8    SmcMssp;
  UINT8    SmcEfbs;
  UINT8    SmcEfms;
  UINT8    SmcBbif;
  UINT8    SmcCommitReplyEfms;
  UINT8    SmcCommitBbifAfter;
  int      SmcCommitPollDelay;
  int      SmcCommitPollLeft;
  int      SmcWriteCalls;
  UINT8    SmcWrittenEfmu[16];
  UINT8    SmcWrittenEfro[16];
  UINT8    SmcWrittenEfmv[32];
  UINT8    SmcWrittenEfbsLog[8];
  int      SmcWrittenEfbsCount;
  BOOLEAN  HasApfsSystemVol;
  APPLE_T2_APFS_VOLUME_INFO ApfsSystemVol;
  BOOLEAN  HasRtcRam;
  UINT8    RtcWlf[4];
  UINT8    RtcHibMagic[4];
  BOOLEAN  HasRtcHibMagic;
  int      RtcForbiddenKeyReads;
  BOOLEAN  HasDebugLog;
  char     DebugLogData[512];
  UINT32   DebugLogLost;
  BOOLEAN  DebugLogStallPos;
  BOOLEAN  HasSepProto;
  VOID     *SepProtoPciIoOverride;
  EFI_STATUS SepOolSendStatus;
  EFI_STATUS SepOolRecvStatus;
  EFI_STATUS SepSendStatus;
  EFI_STATUS SepRecvStatus;
  UINT64   SepReplyMsg;
  UINT64   SepReplyQueue[4];
  int      SepReplyQueueLen;
  UINT64   SepLastSentMsg;
  UINT32   SepLastTimeoutMs;
  UINT8    SepLastRecvEp;
  int      SepOolSendCalls;
  int      SepOolRecvCalls;
  UINT8    SepLastOolSendEp;
  UINT8    SepLastOolRecvEp;
  UINTN    SepLastOolSendSize;
  UINTN    SepLastOolRecvSize;
  UINT8    SepCapturedSendPayload[96];
  UINT8    SepMockRecvPayload[128];
  UINTN    SepMockRecvPayloadLen;
  VOID     *SepBoundSendBuf;
  VOID     *SepBoundRecvBuf;
  int      SepSendCalls;
  int      SepRecvCalls;
  int      PciBufFailOnCall;
  int      PciBufAllocCalls;
  int      PciBufFreeCalls;
  BOOLEAN  PciBufZeroedOnFree;
  BOOLEAN  HasSecureBoot;
  UINTN    SbRevision;
  UINT8    SbPolicy;
  UINT8    SbFailReason;
  UINT8    SbKernelFailReason;
  UINT8    SbWinPolicy;
  UINT8    SbWinFailReason;
  int      SbWinQueryCalls;
  BOOLEAN  HasExtraAppleProtos;
  int      ApfsUnlockHandleCount;
  BOOLEAN  HasTime;
  EFI_TIME Now;

  int           PciCount;
  MOCK_PCI_DEV  PciDevs[MAX_PCI_DEVS];
  char          MmioTrace[MAX_MMIO_TRACE][48];
  int           MmioTraceCount;

  int              NvramCount;
  MOCK_NVRAM_ITEM  Nvram[MAX_NVRAM_ITEMS];
  BOOLEAN          ForceSmallNameRetryOnce;
  BOOLEAN          DidSmallNameRetry;
  int              SensitivePayloadReadViolations;
  int              NvramCalls;

  BOOLEAN     HasEsp;
  BOOLEAN     PreExistingFile;
  int         DeletedExistingCount;
  int         FsOpenCalls;
  CHAR16      SavedFileName[64];
  char        SavedReport[T2_SEP_DIAG_REPORT_CAPACITY];
  UINTN       SavedReportSize;

  // Fallback ESP enumeration handles (0xE510, 0xE511, 0xE512)
  int         ExtraEspCount;
  UINTN       ExtraEspPrio[4];
  BOOLEAN     ExtraEspReadOnly[4];
  EFI_HANDLE  LastWrittenEspHandle;

  char     ConsoleBuf[T2_SEP_DIAG_REPORT_CAPACITY];
  UINTN    ConsoleLen;
  int      DebugLogPrints;
  int      ConInResetCalls;
  int      WaitForEventCalls;
  int      ReadKeyCalls;
  UINT64   TotalStallUs;

  int      PoolAllocCount;
  int      PoolFreeCount;

  EFI_LOADED_IMAGE_PROTOCOL  LoadedImage;
} MOCK_ENV;

static MOCK_ENV gEnv;

static EFI_STATUS EFIAPI MockAllocatePool (EFI_MEMORY_TYPE Type, UINTN Size, VOID **Buffer);
static EFI_STATUS EFIAPI MockFreePool (VOID *Buffer);

static void
TraceOp (const char *Entry)
{
  if (gEnv.MmioTraceCount < MAX_MMIO_TRACE) {
    snprintf (gEnv.MmioTrace[gEnv.MmioTraceCount++], sizeof (gEnv.MmioTrace[0]), "%s", Entry);
  }
}

static void
SetCfg16 (MOCK_PCI_DEV *Dev, UINT32 Off, UINT16 Val)
{
  Dev->Cfg[Off]     = (UINT8)(Val & 0xFFU);
  Dev->Cfg[Off + 1] = (UINT8)((Val >> 8) & 0xFFU);
}

static void
SetCfg32 (MOCK_PCI_DEV *Dev, UINT32 Off, UINT32 Val)
{
  Dev->Cfg[Off]     = (UINT8)(Val & 0xFFU);
  Dev->Cfg[Off + 1] = (UINT8)((Val >> 8) & 0xFFU);
  Dev->Cfg[Off + 2] = (UINT8)((Val >> 16) & 0xFFU);
  Dev->Cfg[Off + 3] = (UINT8)((Val >> 24) & 0xFFU);
}

static UINT16
GetCfg16 (const MOCK_PCI_DEV *Dev, UINT32 Off)
{
  return (UINT16)(Dev->Cfg[Off] | ((UINT16)Dev->Cfg[Off + 1] << 8));
}

static UINT32
GetCfg32 (const MOCK_PCI_DEV *Dev, UINT32 Off)
{
  return (UINT32)Dev->Cfg[Off]
         | ((UINT32)Dev->Cfg[Off + 1] << 8)
         | ((UINT32)Dev->Cfg[Off + 2] << 16)
         | ((UINT32)Dev->Cfg[Off + 3] << 24);
}

static MOCK_PCI_DEV *
PciDevFromProto (EFI_PCI_IO_PROTOCOL *This)
{
  for (int i = 0; i < gEnv.PciCount; ++i) {
    if (&gEnv.PciDevs[i].Proto == This) {
      return &gEnv.PciDevs[i];
    }
  }
  return NULL;
}

static EFI_STATUS EFIAPI
MockPciAllocateBuffer (
  EFI_PCI_IO_PROTOCOL  *This,
  EFI_ALLOCATE_TYPE    Type,
  EFI_MEMORY_TYPE      MemoryType,
  UINTN                Pages,
  VOID                 **HostAddress,
  UINT64               Attributes
  )
{
  (VOID)This;
  assert (Type == AllocateAnyPages && MemoryType == EfiBootServicesData && Pages > 0 && HostAddress != NULL && Attributes == 0);
  int CallNum = ++gEnv.PciBufAllocCalls;
  if (gEnv.PciBufFailOnCall > 0 && CallNum == gEnv.PciBufFailOnCall) {
    *HostAddress = NULL;
    return EFI_OUT_OF_RESOURCES;
  }
  VOID *Mem = malloc (Pages * 4096U);
  if (Mem == NULL) {
    *HostAddress = NULL;
    return EFI_OUT_OF_RESOURCES;
  }
  memset (Mem, 0xA5, Pages * 4096U);
  *HostAddress = Mem;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockPciFreeBuffer (
  EFI_PCI_IO_PROTOCOL  *This,
  UINTN                Pages,
  VOID                 *HostAddress
  )
{
  (VOID)This;
  assert (Pages > 0 && HostAddress != NULL);
  const UINT8 *B = (const UINT8 *)HostAddress;
  BOOLEAN AllZero = TRUE;
  for (UINTN i = 0; i < Pages * 4096U; ++i) {
    if (B[i] != 0U) {
      AllZero = FALSE;
      break;
    }
  }
  if (!AllZero) {
    gEnv.PciBufZeroedOnFree = FALSE;
  }
  free (HostAddress);
  gEnv.PciBufFreeCalls++;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockPciGetLocation (EFI_PCI_IO_PROTOCOL *This, UINTN *Seg, UINTN *Bus, UINTN *Dev, UINTN *Func)
{
  MOCK_PCI_DEV *D = PciDevFromProto (This);
  assert (D != NULL);
  *Seg  = D->Seg;
  *Bus  = D->Bus;
  *Dev  = D->Dev;
  *Func = D->Func;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockPciCfgRead (EFI_PCI_IO_PROTOCOL *This, EFI_PCI_IO_PROTOCOL_WIDTH Width, UINT32 Offset, UINTN Count, VOID *Buffer)
{
  MOCK_PCI_DEV *D = PciDevFromProto (This);
  assert (D != NULL);

  if (Offset == 0x00 && Width == EfiPciIoWidthUint16 && D->FlrCrsPollsLeft > 0) {
    D->FlrCrsPollsLeft--;
    *(UINT16 *)Buffer = 0xFFFFU;
    return EFI_SUCCESS;
  }

  UINTN ElemSize = (Width == EfiPciIoWidthUint8) ? 1U : (Width == EfiPciIoWidthUint16) ? 2U : 4U;
  assert (Offset + ElemSize * Count <= sizeof (D->Cfg));
  memcpy (Buffer, &D->Cfg[Offset], ElemSize * Count);
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockPciCfgWrite (EFI_PCI_IO_PROTOCOL *This, EFI_PCI_IO_PROTOCOL_WIDTH Width, UINT32 Offset, UINTN Count, VOID *Buffer)
{
  MOCK_PCI_DEV *D = PciDevFromProto (This);
  assert (D != NULL);
  D->PciWriteCalls++;

  UINTN ElemSize = (Width == EfiPciIoWidthUint8) ? 1U : (Width == EfiPciIoWidthUint16) ? 2U : 4U;
  assert (Offset + ElemSize * Count <= sizeof (D->Cfg));

  // Detect PCIe FLR initiation at DevCtl (CapOff 0x50 + 0x08 = 0x58, bit 15)
  if (Width == EfiPciIoWidthUint16 && Offset == 0x58 && ((*(UINT16 *)Buffer) & 0x8000U) != 0) {
    TraceOp ("pci:flr");
    if (D->SimulateFlrClear) {
      SetCfg16 (D, 0x04, 0x0000U); // Clear MSE/BME
      SetCfg32 (D, 0x20, 0x00000004U); // Zero 64-bit BAR4 low address bits
      SetCfg32 (D, 0x24, 0x00000000U); // Zero BAR4 high bits
    }
    return EFI_SUCCESS;
  }

  memcpy (&D->Cfg[Offset], Buffer, ElemSize * Count);
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockPciGetBarAttributes (EFI_PCI_IO_PROTOCOL *This, UINT8 BarIndex, UINT64 *Supports, VOID **Resources)
{
  MOCK_PCI_DEV *D = PciDevFromProto (This);
  assert (D != NULL);
  if (Supports != NULL) {
    *Supports = 0;
  }
  if (!D->ExposeBarAttributes || BarIndex != D->ActiveBarIndex) {
    return EFI_UNSUPPORTED;
  }
  UINT8 *Desc = NULL;
  EFI_STATUS St = MockAllocatePool (EfiBootServicesData, 46U, (VOID **)&Desc);
  if (EFI_ERROR (St)) {
    return St;
  }
  memset (Desc, 0, 46U);
  Desc[0] = 0x8AU; // ACPI QWORD Address Space Descriptor
  Desc[1] = 43U;
  Desc[2] = 0U;
  Desc[3] = 0x00U; // Memory
  UINT64 Addr = ((UINT64)GetCfg32 (D, 0x24) << 32) | (UINT64)(GetCfg32 (D, 0x20) & ~0x0FU);
  UINT64 Len  = 0x10000ULL;
  memcpy (&Desc[14], &Addr, sizeof (Addr));
  memcpy (&Desc[38], &Len, sizeof (Len));
  if (Resources != NULL) {
    *Resources = Desc;
  } else {
    MockFreePool (Desc);
  }
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockPciMemRead (EFI_PCI_IO_PROTOCOL *This, EFI_PCI_IO_PROTOCOL_WIDTH Width, UINT8 BarIndex, UINT64 Offset, UINTN Count, VOID *Buffer)
{
  MOCK_PCI_DEV *D = PciDevFromProto (This);
  assert (D != NULL);
  assert (Width == EfiPciIoWidthUint32 && Count == 1);
  if (D->MemReadForceStatus != EFI_SUCCESS) {
    return D->MemReadForceStatus;
  }
  if (BarIndex != D->ActiveBarIndex) {
    return EFI_UNSUPPORTED;
  }
  D->Bar4ReadCalls++;

  UINT32 *Out = (UINT32 *)Buffer;
  if (D->Bar4AllOnes) {
    *Out = 0xFFFFFFFFU;
    return EFI_SUCCESS;
  }

  switch (Offset) {
    case APPLE_T2_SEPM_REG_INBOX_CTRL:
      if (D->StuckInboxNotEmpty || D->FifoHead < D->FifoCount) {
        *Out = D->InboxCtrl & ~APPLE_T2_SEPM_INBOX_EMPTY_BIT;
      } else {
        *Out = D->InboxCtrl | APPLE_T2_SEPM_INBOX_EMPTY_BIT;
      }
      return EFI_SUCCESS;
    case APPLE_T2_SEPM_REG_OUTBOX_CTRL:
      *Out = D->OutboxCtrl;
      return EFI_SUCCESS;
    case APPLE_T2_SEPM_REG_STATUS:
      *Out = D->StatusReg;
      return EFI_SUCCESS;
    case APPLE_T2_SEPM_REG_INT_DISABLE:
      *Out = D->IntDisable;
      return EFI_SUCCESS;
    case APPLE_T2_SEPM_REG_INT_ENABLE:
      *Out = D->IntEnable;
      return EFI_SUCCESS;
    case APPLE_T2_SEPM_REG_AKF_CTRL0:
      *Out = D->AkfCtrl0;
      return EFI_SUCCESS;
    case APPLE_T2_SEPM_REG_AKF_CTRL1:
      *Out = D->AkfCtrl1;
      return EFI_SUCCESS;
    case APPLE_T2_SEPM_REG_INBOX_MSG0:
    case APPLE_T2_SEPM_REG_INBOX_MSG1:
    case APPLE_T2_SEPM_REG_INBOX_MSG2:
    case APPLE_T2_SEPM_REG_INBOX_MSG3: {
      UINTN WordIdx = (UINTN)((Offset - APPLE_T2_SEPM_REG_INBOX_MSG0) / 4ULL);
      D->Bar4MsgReadCalls++;
      if (D->FifoHead < D->FifoCount) {
        *Out = D->Fifo[D->FifoHead][WordIdx];
        if (WordIdx == 3U) {
          TraceOp ("mmio:pop_msg");
          D->FifoHead++;
        }
      } else {
        *Out = 0xDEADBEEFU;
      }
      return EFI_SUCCESS;
    }
    default:
      *Out = 0;
      return EFI_SUCCESS;
  }
}

static EFI_STATUS EFIAPI
MockPciMemWrite (EFI_PCI_IO_PROTOCOL *This, EFI_PCI_IO_PROTOCOL_WIDTH Width, UINT8 BarIndex, UINT64 Offset, UINTN Count, VOID *Buffer)
{
  MOCK_PCI_DEV *D = PciDevFromProto (This);
  assert (D != NULL);
  assert (Width == EfiPciIoWidthUint32 && Count == 1 && BarIndex == D->ActiveBarIndex);
  D->Bar4WriteCalls++;

  UINT32 Val = *(UINT32 *)Buffer;
  switch (Offset) {
    case APPLE_T2_SEPM_REG_INT_DISABLE:
      D->IntDisable = Val;
      TraceOp ("mmio:int_disable");
      return EFI_SUCCESS;
    case APPLE_T2_SEPM_REG_INT_ENABLE:
      D->IntEnable = Val;
      TraceOp ("mmio:int_enable");
      return EFI_SUCCESS;
    case APPLE_T2_SEPM_REG_AKF_CTRL0:
      D->AkfCtrl0 = Val;
      TraceOp ("mmio:akf0");
      return EFI_SUCCESS;
    case APPLE_T2_SEPM_REG_AKF_CTRL1:
      D->AkfCtrl1 = Val;
      TraceOp ("mmio:akf1");
      return EFI_SUCCESS;
    default:
      return EFI_SUCCESS;
  }
}

static BOOLEAN EFIAPI
MockIsGibraltar (APPLE_T2_SYSTEM_INFO_PROTOCOL *This)
{
  (VOID)This;
  return gEnv.IsGibraltar;
}

static EFI_STATUS EFIAPI
MockGebkGetKey (APPLE_T2_GEBK_PROTOCOL *This, UINT32 Key, VOID *Buf, UINTN *Size)
{
  (VOID)This;
  if (Key != APPLE_SMC_KEY_HBKP || *Size < 32) {
    return EFI_NOT_FOUND;
  }
  memset (Buf, gEnv.GebkNonZero ? 0xAB : 0x00, 32);
  *Size = 32;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockSmcRead (APPLE_T2_SMC_IO_PROTOCOL *This, UINT32 Key, UINT8 Size, UINT8 *Value)
{
  (VOID)This;
  if (Key == APPLE_SMC_KEY_HBKP && Size == 32) {
    memset (Value, gEnv.SmcHbkpNonZero ? 0xCD : 0x00, 32);
    return EFI_SUCCESS;
  }
  if (Key == APPLE_SMC_KEY_MSSD && Size == 1) {
    Value[0] = (UINT8)gEnv.SmcMssd;
    return EFI_SUCCESS;
  }
  if (Key == APPLE_SMC_KEY_MSSP && Size == 1) {
    Value[0] = gEnv.SmcMssp;
    return EFI_SUCCESS;
  }
  if (Key == APPLE_SMC_KEY_EFBS && Size == 1) {
    Value[0] = gEnv.SmcEfbs;
    return EFI_SUCCESS;
  }
  if (Key == APPLE_SMC_KEY_EFMS && Size == 1) {
    if (gEnv.SmcCommitPollLeft > 0) {
      gEnv.SmcCommitPollLeft--;
      Value[0] = APPLE_SMC_EFMS_NOT_READY;
      return EFI_SUCCESS;
    }
    Value[0] = gEnv.SmcEfms;
    return EFI_SUCCESS;
  }
  if (Key == APPLE_SMC_KEY_BBIF && Size == 1) {
    Value[0] = gEnv.SmcBbif;
    return EFI_SUCCESS;
  }
  if (Key == APPLE_SMC_KEY_LSSB && Size == 2) {
    Value[0] = 0x01;
    Value[1] = 0x02;
    return EFI_SUCCESS;
  }
  return EFI_NOT_FOUND;
}

static EFI_STATUS EFIAPI
MockSmcWrite (APPLE_T2_SMC_IO_PROTOCOL *This, UINT32 Key, UINT8 Size, CONST UINT8 *Value)
{
  (VOID)This;
  gEnv.SmcWriteCalls++;
  if (Key == APPLE_SMC_KEY_EFMU && Size == APPLE_SMC_MACBOOT_UUID_SIZE) {
    memcpy (gEnv.SmcWrittenEfmu, Value, Size);
    return EFI_SUCCESS;
  }
  if (Key == APPLE_SMC_KEY_EFRO && Size == APPLE_SMC_MACBOOT_UUID_SIZE) {
    memcpy (gEnv.SmcWrittenEfro, Value, Size);
    return EFI_SUCCESS;
  }
  if (Key == APPLE_SMC_KEY_EFMV && Size == APPLE_SMC_BRIDGE_VERSION_SIZE) {
    memcpy (gEnv.SmcWrittenEfmv, Value, Size);
    return EFI_SUCCESS;
  }
  if (Key == APPLE_SMC_KEY_EFMS && Size == 1) {
    gEnv.SmcEfms = Value[0];
    return EFI_SUCCESS;
  }
  if (Key == APPLE_SMC_KEY_EFBS && Size == 1) {
    UINT8 Prev = gEnv.SmcEfbs;
    gEnv.SmcEfbs = Value[0];
    if (gEnv.SmcWrittenEfbsCount < 8) {
      gEnv.SmcWrittenEfbsLog[gEnv.SmcWrittenEfbsCount++] = Value[0];
    }
    if (Value[0] == APPLE_SMC_EFBS_MACBOOT_COMMIT) {
      assert (Prev != APPLE_SMC_EFBS_MACBOOT_COMMIT);
      assert (gEnv.SmcEfms == APPLE_SMC_EFMS_NOT_READY);
      TraceOp ("smc:macboot_commit");
      gEnv.SmcCommitPollLeft = gEnv.SmcCommitPollDelay;
      gEnv.SmcEfms           = gEnv.SmcCommitReplyEfms;
      if (gEnv.SmcCommitReplyEfms == APPLE_SMC_EFMS_OK) {
        gEnv.SmcBbif = gEnv.SmcCommitBbifAfter;
      }
    }
    return EFI_SUCCESS;
  }
  return EFI_UNSUPPORTED;
}

static EFI_STATUS EFIAPI
MockRtcRead (APPLE_T2_RTC_RAM_PROTOCOL *This, UINT8 *Buf, UINTN Size, UINTN Addr)
{
  (VOID)This;
  if (Addr == APPLE_RTC_WLF_OFFSET && Size == APPLE_RTC_WLF_SIZE) {
    memcpy (Buf, gEnv.RtcWlf, 4);
    return EFI_SUCCESS;
  }
  if (Addr == APPLE_RTC_HIBERNATE_MAGIC_OFFSET && Size == APPLE_RTC_HIBERNATE_MAGIC_SIZE) {
    if (!gEnv.HasRtcHibMagic) {
      return EFI_NOT_FOUND;
    }
    memcpy (Buf, gEnv.RtcHibMagic, 4);
    return EFI_SUCCESS;
  }
  if (Addr >= 0x84U && Addr < 0xB0U) {
    gEnv.RtcForbiddenKeyReads++;
  }
  return EFI_NOT_FOUND;
}

static EFI_STATUS EFIAPI
MockDebugLogPrint (CONST CHAR8 *Msg)
{
  (VOID)Msg;
  gEnv.DebugLogPrints++;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockDebugLogExtract (UINT32 *Position, UINTN *BufferSize, CHAR8 *Buffer, UINT32 *LostCharacters)
{
  UINTN Total = strlen (gEnv.DebugLogData);
  if (LostCharacters != NULL) {
    *LostCharacters = gEnv.DebugLogLost;
  }
  if (Position == NULL || BufferSize == NULL || *Position >= Total) {
    return (EFI_ERROR_BIT | 31U); // EFI_END_OF_FILE
  }
  UINTN Rem = Total - *Position;
  UINTN Copy = (Rem > 32U) ? 32U : Rem; // Force multi-chunk extraction in tests
  if (Copy > *BufferSize) {
    Copy = *BufferSize;
  }
  if (Buffer != NULL) {
    memcpy (Buffer, gEnv.DebugLogData + *Position, Copy);
  }
  *BufferSize = Copy;
  if (!gEnv.DebugLogStallPos) {
    *Position += (UINT32)Copy;
  }
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockSepSetOolSend (APPLE_T2_SEP_PROTOCOL *This, VOID *Buffer, UINTN Size, UINT8 Endpoint)
{
  (VOID)This;
  assert (Buffer != NULL && Size == APPLE_T2_SEP_SKS_OOL_SIZE);
  gEnv.SepOolSendCalls++;
  gEnv.SepLastOolSendEp   = Endpoint;
  gEnv.SepLastOolSendSize = Size;
  gEnv.SepBoundSendBuf    = Buffer;
  return gEnv.SepOolSendStatus;
}

static EFI_STATUS EFIAPI
MockSepSetOolRecv (APPLE_T2_SEP_PROTOCOL *This, VOID *Buffer, UINTN Size, UINT8 Endpoint)
{
  (VOID)This;
  assert (Buffer != NULL && Size == APPLE_T2_SEP_SKS_OOL_SIZE);
  gEnv.SepOolRecvCalls++;
  gEnv.SepLastOolRecvEp   = Endpoint;
  gEnv.SepLastOolRecvSize = Size;
  gEnv.SepBoundRecvBuf    = Buffer;
  return gEnv.SepOolRecvStatus;
}

static EFI_STATUS EFIAPI
MockSepSendMessage (APPLE_T2_SEP_PROTOCOL *This, CONST UINT64 *Message, UINT32 TimeoutMs)
{
  (VOID)This;
  assert (Message != NULL && (TimeoutMs == T2_SEP_DIAG_PING_TIMEOUT_MS || TimeoutMs == T2_SEP_DIAG_EP7_TIMEOUT_MS));
  TraceOp ("sep:send");
  gEnv.SepSendCalls++;
  gEnv.SepLastSentMsg   = *Message;
  gEnv.SepLastTimeoutMs = TimeoutMs;
  if (gEnv.SepBoundSendBuf != NULL) {
    memcpy (gEnv.SepCapturedSendPayload, gEnv.SepBoundSendBuf, sizeof (gEnv.SepCapturedSendPayload));
  }
  return gEnv.SepSendStatus;
}

static EFI_STATUS EFIAPI
MockSepRecvMessage (APPLE_T2_SEP_PROTOCOL *This, UINT64 *Message, UINT8 Endpoint, UINT32 TimeoutMs)
{
  (VOID)This;
  assert (Message != NULL && (TimeoutMs == T2_SEP_DIAG_PING_TIMEOUT_MS || TimeoutMs == T2_SEP_DIAG_EP7_TIMEOUT_MS));
  int CallIdx = gEnv.SepRecvCalls++;
  gEnv.SepLastRecvEp    = Endpoint;
  gEnv.SepLastTimeoutMs = TimeoutMs;
  if (CallIdx < gEnv.SepReplyQueueLen) {
    *Message = gEnv.SepReplyQueue[CallIdx];
  } else {
    *Message = gEnv.SepReplyMsg;
  }
  if (!EFI_ERROR (gEnv.SepRecvStatus) && gEnv.SepBoundRecvBuf != NULL && gEnv.SepMockRecvPayloadLen > 0) {
    memcpy (gEnv.SepBoundRecvBuf, gEnv.SepMockRecvPayload, gEnv.SepMockRecvPayloadLen);
  }
  return gEnv.SepRecvStatus;
}

static EFI_STATUS EFIAPI MockSbGetPolicy (APPLE_T2_SECURE_BOOT_PROTOCOL *This, UINT8 *Val) { (VOID)This; *Val = gEnv.SbPolicy; return EFI_SUCCESS; }
static EFI_STATUS EFIAPI MockSbGetFail (APPLE_T2_SECURE_BOOT_PROTOCOL *This, UINT8 *Val) { (VOID)This; *Val = gEnv.SbFailReason; return EFI_SUCCESS; }
static EFI_STATUS EFIAPI MockSbGetKFail (APPLE_T2_SECURE_BOOT_PROTOCOL *This, UINT8 *Val) { (VOID)This; *Val = gEnv.SbKernelFailReason; return EFI_SUCCESS; }
static EFI_STATUS EFIAPI MockSbGetWinPol (APPLE_T2_SECURE_BOOT_PROTOCOL *This, UINT8 *Val) { (VOID)This; gEnv.SbWinQueryCalls++; *Val = gEnv.SbWinPolicy; return EFI_SUCCESS; }
static EFI_STATUS EFIAPI MockSbGetWinFail (APPLE_T2_SECURE_BOOT_PROTOCOL *This, UINT8 *Val) { (VOID)This; gEnv.SbWinQueryCalls++; *Val = gEnv.SbWinFailReason; return EFI_SUCCESS; }

static APPLE_T2_SYSTEM_INFO_PROTOCOL  gMockSysInfo  = { 1, MockIsGibraltar };
static APPLE_T2_OS_INFO_PROTOCOL      gMockOsInfo   = { 2, NULL, NULL };
static APPLE_T2_GEBK_PROTOCOL         gMockGebk     = { 1, NULL, MockGebkGetKey, NULL };
static APPLE_T2_SMC_IO_PROTOCOL       gMockSmcIo    = { 1, MockSmcRead, MockSmcWrite };
static APPLE_T2_RTC_RAM_PROTOCOL      gMockRtcRam   = { NULL, MockRtcRead, NULL };
static APPLE_T2_DEBUG_LOG_PROTOCOL    gMockDebugLog = { 0x10000, MockDebugLogPrint, MockDebugLogExtract, NULL, NULL };
static APPLE_T2_SEP_PROTOCOL          gMockSepProto = {
  0x20000, NULL, NULL, MockSepSetOolRecv, MockSepSetOolSend, MockSepSendMessage, MockSepRecvMessage
};
static APPLE_T2_SECURE_BOOT_PROTOCOL  gMockSbProto  = {
  0x10000, NULL, NULL, NULL,
  MockSbGetPolicy, MockSbGetFail, NULL, MockSbGetKFail, NULL,
  NULL, NULL, MockSbGetWinPol, MockSbGetWinFail, NULL
};
static UINTN gMockSimpleProtoRev = 0x10000;
static CHAR16 gMockFirmwareVendor[] = L"Apple";
static EFI_CONFIGURATION_TABLE gMockConfigTables[2] = {
  { APPLE_T2_SYSTEM_INFO_PROTOCOL_GUID, (VOID *)0x11110000 },
  { APPLE_T2_SEP_PROTOCOL_GUID,         (VOID *)0x22220000 }
};

static EFI_FILE_PROTOCOL  gMockRootDir;
static EFI_FILE_PROTOCOL  gMockEfiDir;
static EFI_FILE_PROTOCOL  gMockExistingFile;
static EFI_FILE_PROTOCOL  gMockReportFile;
static EFI_FILE_PROTOCOL  gMockProbeFile;
static EFI_HANDLE         gActiveFsHandle = NULL;
static int                gActiveExtraIdx = -1;

static UINTN
Str16Len (const CHAR16 *S)
{
  UINTN N = 0;
  while (S[N] != L'\0') ++N;
  return N;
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
MockFileClose (EFI_FILE_PROTOCOL *This)
{
  (VOID)This;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockFileFlush (EFI_FILE_PROTOCOL *This)
{
  (VOID)This;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockFileDelete (EFI_FILE_PROTOCOL *This)
{
  assert (This == &gMockExistingFile);
  gEnv.DeletedExistingCount++;
  gEnv.PreExistingFile = FALSE;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockFileWrite (EFI_FILE_PROTOCOL *This, UINTN *BufferSize, VOID *Buffer)
{
  assert (This == &gMockReportFile);
  UINTN N = *BufferSize;
  if (gEnv.SavedReportSize + N >= sizeof (gEnv.SavedReport)) {
    N = sizeof (gEnv.SavedReport) - 1U - gEnv.SavedReportSize;
  }
  memcpy (gEnv.SavedReport + gEnv.SavedReportSize, Buffer, N);
  gEnv.SavedReportSize += N;
  gEnv.SavedReport[gEnv.SavedReportSize] = '\0';
  *BufferSize = N;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockRootGetInfo (EFI_FILE_PROTOCOL *This, EFI_GUID *InfoType, UINTN *BufferSize, VOID *Buffer)
{
  (VOID)This;
  if (gActiveExtraIdx == 0 && gEnv.HasApfsSystemVol && CompareGuid (InfoType, &kApfsVolInfoGuid)) {
    UINTN Needed = APPLE_T2_APFS_VOLUME_INFO_V2_SIZE;
    if (*BufferSize < Needed || Buffer == NULL) {
      *BufferSize = Needed;
      return EFI_BUFFER_TOO_SMALL;
    }
    memcpy (Buffer, &gEnv.ApfsSystemVol, Needed);
    *BufferSize = Needed;
    return EFI_SUCCESS;
  }
  return EFI_UNSUPPORTED;
}

static EFI_STATUS EFIAPI
MockRootOpen (EFI_FILE_PROTOCOL *This, EFI_FILE_PROTOCOL **NewHandle, CHAR16 *FileName, UINT64 OpenMode, UINT64 Attrs)
{
  (VOID)This;
  (VOID)Attrs;
  gEnv.FsOpenCalls++;

  if (gActiveExtraIdx >= 0) {
    UINTN Prio = gEnv.ExtraEspPrio[gActiveExtraIdx];
    if ((OpenMode & EFI_FILE_MODE_WRITE) == 0) {
      if (Str16Eq (FileName, L"EFI\\OC\\Tools\\T2SepDiag.efi") && Prio >= 3U) {
        *NewHandle = &gMockProbeFile;
        return EFI_SUCCESS;
      }
      if (Str16Eq (FileName, L"EFI\\OC\\OpenCore.efi") && Prio >= 2U) {
        *NewHandle = &gMockProbeFile;
        return EFI_SUCCESS;
      }
      if (Str16Eq (FileName, L"EFI") && Prio >= 1U) {
        *NewHandle = &gMockProbeFile;
        return EFI_SUCCESS;
      }
      return EFI_NOT_FOUND;
    }
    if (gEnv.ExtraEspReadOnly[gActiveExtraIdx]) {
      return EFI_UNSUPPORTED;
    }
  }

  if (Str16Eq (FileName, L"EFI")) {
    *NewHandle = &gMockEfiDir;
    return EFI_SUCCESS;
  }
  return EFI_NOT_FOUND;
}

static EFI_STATUS EFIAPI
MockEfiDirOpen (EFI_FILE_PROTOCOL *This, EFI_FILE_PROTOCOL **NewHandle, CHAR16 *FileName, UINT64 OpenMode, UINT64 Attrs)
{
  (VOID)This;
  (VOID)Attrs;
  gEnv.FsOpenCalls++;
  if ((OpenMode & EFI_FILE_MODE_CREATE) == 0) {
    if (gEnv.PreExistingFile) {
      *NewHandle = &gMockExistingFile;
      return EFI_SUCCESS;
    }
    return EFI_NOT_FOUND;
  }

  UINTN Len = Str16Len (FileName);
  assert (Len < sizeof (gEnv.SavedFileName) / sizeof (gEnv.SavedFileName[0]));
  memcpy (gEnv.SavedFileName, FileName, (Len + 1U) * sizeof (CHAR16));
  gEnv.SavedReportSize      = 0;
  gEnv.SavedReport[0]       = '\0';
  gEnv.LastWrittenEspHandle = gActiveFsHandle;
  *NewHandle                = &gMockReportFile;
  return EFI_SUCCESS;
}

static EFI_SIMPLE_FILE_SYSTEM_PROTOCOL gMockExtraFs[4];

static EFI_STATUS EFIAPI
MockOpenVolume (EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *This, EFI_FILE_PROTOCOL **Root)
{
  gActiveExtraIdx = -1;
  gActiveFsHandle = (EFI_HANDLE)0xE500;
  for (int i = 0; i < 4; ++i) {
    if (This == &gMockExtraFs[i]) {
      gActiveExtraIdx = i;
      gActiveFsHandle = (EFI_HANDLE)(uintptr_t)(0xE510U + (uintptr_t)i);
      break;
    }
  }
  *Root = &gMockRootDir;
  return EFI_SUCCESS;
}

static EFI_SIMPLE_FILE_SYSTEM_PROTOCOL gMockFs = { 0x10000, MockOpenVolume };

static EFI_STATUS EFIAPI
MockConOutString (EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This, CHAR16 *String)
{
  (VOID)This;
  for (UINTN i = 0; String[i] != L'\0'; ++i) {
    if (gEnv.ConsoleLen + 1 < sizeof (gEnv.ConsoleBuf)) {
      gEnv.ConsoleBuf[gEnv.ConsoleLen++] = (CHAR8)(String[i] & 0x7FU);
      gEnv.ConsoleBuf[gEnv.ConsoleLen]   = '\0';
    }
  }
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockConInReset (EFI_SIMPLE_TEXT_INPUT_PROTOCOL *This, BOOLEAN Extended)
{
  (VOID)This;
  (VOID)Extended;
  gEnv.ConInResetCalls++;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockConInReadKey (EFI_SIMPLE_TEXT_INPUT_PROTOCOL *This, EFI_INPUT_KEY *Key)
{
  (VOID)This;
  gEnv.ReadKeyCalls++;
  Key->ScanCode    = 0;
  Key->UnicodeChar = L' ';
  return EFI_SUCCESS;
}

static EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL gMockConOut = { NULL, MockConOutString };
static EFI_SIMPLE_TEXT_INPUT_PROTOCOL  gMockConIn  = { MockConInReset, MockConInReadKey, (EFI_EVENT)0x7777 };

static EFI_STATUS EFIAPI
MockAllocatePool (EFI_MEMORY_TYPE Type, UINTN Size, VOID **Buffer)
{
  (VOID)Type;
  *Buffer = malloc (Size);
  if (*Buffer == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }
  gEnv.PoolAllocCount++;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockFreePool (VOID *Buffer)
{
  free (Buffer);
  gEnv.PoolFreeCount++;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockLocateProtocol (EFI_GUID *Protocol, VOID *Reg, VOID **Interface)
{
  (VOID)Reg;
  if (CompareGuid (Protocol, &kSysInfoGuid)) {
    if (!gEnv.HasSysInfo) return EFI_NOT_FOUND;
    *Interface = &gMockSysInfo;
    return EFI_SUCCESS;
  }
  if (CompareGuid (Protocol, &kGebkGuid)) {
    if (!gEnv.HasGebk) return EFI_NOT_FOUND;
    *Interface = &gMockGebk;
    return EFI_SUCCESS;
  }
  if (CompareGuid (Protocol, &kSmcIoGuid)) {
    if (!gEnv.HasSmcIo) return EFI_NOT_FOUND;
    *Interface = &gMockSmcIo;
    return EFI_SUCCESS;
  }
  if (CompareGuid (Protocol, &kRtcRamGuid)) {
    if (!gEnv.HasRtcRam) return EFI_NOT_FOUND;
    *Interface = &gMockRtcRam;
    return EFI_SUCCESS;
  }
  if (CompareGuid (Protocol, &kDebugLogGuid)) {
    if (!gEnv.HasDebugLog) return EFI_NOT_FOUND;
    *Interface = &gMockDebugLog;
    return EFI_SUCCESS;
  }
  if (CompareGuid (Protocol, &kSepProtoGuid)) {
    if (!gEnv.HasSepProto) return EFI_NOT_FOUND;
    gMockSepProto.PciIo = gEnv.SepProtoPciIoOverride;
    *Interface          = &gMockSepProto;
    return EFI_SUCCESS;
  }
  if (CompareGuid (Protocol, &kSecureBootGuid)) {
    if (!gEnv.HasSecureBoot) return EFI_NOT_FOUND;
    gMockSbProto.Revision = (gEnv.SbRevision != 0) ? gEnv.SbRevision : APPLE_SECURE_BOOT_MIN_WINDOWS_REVISION;
    *Interface            = &gMockSbProto;
    return EFI_SUCCESS;
  }
  if (gEnv.HasExtraAppleProtos
      && (CompareGuid (Protocol, &kOsInfoGuid)
          || CompareGuid (Protocol, &kImg4VerifyGuid)
          || CompareGuid (Protocol, &kDevCtrlGuid)
          || CompareGuid (Protocol, &kRestartDataGuid)
          || CompareGuid (Protocol, &kApfsUnlockGuid)
          || CompareGuid (Protocol, &kBootPolicyGuid)
          || CompareGuid (Protocol, &kSecArchGuid)
          || CompareGuid (Protocol, &kSec2ArchGuid)))
  {
    *Interface = CompareGuid (Protocol, &kOsInfoGuid) ? (VOID *)&gMockOsInfo : (VOID *)&gMockSimpleProtoRev;
    return EFI_SUCCESS;
  }
  return EFI_NOT_FOUND;
}

static EFI_STATUS EFIAPI
MockProtocolsPerHandle (EFI_HANDLE Handle, EFI_GUID ***ProtocolBuffer, UINTN *ProtocolBufferCount)
{
  uintptr_t Idx = (uintptr_t)Handle - 0x2000U;
  if (Idx >= (uintptr_t)gEnv.PciCount) {
    return EFI_NOT_FOUND;
  }
  UINT16 Did = GetCfg16 (&gEnv.PciDevs[Idx], 0x02);
  UINTN  Cnt = (Did == APPLE_T2_PCI_DEVICE_SEPM && gEnv.HasSepProto) ? 2U : 1U;
  EFI_GUID **Arr = NULL;
  EFI_STATUS St = MockAllocatePool (EfiBootServicesData, Cnt * sizeof (EFI_GUID *), (VOID **)&Arr);
  if (EFI_ERROR (St)) {
    return St;
  }
  Arr[0] = &gEfiPciIoProtocolGuid;
  if (Cnt == 2U) {
    Arr[1] = (EFI_GUID *)(uintptr_t)&kSepProtoGuid;
  }
  *ProtocolBuffer      = Arr;
  *ProtocolBufferCount = Cnt;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockLocateHandleBuffer (EFI_LOCATE_SEARCH_TYPE SearchType, EFI_GUID *Protocol, VOID *SearchKey, UINTN *NoHandles, EFI_HANDLE **Buffer)
{
  (VOID)SearchType;
  (VOID)SearchKey;
  if (CompareGuid (Protocol, &gEfiPciIoProtocolGuid)) {
    if (gEnv.PciCount == 0) {
      return EFI_NOT_FOUND;
    }
    EFI_HANDLE *Arr = NULL;
    EFI_STATUS St = MockAllocatePool (EfiBootServicesData, (UINTN)gEnv.PciCount * sizeof (EFI_HANDLE), (VOID **)&Arr);
    if (EFI_ERROR (St)) return St;
    for (int i = 0; i < gEnv.PciCount; ++i) {
      Arr[i] = (EFI_HANDLE)(uintptr_t)(0x2000 + i);
    }
    *NoHandles = (UINTN)gEnv.PciCount;
    *Buffer    = Arr;
    return EFI_SUCCESS;
  }
  if (CompareGuid (Protocol, &gEfiSimpleFileSystemProtocolGuid)) {
    if (gEnv.ExtraEspCount == 0) {
      return EFI_NOT_FOUND;
    }
    EFI_HANDLE *Arr = NULL;
    EFI_STATUS St = MockAllocatePool (EfiBootServicesData, (UINTN)gEnv.ExtraEspCount * sizeof (EFI_HANDLE), (VOID **)&Arr);
    if (EFI_ERROR (St)) return St;
    for (int i = 0; i < gEnv.ExtraEspCount; ++i) {
      Arr[i] = (EFI_HANDLE)(uintptr_t)(0xE510 + i);
    }
    *NoHandles = (UINTN)gEnv.ExtraEspCount;
    *Buffer    = Arr;
    return EFI_SUCCESS;
  }
  if (CompareGuid (Protocol, &kSepProtoGuid) && gEnv.HasSepProto) {
    EFI_HANDLE *Arr = NULL;
    EFI_STATUS St = MockAllocatePool (EfiBootServicesData, sizeof (EFI_HANDLE), (VOID **)&Arr);
    if (EFI_ERROR (St)) return St;
    Arr[0]     = (EFI_HANDLE)0x2002;
    *NoHandles = 1U;
    *Buffer    = Arr;
    return EFI_SUCCESS;
  }
  if (CompareGuid (Protocol, &kApfsUnlockGuid) && gEnv.ApfsUnlockHandleCount > 0) {
    EFI_HANDLE *Arr = NULL;
    EFI_STATUS St = MockAllocatePool (EfiBootServicesData, (UINTN)gEnv.ApfsUnlockHandleCount * sizeof (EFI_HANDLE), (VOID **)&Arr);
    if (EFI_ERROR (St)) return St;
    for (int i = 0; i < gEnv.ApfsUnlockHandleCount; ++i) {
      Arr[i] = (EFI_HANDLE)(uintptr_t)(0x4000 + i);
    }
    *NoHandles = (UINTN)gEnv.ApfsUnlockHandleCount;
    *Buffer    = Arr;
    return EFI_SUCCESS;
  }
  return EFI_NOT_FOUND;
}

static EFI_STATUS EFIAPI
MockHandleProtocol (EFI_HANDLE Handle, EFI_GUID *Protocol, VOID **Interface)
{
  if (CompareGuid (Protocol, &gEfiLoadedImageProtocolGuid)) {
    *Interface = &gEnv.LoadedImage;
    return EFI_SUCCESS;
  }
  if (CompareGuid (Protocol, &gEfiSimpleFileSystemProtocolGuid)) {
    if (gEnv.HasEsp && Handle == (EFI_HANDLE)0xE500) {
      *Interface = &gMockFs;
      return EFI_SUCCESS;
    }
    uintptr_t ExtraIdx = (uintptr_t)Handle - 0xE510U;
    if (ExtraIdx < (uintptr_t)gEnv.ExtraEspCount) {
      *Interface = &gMockExtraFs[ExtraIdx];
      return EFI_SUCCESS;
    }
    return EFI_UNSUPPORTED;
  }
  if (CompareGuid (Protocol, &gEfiPciIoProtocolGuid)) {
    uintptr_t Idx = (uintptr_t)Handle - 0x2000U;
    if (Idx < (uintptr_t)gEnv.PciCount) {
      *Interface = &gEnv.PciDevs[Idx].Proto;
      return EFI_SUCCESS;
    }
    return EFI_UNSUPPORTED;
  }
  return EFI_NOT_FOUND;
}

static EFI_STATUS EFIAPI
MockWaitForEvent (UINTN NumEvents, EFI_EVENT *Events, UINTN *Index)
{
  (VOID)NumEvents;
  (VOID)Events;
  gEnv.WaitForEventCalls++;
  *Index = 0;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockStall (UINTN Microseconds)
{
  gEnv.TotalStallUs += Microseconds;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockGetTime (EFI_TIME *Time, EFI_TIME_CAPABILITIES *Caps)
{
  (VOID)Caps;
  if (!gEnv.HasTime) {
    return EFI_UNSUPPORTED;
  }
  *Time = gEnv.Now;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockGetNextVariableName (UINTN *NameSize, CHAR16 *Name, EFI_GUID *Guid)
{
  gEnv.NvramCalls++;
  int NextIdx = 0;

  if (Name[0] != L'\0') {
    NextIdx = -1;
    for (int i = 0; i < gEnv.NvramCount; ++i) {
      if (CompareGuid (&gEnv.Nvram[i].Guid, Guid) && Str16Eq (gEnv.Nvram[i].Name, Name)) {
        NextIdx = i + 1;
        break;
      }
    }
    if (NextIdx < 0) {
      return EFI_INVALID_PARAMETER;
    }
  }

  if (NextIdx >= gEnv.NvramCount) {
    return EFI_NOT_FOUND;
  }

  if (gEnv.ForceSmallNameRetryOnce && !gEnv.DidSmallNameRetry && NextIdx == 0) {
    gEnv.DidSmallNameRetry = TRUE;
    *NameSize = 1024U;
    return EFI_BUFFER_TOO_SMALL;
  }

  UINTN Needed = (Str16Len (gEnv.Nvram[NextIdx].Name) + 1U) * sizeof (CHAR16);
  if (*NameSize < Needed) {
    *NameSize = Needed;
    return EFI_BUFFER_TOO_SMALL;
  }

  memcpy (Name, gEnv.Nvram[NextIdx].Name, Needed);
  *Guid     = gEnv.Nvram[NextIdx].Guid;
  *NameSize = Needed;
  return EFI_SUCCESS;
}

static EFI_STATUS EFIAPI
MockGetVariable (CHAR16 *Name, EFI_GUID *Guid, UINT32 *Attrs, UINTN *DataSize, VOID *Data)
{
  gEnv.NvramCalls++;
  for (int i = 0; i < gEnv.NvramCount; ++i) {
    if (CompareGuid (&gEnv.Nvram[i].Guid, Guid) && Str16Eq (gEnv.Nvram[i].Name, Name)) {
      if (Attrs != NULL) {
        *Attrs = gEnv.Nvram[i].Attrs;
      }
      if (gEnv.Nvram[i].IsSensitive && Data != NULL) {
        gEnv.SensitivePayloadReadViolations++;
      }
      if (*DataSize < gEnv.Nvram[i].DataSize) {
        *DataSize = gEnv.Nvram[i].DataSize;
        return EFI_BUFFER_TOO_SMALL;
      }
      if (Data != NULL && gEnv.Nvram[i].DataSize > 0) {
        memcpy (Data, gEnv.Nvram[i].Data, gEnv.Nvram[i].DataSize);
      }
      *DataSize = gEnv.Nvram[i].DataSize;
      return EFI_SUCCESS;
    }
  }
  return EFI_NOT_FOUND;
}

static EFI_BOOT_SERVICES     gMockBS;
static EFI_RUNTIME_SERVICES  gMockRT;
static EFI_SYSTEM_TABLE      gMockST;

static MOCK_PCI_DEV *
AddMockPciDev (UINTN Bus, UINTN Dev, UINTN Func, UINT16 Vid, UINT16 Did)
{
  assert (gEnv.PciCount < MAX_PCI_DEVS);
  MOCK_PCI_DEV *D = &gEnv.PciDevs[gEnv.PciCount++];
  memset (D, 0, sizeof (*D));
  D->Seg  = 0;
  D->Bus  = Bus;
  D->Dev  = Dev;
  D->Func = Func;
  SetCfg16 (D, 0x00, Vid);
  SetCfg16 (D, 0x02, Did);
  SetCfg16 (D, 0x04, 0x0006U); // MSE + BME
  SetCfg16 (D, 0x06, 0x0010U); // Capabilities List present
  D->Cfg[0x08] = 0x01U;
  D->Cfg[0x0E] = 0x00U;        // Type 0 endpoint
  SetCfg16 (D, 0x2C, Vid);
  SetCfg16 (D, 0x2E, Did);

  // PM cap at 0x40 -> next 0x50; PCIe cap at 0x50 -> next 0x00
  D->Cfg[0x34] = 0x40U;
  D->Cfg[0x40] = 0x01U; // PM CapID
  D->Cfg[0x41] = 0x50U; // Next
  SetCfg16 (D, 0x44, 0x0008U); // D0, NoSoftReset=1

  D->Cfg[0x50] = 0x10U; // PCIe CapID
  D->Cfg[0x51] = 0x00U; // End
  SetCfg32 (D, 0x54, (1U << 28)); // DevCap: FLR capable
  SetCfg16 (D, 0x58, 0x0010U);    // DevCtl

  // 64-bit BAR4 placed above 4 GB (0x00000040_00000000)
  SetCfg32 (D, 0x20, 0x00000004U);
  SetCfg32 (D, 0x24, 0x00000040U);

  D->ActiveBarIndex      = APPLE_T2_SEPM_BAR_INDEX;
  D->MemReadForceStatus  = EFI_SUCCESS;
  D->ExposeBarAttributes = FALSE;
  D->InboxCtrl           = APPLE_T2_SEPM_INBOX_EMPTY_BIT;
  D->OutboxCtrl          = 0x00000000U;
  D->StatusReg           = 0x00000001U;
  D->AkfCtrl0            = 0x00000000U;
  D->AkfCtrl1            = 0x00000001U;

  D->Proto.Mem.Read         = MockPciMemRead;
  D->Proto.Mem.Write        = MockPciMemWrite;
  D->Proto.Pci.Read         = MockPciCfgRead;
  D->Proto.Pci.Write        = MockPciCfgWrite;
  D->Proto.AllocateBuffer   = MockPciAllocateBuffer;
  D->Proto.FreeBuffer       = MockPciFreeBuffer;
  D->Proto.GetLocation      = MockPciGetLocation;
  D->Proto.GetBarAttributes = MockPciGetBarAttributes;
  return D;
}

static void
AddMockNvram (const EFI_GUID *Guid, const CHAR16 *Name, const void *Data, UINTN Size, BOOLEAN Sensitive)
{
  assert (gEnv.NvramCount < MAX_NVRAM_ITEMS);
  MOCK_NVRAM_ITEM *Item = &gEnv.Nvram[gEnv.NvramCount++];
  Item->Guid        = *Guid;
  UINTN Len         = Str16Len (Name);
  assert (Len < 64);
  memcpy (Item->Name, Name, (Len + 1U) * sizeof (CHAR16));
  Item->Attrs       = 0x07U;
  assert (Size <= sizeof (Item->Data));
  memcpy (Item->Data, Data, Size);
  Item->DataSize    = Size;
  Item->IsSensitive = Sensitive;
}

static void
ResetEnv (const CHAR16 *LoadOptions)
{
  memset (&gEnv, 0, sizeof (gEnv));

  gEnv.HasSysInfo     = TRUE;
  gEnv.IsGibraltar    = TRUE;
  gEnv.HasGebk        = TRUE;
  gEnv.GebkNonZero    = TRUE;
  gEnv.HasSmcIo       = TRUE;
  gEnv.SmcHbkpNonZero = TRUE;
  gEnv.SmcMssd            = -60;
  gEnv.SmcMssp            = 0x03;
  gEnv.SmcEfbs            = 0x01;
  gEnv.SmcEfms            = 0x00;
  gEnv.SmcBbif            = 0x4A;
  gEnv.SmcCommitReplyEfms = APPLE_SMC_EFMS_OK;
  gEnv.SmcCommitBbifAfter = 0x0E;
  gEnv.HasRtcRam      = TRUE;
  gEnv.RtcWlf[0]      = 0x01;
  gEnv.RtcWlf[1]      = 0x40;
  gEnv.RtcWlf[2]      = 0x1E;
  gEnv.RtcWlf[3]      = 0x00;
  gEnv.HasDebugLog        = TRUE;
  gEnv.HasEsp             = TRUE;
  gEnv.HasTime            = TRUE;
  gEnv.PciBufZeroedOnFree = TRUE;
  gEnv.Now.Year       = 2026;
  gEnv.Now.Month      = 12;
  gEnv.Now.Day        = 17;
  gEnv.Now.Hour       = 5;
  gEnv.Now.Minute     = 30;
  gEnv.Now.Second     = 45;

  gEnv.LoadedImage.DeviceHandle = (EFI_HANDLE)0xE500;
  if (LoadOptions != NULL) {
    UINTN Len = Str16Len (LoadOptions);
    gEnv.LoadedImage.LoadOptions     = (VOID *)(uintptr_t)LoadOptions;
    gEnv.LoadedImage.LoadOptionsSize = (UINT32)((Len + 1U) * sizeof (CHAR16));
  }

  memset (&gMockRootDir, 0, sizeof (gMockRootDir));
  memset (&gMockEfiDir, 0, sizeof (gMockEfiDir));
  memset (&gMockExistingFile, 0, sizeof (gMockExistingFile));
  memset (&gMockReportFile, 0, sizeof (gMockReportFile));
  memset (&gMockProbeFile, 0, sizeof (gMockProbeFile));
  for (int i = 0; i < 4; ++i) {
    gMockExtraFs[i].Revision   = 0x10000;
    gMockExtraFs[i].OpenVolume = MockOpenVolume;
  }

  gMockRootDir.Open        = MockRootOpen;
  gMockRootDir.Close       = MockFileClose;
  gMockRootDir.GetInfo     = MockRootGetInfo;
  gMockEfiDir.Open         = MockEfiDirOpen;
  gMockEfiDir.Close        = MockFileClose;
  gMockExistingFile.Delete = MockFileDelete;
  gMockExistingFile.Close  = MockFileClose;
  gMockReportFile.Write    = MockFileWrite;
  gMockReportFile.Flush    = MockFileFlush;
  gMockReportFile.Close    = MockFileClose;
  gMockProbeFile.Close     = MockFileClose;

  memset (&gMockBS, 0, sizeof (gMockBS));
  memset (&gMockRT, 0, sizeof (gMockRT));
  memset (&gMockST, 0, sizeof (gMockST));

  gMockBS.AllocatePool       = MockAllocatePool;
  gMockBS.FreePool           = MockFreePool;
  gMockBS.LocateProtocol     = MockLocateProtocol;
  gMockBS.LocateHandleBuffer = MockLocateHandleBuffer;
  gMockBS.HandleProtocol     = MockHandleProtocol;
  gMockBS.ProtocolsPerHandle = MockProtocolsPerHandle;
  gMockBS.WaitForEvent       = MockWaitForEvent;
  gMockBS.Stall              = MockStall;

  gMockRT.GetTime             = MockGetTime;
  gMockRT.GetVariable         = MockGetVariable;
  gMockRT.GetNextVariableName = MockGetNextVariableName;

  gMockST.Hdr.Revision         = 0x0002001E;
  gMockST.FirmwareVendor       = gMockFirmwareVendor;
  gMockST.FirmwareRevision     = 0x00010002;
  gMockST.ConIn                = &gMockConIn;
  gMockST.ConOut               = &gMockConOut;
  gMockST.NumberOfTableEntries = 2U;
  gMockST.ConfigurationTable   = gMockConfigTables;

  gBS = &gMockBS;
  gRT = &gMockRT;
  gST = &gMockST;
}

static void
test_parse_load_options (void)
{
  T2_SEP_DIAG_CONFIG Cfg;

  T2SepDiagParseLoadOptions (NULL, 0, &Cfg);
  assert (Cfg.ActionMask == 0 && !Cfg.DryRun && !Cfg.NoFile && !Cfg.NoPause && !Cfg.Verbose);

  const CHAR16 Opts1[] = L"T2SepDiag.efi  --DRAIN-SEP  --No-File  --NO-PAUSE  -V  --unknown";
  T2SepDiagParseLoadOptions (Opts1, sizeof (Opts1), &Cfg);
  assert (Cfg.ActionMask == T2_SEP_ACTION_DRAIN);
  assert (!Cfg.DryRun && Cfg.NoFile && Cfg.NoPause && Cfg.Verbose);

  const CHAR16 Opts2[] = L"--flr-sep --rearm-sep --dry-run --verbose";
  T2SepDiagParseLoadOptions (Opts2, sizeof (Opts2), &Cfg);
  assert (Cfg.ActionMask == (T2_SEP_ACTION_FLR | T2_SEP_ACTION_REARM));
  assert (Cfg.DryRun && !Cfg.NoFile && !Cfg.NoPause && Cfg.Verbose);

  // Unterminated bounded slice ("--no-pause")
  const CHAR16 Opts3[10] = { L'-', L'-', L'n', L'o', L'-', L'p', L'a', L'u', L's', L'e' };
  T2SepDiagParseLoadOptions (Opts3, sizeof (Opts3), &Cfg);
  assert (Cfg.NoPause && Cfg.ActionMask == 0);

  const CHAR16 Opts4[] = L"--ping-sep --probe-ep7 --commit-macboot --no-pause";
  T2SepDiagParseLoadOptions (Opts4, sizeof (Opts4), &Cfg);
  assert (Cfg.ActionMask == (T2_SEP_ACTION_PING | T2_SEP_ACTION_PROBE_EP7 | T2_SEP_ACTION_COMMIT_MACBOOT) && Cfg.NoPause && !Cfg.DryRun);

  printf ("PASS: test_parse_load_options\n");
}

static void
test_redaction_rules (void)
{
  // Diagnostic variables MUST NOT be redacted
  assert (!T2SepDiagShouldRedactVar (L"boot-args"));
  assert (!T2SepDiagShouldRedactVar (L"csr-active-config"));
  assert (!T2SepDiagShouldRedactVar (L"AppleSecureBootPolicy"));
  assert (!T2SepDiagShouldRedactVar (L"AppleFailedBootPolicy"));
  assert (!T2SepDiagShouldRedactVar (L"AppleFailedBootVolumeUUID"));
  assert (!T2SepDiagShouldRedactVar (L"HardwareModel"));
  assert (!T2SepDiagShouldRedactVar (L"HW_BOOT_DATA"));
  assert (!T2SepDiagShouldRedactVar (L"ApBoardID"));
  assert (!T2SepDiagShouldRedactVar (L"ApChipID"));
  assert (!T2SepDiagShouldRedactVar (L"CertificateEpoch"));
  assert (!T2SepDiagShouldRedactVar (L"prev-lang:kbd"));
  assert (!T2SepDiagShouldRedactVar (L"recovery-boot-mode"));
  assert (!T2SepDiagShouldRedactVar (L"BootOrder"));
  assert (!T2SepDiagShouldRedactVar (L"opencore-version"));
  assert (!T2SepDiagShouldRedactVar (L"ignition-blob"));
  assert (!T2SepDiagShouldRedactVar (L"SystemAudioVolume"));

  // Personal / auth / hardware-ID / key variables MUST be redacted
  assert (T2SepDiagShouldRedactVar (L"fmm-computer-name"));
  assert (T2SepDiagShouldRedactVar (L"fmm-mobileme-token-FMM"));
  assert (T2SepDiagShouldRedactVar (L"fmm-mobileme-token-FMM-BridgeHasAccount"));
  assert (T2SepDiagShouldRedactVar (L"bluetoothExternalDongleFailed"));
  assert (T2SepDiagShouldRedactVar (L"bluetoothInternalControllerInfo"));
  assert (T2SepDiagShouldRedactVar (L"good-samaritan-message"));
  assert (T2SepDiagShouldRedactVar (L"IDInstallerDataV2"));
  assert (T2SepDiagShouldRedactVar (L"ApECID"));
  assert (T2SepDiagShouldRedactVar (L"boot-info-payload"));
  assert (T2SepDiagShouldRedactVar (L"HBKP"));
  assert (T2SepDiagShouldRedactVar (L"LocationServicesEnabled"));
  assert (T2SepDiagShouldRedactVar (L"efi-login-state"));
  assert (T2SepDiagShouldRedactVar (L"RecoveryKey"));
  assert (T2SepDiagShouldRedactVar (L"SystemSerialNumber"));
  assert (T2SepDiagShouldRedactVar (L"SrNm"));
  assert (T2SepDiagShouldRedactVar (L"SSN"));
  assert (T2SepDiagShouldRedactVar (L"battery-health"));
  assert (T2SepDiagShouldRedactVar (L"MLB"));
  assert (T2SepDiagShouldRedactVar (L"ROM"));
  assert (T2SepDiagShouldRedactVar (NULL));
  assert (T2SepDiagShouldRedactVar (L""));

  printf ("PASS: test_redaction_rules\n");
}

static void
test_non_t2_rejected (void)
{
  ResetEnv (L"--no-pause");
  gEnv.IsGibraltar = FALSE;
  AddMockPciDev (0x01, 0x00, 0x02, APPLE_PCI_VENDOR_ID, APPLE_T2_PCI_DEVICE_SEPM);

  EFI_STATUS St = T2SepDiagEntryPoint ((EFI_HANDLE)0x1, &gMockST);
  assert (St == EFI_UNSUPPORTED);
  assert (gEnv.NvramCalls == 0);
  assert (gEnv.FsOpenCalls == 0);
  assert (gEnv.PciDevs[0].Bar4ReadCalls == 0);
  assert (gEnv.PoolAllocCount == gEnv.PoolFreeCount);

  ResetEnv (L"--no-pause");
  gEnv.HasSysInfo = FALSE;
  St = T2SepDiagEntryPoint ((EFI_HANDLE)0x1, &gMockST);
  assert (St == EFI_UNSUPPORTED);

  printf ("PASS: test_non_t2_rejected\n");
}

static void
test_dry_run_touches_nothing (void)
{
  ResetEnv (L"--dry-run --flr-sep --rearm-sep");
  MOCK_PCI_DEV *Sepm = AddMockPciDev (0x01, 0x00, 0x02, APPLE_PCI_VENDOR_ID, APPLE_T2_PCI_DEVICE_SEPM);

  EFI_STATUS St = T2SepDiagEntryPoint ((EFI_HANDLE)0x1, &gMockST);
  assert (St == EFI_SUCCESS);
  assert (gEnv.NvramCalls == 0);
  assert (gEnv.FsOpenCalls == 0);
  assert (Sepm->Bar4ReadCalls == 0);
  assert (Sepm->Bar4WriteCalls == 0);
  assert (Sepm->PciWriteCalls == 0);
  assert (gEnv.WaitForEventCalls == 0);
  assert (strstr (gEnv.ConsoleBuf, "dry-run") != NULL);

  printf ("PASS: test_dry_run_touches_nothing\n");
}

static void
test_readonly_snapshot_and_esp_file (void)
{
  ResetEnv (L"--no-pause");
  gEnv.ForceSmallNameRetryOnce = TRUE;

  // Non-Apple device (should be skipped) + ANS2 + SEPM with pending inbox msg
  AddMockPciDev (0x00, 0x02, 0x00, 0x8086U, 0x3E9BU);
  AddMockPciDev (0x01, 0x00, 0x00, APPLE_PCI_VENDOR_ID, APPLE_T2_PCI_DEVICE_ANS2);
  MOCK_PCI_DEV *Sepm = AddMockPciDev (0x01, 0x00, 0x02, APPLE_PCI_VENDOR_ID, APPLE_T2_PCI_DEVICE_SEPM);
  Sepm->FifoCount  = 1;
  Sepm->Fifo[0][0] = 0x11223344U;
  Sepm->Fifo[0][1] = 0x55667788U;
  Sepm->Fifo[0][2] = 0x99AABBCCU;
  Sepm->Fifo[0][3] = 0xDDEEFF00U;

  const char BootArgs[] = "debug=0x100";
  const char SecretTok[] = "SUPER_SECRET_TOKEN";
  const UINT8 SbPol[1] = { 0x01 };
  const UINT8 FbPol[1] = { 0x02 };
  const UINT8 Ecid[8]  = { 0xDE, 0xAD, 0xBE, 0xEF, 0xCA, 0xFE, 0xBA, 0xBE };
  const char OcVer[]   = "REL-109-2026-12-01";

  AddMockNvram (&kAppleBootGuid, L"boot-args", BootArgs, sizeof (BootArgs), FALSE);
  AddMockNvram (&kAppleBootGuid, L"fmm-mobileme-token-FMM", SecretTok, sizeof (SecretTok) - 1U, TRUE);
  AddMockNvram (&kAppleSecureBootGuid, L"AppleSecureBootPolicy", SbPol, sizeof (SbPol), FALSE);
  AddMockNvram (&kAppleSecureBootGuid, L"ApECID", Ecid, sizeof (Ecid), TRUE);
  AddMockNvram (&kAppleFailedBootGuid, L"AppleFailedBootPolicy", FbPol, sizeof (FbPol), FALSE);
  AddMockNvram (&kOpenCoreGuid, L"opencore-version", OcVer, sizeof (OcVer), FALSE);

  EFI_STATUS St = T2SepDiagEntryPoint ((EFI_HANDLE)0x1, &gMockST);
  assert (St == EFI_SUCCESS);

  // Zero mutations and FIFO must NOT be popped in read-only mode
  assert (gEnv.SmcWriteCalls == 0);
  assert (Sepm->PciWriteCalls == 0);
  assert (Sepm->Bar4WriteCalls == 0);
  assert (Sepm->Bar4MsgReadCalls == 0);
  assert (Sepm->FifoHead == 0);
  assert (gEnv.DidSmallNameRetry);
  assert (gEnv.SensitivePayloadReadViolations == 0);
  assert (gEnv.PoolAllocCount == gEnv.PoolFreeCount);

  assert (Str16Eq (gEnv.SavedFileName, L"T2SepDiag-20261217-053045.txt"));
  assert (strstr (gEnv.SavedReport, "Mode: READ-ONLY") != NULL);
  assert (strstr (gEnv.SavedReport, "EB.WL.WLF (0xB0..0xB3): 01 40 1E 00") != NULL);
  assert (strstr (gEnv.SavedReport, "signed=-60") != NULL);
  assert (strstr (gEnv.SavedReport, "SMC  EFMS (EfiMacBootStatus): 00") != NULL);
  assert (strstr (gEnv.SavedReport, "SMC  BBIF (BridgeBootInfoFlags): 4A") != NULL);
  assert (strstr (gEnv.ConsoleBuf, "BBIF=0x4A") != NULL);
  assert (strstr (gEnv.SavedReport, "nonzero (redacted)") != NULL);
  assert (strstr (gEnv.SavedReport, "AB AB") == NULL);
  assert (strstr (gEnv.SavedReport, "CD CD") == NULL);
  assert (strstr (gEnv.SavedReport, "8086:3E9B") == NULL);
  assert (strstr (gEnv.SavedReport, "[106B:2005] ANS2") != NULL);
  assert (strstr (gEnv.SavedReport, "[106B:1802] SEPM") != NULL);
  assert (strstr (gEnv.SavedReport, "(PENDING)") != NULL);
  assert (strstr (gEnv.SavedReport, "boot-args") != NULL);
  assert (strstr (gEnv.SavedReport, "\"debug=0x100\"") != NULL);
  assert (strstr (gEnv.SavedReport, "(AppleSecureBoot):AppleSecureBootPolicy") != NULL);
  assert (strstr (gEnv.SavedReport, "(OpenCore):opencore-version") != NULL);
  assert (strstr (gEnv.SavedReport, "[REDACTED 18 bytes]") != NULL);
  assert (strstr (gEnv.SavedReport, "[REDACTED 8 bytes]") != NULL);
  assert (strstr (gEnv.SavedReport, "SUPER_SECRET_TOKEN") == NULL);
  assert (strstr (gEnv.SavedReport, "DE AD BE EF") == NULL);

  printf ("PASS: test_readonly_snapshot_and_esp_file\n");
}

static void
test_bar4_safety_guards_and_cap_cycle (void)
{
  // Case A: Memory Space Enable OFF + cyclic PCI capabilities chain
  ResetEnv (L"--drain-sep --no-file --no-pause");
  MOCK_PCI_DEV *Sepm = AddMockPciDev (0x01, 0x00, 0x02, APPLE_PCI_VENDOR_ID, APPLE_T2_PCI_DEVICE_SEPM);
  SetCfg16 (Sepm, 0x04, 0x0000U); // MSE off
  Sepm->Cfg[0x51] = 0x40U;        // Introduce 0x40 -> 0x50 -> 0x40 cap cycle

  EFI_STATUS St = T2SepDiagEntryPoint ((EFI_HANDLE)0x1, &gMockST);
  assert (St == EFI_SUCCESS);
  assert (Sepm->Bar4ReadCalls == 0);
  assert (Sepm->Bar4WriteCalls == 0);
  assert (strstr (gEnv.ConsoleBuf, "unavailable") != NULL);

  // Case B: BAR4 returns 0xFFFFFFFF (ALL_ONES) -> --rearm-sep MUST NOT write
  ResetEnv (L"--rearm-sep --no-file --no-pause");
  Sepm = AddMockPciDev (0x01, 0x00, 0x02, APPLE_PCI_VENDOR_ID, APPLE_T2_PCI_DEVICE_SEPM);
  Sepm->Bar4AllOnes = TRUE;

  St = T2SepDiagEntryPoint ((EFI_HANDLE)0x1, &gMockST);
  assert (St == EFI_SUCCESS);
  assert (Sepm->Bar4WriteCalls == 0);
  assert (Sepm->Bar4MsgReadCalls == 0);
  assert (strstr (gEnv.ConsoleBuf, "ALL_ONES") != NULL);
  assert (gEnv.PoolAllocCount == gEnv.PoolFreeCount);

  printf ("PASS: test_bar4_safety_guards_and_cap_cycle\n");
}

static void
test_experimental_drain_sep_and_cap (void)
{
  // Case A: 2 pending messages -> drained cleanly
  ResetEnv (L"--drain-sep --no-pause");
  MOCK_PCI_DEV *Sepm = AddMockPciDev (0x01, 0x00, 0x02, APPLE_PCI_VENDOR_ID, APPLE_T2_PCI_DEVICE_SEPM);
  Sepm->FifoCount  = 2;
  Sepm->Fifo[0][0] = 0x01020304U;
  Sepm->Fifo[0][3] = 0xAABBCCDDU;
  Sepm->Fifo[1][0] = 0x11112222U;
  Sepm->Fifo[1][3] = 0x33334444U;

  EFI_STATUS St = T2SepDiagEntryPoint ((EFI_HANDLE)0x1, &gMockST);
  assert (St == EFI_SUCCESS);
  assert (Sepm->FifoHead == 2);
  assert (Sepm->Bar4MsgReadCalls == 8); // 2 messages * 4 dwords
  assert (Sepm->Bar4WriteCalls == 0);
  assert (strstr (gEnv.SavedReport, "[drain #1] 0x01020304") != NULL);
  assert (strstr (gEnv.SavedReport, "[drain #2] 0x11112222") != NULL);
  assert (strstr (gEnv.SavedReport, "SEPM BAR4 (AFTER): INBOX_CTRL=0x00020000(empty)") != NULL);

  // Case B: Stuck hardware inbox never clears -> capped at T2_SEP_DIAG_MAX_DRAIN_MSGS (64)
  ResetEnv (L"--drain-sep --no-file --no-pause");
  Sepm = AddMockPciDev (0x01, 0x00, 0x02, APPLE_PCI_VENDOR_ID, APPLE_T2_PCI_DEVICE_SEPM);
  Sepm->StuckInboxNotEmpty = TRUE;

  St = T2SepDiagEntryPoint ((EFI_HANDLE)0x1, &gMockST);
  assert (St == EFI_SUCCESS);
  assert (Sepm->Bar4MsgReadCalls == (int)(T2_SEP_DIAG_MAX_DRAIN_MSGS * 4U));
  assert (gEnv.PoolAllocCount == gEnv.PoolFreeCount);

  printf ("PASS: test_experimental_drain_sep_and_cap\n");
}

static void
test_experimental_rearm_sep (void)
{
  ResetEnv (L"--rearm-sep --no-pause");
  MOCK_PCI_DEV *Sepm = AddMockPciDev (0x01, 0x00, 0x02, APPLE_PCI_VENDOR_ID, APPLE_T2_PCI_DEVICE_SEPM);
  Sepm->FifoCount  = 1;
  Sepm->Fifo[0][0] = 0xCAFEBABEU;
  Sepm->AkfCtrl0   = 0x99U;
  Sepm->AkfCtrl1   = 0x00U;

  EFI_STATUS St = T2SepDiagEntryPoint ((EFI_HANDLE)0x1, &gMockST);
  assert (St == EFI_SUCCESS);
  assert (Sepm->IntDisable == APPLE_T2_SEPM_INT_MASK);
  assert (Sepm->AkfCtrl0 == 0U);
  assert (Sepm->AkfCtrl1 == 1U);
  assert (Sepm->IntEnable == APPLE_T2_SEPM_INT_MASK);
  assert (gEnv.TotalStallUs == 50000ULL);

  // Verify exact ordering: INT_DISABLE -> drain pop -> AKF0 -> AKF1 -> INT_ENABLE
  assert (gEnv.MmioTraceCount == 5);
  assert (strcmp (gEnv.MmioTrace[0], "mmio:int_disable") == 0);
  assert (strcmp (gEnv.MmioTrace[1], "mmio:pop_msg") == 0);
  assert (strcmp (gEnv.MmioTrace[2], "mmio:akf0") == 0);
  assert (strcmp (gEnv.MmioTrace[3], "mmio:akf1") == 0);
  assert (strcmp (gEnv.MmioTrace[4], "mmio:int_enable") == 0);

  printf ("PASS: test_experimental_rearm_sep\n");
}

static void
test_experimental_flr_sep (void)
{
  // Case A: FLR capable, clears 64-bit BAR4 above 4GB + Command, 2 CRS polls before recovery
  ResetEnv (L"--flr-sep --no-pause");
  MOCK_PCI_DEV *Sepm = AddMockPciDev (0x01, 0x00, 0x02, APPLE_PCI_VENDOR_ID, APPLE_T2_PCI_DEVICE_SEPM);
  Sepm->SimulateFlrClear = TRUE;
  Sepm->FlrCrsPollsLeft  = 2;

  EFI_STATUS St = T2SepDiagEntryPoint ((EFI_HANDLE)0x1, &gMockST);
  assert (St == EFI_SUCCESS);
  assert (gEnv.MmioTraceCount == 1 && strcmp (gEnv.MmioTrace[0], "pci:flr") == 0);
  assert (GetCfg16 (Sepm, 0x04) == 0x0006U);      // Command restored
  assert (GetCfg32 (Sepm, 0x20) == 0x00000004U);  // 64-bit BAR4 low restored
  assert (GetCfg32 (Sepm, 0x24) == 0x00000040U);  // 64-bit BAR4 high restored!
  assert (gEnv.TotalStallUs == 150000ULL + 2ULL * 50000ULL + 10000ULL);
  assert (strstr (gEnv.SavedReport, "Issued PCIe FLR") != NULL);

  // Case B: FLR not advertised in DevCap -> skipped safely
  ResetEnv (L"--flr-sep --no-file --no-pause");
  Sepm = AddMockPciDev (0x01, 0x00, 0x02, APPLE_PCI_VENDOR_ID, APPLE_T2_PCI_DEVICE_SEPM);
  SetCfg32 (Sepm, 0x54, 0x00000000U); // Clear FLR capability bit 28

  St = T2SepDiagEntryPoint ((EFI_HANDLE)0x1, &gMockST);
  assert (St == EFI_SUCCESS);
  assert (Sepm->PciWriteCalls == 0);
  assert (strstr (gEnv.ConsoleBuf, "unsupported by PCIe DevCap") != NULL);

  printf ("PASS: test_experimental_flr_sep\n");
}

static void
test_fallback_filename_verbose_and_pause (void)
{
  // Fallback filename when GetTime fails + deletes stale file + pauses for key + verbose debug log
  ResetEnv (L"--verbose");
  gEnv.HasTime         = FALSE;
  gEnv.PreExistingFile = TRUE;
  AddMockPciDev (0x01, 0x00, 0x02, APPLE_PCI_VENDOR_ID, APPLE_T2_PCI_DEVICE_SEPM);

  EFI_STATUS St = T2SepDiagEntryPoint ((EFI_HANDLE)0x1, &gMockST);
  assert (St == EFI_SUCCESS);
  assert (Str16Eq (gEnv.SavedFileName, L"T2SepDiag.txt"));
  assert (gEnv.DeletedExistingCount == 1);
  assert (gEnv.DebugLogPrints > 0);
  assert (gEnv.ConInResetCalls == 1);
  assert (gEnv.WaitForEventCalls == 1);
  assert (gEnv.ReadKeyCalls == 1);
  assert (gEnv.PoolAllocCount == gEnv.PoolFreeCount);

  printf ("PASS: test_fallback_filename_verbose_and_pause\n");
}

static void
test_esp_fallback_when_device_handle_unsupported (void)
{
  // Case A: RealPath=false -> DeviceHandle lacks SimpleFileSystem; picks priority-3 ESP with T2SepDiag.efi
  ResetEnv (L"--no-pause");
  gEnv.HasEsp                   = FALSE;
  gEnv.LoadedImage.DeviceHandle = (EFI_HANDLE)0xDEAD;
  gEnv.ExtraEspCount            = 3;
  gEnv.ExtraEspPrio[0]          = 1U; // Generic \EFI
  gEnv.ExtraEspPrio[1]          = 2U; // OpenCore \EFI\OC\OpenCore.efi
  gEnv.ExtraEspPrio[2]          = 3U; // USB ESP with \EFI\OC\Tools\T2SepDiag.efi
  AddMockPciDev (0x02, 0x00, 0x02, APPLE_PCI_VENDOR_ID, APPLE_T2_PCI_DEVICE_SEPM);

  EFI_STATUS St = T2SepDiagEntryPoint ((EFI_HANDLE)0x1, &gMockST);
  assert (St == EFI_SUCCESS);
  assert (gEnv.LastWrittenEspHandle == (EFI_HANDLE)0xE512);
  assert (strstr (gEnv.ConsoleBuf, "Saved: \\EFI\\T2SepDiag-20261217-053045.txt") != NULL);
  assert (gEnv.PoolAllocCount == gEnv.PoolFreeCount);

  // Case B: Priority-3 ESP is read-only -> falls back cleanly to writable priority-2 OpenCore ESP
  ResetEnv (L"--no-pause");
  gEnv.HasEsp                   = FALSE;
  gEnv.LoadedImage.DeviceHandle = NULL;
  gEnv.ExtraEspCount            = 3;
  gEnv.ExtraEspPrio[0]          = 1U;
  gEnv.ExtraEspPrio[1]          = 2U;
  gEnv.ExtraEspPrio[2]          = 3U;
  gEnv.ExtraEspReadOnly[2]      = TRUE;
  AddMockPciDev (0x02, 0x00, 0x02, APPLE_PCI_VENDOR_ID, APPLE_T2_PCI_DEVICE_SEPM);

  St = T2SepDiagEntryPoint ((EFI_HANDLE)0x1, &gMockST);
  assert (St == EFI_SUCCESS);
  assert (gEnv.LastWrittenEspHandle == (EFI_HANDLE)0xE511);
  assert (gEnv.PoolAllocCount == gEnv.PoolFreeCount);

  printf ("PASS: test_esp_fallback_when_device_handle_unsupported\n");
}

static void
test_sepm_bar4_packed_index_and_mem_read_error (void)
{
  // Case A: UEFI packs 64-bit BAR4 at PciIo BarIndex=2 (BAR4 index 4 returns EFI_UNSUPPORTED)
  ResetEnv (L"--drain-sep --no-file --no-pause");
  MOCK_PCI_DEV *Sepm = AddMockPciDev (0x02, 0x00, 0x02, APPLE_PCI_VENDOR_ID, APPLE_T2_PCI_DEVICE_SEPM);
  Sepm->ActiveBarIndex      = 2U;
  Sepm->ExposeBarAttributes = TRUE;
  Sepm->FifoCount           = 1;
  Sepm->Fifo[0][0]          = 0xAABB1122U;

  EFI_STATUS St = T2SepDiagEntryPoint ((EFI_HANDLE)0x1, &gMockST);
  assert (St == EFI_SUCCESS);
  assert (Sepm->FifoHead == 1);
  assert (strstr (gEnv.ConsoleBuf, "SEPM BARs:") != NULL);
  assert (strstr (gEnv.ConsoleBuf, "SEPM BAR4 (BEFORE): INBOX_CTRL=") != NULL);
  assert (strstr (gEnv.ConsoleBuf, "SEPM BAR4 (AFTER): INBOX_CTRL=0x00020000(empty)") != NULL);
  assert (gEnv.PoolAllocCount == gEnv.PoolFreeCount);

  // Case B: BAR4 assigned in config space, MSE=1, but PciIo->Mem.Read returns EFI_UNSUPPORTED
  ResetEnv (L"--no-file --no-pause");
  Sepm = AddMockPciDev (0x02, 0x00, 0x02, APPLE_PCI_VENDOR_ID, APPLE_T2_PCI_DEVICE_SEPM);
  Sepm->MemReadForceStatus = EFI_UNSUPPORTED;

  St = T2SepDiagEntryPoint ((EFI_HANDLE)0x1, &gMockST);
  assert (St == EFI_SUCCESS);
  assert (strstr (gEnv.ConsoleBuf, "SEPM BARs:") != NULL);
  assert (strstr (gEnv.ConsoleBuf, "BAR4=0x0000004000000000 idx=4 Mem.Read=0x8000000000000003") != NULL);
  assert (gEnv.PoolAllocCount == gEnv.PoolFreeCount);

  printf ("PASS: test_sepm_bar4_packed_index_and_mem_read_error\n");
}

static void
test_full_preboot_dump_and_ping_sep (void)
{
  // Case A: Read-only full pre-boot dump captures system tables, RTC 'AAPL' check without
  // reading key bytes, EFI_SEP_PROTOCOL + PciIo match, AppleSecureBoot queries,
  // ProtocolsPerHandle, 256-byte SEPM/BCE PCI config, AppleDebugLog buffer, and full >128B XML NVRAM.
  ResetEnv (L"--no-pause");
  gEnv.HasRtcHibMagic      = TRUE;
  memcpy (gEnv.RtcHibMagic, "AAPL", 4);
  gEnv.HasSepProto         = TRUE;
  gEnv.HasSecureBoot       = TRUE;
  gEnv.SbPolicy            = 0x00;
  gEnv.SbFailReason        = 0x00;
  gEnv.SbKernelFailReason  = 0x02;
  gEnv.SbWinPolicy         = 0x00;
  gEnv.SbWinFailReason     = 0x00;
  gEnv.HasExtraAppleProtos = TRUE;
  gEnv.ApfsUnlockHandleCount = 2;
  snprintf (gEnv.DebugLogData, sizeof (gEnv.DebugLogData),
            "#[EB|LOG:INIT] T2 preboot line 1\r\n#[EB|H:NOT] T2 preboot line 2\n");
  gEnv.DebugLogLost = 3U;

  AddMockPciDev (0x02, 0x00, 0x01, APPLE_PCI_VENDOR_ID, APPLE_T2_PCI_DEVICE_BCE);
  MOCK_PCI_DEV *Sepm = AddMockPciDev (0x02, 0x00, 0x02, APPLE_PCI_VENDOR_ID, APPLE_T2_PCI_DEVICE_SEPM);
  gEnv.SepProtoPciIoOverride = &Sepm->Proto;

  // Real T2 BridgeOSNVRAMDiags is NUL-padded to 1024 bytes; fixed 16B HardwareModel is also NUL-padded.
  char PaddedDiagXml[1024];
  memset (PaddedDiagXml, 0, sizeof (PaddedDiagXml));
  snprintf (PaddedDiagXml, sizeof (PaddedDiagXml),
            "<dict ID=\"0\"><key>SystemUsed</key><integer size=\"32\">0x0</integer>"
            "<key>BridgeOSBootCount</key><integer size=\"32\">0x2A</integer>"
            "<key>TrailingMarker</key><string>END_OF_BRIDGEOS_NVRAM_DIAGS</string></dict>");
  AddMockNvram (&kAppleSecureBootGuid, L"BridgeOSNVRAMDiags", PaddedDiagXml, sizeof (PaddedDiagXml), FALSE);

  char PaddedHwModel[16];
  memset (PaddedHwModel, 0, sizeof (PaddedHwModel));
  memcpy (PaddedHwModel, "j680ap", 6);
  AddMockNvram (&kAppleSecureBootGuid, L"HardwareModel", PaddedHwModel, sizeof (PaddedHwModel), FALSE);

  // 4-byte binary scalar that starts with ASCII 'E' + trailing zeroes MUST NOT decode as ASCII
  const UINT8 BinaryScalar[4] = { 0x45, 0x00, 0x00, 0x00 };
  AddMockNvram (&kAppleBootGuid, L"BinaryScalarTest", BinaryScalar, sizeof (BinaryScalar), FALSE);

  // AppleVendor:SrNm, SSN, and battery-health MUST be redacted without payload read
  const char FakeSerial[] = "C02TEST00001";
  const char FakeBattHealth[] = "{\"Battery Serial\":\"C015TESTBATT99\"}";
  AddMockNvram (&kAppleBootGuid, L"SrNm", FakeSerial, sizeof (FakeSerial), TRUE);
  AddMockNvram (&kAppleBootGuid, L"SSN", FakeSerial, sizeof (FakeSerial), TRUE);
  AddMockNvram (&kAppleBootGuid, L"battery-health", FakeBattHealth, sizeof (FakeBattHealth), TRUE);

  EFI_STATUS St = T2SepDiagEntryPoint ((EFI_HANDLE)0x1, &gMockST);
  assert (St == EFI_SUCCESS);
  assert (gEnv.SepSendCalls == 0 && gEnv.SepRecvCalls == 0); // Read-only mode MUST NOT ping SEP
  assert (gEnv.RtcForbiddenKeyReads == 0);
  assert (gEnv.SensitivePayloadReadViolations == 0);
  assert (gEnv.SbWinQueryCalls == 2);
  assert (gEnv.PoolAllocCount == gEnv.PoolFreeCount);

  assert (strstr (gEnv.SavedReport, "T2SepDiag v0.1.4") != NULL);
  assert (strstr (gEnv.SavedReport, "C02TEST00001") == NULL);
  assert (strstr (gEnv.SavedReport, "C015TESTBATT99") == NULL);
  assert (strstr (gEnv.SavedReport, ":SrNm [attr=0x07 len=13] = [REDACTED 13 bytes]") != NULL);
  assert (strstr (gEnv.SavedReport, ":SSN [attr=0x07 len=13] = [REDACTED 13 bytes]") != NULL);
  assert (strstr (gEnv.SavedReport, ":battery-health [attr=0x07 len=36] = [REDACTED 36 bytes]") != NULL);
  assert (strstr (gEnv.SavedReport, "FirmwareVendor: Apple") != NULL);
  assert (strstr (gEnv.SavedReport, "ConfigurationTables (2):") != NULL);
  assert (strstr (gEnv.SavedReport, "Hibernate Magic (0x80..0x83): present ('AAPL')") != NULL);
  assert (strstr (gEnv.SavedReport, "EFI_SEP_PROTOCOL (307F4965-...): present") != NULL);
  assert (strstr (gEnv.SavedReport, "(matches-SEPM)") != NULL);
  assert (strstr (gEnv.SavedReport, "APPLE_SECURE_BOOT_PROTOCOL: present") != NULL);
  assert (strstr (gEnv.SavedReport, "GetKernelFailureReason: status=0x0000000000000000 val=0x02") != NULL);
  assert (strstr (gEnv.SavedReport, "APPLE_IMG4_VERIFICATION (314735F0-26FE-11E8-A470-B8E8562CBAFA): present") != NULL);
  assert (strstr (gEnv.SavedReport, "APPLE_DEVICE_CONTROL (8ECE08D8-A6D4-430B-A7B0-2DF318E7884A): present") != NULL);
  assert (strstr (gEnv.SavedReport, "APFS_VOLUME_UNLOCK") != NULL);
  assert (strstr (gEnv.SavedReport, "handles=2") != NULL);
  assert (strstr (gEnv.SavedReport, "Protocols (2):") != NULL);
  assert (strstr (gEnv.SavedReport, "(AppleSepProtocol)") != NULL);
  assert (strstr (gEnv.SavedReport, "PCI Config (0x00..0xFF):") != NULL);
  assert (strstr (gEnv.SavedReport, "0xF0:") != NULL);
  assert (strstr (gEnv.SavedReport, "#[EB|LOG:INIT] T2 preboot line 1") != NULL);
  assert (strstr (gEnv.SavedReport, "#[EB|H:NOT] T2 preboot line 2") != NULL);
  assert (strstr (gEnv.SavedReport, "lost=3") != NULL);
  assert (strstr (gEnv.SavedReport, "END_OF_BRIDGEOS_NVRAM_DIAGS") != NULL);
  assert (strstr (gEnv.SavedReport, "\"j680ap\"") != NULL);
  assert (strstr (gEnv.SavedReport, "BinaryScalarTest [attr=0x07 len=4] = 45 00 00 00\n") != NULL);
  assert (strstr (gEnv.ConsoleBuf, "EFI_SEP_PROTOCOL: present") != NULL);
  assert (strstr (gEnv.ConsoleBuf, "AppleSecureBoot: pol=0x00 fail=0x00 kfail=0x02") != NULL);

  // Case B: Opt-in --ping-sep drains unsolicited EP0 tag=0 message and stops on matching EP0 tag=1 NOP reply
  ResetEnv (L"--ping-sep --no-pause");
  gEnv.HasSepProto      = TRUE;
  gEnv.SepSendStatus    = EFI_SUCCESS;
  gEnv.SepRecvStatus    = EFI_SUCCESS;
  gEnv.SepReplyQueue[0] = 0x0000000000010000ULL; // unsolicited EP0 tag=0
  gEnv.SepReplyQueue[1] = 0x0000000000010100ULL; // matching EP0 tag=1 reply
  gEnv.SepReplyQueueLen = 2;
  Sepm = AddMockPciDev (0x02, 0x00, 0x02, APPLE_PCI_VENDOR_ID, APPLE_T2_PCI_DEVICE_SEPM);
  gEnv.SepProtoPciIoOverride = &Sepm->Proto;

  St = T2SepDiagEntryPoint ((EFI_HANDLE)0x1, &gMockST);
  assert (St == EFI_SUCCESS);
  assert (gEnv.SepSendCalls == 1 && gEnv.SepRecvCalls == 2);
  assert (gEnv.SepLastSentMsg == APPLE_T2_SEP_NOP_MSG);
  assert (gEnv.SepLastRecvEp == APPLE_T2_SEP_EP_CONTROL);
  assert (strstr (gEnv.SavedReport, "ReceiveMessage[0](EP0, 2000ms): status=0x0000000000000000 reply=0x0000000000010000 (ep=0x00 tag=0x00 op=0x01)") != NULL);
  assert (strstr (gEnv.SavedReport, "ReceiveMessage[1](EP0, 2000ms): status=0x0000000000000000 reply=0x0000000000010100 (ep=0x00 tag=0x01 op=0x01)") != NULL);
  assert (strstr (gEnv.ConsoleBuf, "Action --ping-sep: recv=0x0000000000000000 reply=0x0000000000010100") != NULL);
  assert (strstr (gEnv.ConsoleBuf, "SEPM BAR4 (AFTER):") != NULL);
  assert (gEnv.PoolAllocCount == gEnv.PoolFreeCount);

  // Case C: --ping-sep when SendMessage fails + DebugLog stalled Position guard + SecureBoot rev < 4 skips Windows slots
  ResetEnv (L"--ping-sep --no-pause");
  gEnv.HasSepProto      = TRUE;
  gEnv.SepSendStatus    = EFI_DEVICE_ERROR;
  gEnv.HasSecureBoot    = TRUE;
  gEnv.SbRevision       = 2U;
  gEnv.DebugLogStallPos = TRUE;
  snprintf (gEnv.DebugLogData, sizeof (gEnv.DebugLogData), "stalled-buffer-test-data-0123456789abcdef");
  AddMockPciDev (0x02, 0x00, 0x02, APPLE_PCI_VENDOR_ID, APPLE_T2_PCI_DEVICE_SEPM);

  St = T2SepDiagEntryPoint ((EFI_HANDLE)0x1, &gMockST);
  assert (St == EFI_SUCCESS);
  assert (gEnv.SepSendCalls == 1 && gEnv.SepRecvCalls == 0);
  assert (gEnv.SbWinQueryCalls == 0);
  assert (strstr (gEnv.SavedReport, "Windows queries skipped (rev < 4)") != NULL);
  assert (strstr (gEnv.ConsoleBuf, "Action --ping-sep: send err=0x8000000000000007") != NULL);
  assert (gEnv.PoolAllocCount == gEnv.PoolFreeCount);

  printf ("PASS: test_full_preboot_dump_and_ping_sep\n");
}

static void
test_probe_ep7_protocol_paths (void)
{
  // Case A: Full SKS EP 7 IPC_GET_CAPABILITIES happy path with spurious message drain + reply decode + scrub/free
  ResetEnv (L"--probe-ep7 --no-pause");
  gEnv.HasSepProto       = TRUE;
  gEnv.SepOolSendStatus  = EFI_SUCCESS;
  gEnv.SepOolRecvStatus  = EFI_SUCCESS;
  gEnv.SepSendStatus     = EFI_SUCCESS;
  gEnv.SepRecvStatus     = EFI_SUCCESS;
  // First message: spurious non-reply on EP 7 (is_reply=0); second: valid reply len=0x5C, msgno=1, cmd=0x4D|0x80=0xCD, ep=7
  gEnv.SepReplyQueue[0]  = 0x0000000000014D07ULL;
  gEnv.SepReplyQueue[1]  = 0x005C00000001CD07ULL;
  gEnv.SepReplyQueueLen  = 2;

  // Build synthetic SKS v1 reply in RecvBuf: hdr_len=0x48, sks_status=0x00000000, caps=0x0000000000000002
  memset (gEnv.SepMockRecvPayload, 0, sizeof (gEnv.SepMockRecvPayload));
  gEnv.SepMockRecvPayload[0]    = 0x48U;
  gEnv.SepMockRecvPayload[0x14] = 0x01U;
  gEnv.SepMockRecvPayload[0x50] = 0x02U; // caps = 2
  gEnv.SepMockRecvPayloadLen    = 0x5CU;

  MOCK_PCI_DEV *Sepm = AddMockPciDev (0x02, 0x00, 0x02, APPLE_PCI_VENDOR_ID, APPLE_T2_PCI_DEVICE_SEPM);
  gEnv.SepProtoPciIoOverride = &Sepm->Proto;

  EFI_STATUS St = T2SepDiagEntryPoint ((EFI_HANDLE)0x1, &gMockST);
  assert (St == EFI_SUCCESS);
  assert (gEnv.PciBufAllocCalls == 2 && gEnv.PciBufFreeCalls == 2);
  assert (gEnv.PciBufZeroedOnFree == TRUE);
  assert (gEnv.SepOolSendCalls == 1 && gEnv.SepLastOolSendEp == APPLE_T2_SEP_EP_SKS);
  assert (gEnv.SepOolRecvCalls == 1 && gEnv.SepLastOolRecvEp == APPLE_T2_SEP_EP_SKS);
  assert (gEnv.SepSendCalls == 1 && gEnv.SepLastSentMsg == APPLE_T2_SEP_SKS_GET_CAP_MSG);
  assert (gEnv.SepRecvCalls == 2 && gEnv.SepLastRecvEp == APPLE_T2_SEP_EP_SKS);
  assert (gEnv.SepLastTimeoutMs == T2_SEP_DIAG_EP7_TIMEOUT_MS);
  // Verify exact SHA-256 truncated digest + header version + payload query=1 in captured SendBuf
  assert (gEnv.SepCapturedSendPayload[0] == 0x48U && gEnv.SepCapturedSendPayload[4] == 0x35U && gEnv.SepCapturedSendPayload[19] == 0xFAU);
  assert (gEnv.SepCapturedSendPayload[0x14] == 0x01U && gEnv.SepCapturedSendPayload[0x50] == 0x01U);
  assert (strstr (gEnv.SavedReport, "Mode: EXPERIMENTAL --probe-ep7") != NULL);
  assert (strstr (gEnv.SavedReport, "SetOolSendBuffer(EP7, 0x4000): status=0x0000000000000000") != NULL);
  assert (strstr (gEnv.SavedReport, "SetOolReceiveBuffer(EP7, 0x4000): status=0x0000000000000000") != NULL);
  assert (strstr (gEnv.SavedReport, "ReceiveMessage[1](EP7, 5000ms): status=0x0000000000000000 reply=0x005C00000001CD07 (ep=0x07 cmd=0x4D is_reply=1 msgno=0x01 len=0x005C)") != NULL);
  assert (strstr (gEnv.SavedReport, "SKS reply: hdr_len=0x48 sks_status=0x00000000 caps=0x0000000000000002") != NULL);
  assert (strstr (gEnv.ConsoleBuf, "Action --probe-ep7: recv=0x0000000000000000 reply=0x005C00000001CD07") != NULL);
  assert (gEnv.PoolAllocCount == gEnv.PoolFreeCount);

  // Case B: SetOolSendBuffer(EP7) fails -> skips SetOolReceiveBuffer and SendMessage, frees both DMA buffers cleanly
  ResetEnv (L"--probe-ep7 --no-pause");
  gEnv.HasSepProto      = TRUE;
  gEnv.SepOolSendStatus = EFI_TIMEOUT;
  Sepm = AddMockPciDev (0x02, 0x00, 0x02, APPLE_PCI_VENDOR_ID, APPLE_T2_PCI_DEVICE_SEPM);
  gEnv.SepProtoPciIoOverride = &Sepm->Proto;

  St = T2SepDiagEntryPoint ((EFI_HANDLE)0x1, &gMockST);
  assert (St == EFI_SUCCESS);
  assert (gEnv.PciBufAllocCalls == 2 && gEnv.PciBufFreeCalls == 2);
  assert (gEnv.PciBufZeroedOnFree == TRUE);
  assert (gEnv.SepOolSendCalls == 1 && gEnv.SepOolRecvCalls == 0 && gEnv.SepSendCalls == 0);
  assert (strstr (gEnv.ConsoleBuf, "Action --probe-ep7: set-ool-send err=0x8000000000000012") != NULL);
  assert (gEnv.PoolAllocCount == gEnv.PoolFreeCount);

  // Case C: SetOolSend & SetOolRecv succeed, EP 7 ReceiveMessage times out (exact cold-T2 signature)
  ResetEnv (L"--probe-ep7 --no-pause");
  gEnv.HasSepProto      = TRUE;
  gEnv.SepOolSendStatus = EFI_SUCCESS;
  gEnv.SepOolRecvStatus = EFI_SUCCESS;
  gEnv.SepSendStatus    = EFI_SUCCESS;
  gEnv.SepRecvStatus    = EFI_TIMEOUT;
  Sepm = AddMockPciDev (0x02, 0x00, 0x02, APPLE_PCI_VENDOR_ID, APPLE_T2_PCI_DEVICE_SEPM);
  gEnv.SepProtoPciIoOverride = &Sepm->Proto;

  St = T2SepDiagEntryPoint ((EFI_HANDLE)0x1, &gMockST);
  assert (St == EFI_SUCCESS);
  assert (gEnv.PciBufAllocCalls == 2 && gEnv.PciBufFreeCalls == 2);
  assert (gEnv.PciBufZeroedOnFree == TRUE);
  assert (gEnv.SepOolSendCalls == 1 && gEnv.SepOolRecvCalls == 1 && gEnv.SepSendCalls == 1 && gEnv.SepRecvCalls == 1);
  assert (strstr (gEnv.ConsoleBuf, "Action --probe-ep7: recv=0x8000000000000012 reply=0x0000000000000000") != NULL);
  assert (gEnv.PoolAllocCount == gEnv.PoolFreeCount);

  // Case D: AllocateBuffer fails on 2nd call (Recv) -> frees 1st buffer without leaking
  ResetEnv (L"--probe-ep7 --no-pause");
  gEnv.HasSepProto      = TRUE;
  gEnv.PciBufFailOnCall = 2;
  Sepm = AddMockPciDev (0x02, 0x00, 0x02, APPLE_PCI_VENDOR_ID, APPLE_T2_PCI_DEVICE_SEPM);
  gEnv.SepProtoPciIoOverride = &Sepm->Proto;

  St = T2SepDiagEntryPoint ((EFI_HANDLE)0x1, &gMockST);
  assert (St == EFI_SUCCESS);
  assert (gEnv.PciBufAllocCalls == 2 && gEnv.PciBufFreeCalls == 1);
  assert (gEnv.SepOolSendCalls == 0);
  assert (strstr (gEnv.ConsoleBuf, "Action --probe-ep7: alloc-recv err=0x8000000000000009") != NULL);
  assert (gEnv.PoolAllocCount == gEnv.PoolFreeCount);

  printf ("PASS: test_probe_ep7_protocol_paths\n");
}

static void
test_experimental_commit_macboot_and_probe_ep7 (void)
{
  const UINT8 ExpectedFloor[32] = APPLE_T2_BRIDGE_VERSION_FLOOR_INIT;

  // Case A: --commit-macboot --probe-ep7 discovers APFS v2 System volume, runs commit BEFORE EP 7 probe,
  // verifies big-endian EFMU/EFRO, 15.16.0.0 floor EFMV, EFMS polling, BBIF 0x4A->0x0E, and EFBS restore.
  ResetEnv (L"--commit-macboot --probe-ep7 --no-pause");
  gEnv.SmcEfbs             = APPLE_SMC_EFBS_BOOTER_OTHER;
  gEnv.SmcBbif             = 0x4AU;
  gEnv.SmcCommitPollDelay  = 2;
  gEnv.SmcCommitReplyEfms  = APPLE_SMC_EFMS_OK;
  gEnv.SmcCommitBbifAfter  = 0x0EU;
  gEnv.ExtraEspCount       = 1;
  gEnv.HasApfsSystemVol    = TRUE;
  gEnv.ApfsSystemVol.Revision = APPLE_T2_APFS_VOLUME_INFO_REV_V2;
  gEnv.ApfsSystemVol.Role     = APPLE_T2_APFS_VOLUME_ROLE_SYSTEM;
  gEnv.ApfsSystemVol.Uuid     = (EFI_GUID){ 0xA1B2C3D4, 0xE5F6, 0x0718, { 0x29, 0x3A, 0x4B, 0x5C, 0x6D, 0x7E, 0x8F, 0x90 } };
  gEnv.ApfsSystemVol.VolumeGroupUuid = (EFI_GUID){ 0x12345678, 0x9ABC, 0xDEF0, { 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88 } };
  gEnv.HasSepProto         = TRUE;
  gEnv.SepOolSendStatus    = EFI_SUCCESS;
  gEnv.SepOolRecvStatus    = EFI_SUCCESS;
  gEnv.SepSendStatus       = EFI_SUCCESS;
  gEnv.SepRecvStatus       = EFI_SUCCESS;
  gEnv.SepReplyMsg         = 0x005C00000001CD07ULL;

  MOCK_PCI_DEV *Sepm = AddMockPciDev (0x02, 0x00, 0x02, APPLE_PCI_VENDOR_ID, APPLE_T2_PCI_DEVICE_SEPM);
  gEnv.SepProtoPciIoOverride = &Sepm->Proto;

  EFI_STATUS St = T2SepDiagEntryPoint ((EFI_HANDLE)0x1, &gMockST);
  assert (St == EFI_SUCCESS);

  const UINT8 ExpectedEfmuBe[16] = {
    0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0xF6, 0x07, 0x18,
    0x29, 0x3A, 0x4B, 0x5C, 0x6D, 0x7E, 0x8F, 0x90
  };
  const UINT8 ExpectedEfroBe[16] = {
    0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC, 0xDE, 0xF0,
    0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88
  };
  assert (memcmp (gEnv.SmcWrittenEfmu, ExpectedEfmuBe, 16) == 0);
  assert (memcmp (gEnv.SmcWrittenEfro, ExpectedEfroBe, 16) == 0);
  assert (memcmp (gEnv.SmcWrittenEfmv, ExpectedFloor, 32) == 0);
  assert (gEnv.SmcWrittenEfbsCount == 2);
  assert (gEnv.SmcWrittenEfbsLog[0] == APPLE_SMC_EFBS_MACBOOT_COMMIT);
  assert (gEnv.SmcWrittenEfbsLog[1] == APPLE_SMC_EFBS_BOOTER_OTHER);
  assert (gEnv.TotalStallUs == 2000ULL);
  assert (gEnv.MmioTraceCount == 2);
  assert (strcmp (gEnv.MmioTrace[0], "smc:macboot_commit") == 0);
  assert (strcmp (gEnv.MmioTrace[1], "sep:send") == 0);
  assert (strstr (gEnv.SavedReport, "Mode: EXPERIMENTAL --commit-macboot --probe-ep7") != NULL);
  assert (strstr (gEnv.SavedReport, "[--commit-macboot] target=apfs-system EFMV=15.16.0.0-floor") != NULL);
  assert (strstr (gEnv.SavedReport, "[--commit-macboot] Poll EFMS: status=0x0000000000000000 val=0x01 (BootPolicyOk) elapsed=2ms") != NULL);
  assert (strstr (gEnv.ConsoleBuf, "Action --commit-macboot: efms=0x01(BootPolicyOk) bbif=0x4A->0x0E (2ms)") != NULL);
  assert (gEnv.PoolAllocCount == gEnv.PoolFreeCount);

  // Case B: --commit-macboot with no SEPM PCI device, no mounted APFS volume, and EFBS already 0x11
  ResetEnv (L"--commit-macboot --no-file --no-pause");
  gEnv.SmcEfbs            = APPLE_SMC_EFBS_MACBOOT_COMMIT;
  gEnv.SmcCommitReplyEfms = APPLE_SMC_EFMS_REBOOT;

  St = T2SepDiagEntryPoint ((EFI_HANDLE)0x1, &gMockST);
  assert (St == EFI_SUCCESS);
  const UINT8 LocalRecoveryEfmuBe[16] = {
    0xAF, 0x67, 0x70, 0x42, 0x93, 0x46, 0x11, 0xE7,
    0x9F, 0x13, 0x72, 0x00, 0x00, 0x2B, 0xCC, 0x50
  };
  const UINT8 SentinelEfroBe[16] = {
    0x90, 0x0C, 0x76, 0x93, 0x8C, 0x14, 0x58, 0xBA,
    0xB4, 0x4E, 0x97, 0x45, 0x15, 0xD2, 0x7C, 0x78
  };
  assert (memcmp (gEnv.SmcWrittenEfmu, LocalRecoveryEfmuBe, 16) == 0);
  assert (memcmp (gEnv.SmcWrittenEfro, SentinelEfroBe, 16) == 0);
  assert (gEnv.SmcWrittenEfbsCount == 3);
  assert (gEnv.SmcWrittenEfbsLog[0] == APPLE_SMC_EFBS_BOOTER_OTHER);
  assert (gEnv.SmcWrittenEfbsLog[1] == APPLE_SMC_EFBS_MACBOOT_COMMIT);
  assert (gEnv.SmcWrittenEfbsLog[2] == APPLE_SMC_EFBS_BOOTER_OTHER);
  assert (strstr (gEnv.ConsoleBuf, "Action --commit-macboot: efms=0x03(BootPolicyReboot) bbif=0x4A->0x4A (0ms)") != NULL);
  assert (gEnv.PoolAllocCount == gEnv.PoolFreeCount);

  printf ("PASS: test_experimental_commit_macboot_and_probe_ep7\n");
}

int
main (void)
{
  test_parse_load_options ();
  test_redaction_rules ();
  test_non_t2_rejected ();
  test_dry_run_touches_nothing ();
  test_readonly_snapshot_and_esp_file ();
  test_bar4_safety_guards_and_cap_cycle ();
  test_experimental_drain_sep_and_cap ();
  test_experimental_rearm_sep ();
  test_experimental_flr_sep ();
  test_fallback_filename_verbose_and_pause ();
  test_esp_fallback_when_device_handle_unsupported ();
  test_sepm_bar4_packed_index_and_mem_read_error ();
  test_full_preboot_dump_and_ping_sep ();
  test_probe_ep7_protocol_paths ();
  test_experimental_commit_macboot_and_probe_ep7 ();
  printf ("All T2SepDiag host unit tests passed.\n");
  return 0;
}
