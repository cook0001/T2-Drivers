// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Daniel Cook (cook0001) and T2-Drivers contributors. All Rights Reserved.

#ifndef APPLE_T2_PROTOCOLS_H
#define APPLE_T2_PROTOCOLS_H

#ifdef T2_HOST_TEST
#include "uefi_mock.h"
#else
#include <Uefi.h>
#endif

// Apple SMC 4CC keys (big-endian u32, verified in macOS boot.efi and AppleSMC.kext).
#define APPLE_SMC_KEY_HBKP              0x48424B50U
#define APPLE_SMC_HBKP_SIZE             32U
#define APPLE_SMC_KEY_MSSD              0x4D535344U  // Previous shutdown cause (1 byte, int8)
#define APPLE_SMC_KEY_MSSP              0x4D535350U  // Sleep/wake progress data (1 byte)
#define APPLE_SMC_KEY_MSDW              0x4D534457U  // Shutdown imminent flag (1 byte)
#define APPLE_SMC_KEY_EFBS              0x45464253U  // EFI boot status (1 byte)
#define APPLE_SMC_KEY_EFMS              0x45464D53U  // EFI MacBoot status handshake (1 byte)
#define APPLE_SMC_KEY_EFMU              0x45464D55U  // EFI MacBoot volume UUID (16 bytes, RFC 4122 BE)
#define APPLE_SMC_KEY_EFRO              0x4546524FU  // EFI MacBoot root/group UUID (16 bytes, RFC 4122 BE)
#define APPLE_SMC_KEY_EFMV              0x45464D56U  // EFI MacBoot BridgeVersion.bin payload (32 bytes)
#define APPLE_SMC_KEY_BBIF              0x42424946U  // Bridge boot info flags (1 byte)
#define APPLE_SMC_KEY_LSSB              0x4C535342U  // System boot/shutdown state (2 bytes)
#define APPLE_SMC_KEY_OSWD              0x4F535744U  // OS watchdog timer (2 bytes)

// T2 MacBoot SMC handshake constants (verified in J137 MacEFI BdsDxe and
// bridgeOS 24P6010 multiboot plugin).
#define APPLE_SMC_MACBOOT_UUID_SIZE       16U
#define APPLE_SMC_BRIDGE_VERSION_SIZE     32U
#define APPLE_SMC_EFBS_BOOTER_APPLE       0x0BU
#define APPLE_SMC_EFBS_BOOTER_OTHER       0x0CU
#define APPLE_SMC_EFBS_MACBOOT_QUERY      0x10U
#define APPLE_SMC_EFBS_MACBOOT_COMMIT     0x11U
#define APPLE_SMC_EFBS_REBOOT             0x15U
#define APPLE_SMC_EFMS_NOT_READY          0x00U
#define APPLE_SMC_EFMS_OK                 0x01U
#define APPLE_SMC_EFMS_UPDATE             0x02U
#define APPLE_SMC_EFMS_REBOOT             0x03U
#define APPLE_SMC_EFMS_UNKNOWN            0x04U
#define APPLE_T2_MACBOOT_POLL_STALL_US    1000U
#define APPLE_T2_MACBOOT_POLL_MAX_MS      10000U

// Minimum BridgeVersion.bin (15.16.0.0) accepted by bridgeOS multiboot.
#define APPLE_T2_BRIDGE_VERSION_FLOOR_INIT \
  { 0x01, 0x01, 0x00, 0x00, 0x0F, 0x00, 0x00, 0x00, \
    0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, \
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, \
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 }

// Apple T2 PCIe IDs and SEPM (AppleSEPIntelIOP) BAR4 MMIO offsets
// (verified in macOS 26.7.3 AppleSEPManager.kext).
#define APPLE_PCI_VENDOR_ID             0x106BU
#define APPLE_T2_PCI_DEVICE_ANS2        0x2005U
#define APPLE_T2_PCI_DEVICE_BCE         0x1801U
#define APPLE_T2_PCI_DEVICE_SEPM        0x1802U
#define APPLE_T2_PCI_DEVICE_ADIO        0x1803U

