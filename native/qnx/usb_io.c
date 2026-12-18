/* QNX Neutrino 6.5 SP1 USB DDK, libusbdi.
 * https://www.qnx.com/developers/docs/6.5.0SP1/ddk_en/usb/api.html
 * In this DDK usbd_setup_control() is unimplemented. Use synchronous
 * usbd_setup_vendor() and obtain the completed byte count from the URB. */
#include "usb_io.h"
#include <string.h>
#if defined(__QNXNTO__)
#include <sys/usbdi.h>
#elif defined(EV_QNX_USB_TEST_ONLY)
#include "tests/usbdi_double.h"
#else
#error This adapter requires the QNX Neutrino USB DDK.
#endif

static int ready(const ev_qnx_usb *io, uint16_t len, unsigned ms)
{
    return io && io->authorised == 1 && !io->retired && io->device &&
           io->urb && io->shared && io->capacity && len <= io->capacity &&
           ms && ms <= 5000u && ms != (unsigned)USBD_TIME_DEFAULT &&
           ms != (unsigned)USBD_TIME_INFINITY;
}

static int bound(const ev_qnx_usb *io, struct usbd_pipe *pipe, uint8_t ep)
{
    uint32_t number;
    if (!pipe || usbd_pipe_device(pipe) != io->device) return 0;
    number = usbd_pipe_endpoint(pipe);
    return number == ep || number == (uint32_t)(ep & 0x0fu);
}

static int transfer(ev_qnx_usb *io, struct usbd_pipe *pipe, uint8_t request,
                    uint16_t index, int input, uint8_t *data, uint16_t len,
                    unsigned ms)
{
    int setup;
    uint32_t flags = input ? URB_DIR_IN : URB_DIR_OUT;
    uint32_t status = 0, actual = 0;

    /* Fail closed on any error, including uncertain completion. */
    io->retired = 1;
    if (input) memset(io->shared, 0, len);
    else if (len) memcpy(io->shared, data, len);

    if (request) {
        setup = usbd_setup_vendor(io->urb, flags, request,
                                  USB_TYPE_VENDOR | USB_RECIPIENT_DEVICE,
                                  0, index, io->shared, len);
    } else {
        if (input) flags |= URB_SHORT_XFER_OK;
        setup = usbd_setup_bulk(io->urb, flags, io->shared, len);
    }
    if (setup != 0 || usbd_io(io->urb, pipe, NULL, NULL, ms) != 0 ||
        usbd_urb_status(io->urb, &status, &actual) != 0 ||
        status != USBD_STATUS_CMP || actual > len) return -1;
    if (input && actual) memcpy(data, io->shared, actual);
    if (actual == len || (input && !request)) io->retired = 0;
    return (int)actual;
}

int ev_qnx_control(void *ctx, uint8_t type, uint8_t request,
                   uint16_t value, uint16_t index, uint8_t *data,
                   uint16_t len, unsigned ms)
{
    ev_qnx_usb *io = ctx;
    int result;
    if (!ready(io, len, ms) || value || io->bulk_in || io->bulk_out ||
        !bound(io, io->control, 0)) return -1;
    switch (request) {
    case 51: /* GET_PROTOCOL */
        if (io->phase || type != 0xc0 || index || !data || len != 2) return -1;
        break;
    case 52: /* The six indexed UTF-8 strings, each including the final NUL. */
        if (type != 0x40 || index >= 6 || io->phase != 1u + index || !data ||
            !len || len > 256 || data[len - 1] || memchr(data, 0, len - 1))
            return -1;
        break;
    case 53: /* START_ACCESSORY. The original device handle now expires. */
        if (type != 0x40 || io->phase != 7 || index || data || len) return -1;
        break;
    default:
        return -1;
    }
    result = transfer(io, io->control, request, index, request == 51, data, len, ms);
    if (result == len) {
        ++io->phase;
        if (request == 53 || (request == 51 &&
            (data[1] || (data[0] != 1 && data[0] != 2)))) io->retired = 1;
    }
    return result;
}

int ev_qnx_bulk_bound(const ev_qnx_usb *io)
{
    return io && io->authorised == 1 && !io->retired &&
           io->device && !io->control && !io->phase &&
           io->address_in >= 0x81 && io->address_in <= 0x8f &&
           io->address_out && io->address_out <= 15 &&
           io->bulk_in != io->bulk_out &&
           bound(io, io->bulk_in, io->address_in) &&
           bound(io, io->bulk_out, io->address_out);
}

int ev_qnx_bulk(void *ctx, uint8_t ep, uint8_t *data,
                uint16_t len, unsigned ms)
{
    ev_qnx_usb *io = ctx;
    int input;
    if (!ready(io, len, ms) || !len || !data ||
        (ep != io->address_in && ep != io->address_out) ||
        !ev_qnx_bulk_bound(io)) return -1;
    input = ep == io->address_in;
    return transfer(io, input ? io->bulk_in : io->bulk_out, 0, 0, input,
                    data, len, ms);
}
