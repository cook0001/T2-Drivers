#ifndef APPLE_T2_PROTOCOLS_H
#define APPLE_T2_PROTOCOLS_H

#ifdef T2_HOST_TEST
#include "uefi_mock.h"
#else
#include <Uefi.h>
#endif

// Apple SMC 4CC keys (big-endian u32, verified in macOS boot.efi).
#define APPLE_SMC_KEY_HBKP              0x48424B50U
#define APPLE_SMC_HBKP_SIZE             32U

// boot.efi EB.WL.WLF RTC CMOS offset and record size.
#define APPLE_RTC_WLF_OFFSET            0xB0U
#define APPLE_RTC_WLF_SIZE              4U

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
(EFIAPI *APPLE_T2_DEBUG_LOG_WRITE_FILES)(
  VOID
  );

typedef struct {
  UINTN                           Revision;
  APPLE_T2_DEBUG_LOG_PRINT        Print;          // offset 0x08
  VOID                            *ExtractBuffer;  // offset 0x10
  APPLE_T2_DEBUG_LOG_WRITE_FILES  WriteFiles;      // offset 0x18
  VOID                            *SetupFiles;     // offset 0x20
} APPLE_T2_DEBUG_LOG_PROTOCOL;

// LoginWindow named-event GUIDs (boot.efi 0xa99c8 / 0xa99d8).
#define APPLE_EFI_LOGIN_WINDOW_ENTER_GUID \
  { 0x816749EE, 0xFA96, 0x4853, { 0xBF, 0x88, 0x2C, 0x8A, 0xE5, 0x3B, 0x31, 0xC9 } }

#define APPLE_EFI_LOGIN_WINDOW_EXIT_GUID \
  { 0x01AAACBA, 0x34AC, 0x42E3, { 0x98, 0x47, 0x66, 0x83, 0x7D, 0xAC, 0x5F, 0x5E } }

// Apple NVRAM variable GUIDs (boot.efi 0xa98e8 / 0xa9490).
#define APPLE_BOOT_INFO_VARIABLE_GUID \
  { 0x8D63D4FE, 0xBD3C, 0x4AAD, { 0x88, 0x1D, 0x86, 0xFD, 0x97, 0x4B, 0xC1, 0xDF } }

#define APPLE_BOOT_VARIABLE_GUID \
  { 0x7C436110, 0xAB2A, 0x4BBB, { 0xA8, 0x80, 0xFE, 0x41, 0x99, 0x5C, 0x9F, 0x82 } }

#endif // APPLE_T2_PROTOCOLS_H
