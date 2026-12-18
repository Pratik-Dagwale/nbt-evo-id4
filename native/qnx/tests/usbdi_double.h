#ifndef EVOBENCH_TEST_USBDI_DOUBLE_H
#define EVOBENCH_TEST_USBDI_DOUBLE_H

#if !defined(EV_QNX_USB_TEST_ONLY) || defined(__QNXNTO__)
#error The fake USB stack is only for isolated non-QNX unit tests.
#endif

/* Deliberately synthetic, not DDK headers or binary-compatible definitions.
 * These values and layouts exist only to test our adapter's control flow. */
#include <stdint.h>
struct usbd_device { int tag; };
struct usbd_pipe { struct usbd_device *owner; uint32_t number; };
struct usbd_urb {
    uint32_t flags;
    uint16_t request, index;
    uint8_t *buf;
    uint32_t len;
};
enum {
    URB_DIR_IN = 1, URB_DIR_OUT = 2, URB_SHORT_XFER_OK = 4,
    USB_TYPE_VENDOR = 0x40, USB_RECIPIENT_DEVICE = 0, USBD_STATUS_CMP = 8,
    USBD_TIME_DEFAULT = 0, USBD_TIME_INFINITY = -1
};
struct usbd_device *usbd_pipe_device(struct usbd_pipe *);
uint32_t usbd_pipe_endpoint(struct usbd_pipe *);
int usbd_setup_vendor(struct usbd_urb *, uint32_t, uint16_t, uint16_t,
                      uint16_t, uint16_t, void *, uint32_t);
int usbd_setup_bulk(struct usbd_urb *, uint32_t, void *, uint32_t);
int usbd_io(struct usbd_urb *, struct usbd_pipe *,
            void (*function)(struct usbd_urb *, struct usbd_pipe *, void *),
            void *, uint32_t);
int usbd_urb_status(struct usbd_urb *, uint32_t *, uint32_t *);
#endif