// AppleSEPIntelIOP::start maps kIOPCIConfigBaseAddress4 (PCI offset 0x20 -> BarIndex 4).
#define APPLE_T2_SEPM_BAR_INDEX         4U
#define APPLE_T2_SEPM_REG_INBOX_CTRL    0x0108ULL
#define APPLE_T2_SEPM_REG_OUTBOX_CTRL   0x010CULL
#define APPLE_T2_SEPM_REG_INBOX_MSG0    0x0810ULL
#define APPLE_T2_SEPM_REG_INBOX_MSG1    0x0814ULL
#define APPLE_T2_SEPM_REG_INBOX_MSG2    0x0818ULL
#define APPLE_T2_SEPM_REG_INBOX_MSG3    0x081CULL
#define APPLE_T2_SEPM_REG_OUTBOX_MSG0   0x0820ULL
#define APPLE_T2_SEPM_REG_STATUS        0x8020ULL
#define APPLE_T2_SEPM_REG_INT_DISABLE   0x8024ULL
#define APPLE_T2_SEPM_REG_INT_ENABLE    0x8028ULL
#define APPLE_T2_SEPM_REG_AKF_CTRL0     0x8040ULL
#define APPLE_T2_SEPM_REG_AKF_CTRL1     0x8048ULL

#define APPLE_T2_SEPM_INBOX_EMPTY_BIT   0x00020000U
#define APPLE_T2_SEPM_OUTBOX_FULL_BIT   0x00010000U
#define APPLE_T2_SEPM_INT_MASK          0x00000005U

// boot.efi EB.WL.WLF RTC CMOS offset and record size.
#define APPLE_RTC_HIBERNATE_MAGIC_OFFSET  0x80U
#define APPLE_RTC_HIBERNATE_MAGIC_SIZE    4U
#define APPLE_RTC_WLF_OFFSET              0xB0U
#define APPLE_RTC_WLF_SIZE                4U

// Apple T2 SEP AKF endpoint numbers and control/SKS wire constants
// (verified in macOS 26.7.3 apfs.efi, AppleSEPManager.kext, and AppleKeyStore.kext).
#define APPLE_T2_SEP_EP_CONTROL               0U
#define APPLE_T2_SEP_EP_SKS                   7U
#define APPLE_T2_SEP_NOP_MSG                  0x0000000000000100ULL
#define APPLE_T2_SEP_SKS_CMD_GET_CAPABILITIES 0x4DU
#define APPLE_T2_SEP_SKS_OOL_PAGES            4U
#define APPLE_T2_SEP_SKS_OOL_SIZE             0x4000U
#define APPLE_T2_SEP_SKS_GET_CAP_WIRE_LEN     0x5CU
#define APPLE_T2_SEP_SKS_GET_CAP_MSG          0x005C000000014D07ULL

#define APPLE_DEBUG_LOG_MIN_REVISION    0x10000U

// Apple System Info protocol (Gibraltar / T2 detection, boot.efi 0x40c94).
// 82ED9A9E-CCBB-4CD2-8A94-F4E3559AF911
#define APPLE_T2_SYSTEM_INFO_PROTOCOL_GUID \
  { 0x82ED9A9E, 0xCCBB, 0x4CD2, { 0x8A, 0x94, 0xF4, 0xE3, 0x55, 0x9A, 0xF9, 0x11 } }

typedef struct APPLE_T2_SYSTEM_INFO_PROTOCOL_ APPLE_T2_SYSTEM_INFO_PROTOCOL;

// boot.efi passes This in %rcx when calling *0x8(%rcx) at 0x40caf..0x40cb3.
typedef
BOOLEAN
(EFIAPI *APPLE_T2_SYSTEM_INFO_IS_GIBRALTAR)(
  IN APPLE_T2_SYSTEM_INFO_PROTOCOL  *This
  );

