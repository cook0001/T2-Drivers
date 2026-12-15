#ifndef UEFI_MOCK_H
#define UEFI_MOCK_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define IN
#define OUT
#define OPTIONAL
#define CONST    const
#define STATIC   static
#define VOID     void
#define EFIAPI

typedef uint8_t   BOOLEAN;
typedef uint8_t   UINT8;
typedef uint16_t  UINT16;
typedef uint32_t  UINT32;
typedef uint64_t  UINT64;
typedef uintptr_t UINTN;
typedef char      CHAR8;
typedef wchar_t   CHAR16;

_Static_assert(sizeof(CHAR16) == 2, "CHAR16 must be 16-bit (-fshort-wchar)");

#define TRUE  ((BOOLEAN)1)
#define FALSE ((BOOLEAN)0)

typedef UINTN  EFI_STATUS;
typedef VOID   *EFI_HANDLE;
typedef VOID   *EFI_EVENT;
typedef UINTN  EFI_TPL;

#define EFI_ERROR_BIT          ((UINTN)1ULL << 63)
#define EFI_SUCCESS            ((EFI_STATUS)0)
#define EFI_UNSUPPORTED        (EFI_ERROR_BIT | 3U)
#define EFI_BUFFER_TOO_SMALL   (EFI_ERROR_BIT | 5U)
#define EFI_NOT_FOUND          (EFI_ERROR_BIT | 14U)
#define EFI_ALREADY_STARTED    (EFI_ERROR_BIT | 20U)
#define EFI_DEVICE_ERROR       (EFI_ERROR_BIT | 7U)
#define EFI_ERROR(Status)      (((Status) & EFI_ERROR_BIT) != 0)

#define TPL_APPLICATION        4U
#define TPL_CALLBACK           8U
#define TPL_NOTIFY             16U
#define TPL_HIGH_LEVEL         31U

#define EVT_NOTIFY_SIGNAL      0x00000200U
#define EFI_NATIVE_INTERFACE   0U

#define DEBUG_INFO             0x00000040U
#define DEBUG(Expression)      do { (VOID)0; } while (0)

typedef struct {
  UINT32  Data1;
  UINT16  Data2;
  UINT16  Data3;
  UINT8   Data4[8];
} EFI_GUID;

typedef enum {
  EfiResetCold,
  EfiResetWarm,
  EfiResetShutdown,
  EfiResetPlatformSpecific
} EFI_RESET_TYPE;

typedef struct {
  UINT64  Signature;
  UINT32  Revision;
  UINT32  HeaderSize;
  UINT32  CRC32;
  UINT32  Reserved;
} EFI_TABLE_HEADER;

typedef VOID (EFIAPI *EFI_EVENT_NOTIFY)(
  IN EFI_EVENT  Event,
  IN VOID       *Context
  );

typedef VOID (EFIAPI *EFI_RESET_SYSTEM)(
  IN EFI_RESET_TYPE  ResetType,
  IN EFI_STATUS      ResetStatus,
  IN UINTN           DataSize,
  IN VOID            *ResetData OPTIONAL
  );

typedef EFI_STATUS (EFIAPI *EFI_GET_VARIABLE)(
  IN     CHAR16    *VariableName,
  IN     EFI_GUID  *VendorGuid,
  OUT    UINT32    *Attributes OPTIONAL,
  IN OUT UINTN     *DataSize,
  OUT    VOID      *Data OPTIONAL
  );

typedef EFI_STATUS (EFIAPI *EFI_SET_VARIABLE)(
  IN CHAR16    *VariableName,
  IN EFI_GUID  *VendorGuid,
  IN UINT32    Attributes,
  IN UINTN     DataSize,
  IN VOID      *Data
  );

typedef EFI_STATUS (EFIAPI *EFI_CONVERT_POINTER)(
  IN UINTN  DebugDisposition,
  IN VOID   **Address
  );

