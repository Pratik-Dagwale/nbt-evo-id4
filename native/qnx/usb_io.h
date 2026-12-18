#ifndef EVOBENCH_QNX_USB_IO_H
#define EVOBENCH_QNX_USB_IO_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct usbd_device;
struct usbd_pipe;
struct usbd_urb;

/*
 * Synchronous, single-owner adapter for an authorised USB test bench.
 * The caller supplies a zero-initialised context and owns EVERYTHING it
 * references. The caller must establish exclusive access and keep the same
 * selected phone, device, pipes and request resources valid for the entire
 * call, including during unplug. This layer has no attach or reset operation.
 *
 * Populate control only for the initial AOA negotiation. On re-enumeration
 * retire the old handles. Bind a NEW context to the re-identified device,
 * with only the two accessory bulk pipes and addresses from aoa_parse_config.
 * No ADB pipe may be supplied. The caller must bind each pipe to the correct
 * direction as usbd_pipe_endpoint() may return only the endpoint number.
 *
 * Use an idle, unlinked usbd_alloc_urb(NULL) request and a dedicated, nonzero
 * usbd_alloc(capacity) buffer. Neither may alias the application's data.
 * Disable thread cancellation during a call. On I/O failure, do not retry,
 * reset, reuse or release resources until the owner confirms the DDK has
 * finished with them. No background work or automatic recovery is provided.
 */
typedef struct {
    struct usbd_device *device;
    struct usbd_pipe *control;
    struct usbd_pipe *bulk_in, *bulk_out;
    uint8_t address_in, address_out;
    struct usbd_urb *urb;
    uint8_t *shared;
    size_t capacity;
    int authorised;   /* 1 only while the selected bench phone is authorised. */
    unsigned phase;   /* Internal. Zero initially. */
    int retired;      /* Internal. Set after a device-mode switch or I/O fault. */
} ev_qnx_usb;

/* Callback results are the actual byte count or a negative error.
 * A timeout is per request (1 to 5000 ms), subject to USB stack scheduling. */
int ev_qnx_control(void *ctx, uint8_t request_type, uint8_t request,
                   uint16_t value, uint16_t index, uint8_t *data,
                   uint16_t length, unsigned timeout_ms);

int ev_qnx_bulk(void *ctx, uint8_t endpoint, uint8_t *data,
                uint16_t length, unsigned timeout_ms);

/* Check both accessory pipe owners and endpoint numbers without submitting
 * a request. The owner must still verify direction and selection. */
int ev_qnx_bulk_bound(const ev_qnx_usb *io);

#ifdef __cplusplus
}
#endif
#endif