struct APPLE_T2_SYSTEM_INFO_PROTOCOL_ {
  UINTN                             Revision;
  APPLE_T2_SYSTEM_INFO_IS_GIBRALTAR IsGibraltar;
};

// EFI OS Info protocol (boot.efi 0x6da2..0x6e6a).
// C5C5DA95-7D5C-45E6-B2F1-3FD52BB10077
#define APPLE_T2_OS_INFO_PROTOCOL_GUID \
  { 0xC5C5DA95, 0x7D5C, 0x45E6, { 0xB2, 0xF1, 0x3F, 0xD5, 0x2B, 0xB1, 0x00, 0x77 } }

typedef
VOID
(EFIAPI *APPLE_T2_OS_INFO_SET_STRING)(
  IN CONST CHAR8  *Value
  );

typedef struct {
  UINTN                        Revision;
  APPLE_T2_OS_INFO_SET_STRING  OSName;    // Revision >= 1, no This argument
  APPLE_T2_OS_INFO_SET_STRING  OSVendor;  // Revision >= 2, no This argument
} APPLE_T2_OS_INFO_PROTOCOL;

// Apple T2 Encrypted Boot Key protocol (EB.CS.GEBK, boot.efi 0x1f77e..0x1f7f4).
// E87B4CCA-E365-42D1-B1F5-1AEEE1A7C640
#define APPLE_T2_GEBK_PROTOCOL_GUID \
  { 0xE87B4CCA, 0xE365, 0x42D1, { 0xB1, 0xF5, 0x1A, 0xEE, 0xE1, 0xA7, 0xC6, 0x40 } }

typedef struct APPLE_T2_GEBK_PROTOCOL_ APPLE_T2_GEBK_PROTOCOL;

typedef
EFI_STATUS
(EFIAPI *APPLE_T2_GEBK_GET_KEY)(
  IN     APPLE_T2_GEBK_PROTOCOL  *This,
  IN     UINT32                  Key,
  OUT    VOID                    *Buffer,
  IN OUT UINTN                   *Size
  );

typedef
EFI_STATUS
(EFIAPI *APPLE_T2_GEBK_ERASE_KEY)(
  IN APPLE_T2_GEBK_PROTOCOL  *This,
  IN UINT32                  Key
  );

struct APPLE_T2_GEBK_PROTOCOL_ {
  UINTN                    Revision;
  VOID                     *Reserved08;
  APPLE_T2_GEBK_GET_KEY    GetKey;    // offset 0x10
  APPLE_T2_GEBK_ERASE_KEY  EraseKey;  // offset 0x18
};

// Apple SMC I/O protocol (boot.efi 0x1f898..0x1f914).
// 17407E5A-AF6C-4EE8-98A8-00210453CDD9
#define APPLE_T2_SMC_IO_PROTOCOL_GUID \
  { 0x17407E5A, 0xAF6C, 0x4EE8, { 0x98, 0xA8, 0x00, 0x21, 0x04, 0x53, 0xCD, 0xD9 } }

typedef struct APPLE_T2_SMC_IO_PROTOCOL_ APPLE_T2_SMC_IO_PROTOCOL;

typedef
EFI_STATUS
(EFIAPI *APPLE_T2_SMC_IO_READ_VALUE)(
  IN  APPLE_T2_SMC_IO_PROTOCOL  *This,
  IN  UINT32                    Key,
  IN  UINT8                     Size,
  OUT UINT8                     *Value
  );

typedef
EFI_STATUS
(EFIAPI *APPLE_T2_SMC_IO_WRITE_VALUE)(
  IN APPLE_T2_SMC_IO_PROTOCOL  *This,
  IN UINT32                    Key,
  IN UINT8                     Size,
  IN CONST UINT8               *Value
  );

