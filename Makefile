VERSION  := 0.1.4
EDK2_TAG := edk2-stable202611

ifeq ($(origin CC),default)
CC := clang
endif

SANITIZE_FLAGS ?= -fsanitize=address,undefined
COMMON_FLAGS := -std=c11 -fshort-wchar -Wall -Wextra -Werror -Wshadow -Wwrite-strings -Wstrict-prototypes -DT2_HOST_TEST -IInclude -ITests
CFLAGS ?= $(COMMON_FLAGS) -O1 -g $(SANITIZE_FLAGS) -fno-omit-frame-pointer

.PHONY: test test-scripts analyze clean

test: build/test_t2_shutdown_fix build/test_t2_mac_boot build/test_t2_sep_diag
	./build/test_t2_shutdown_fix
	./build/test_t2_mac_boot
	./build/test_t2_sep_diag

test-scripts:
	python3 -W error -m unittest discover -s Tests -p 'test_*.py' -v

analyze:
	@mkdir -p build/analyze
	$(CC) --analyze -Xanalyzer -analyzer-output=text -Xanalyzer -analyzer-werror $(COMMON_FLAGS) -IDrivers/T2ShutdownFix Drivers/T2ShutdownFix/T2ShutdownFix.c -o build/analyze/T2ShutdownFix.plist
	$(CC) --analyze -Xanalyzer -analyzer-output=text -Xanalyzer -analyzer-werror $(COMMON_FLAGS) -IDrivers/T2MacBoot Drivers/T2MacBoot/T2MacBoot.c -o build/analyze/T2MacBoot.plist
	$(CC) --analyze -Xanalyzer -analyzer-output=text -Xanalyzer -analyzer-werror $(COMMON_FLAGS) -IDrivers/T2SepDiag Drivers/T2SepDiag/T2SepDiag.c -o build/analyze/T2SepDiag.plist

build/test_t2_shutdown_fix: Include/AppleT2Protocols.h Drivers/T2ShutdownFix/T2ShutdownFix.h Drivers/T2ShutdownFix/T2ShutdownFix.c Tests/uefi_mock.h Tests/test_t2_shutdown_fix.c
	@mkdir -p build
	$(CC) $(CFLAGS) -IDrivers/T2ShutdownFix Drivers/T2ShutdownFix/T2ShutdownFix.c Tests/test_t2_shutdown_fix.c -o $@

build/test_t2_mac_boot: Include/AppleT2Protocols.h Drivers/T2MacBoot/T2MacBoot.h Drivers/T2MacBoot/T2MacBoot.c Tests/uefi_mock.h Tests/test_t2_mac_boot.c
	@mkdir -p build
	$(CC) $(CFLAGS) -IDrivers/T2MacBoot Drivers/T2MacBoot/T2MacBoot.c Tests/test_t2_mac_boot.c -o $@

build/test_t2_sep_diag: Include/AppleT2Protocols.h Drivers/T2SepDiag/T2SepDiag.h Drivers/T2SepDiag/T2SepDiag.c Tests/uefi_mock.h Tests/test_t2_sep_diag.c
	@mkdir -p build
	$(CC) $(CFLAGS) -IDrivers/T2SepDiag Drivers/T2SepDiag/T2SepDiag.c Tests/test_t2_sep_diag.c -o $@

clean:
	rm -rf build
