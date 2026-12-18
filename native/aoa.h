#ifndef EVOBENCH_NATIVE_AOA_H
#define EVOBENCH_NATIVE_AOA_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Android Open Accessory (AOA) bench transport. No USB enumeration,
 * configuration changes, OS calls, vehicle I/O or Android Auto authentication
 * are implemented here. AOA_READY says nothing about projection readiness. */
typedef enum {
    AOA_READY = 0,
    AOA_REENUMERATE = 1,
    AOA_INVALID = -1,
    AOA_DENIED = -2,
    AOA_UNSUPPORTED = -3,
    AOA_IO = -4,
    AOA_BAD_DESCRIPTOR = -5
} aoa_result;

typedef struct {
    uint16_t vid, pid;
    int authorised; /* Exactly 1 after explicit selection of this Android phone. */
} aoa_phone;

typedef struct {
    uint8_t configuration, interface_number, bulk_in, bulk_out;
    uint16_t in_packet_size, out_packet_size;
} aoa_endpoints;

/* Synchronous control transfer on endpoint zero of the selected test phone.
 * The callback must enforce the supplied timeout, reject a changed device
 * and return the byte count (or a negative error). Never retain data pointers. */
typedef int (*aoa_control_fn)(void *ctx, uint8_t request_type, uint8_t request,
                              uint16_t value, uint16_t index, uint8_t *data,
                              uint16_t length, unsigned timeout_ms);

/* Pure VID/PID classification. This does not grant transfer permission. */
int aoa_is_accessory(const aoa_phone *phone);

/* One host negotiation only, using Android Auto dispatch selectors.
 * If the device is already in a supported AOA mode, no callback is made.
 * Otherwise, this can change the phone's USB mode. No retries or scanning.
 * AOA_REENUMERATE: discard the old handle. An external host must verify a
 * new accessory on the same physical port with a bounded wait. Do not
 * renegotiate after an error or use a different device automatically. */
aoa_result aoa_negotiate(const aoa_phone *phone, aoa_control_fn transfer, void *ctx);

/* Parse one entire configuration descriptor for 18d1:2d00 or 18d1:2d01.
 * This performs no USB I/O. Out is cleared on failure. Endpoint addresses
 * retain the direction bit. Interface 1, when present, is never selected. */
aoa_result aoa_parse_config(const aoa_phone *phone, const uint8_t *bytes,
                            size_t size, aoa_endpoints *out);

#ifdef __cplusplus
}
#endif
#endif