struct APPLE_T2_SMC_IO_PROTOCOL_ {
  UINTN                         Revision;
  APPLE_T2_SMC_IO_READ_VALUE    SmcReadValue;   // offset 0x08
  APPLE_T2_SMC_IO_WRITE_VALUE   SmcWriteValue;  // offset 0x10
};

// Apple RTC RAM protocol (boot.efi 0x19015 / 0x1bd06).
// E121EC07-9C42-45EE-B0B6-FFF8EF03C521
#define APPLE_T2_RTC_RAM_PROTOCOL_GUID \
  { 0xE121EC07, 0x9C42, 0x45EE, { 0xB0, 0xB6, 0xFF, 0xF8, 0xEF, 0x03, 0xC5, 0x21 } }

typedef struct APPLE_T2_RTC_RAM_PROTOCOL_ APPLE_T2_RTC_RAM_PROTOCOL;

typedef
EFI_STATUS
(EFIAPI *APPLE_T2_RTC_RAM_READ_MEMORY)(
  IN  APPLE_T2_RTC_RAM_PROTOCOL  *This,
  OUT UINT8                      *Buffer,
  IN  UINTN                      BufferSize,
  IN  UINTN                      Address
  );

typedef
EFI_STATUS
(EFIAPI *APPLE_T2_RTC_RAM_WRITE_MEMORY)(
  IN APPLE_T2_RTC_RAM_PROTOCOL  *This,
  IN CONST UINT8                *Buffer,
  IN UINTN                      BufferSize,
  IN UINTN                      Address
  );

struct APPLE_T2_RTC_RAM_PROTOCOL_ {
  VOID                            *GetAvailableMemory;  // offset 0x00
  APPLE_T2_RTC_RAM_READ_MEMORY    ReadMemory;           // offset 0x08
  APPLE_T2_RTC_RAM_WRITE_MEMORY   WriteMemory;          // offset 0x10
};

// Apple Debug Log protocol (OpenCorePkg AppleDebugLog.h).
// DDFA34FB-FE1F-48EA-B213-FB4A4CD57BE3
#define APPLE_T2_DEBUG_LOG_PROTOCOL_GUID \
  { 0xDDFA34FB, 0xFE1F, 0x48EA, { 0xB2, 0x13, 0xFB, 0x4A, 0x4C, 0xD5, 0x7B, 0xE3 } }

typedef
EFI_STATUS
(EFIAPI *APPLE_T2_DEBUG_LOG_PRINT)(
  IN CONST CHAR8  *Message
  );

typedef
EFI_STATUS
(EFIAPI *APPLE_T2_DEBUG_LOG_EXTRACT_BUFFER)(
  IN OUT UINT32  *Position,
  IN OUT UINTN   *BufferSize,
  OUT    CHAR8   *Buffer          OPTIONAL,
  OUT    UINT32  *LostCharacters  OPTIONAL
  );

typedef
EFI_STATUS
(EFIAPI *APPLE_T2_DEBUG_LOG_WRITE_FILES)(
  VOID
  );

typedef struct {
  UINTN                               Revision;
  APPLE_T2_DEBUG_LOG_PRINT            Print;          // offset 0x08
  APPLE_T2_DEBUG_LOG_EXTRACT_BUFFER   ExtractBuffer;  // offset 0x10
  APPLE_T2_DEBUG_LOG_WRITE_FILES      WriteFiles;     // offset 0x18
  VOID                                *SetupFiles;    // offset 0x20
} APPLE_T2_DEBUG_LOG_PROTOCOL;

// Apple T2 EFI SEP protocol (verified in macOS 26.7.3 apfs.efi 0x7cea2, 0x7d21c, 0x8646e..0x86534).
// 307F4965-33E3-4ABA-9A1A-0010D0ABA328
#define APPLE_T2_SEP_PROTOCOL_GUID \
  { 0x307F4965, 0x33E3, 0x4ABA, { 0x9A, 0x1A, 0x00, 0x10, 0xD0, 0xAB, 0xA3, 0x28 } }

