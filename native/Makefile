# Native library and offline tests only. No flash, deploy or device targets.
CC ?= cc
QCC ?= qcc
QNX_VARIANT ?= gcc_ntoarmv7le
QNX_AR ?= ntoarm-ar
OUT ?= build
WARN = -std=c99 -Wall -Wextra -Werror -pedantic
CFLAGS ?= -O2
COMMON = $(WARN) $(CFLAGS)
CORE = aoa.c wired.c
DRIVER = qnx/usb_io.c qnx/receiver.c
HEADERS = aoa.h wired.h qnx/usb_io.h qnx/receiver.h
ARM_CC ?= clang
ARM_FLAGS = --target=armv7-none-eabi -mfloat-abi=soft -ffreestanding -fno-builtin -Os $(WARN)

.PHONY: test arm-check qnx-lib
test: $(OUT)/aoa_test $(OUT)/wired_test $(OUT)/usb_io_test
	$(OUT)/aoa_test
	$(OUT)/wired_test
	$(OUT)/usb_io_test
	@echo 'QNX adapter logic passed with a test driver. No live USB access.'

$(OUT):
	mkdir -p "$@"

$(OUT)/aoa_test: aoa.c aoa.h tests/aoa_test.c | $(OUT)
	$(CC) $(COMMON) aoa.c tests/aoa_test.c -o $@

$(OUT)/wired_test: $(CORE) $(HEADERS) tests/wired_test.c | $(OUT)
	$(CC) $(COMMON) $(CORE) tests/wired_test.c -o $@

$(OUT)/usb_io_test: $(CORE) $(DRIVER) $(HEADERS) qnx/tests/usbdi_double.h qnx/tests/usb_io_test.c | $(OUT)
	$(CC) $(COMMON) -D_POSIX_C_SOURCE=200809L -DEV_QNX_USB_TEST_ONLY $(CORE) $(DRIVER) qnx/tests/usb_io_test.c -o $@

# ARMv7 little-endian object check only. No system libraries, QNX ABI or image.
arm-check: | $(OUT)
	$(ARM_CC) $(ARM_FLAGS) -c aoa.c -o $(OUT)/aoa-arm.o
	$(ARM_CC) $(ARM_FLAGS) -c wired.c -o $(OUT)/wired-arm.o
	@for obj in $(OUT)/aoa-arm.o $(OUT)/wired-arm.o; do \
	  readelf -h "$$obj" | grep 'Machine:.*ARM' && \
	  readelf -h "$$obj" | grep 'Data:.*little endian' && \
	  readelf -h "$$obj" | grep 'Type:.*REL' || exit 1; \
	done

# Candidate target. Requires the licensed SDK, actual DDK headers and a
# target variant validated against the matching hardware by its integrator.
qnx-lib: | $(OUT)
	@test -n "$$QNX_TARGET" && test -n "$$QNX_HOST" || { echo 'QNX SDK environment required'; exit 1; }
	$(QCC) -V$(QNX_VARIANT) -Wc,-std=gnu99 -O2 -c aoa.c -o $(OUT)/aoa-qnx.o
	$(QCC) -V$(QNX_VARIANT) -Wc,-std=gnu99 -O2 -c wired.c -o $(OUT)/wired-qnx.o
	$(QCC) -V$(QNX_VARIANT) -Wc,-std=gnu99 -O2 -c qnx/usb_io.c -o $(OUT)/usb-io-qnx.o
	$(QCC) -V$(QNX_VARIANT) -Wc,-std=gnu99 -O2 -c qnx/receiver.c -o $(OUT)/receiver-qnx.o
	$(QNX_AR) rcs $(OUT)/libevowire.a $(OUT)/aoa-qnx.o $(OUT)/wired-qnx.o $(OUT)/usb-io-qnx.o $(OUT)/receiver-qnx.o
