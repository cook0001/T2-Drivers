CC ?= clang
CFLAGS ?= -std=c11 -fshort-wchar -Wall -Wextra -Werror -Wshadow -Wwrite-strings -Wstrict-prototypes -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -DT2_HOST_TEST -IInclude -ITests

.PHONY: test clean

test: build/test_t2_shutdown_fix
	./build/test_t2_shutdown_fix

build/test_t2_shutdown_fix: Include/AppleT2Protocols.h Drivers/T2ShutdownFix/T2ShutdownFix.h Drivers/T2ShutdownFix/T2ShutdownFix.c Tests/uefi_mock.h Tests/test_t2_shutdown_fix.c
	@mkdir -p build
	$(CC) $(CFLAGS) -IDrivers/T2ShutdownFix Drivers/T2ShutdownFix/T2ShutdownFix.c Tests/test_t2_shutdown_fix.c -o $@

clean:
	rm -rf build