typedef struct APPLE_T2_SEP_PROTOCOL_ APPLE_T2_SEP_PROTOCOL;

typedef
EFI_STATUS
(EFIAPI *APPLE_T2_SEP_SET_OOL_BUFFER)(
  IN APPLE_T2_SEP_PROTOCOL  *This,
  IN VOID                   *Buffer,
  IN UINTN                  Size,
  IN UINT8                  Endpoint
  );

typedef
EFI_STATUS
(EFIAPI *APPLE_T2_SEP_SEND_MESSAGE)(
  IN APPLE_T2_SEP_PROTOCOL  *This,
  IN CONST UINT64           *Message,
  IN UINT32                 TimeoutMs
  );

typedef
EFI_STATUS
(EFIAPI *APPLE_T2_SEP_RECEIVE_MESSAGE)(
  IN  APPLE_T2_SEP_PROTOCOL  *This,
  OUT UINT64                 *Message,
  IN  UINT8                  Endpoint,
  IN  UINT32                 TimeoutMs
  );

struct APPLE_T2_SEP_PROTOCOL_ {
  UINT64                         Revision;             // offset 0x00
  VOID                           *PciIo;               // offset 0x08 (EFI_PCI_IO_PROTOCOL *)
  VOID                           *Reserved10;          // offset 0x10
  APPLE_T2_SEP_SET_OOL_BUFFER    SetOolReceiveBuffer;  // offset 0x18
  APPLE_T2_SEP_SET_OOL_BUFFER    SetOolSendBuffer;     // offset 0x20
  APPLE_T2_SEP_SEND_MESSAGE      SendMessage;          // offset 0x28
  APPLE_T2_SEP_RECEIVE_MESSAGE   ReceiveMessage;       // offset 0x30
};

// Apple Secure Boot protocol (OpenCorePkg AppleSecureBoot.h, boot.efi 0xaa630).
// 24B73556-2197-4702-82A8-3E1337DAFBF2
#define APPLE_T2_SECURE_BOOT_PROTOCOL_GUID \
  { 0x24B73556, 0x2197, 0x4702, { 0x82, 0xA8, 0x3E, 0x13, 0x37, 0xDA, 0xFB, 0xF2 } }

#define APPLE_SECURE_BOOT_MIN_BASE_REVISION     1U
#define APPLE_SECURE_BOOT_MIN_WINDOWS_REVISION  4U

typedef struct APPLE_T2_SECURE_BOOT_PROTOCOL_ APPLE_T2_SECURE_BOOT_PROTOCOL;

typedef
EFI_STATUS
(EFIAPI *APPLE_T2_SB_GET_UINT8)(
  IN  APPLE_T2_SECURE_BOOT_PROTOCOL  *This,
  OUT UINT8                          *Value
  );

struct APPLE_T2_SECURE_BOOT_PROTOCOL_ {
  UINTN                  Revision;                 // offset 0x00
  VOID                   *SetAvailability;         // offset 0x08
  VOID                   *VerifyImg4ByPath;        // offset 0x10
  VOID                   *VerifyImg4;              // offset 0x18
  APPLE_T2_SB_GET_UINT8  GetPolicy;                // offset 0x20
  APPLE_T2_SB_GET_UINT8  GetFailureReason;         // offset 0x28
  VOID                   *SetFailureReason;        // offset 0x30
  APPLE_T2_SB_GET_UINT8  GetKernelFailureReason;   // offset 0x38
  VOID                   *SetKernelFailureReason;  // offset 0x40
  VOID                   *VerifyWindowsByPath;     // offset 0x48
  VOID                   *VerifyWindows;           // offset 0x50
  APPLE_T2_SB_GET_UINT8  GetWindowsPolicy;         // offset 0x58
  APPLE_T2_SB_GET_UINT8  GetWindowsFailureReason;  // offset 0x60
  VOID                   *SetWindowsFailureReason; // offset 0x68
};

