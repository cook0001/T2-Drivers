// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Daniel Cook (cook0001) and T2-Drivers contributors. All Rights Reserved.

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
typedef int8_t    INT8;
typedef int16_t   INT16;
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
#define EFI_INVALID_PARAMETER  (EFI_ERROR_BIT | 2U)
#define EFI_UNSUPPORTED        (EFI_ERROR_BIT | 3U)
#define EFI_BUFFER_TOO_SMALL   (EFI_ERROR_BIT | 5U)
#define EFI_NOT_READY          (EFI_ERROR_BIT | 6U)
#define EFI_DEVICE_ERROR       (EFI_ERROR_BIT | 7U)
#define EFI_OUT_OF_RESOURCES   (EFI_ERROR_BIT | 9U)
#define EFI_NOT_FOUND          (EFI_ERROR_BIT | 14U)
#define EFI_TIMEOUT            (EFI_ERROR_BIT | 18U)
#define EFI_ALREADY_STARTED    (EFI_ERROR_BIT | 20U)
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

typedef EFI_STATUS (EFIAPI *EFI_GET_NEXT_VARIABLE_NAME)(
  IN OUT UINTN     *VariableNameSize,
  IN OUT CHAR16    *VariableName,
  IN OUT EFI_GUID  *VendorGuid
  );

typedef struct {
  UINT16  Year;
  UINT8   Month;
  UINT8   Day;
  UINT8   Hour;
  UINT8   Minute;
  UINT8   Second;
  UINT8   Pad1;
  UINT32  Nanosecond;
  INT16   TimeZone;
  UINT8   Daylight;
  UINT8   Pad2;
} EFI_TIME;

typedef struct {
  UINT32   Resolution;
  UINT32   Accuracy;
  BOOLEAN  SetsToZero;
} EFI_TIME_CAPABILITIES;

typedef EFI_STATUS (EFIAPI *EFI_GET_TIME)(
  OUT EFI_TIME               *Time,
  OUT EFI_TIME_CAPABILITIES  *Capabilities OPTIONAL
  );

typedef EFI_STATUS (EFIAPI *EFI_CONVERT_POINTER)(
  IN UINTN  DebugDisposition,
  IN VOID   **Address
  );

typedef struct {
  EFI_TABLE_HEADER            Hdr;
  EFI_GET_TIME                GetTime;
  EFI_GET_VARIABLE            GetVariable;
  EFI_GET_NEXT_VARIABLE_NAME  GetNextVariableName;
  EFI_SET_VARIABLE            SetVariable;
  EFI_RESET_SYSTEM            ResetSystem;
  EFI_CONVERT_POINTER         ConvertPointer;
} EFI_RUNTIME_SERVICES;

typedef enum {
  AllocateAnyPages,
  AllocateMaxAddress,
  AllocateAddress,
  MaxAllocateType
} EFI_ALLOCATE_TYPE;

typedef enum {
  EfiReservedMemoryType,
  EfiLoaderCode,
  EfiLoaderData,
  EfiBootServicesCode,
  EfiBootServicesData
} EFI_MEMORY_TYPE;

typedef enum {
  AllHandles,
  ByRegisterNotify,
  ByProtocol
} EFI_LOCATE_SEARCH_TYPE;

typedef EFI_TPL (EFIAPI *EFI_RAISE_TPL)(IN EFI_TPL NewTpl);
typedef VOID (EFIAPI *EFI_RESTORE_TPL)(IN EFI_TPL OldTpl);
typedef EFI_STATUS (EFIAPI *EFI_ALLOCATE_POOL)(
  IN  EFI_MEMORY_TYPE  PoolType,
  IN  UINTN            Size,
  OUT VOID             **Buffer
  );
typedef EFI_STATUS (EFIAPI *EFI_FREE_POOL)(IN VOID *Buffer);
typedef EFI_STATUS (EFIAPI *EFI_LOCATE_PROTOCOL)(
  IN  EFI_GUID  *Protocol,
  IN  VOID      *Registration OPTIONAL,
  OUT VOID      **Interface
  );
typedef EFI_STATUS (EFIAPI *EFI_LOCATE_HANDLE_BUFFER)(
  IN  EFI_LOCATE_SEARCH_TYPE  SearchType,
  IN  EFI_GUID                *Protocol OPTIONAL,
  IN  VOID                    *SearchKey OPTIONAL,
  OUT UINTN                   *NoHandles,
  OUT EFI_HANDLE              **Buffer
  );