typedef struct {
  EFI_TABLE_HEADER     Hdr;
  EFI_GET_VARIABLE     GetVariable;
  EFI_SET_VARIABLE     SetVariable;
  EFI_RESET_SYSTEM     ResetSystem;
  EFI_CONVERT_POINTER  ConvertPointer;
} EFI_RUNTIME_SERVICES;

typedef EFI_TPL (EFIAPI *EFI_RAISE_TPL)(IN EFI_TPL NewTpl);
typedef VOID (EFIAPI *EFI_RESTORE_TPL)(IN EFI_TPL OldTpl);
typedef EFI_STATUS (EFIAPI *EFI_LOCATE_PROTOCOL)(
  IN  EFI_GUID  *Protocol,
  IN  VOID      *Registration OPTIONAL,
  OUT VOID      **Interface
  );
typedef EFI_STATUS (EFIAPI *EFI_HANDLE_PROTOCOL)(
  IN  EFI_HANDLE  Handle,
  IN  EFI_GUID    *Protocol,
  OUT VOID        **Interface
  );
typedef EFI_STATUS (EFIAPI *EFI_INSTALL_PROTOCOL_INTERFACE)(
  IN OUT EFI_HANDLE  *Handle,
  IN     EFI_GUID    *Protocol,
  IN     UINT32      InterfaceType,
  IN     VOID        *Interface
  );
typedef EFI_STATUS (EFIAPI *EFI_UNINSTALL_PROTOCOL_INTERFACE)(
  IN EFI_HANDLE  Handle,
  IN EFI_GUID    *Protocol,
  IN VOID        *Interface
  );
typedef EFI_STATUS (EFIAPI *EFI_CREATE_EVENT_EX)(
  IN  UINT32            Type,
  IN  EFI_TPL           NotifyTpl,
  IN  EFI_EVENT_NOTIFY  NotifyFunction OPTIONAL,
  IN  CONST VOID        *NotifyContext OPTIONAL,
  IN  CONST EFI_GUID    *EventGroup OPTIONAL,
  OUT EFI_EVENT         *Event
  );
typedef EFI_STATUS (EFIAPI *EFI_CLOSE_EVENT)(IN EFI_EVENT Event);
typedef EFI_STATUS (EFIAPI *EFI_CALCULATE_CRC32)(
  IN  VOID    *Data,
  IN  UINTN   DataSize,
  OUT UINT32  *Crc32
  );

typedef struct {
  EFI_RAISE_TPL                     RaiseTPL;
  EFI_RESTORE_TPL                   RestoreTPL;
  EFI_LOCATE_PROTOCOL               LocateProtocol;
  EFI_HANDLE_PROTOCOL               HandleProtocol;
  EFI_INSTALL_PROTOCOL_INTERFACE    InstallProtocolInterface;
  EFI_UNINSTALL_PROTOCOL_INTERFACE  UninstallProtocolInterface;
  EFI_CREATE_EVENT_EX               CreateEventEx;
  EFI_CLOSE_EVENT                   CloseEvent;
  EFI_CALCULATE_CRC32               CalculateCrc32;
} EFI_BOOT_SERVICES;

typedef struct {
  EFI_TABLE_HEADER  Hdr;
} EFI_SYSTEM_TABLE;

typedef struct {
  UINT32  Revision;
  UINT32  LoadOptionsSize;
  VOID    *LoadOptions;
} EFI_LOADED_IMAGE_PROTOCOL;

static inline VOID *
ZeroMem (
  OUT VOID   *Buffer,
  IN  UINTN  Length
  )
{
  return memset (Buffer, 0, Length);
}

extern EFI_BOOT_SERVICES     *gBS;
extern EFI_RUNTIME_SERVICES  *gRT;
extern EFI_GUID              gEfiLoadedImageProtocolGuid;
extern EFI_GUID              gEfiEventExitBootServicesGuid;
extern EFI_GUID              gEfiEventVirtualAddressChangeGuid;

#endif // UEFI_MOCK_H
