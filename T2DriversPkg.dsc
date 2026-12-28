## @file
#  Standalone EDK2 package descriptor for T2-Drivers.
#  Add new T2 UEFI drivers under Drivers/<Name>/ and register their .inf below.
##

[Defines]
  PLATFORM_NAME                  = T2DriversPkg
  PLATFORM_GUID                  = 7A21D9E4-5C8B-4012-9F3E-6B1D2C4E8A90
  PLATFORM_VERSION               = 0.1
  DSC_SPECIFICATION              = 0x0001001B
  OUTPUT_DIRECTORY               = Build/T2DriversPkg
  SUPPORTED_ARCHITECTURES        = X64
  BUILD_TARGETS                  = DEBUG|RELEASE
  SKUID_IDENTIFIER               = DEFAULT

[LibraryClasses]
  BaseLib|MdePkg/Library/BaseLib/BaseLib.inf
  BaseMemoryLib|MdePkg/Library/BaseMemoryLib/BaseMemoryLib.inf
  DebugPrintErrorLevelLib|MdePkg/Library/BaseDebugPrintErrorLevelLib/BaseDebugPrintErrorLevelLib.inf
  DevicePathLib|MdePkg/Library/UefiDevicePathLib/UefiDevicePathLib.inf
  MemoryAllocationLib|MdePkg/Library/UefiMemoryAllocationLib/UefiMemoryAllocationLib.inf
  PcdLib|MdePkg/Library/BasePcdLibNull/BasePcdLibNull.inf
  PrintLib|MdePkg/Library/BasePrintLib/BasePrintLib.inf
  RegisterFilterLib|MdePkg/Library/RegisterFilterLibNull/RegisterFilterLibNull.inf
  StackCheckLib|MdePkg/Library/StackCheckLibNull/StackCheckLibNull.inf
  UefiApplicationEntryPoint|MdePkg/Library/UefiApplicationEntryPoint/UefiApplicationEntryPoint.inf
  UefiBootServicesTableLib|MdePkg/Library/UefiBootServicesTableLib/UefiBootServicesTableLib.inf
  UefiDriverEntryPoint|MdePkg/Library/UefiDriverEntryPoint/UefiDriverEntryPoint.inf
  UefiLib|MdePkg/Library/UefiLib/UefiLib.inf
  UefiRuntimeServicesTableLib|MdePkg/Library/UefiRuntimeServicesTableLib/UefiRuntimeServicesTableLib.inf

[LibraryClasses.common.DXE_RUNTIME_DRIVER]
  DebugLib|MdePkg/Library/BaseDebugLibNull/BaseDebugLibNull.inf

[LibraryClasses.common.UEFI_DRIVER]
  DebugLib|MdePkg/Library/BaseDebugLibNull/BaseDebugLibNull.inf

[LibraryClasses.common.UEFI_APPLICATION]
  DebugLib|MdePkg/Library/BaseDebugLibNull/BaseDebugLibNull.inf

[PcdsFixedAtBuild]
  gEfiMdePkgTokenSpaceGuid.PcdMaximumUnicodeStringLength|1000000
  gEfiMdePkgTokenSpaceGuid.PcdMaximumAsciiStringLength|1000000
  gEfiMdePkgTokenSpaceGuid.PcdDebugPropertyMask|0x07

[BuildOptions]
  GCC:*_*_X64_CC_FLAGS     = -Wall -Wextra -Werror
  CLANGPDB:*_*_X64_CC_FLAGS = -Wall -Wextra -Werror
  XCODE:*_*_X64_CC_FLAGS   = -Wall -Wextra -Werror

[BuildOptions.common.EDKII.DXE_RUNTIME_DRIVER]
  GCC:*_*_X64_DLINK_FLAGS      = -z common-page-size=0x1000
  CLANGPDB:*_*_X64_DLINK_FLAGS = /ALIGN:4096
  XCODE:*_*_X64_DLINK_FLAGS    = -segalign 0x1000

[Components]
  T2DriversPkg/Drivers/T2ShutdownFix/T2ShutdownFix.inf
  T2DriversPkg/Drivers/T2MacBoot/T2MacBoot.inf
  T2DriversPkg/Drivers/T2SepDiag/T2SepDiag.inf