// Additional Apple / UEFI pre-boot protocol GUIDs (verified in boot.efi, apfs.efi, OpenCorePkg, and EDK2).
// 314735F0-26FE-11E8-A470-B8E8562CBAFA (OpenCorePkg AppleImg4Verification.h)
#define APPLE_T2_IMG4_VERIFICATION_PROTOCOL_GUID \
  { 0x314735F0, 0x26FE, 0x11E8, { 0xA4, 0x70, 0xB8, 0xE8, 0x56, 0x2C, 0xBA, 0xFA } }

// 8ECE08D8-A6D4-430B-A7B0-2DF318E7884A (OpenCorePkg AppleDeviceControl.h, boot.efi 0xaa6c0)
#define APPLE_T2_DEVICE_CONTROL_PROTOCOL_GUID \
  { 0x8ECE08D8, 0xA6D4, 0x430B, { 0xA7, 0xB0, 0x2D, 0xF3, 0x18, 0xE7, 0x88, 0x4A } }

#define APPLE_T2_RESTART_DATA_PROTOCOL_GUID \
  { 0x03B99B90, 0xECCF, 0x451D, { 0x80, 0x9E, 0x83, 0x41, 0xFC, 0xB8, 0x30, 0xAC } }

#define APPLE_T2_APFS_UNLOCK_PROTOCOL_GUID \
  { 0x59D76AE4, 0x37E3, 0x55A7, { 0xB4, 0x60, 0xEF, 0x13, 0xD4, 0x6E, 0x60, 0x20 } }

#define APPLE_T2_BOOT_POLICY_PROTOCOL_GUID \
  { 0x62257758, 0x350C, 0x4D0A, { 0xB0, 0xBD, 0xF6, 0xBE, 0x2E, 0x1E, 0x27, 0x2C } }

// Apple APFS FileSystem GetInfo GUIDs and layouts (verified in J137 MacEFI BdsDxe
// 0x1c7af..0x1c9a0, 0x22c30, and 0x22c60).
// 3533CF0D-685F-5EBF-8DC6-7393485BAFA2
#define APPLE_T2_APFS_CONTAINER_INFO_GUID \
  { 0x3533CF0D, 0x685F, 0x5EBF, { 0x8D, 0xC6, 0x73, 0x93, 0x48, 0x5B, 0xAF, 0xA2 } }

// 900C7693-8C14-58BA-B44E-974515D27C78
#define APPLE_T2_APFS_VOLUME_INFO_GUID \
  { 0x900C7693, 0x8C14, 0x58BA, { 0xB4, 0x4E, 0x97, 0x45, 0x15, 0xD2, 0x7C, 0x78 } }

// Apple Local Recovery UUID recognized by bridgeOS multiboot (24P6010 0x2d54
// and J137 BdsDxe 0x1c9bf): starts versioned SEP apps without overwriting
// persistent last_boot_volume_uuid or creating a bogus userdata slot.
// AF677042-9346-11E7-9F13-7200002BCC50
#define APPLE_T2_LOCAL_RECOVERY_UUID \
  { 0xAF677042, 0x9346, 0x11E7, { 0x9F, 0x13, 0x72, 0x00, 0x00, 0x2B, 0xCC, 0x50 } }

#define APPLE_T2_APFS_VOLUME_INFO_REV_V2    0x00020000U
#define APPLE_T2_APFS_VOLUME_INFO_MIN_SIZE  20U
#define APPLE_T2_APFS_VOLUME_INFO_V2_SIZE   40U
#define APPLE_T2_APFS_VOLUME_ROLE_SYSTEM    0x00000001U
#define APPLE_T2_APFS_VOLUME_ROLE_RECOVERY  0x00000004U
#define APPLE_T2_APFS_VOLUME_ROLE_PREBOOT   0x00000010U

