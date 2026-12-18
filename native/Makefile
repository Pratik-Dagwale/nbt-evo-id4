# Native library and offline tests only. No flash, deploy or device targets.
CC ?= cc
QCC ?= qcc
QNX_VARIANT ?= gcc_ntoarmv7le
QNX_AR ?= ntoarm-ar
OUT ?= build
WARN = -std=c99 -Wall -Wextra -Werror -pedantic
CFLAGS ?= -O2
COMMON = $(WARN) $(CFLAGS)
CORE = aoa.c wired.c presentation.c viewport.c discovery.c video.c output.c
DRIVER = qnx/usb_io.c qnx/receiver.c
HEADERS = aoa.h wired.h presentation.h viewport.h discovery.h video.h output.h qnx/usb_io.h qnx/receiver.h
ARM_CC ?= clang
ARM_FLAGS = --target=armv7-none-eabi -mfloat-abi=soft -ffreestanding -fno-builtin -Os $(WARN)

.PHONY: test tls-test phone-test arm-check qnx-lib qnx-video-lib
test: $(CORE:%.c=$(OUT)/%_test) $(OUT)/usb_io_test
	$(OUT)/aoa_test
	$(OUT)/wired_test
	$(OUT)/presentation_test
	$(OUT)/viewport_test
	$(OUT)/discovery_test
	$(OUT)/video_test
	$(OUT)/output_test
	$(OUT)/usb_io_test
	@echo 'QNX adapter logic passed with a test driver. No live USB access.'

# Fixed loopback transport with a test double. Never run a real ADB client.
phone-test: $(OUT)/phone_fixture
	python3 phone/tests/check.py $(OUT)/phone_fixture

$(OUT)/phone_fixture: phone/main.c phone/session.c phone/session.h phone/bridge.h phone/tests/bridge_double.c wired.c wired.h aoa.c aoa.h | $(OUT)
	$(CC) $(COMMON) -DEV_PHONE_TEST_BRIDGE phone/main.c phone/session.c phone/tests/bridge_double.c wired.c aoa.c -o $@

# Offline OpenSSL 3 tests only. Not part of the QNX archive.
tls-test:
	CC="$(CC)" CFLAGS="$(CFLAGS)" sh tls/tests/check.sh

$(OUT):
	mkdir -p "$@"

$(OUT)/aoa_test: aoa.c aoa.h tests/aoa_test.c | $(OUT)
	$(CC) $(COMMON) aoa.c tests/aoa_test.c -o $@

$(OUT)/wired_test: $(CORE) $(HEADERS) tests/wired_test.c | $(OUT)
	$(CC) $(COMMON) $(CORE) tests/wired_test.c -o $@

$(OUT)/presentation_test: presentation.c presentation.h tests/presentation_test.c | $(OUT)
	$(CC) $(COMMON) presentation.c tests/presentation_test.c -o $@

$(OUT)/viewport_test: viewport.c viewport.h tests/viewport_test.c | $(OUT)
	$(CC) $(COMMON) viewport.c tests/viewport_test.c -o $@

$(OUT)/discovery_test: discovery.c discovery.h tests/discovery_test.c | $(OUT)
	$(CC) $(COMMON) discovery.c tests/discovery_test.c -o $@

$(OUT)/video_test: video.c video.h tests/video_test.c | $(OUT)
	$(CC) $(COMMON) video.c tests/video_test.c -o $@

$(OUT)/output_test: output.c output.h presentation.c presentation.h viewport.c viewport.h tests/output_test.c | $(OUT)
	$(CC) $(COMMON) output.c presentation.c viewport.c tests/output_test.c -o $@

$(OUT)/usb_io_test: $(CORE) $(DRIVER) $(HEADERS) qnx/tests/usbdi_double.h qnx/tests/usb_io_test.c | $(OUT)
	$(CC) $(COMMON) -D_POSIX_C_SOURCE=200809L -DEV_QNX_USB_TEST_ONLY $(CORE) $(DRIVER) qnx/tests/usb_io_test.c -o $@

# ARMv7 little-endian object check only. No system libraries, QNX ABI or image.
$(OUT)/%-arm.o: %.c $(HEADERS) | $(OUT)
	$(ARM_CC) $(ARM_FLAGS) -c $< -o $@

arm-check: $(CORE:%.c=$(OUT)/%-arm.o)
	@for obj in $(CORE:%.c=$(OUT)/%-arm.o); do \
	  readelf -h "$$obj" | grep 'Machine:.*ARM' && \
	  readelf -h "$$obj" | grep 'Data:.*little endian' && \
	  readelf -h "$$obj" | grep 'Type:.*REL' || exit 1; \
	done

# Candidate target. Requires the licensed SDK, actual DDK headers and a
# target variant validated against the matching hardware by its integrator.
qnx-lib: | $(OUT)
	@test -n "$$QNX_TARGET" && test -n "$$QNX_HOST" || { echo 'QNX SDK environment required'; exit 1; }
	@for src in $(CORE); do \
	  $(QCC) -V$(QNX_VARIANT) -Wc,-std=gnu99 -O2 -c "$$src" -o "$(OUT)/$${src%.c}-qnx.o" || exit 1; \
	done
	$(QCC) -V$(QNX_VARIANT) -Wc,-std=gnu99 -O2 -c qnx/usb_io.c -o $(OUT)/usb-io-qnx.o
	$(QCC) -V$(QNX_VARIANT) -Wc,-std=gnu99 -O2 -c qnx/receiver.c -o $(OUT)/receiver-qnx.o
	$(QNX_AR) rcs $(OUT)/libevowire.a $(CORE:%.c=$(OUT)/%-qnx.o) $(OUT)/usb-io-qnx.o $(OUT)/receiver-qnx.o

# Optional bench archive only. The licensed SDK must be configured for the
# exact target, with matching OpenSSL 3 and FFmpeg headers. Never take
# includes or libraries from the build host.
QNX_VIDEO_CPPFLAGS ?=
QNX_BENCH_SRC = qnx/video.c tls/client.c tls/handshake.c tls/stream.c codec/avc.c
QNX_BENCH_OBJ = $(foreach src,$(QNX_BENCH_SRC),$(OUT)/$(subst /,-,$(basename $(src)))-qnx.o)
qnx-video-lib: qnx-lib
	@for src in $(QNX_BENCH_SRC); do \
	  name=$$(echo "$${src%.c}" | tr / -); \
	  $(QCC) -V$(QNX_VARIANT) -Wc,-std=gnu99 -O2 $(QNX_VIDEO_CPPFLAGS) \
	    -c "$$src" -o "$(OUT)/$$name-qnx.o" || exit 1; \
	done
	$(QNX_AR) rcs $(OUT)/libevovideo.a $(QNX_BENCH_OBJ)