typedef EFI_STATUS (EFIAPI *EFI_HANDLE_PROTOCOL)(
  IN  EFI_HANDLE  Handle,
  IN  EFI_GUID    *Protocol,
  OUT VOID        **Interface
  );
typedef EFI_STATUS (EFIAPI *EFI_PROTOCOLS_PER_HANDLE)(
  IN  EFI_HANDLE  Handle,
  OUT EFI_GUID    ***ProtocolBuffer,
  OUT UINTN       *ProtocolBufferCount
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
typedef EFI_STATUS (EFIAPI *EFI_WAIT_FOR_EVENT)(
  IN  UINTN      NumberOfEvents,
  IN  EFI_EVENT  *Event,
  OUT UINTN      *Index
  );
typedef EFI_STATUS (EFIAPI *EFI_STALL)(IN UINTN Microseconds);
typedef EFI_STATUS (EFIAPI *EFI_IMAGE_START)(
  IN  EFI_HANDLE  ImageHandle,
  OUT UINTN       *ExitDataSize,
  OUT CHAR16      **ExitData OPTIONAL
  );
typedef EFI_STATUS (EFIAPI *EFI_CALCULATE_CRC32)(
  IN  VOID    *Data,
  IN  UINTN   DataSize,
  OUT UINT32  *Crc32
  );

typedef struct {
  EFI_TABLE_HEADER                  Hdr;
  EFI_RAISE_TPL                     RaiseTPL;
  EFI_RESTORE_TPL                   RestoreTPL;
  EFI_ALLOCATE_POOL                 AllocatePool;
  EFI_FREE_POOL                     FreePool;
  EFI_LOCATE_PROTOCOL               LocateProtocol;
  EFI_LOCATE_HANDLE_BUFFER          LocateHandleBuffer;
  EFI_HANDLE_PROTOCOL               HandleProtocol;
  EFI_PROTOCOLS_PER_HANDLE          ProtocolsPerHandle;
  EFI_INSTALL_PROTOCOL_INTERFACE    InstallProtocolInterface;
  EFI_UNINSTALL_PROTOCOL_INTERFACE  UninstallProtocolInterface;
  EFI_CREATE_EVENT_EX               CreateEventEx;
  EFI_CLOSE_EVENT                   CloseEvent;
  EFI_WAIT_FOR_EVENT                WaitForEvent;
  EFI_STALL                         Stall;
  EFI_IMAGE_START                   StartImage;
  EFI_CALCULATE_CRC32               CalculateCrc32;
} EFI_BOOT_SERVICES;

typedef struct {
  UINT16  ScanCode;
  CHAR16  UnicodeChar;
} EFI_INPUT_KEY;

typedef struct _EFI_SIMPLE_TEXT_INPUT_PROTOCOL EFI_SIMPLE_TEXT_INPUT_PROTOCOL;
typedef EFI_STATUS (EFIAPI *EFI_INPUT_RESET)(
  IN EFI_SIMPLE_TEXT_INPUT_PROTOCOL  *This,
  IN BOOLEAN                         ExtendedVerification
  );
typedef EFI_STATUS (EFIAPI *EFI_INPUT_READ_KEY)(
  IN  EFI_SIMPLE_TEXT_INPUT_PROTOCOL  *This,
  OUT EFI_INPUT_KEY                   *Key
  );
struct _EFI_SIMPLE_TEXT_INPUT_PROTOCOL {
  EFI_INPUT_RESET     Reset;
  EFI_INPUT_READ_KEY  ReadKeyStroke;
  EFI_EVENT           WaitForKey;
};

typedef struct _EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL;
typedef EFI_STATUS (EFIAPI *EFI_TEXT_STRING)(
  IN EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL  *This,
  IN CHAR16                           *String
  );
struct _EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL {
  VOID             *Reset;
  EFI_TEXT_STRING  OutputString;
};

typedef struct {
  EFI_GUID  VendorGuid;
  VOID      *VendorTable;
} EFI_CONFIGURATION_TABLE;

typedef struct {
  EFI_TABLE_HEADER                 Hdr;
  CHAR16                           *FirmwareVendor;
  UINT32                           FirmwareRevision;
  EFI_SIMPLE_TEXT_INPUT_PROTOCOL   *ConIn;
  EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL  *ConOut;
  UINTN                            NumberOfTableEntries;
  EFI_CONFIGURATION_TABLE          *ConfigurationTable;
} EFI_SYSTEM_TABLE;

#define END_DEVICE_PATH_TYPE              0x7FU
#define END_ENTIRE_DEVICE_PATH_SUBTYPE    0xFFU
#define END_INSTANCE_DEVICE_PATH_SUBTYPE  0x01U
#define MEDIA_DEVICE_PATH                 0x04U
#define MEDIA_FILEPATH_DP                 0x04U

typedef struct {
  UINT8  Type;
  UINT8  SubType;
  UINT8  Length[2];
} EFI_DEVICE_PATH_PROTOCOL;

typedef struct {
  UINT32                    Revision;
  EFI_HANDLE                DeviceHandle;
  EFI_DEVICE_PATH_PROTOCOL  *FilePath;
  UINT32                    LoadOptionsSize;
  VOID                      *LoadOptions;
} EFI_LOADED_IMAGE_PROTOCOL;

typedef struct _EFI_PCI_IO_PROTOCOL EFI_PCI_IO_PROTOCOL;

typedef enum {
  EfiPciIoWidthUint8 = 0,
  EfiPciIoWidthUint16,
  EfiPciIoWidthUint32,
  EfiPciIoWidthUint64
} EFI_PCI_IO_PROTOCOL_WIDTH;

typedef EFI_STATUS (EFIAPI *EFI_PCI_IO_PROTOCOL_IO_MEM)(
  IN     EFI_PCI_IO_PROTOCOL        *This,
  IN     EFI_PCI_IO_PROTOCOL_WIDTH  Width,
  IN     UINT8                      BarIndex,
  IN     UINT64                     Offset,
  IN     UINTN                      Count,
  IN OUT VOID                       *Buffer
  );

typedef struct {
  EFI_PCI_IO_PROTOCOL_IO_MEM  Read;
  EFI_PCI_IO_PROTOCOL_IO_MEM  Write;
} EFI_PCI_IO_PROTOCOL_ACCESS;

typedef EFI_STATUS (EFIAPI *EFI_PCI_IO_PROTOCOL_CONFIG)(
  IN     EFI_PCI_IO_PROTOCOL        *This,
  IN     EFI_PCI_IO_PROTOCOL_WIDTH  Width,
  IN     UINT32                     Offset,
  IN     UINTN                      Count,
  IN OUT VOID                       *Buffer
  );

typedef struct {
  EFI_PCI_IO_PROTOCOL_CONFIG  Read;
  EFI_PCI_IO_PROTOCOL_CONFIG  Write;
} EFI_PCI_IO_PROTOCOL_CONFIG_ACCESS;

typedef EFI_STATUS (EFIAPI *EFI_PCI_IO_PROTOCOL_GET_LOCATION)(
  IN  EFI_PCI_IO_PROTOCOL  *This,
  OUT UINTN                *SegmentNumber,
  OUT UINTN                *BusNumber,
  OUT UINTN                *DeviceNumber,
  OUT UINTN                *FunctionNumber
  );

typedef EFI_STATUS (EFIAPI *EFI_PCI_IO_PROTOCOL_GET_BAR_ATTRIBUTES)(
  IN  EFI_PCI_IO_PROTOCOL  *This,
  IN  UINT8                BarIndex,
  OUT UINT64               *Supports OPTIONAL,
  OUT VOID                 **Resources OPTIONAL
  );

typedef EFI_STATUS (EFIAPI *EFI_PCI_IO_PROTOCOL_ALLOCATE_BUFFER)(
  IN  EFI_PCI_IO_PROTOCOL  *This,
  IN  EFI_ALLOCATE_TYPE    Type,
  IN  EFI_MEMORY_TYPE      MemoryType,
  IN  UINTN                Pages,
  OUT VOID                 **HostAddress,
  IN  UINT64               Attributes
  );

typedef EFI_STATUS (EFIAPI *EFI_PCI_IO_PROTOCOL_FREE_BUFFER)(
  IN  EFI_PCI_IO_PROTOCOL  *This,
  IN  UINTN                Pages,
  IN  VOID                 *HostAddress
  );

struct _EFI_PCI_IO_PROTOCOL {
  EFI_PCI_IO_PROTOCOL_ACCESS              Mem;
  EFI_PCI_IO_PROTOCOL_ACCESS              Io;
  EFI_PCI_IO_PROTOCOL_CONFIG_ACCESS       Pci;
  EFI_PCI_IO_PROTOCOL_ALLOCATE_BUFFER     AllocateBuffer;
  EFI_PCI_IO_PROTOCOL_FREE_BUFFER         FreeBuffer;
  EFI_PCI_IO_PROTOCOL_GET_LOCATION        GetLocation;
  EFI_PCI_IO_PROTOCOL_GET_BAR_ATTRIBUTES  GetBarAttributes;
};

#define EFI_FILE_MODE_READ    0x0000000000000001ULL
#define EFI_FILE_MODE_WRITE   0x0000000000000002ULL
#define EFI_FILE_MODE_CREATE  0x8000000000000000ULL
#define EFI_FILE_DIRECTORY    0x0000000000000010ULL

typedef struct _EFI_FILE_PROTOCOL EFI_FILE_PROTOCOL;

typedef EFI_STATUS (EFIAPI *EFI_FILE_OPEN)(
  IN  EFI_FILE_PROTOCOL  *This,
  OUT EFI_FILE_PROTOCOL  **NewHandle,
  IN  CHAR16             *FileName,
  IN  UINT64             OpenMode,
  IN  UINT64             Attributes
  );

typedef EFI_STATUS (EFIAPI *EFI_FILE_CLOSE)(IN EFI_FILE_PROTOCOL *This);
typedef EFI_STATUS (EFIAPI *EFI_FILE_DELETE)(IN EFI_FILE_PROTOCOL *This);
typedef EFI_STATUS (EFIAPI *EFI_FILE_READ)(
  IN     EFI_FILE_PROTOCOL  *This,
  IN OUT UINTN              *BufferSize,
  OUT    VOID               *Buffer
  );
typedef EFI_STATUS (EFIAPI *EFI_FILE_WRITE)(
  IN     EFI_FILE_PROTOCOL  *This,
  IN OUT UINTN              *BufferSize,
  IN     VOID               *Buffer
  );
typedef EFI_STATUS (EFIAPI *EFI_FILE_GET_INFO)(
  IN     EFI_FILE_PROTOCOL  *This,
  IN     EFI_GUID           *InformationType,
  IN OUT UINTN              *BufferSize,
  OUT    VOID               *Buffer
  );
typedef EFI_STATUS (EFIAPI *EFI_FILE_FLUSH)(IN EFI_FILE_PROTOCOL *This);

struct _EFI_FILE_PROTOCOL {
  UINT64             Revision;
  EFI_FILE_OPEN      Open;
  EFI_FILE_CLOSE     Close;
  EFI_FILE_DELETE    Delete;
  EFI_FILE_READ      Read;
  EFI_FILE_WRITE     Write;
  VOID               *GetPosition;
  VOID               *SetPosition;
  EFI_FILE_GET_INFO  GetInfo;
  VOID               *SetInfo;
  EFI_FILE_FLUSH     Flush;
};

typedef struct _EFI_SIMPLE_FILE_SYSTEM_PROTOCOL EFI_SIMPLE_FILE_SYSTEM_PROTOCOL;
typedef EFI_STATUS (EFIAPI *EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_OPEN_VOLUME)(
  IN  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  *This,
  OUT EFI_FILE_PROTOCOL                **Root
  );

struct _EFI_SIMPLE_FILE_SYSTEM_PROTOCOL {
  UINT64                                       Revision;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_OPEN_VOLUME  OpenVolume;
};

static inline VOID *
ZeroMem (
  OUT VOID   *Buffer,
  IN  UINTN  Length
  )
{
  return memset (Buffer, 0, Length);
}

static inline VOID *
CopyMem (
  OUT VOID        *DestinationBuffer,
  IN  CONST VOID  *SourceBuffer,
  IN  UINTN       Length
  )
{
  return memcpy (DestinationBuffer, SourceBuffer, Length);
}

static inline BOOLEAN
CompareGuid (
  IN CONST EFI_GUID  *Guid1,
  IN CONST EFI_GUID  *Guid2
  )
{
  return (BOOLEAN)(memcmp (Guid1, Guid2, sizeof (EFI_GUID)) == 0);
}

extern EFI_BOOT_SERVICES     *gBS;
extern EFI_RUNTIME_SERVICES  *gRT;
extern EFI_SYSTEM_TABLE      *gST;
extern EFI_GUID              gEfiLoadedImageProtocolGuid;
extern EFI_GUID              gEfiEventExitBootServicesGuid;
extern EFI_GUID              gEfiEventVirtualAddressChangeGuid;
extern EFI_GUID              gEfiPciIoProtocolGuid;
extern EFI_GUID              gEfiSimpleFileSystemProtocolGuid;

#endif // UEFI_MOCK_H