typedef struct {
  UINT32    Always1;
  EFI_GUID  Uuid;
} APPLE_T2_APFS_CONTAINER_INFO;

typedef struct {
  UINT32    Revision;
  EFI_GUID  Uuid;
  UINT32    Role;
  EFI_GUID  VolumeGroupUuid;  // Valid when Revision >= APPLE_T2_APFS_VOLUME_INFO_REV_V2
} APPLE_T2_APFS_VOLUME_INFO;

#define T2_EFI_SECURITY_ARCH_PROTOCOL_GUID \
  { 0xA46423E3, 0x4617, 0x49F1, { 0xB9, 0xFF, 0xD1, 0xBF, 0xA9, 0x11, 0x58, 0x39 } }

#define T2_EFI_SECURITY2_ARCH_PROTOCOL_GUID \
  { 0x94AB2F58, 0x1438, 0x4EF1, { 0x91, 0x52, 0x18, 0x94, 0x1A, 0x3A, 0x0E, 0x68 } }

// LoginWindow named-event GUIDs (boot.efi 0xa99c8 / 0xa99d8).
#define APPLE_EFI_LOGIN_WINDOW_ENTER_GUID \
  { 0x816749EE, 0xFA96, 0x4853, { 0xBF, 0x88, 0x2C, 0x8A, 0xE5, 0x3B, 0x31, 0xC9 } }

#define APPLE_EFI_LOGIN_WINDOW_EXIT_GUID \
  { 0x01AAACBA, 0x34AC, 0x42E3, { 0x98, 0x47, 0x66, 0x83, 0x7D, 0xAC, 0x5F, 0x5E } }

// Apple and UEFI NVRAM variable GUIDs.
#define APPLE_BOOT_INFO_VARIABLE_GUID \
  { 0x8D63D4FE, 0xBD3C, 0x4AAD, { 0x88, 0x1D, 0x86, 0xFD, 0x97, 0x4B, 0xC1, 0xDF } }

#define APPLE_BOOT_VARIABLE_GUID \
  { 0x7C436110, 0xAB2A, 0x4BBB, { 0xA8, 0x80, 0xFE, 0x41, 0x99, 0x5C, 0x9F, 0x82 } }

#define APPLE_SECURE_BOOT_VARIABLE_GUID \
  { 0x94B73556, 0x2197, 0x4702, { 0x82, 0xA8, 0x3E, 0x13, 0x37, 0xDA, 0xFB, 0xFB } }

#define APPLE_FAILED_BOOT_VARIABLE_GUID \
  { 0x5EEB160F, 0x45FB, 0x4CE9, { 0xB4, 0xE3, 0x61, 0x03, 0x59, 0xAB, 0xF6, 0xF8 } }

#define APPLE_IGNITION_VARIABLE_GUID \
  { 0x40A0DDD2, 0x77F8, 0x4392, { 0xB4, 0xA3, 0x1E, 0x73, 0x04, 0x20, 0x65, 0x16 } }

#define APPLE_VENDOR_VARIABLE_GUID \
  { 0x4D1EDE05, 0x38C7, 0x4A6A, { 0x9C, 0xC6, 0x4B, 0xCC, 0xA8, 0xB3, 0x8C, 0x14 } }

#define OPENCORE_VENDOR_VARIABLE_GUID \
  { 0x4D1FDA02, 0x38C7, 0x4A6A, { 0x9C, 0xC6, 0x4B, 0xCC, 0xA8, 0xB3, 0x01, 0x02 } }

#define UEFI_GLOBAL_VARIABLE_GUID_INIT \
  { 0x8BE4DF61, 0x93CA, 0x11D2, { 0xAA, 0x0D, 0x00, 0xE0, 0x98, 0x03, 0x2B, 0x8C } }

#endif // APPLE_T2_PROTOCOLS_H
