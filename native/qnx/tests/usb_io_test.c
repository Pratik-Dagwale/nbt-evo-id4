#include "../../aoa.h"
#include "../receiver.h"
#include "usbdi_double.h"
#include <assert.h>
#include <string.h>

static struct usbd_device phone, other;
static struct usbd_pipe ctl = { &phone, 0 }, input = { &phone, 1 }, output = { &phone, 2 };
static struct usbd_urb req;
static uint8_t shared[EV_MAX_RESPONSE];
static const uint8_t reply[] = {0,3,0,8,0,2,0,1,0,7,0,0};
static int calls;
enum injected { GOOD, SETUP, SUBMIT, STATUS, FAULT, LONG, SHORT, BAD_VERSION, FULL_PATH };
static enum injected inject;

static ev_qnx_usb bench(int bulk)
{
    ev_qnx_usb x = {0};
    x.device = &phone;
    x.urb = &req;
    x.shared = shared;
    x.capacity = 512;
    x.authorised = 1;
    if (bulk) {
        x.address_in = 0x81;
        x.address_out = 2;
        x.bulk_in = &input;
        x.bulk_out = &output;
    } else x.control = &ctl;
    inject = GOOD;
    calls = 0;
    return x;
}

struct usbd_device *usbd_pipe_device(struct usbd_pipe *p) { return p->owner; }
uint32_t usbd_pipe_endpoint(struct usbd_pipe *p) { return p->number; }

int usbd_setup_vendor(struct usbd_urb *u, uint32_t flags, uint16_t request,
                      uint16_t type, uint16_t value, uint16_t index, void *p, uint32_t n)
{
    assert(u == &req && p == shared && n <= sizeof shared);
    assert(type == USB_TYPE_VENDOR && !value);
    assert(flags == (request == 51 ? URB_DIR_IN : URB_DIR_OUT));
    if (request == 51) assert(n == 2 && index == 0 && calls == 0);
    else if (request == 52) {
        assert(index < 6 && n && shared[n - 1] == 0);
        assert(calls == 1 + index);
    } else assert(request == 53 && !n && !index && calls == 7);
    *u = (struct usbd_urb){flags, request, index, p, n};
    return inject == SETUP;
}

int usbd_setup_bulk(struct usbd_urb *u, uint32_t flags, void *p, uint32_t n)
{
    assert(u == &req && p == shared && n && n <= sizeof shared);
    *u = (struct usbd_urb){flags, 0, 0, p, n};
    return inject == SETUP;
}

int usbd_io(struct usbd_urb *u, struct usbd_pipe *p,
            void (*fn)(struct usbd_urb *, struct usbd_pipe *, void *),
            void *handle, uint32_t ms)
{
    assert(!fn && !handle && ms && ms <= 5000 && u == &req);
    ++calls;
    if (u->request) {
        assert(p == &ctl && ms == 1000);
        if (u->request == 51) {
            shared[0] = inject == BAD_VERSION ? 3 : 2;
            shared[1] = 0;
        }
    } else if (p == &input) {
        assert(u->flags == (URB_DIR_IN | URB_SHORT_XFER_OK));
        if (inject == FULL_PATH) {
            assert(u->len >= sizeof reply && calls == 2);
            memcpy(u->buf, reply, sizeof reply);
        } else memset(u->buf, 0x7f, u->len);
    } else assert(p == &output && u->flags == URB_DIR_OUT);
    if (inject == FULL_PATH && p == &output) {
        const uint8_t expected[] = {0,3,0,6,0,1,0,1,0,6};
        assert(calls == 1 && u->len == sizeof expected);
        assert(!memcmp(u->buf,expected,sizeof expected));
    }
    return inject == SUBMIT;
}

int usbd_urb_status(struct usbd_urb *u, uint32_t *status, uint32_t *count)
{
    *status = inject == FAULT ? 0 : USBD_STATUS_CMP;
    *count = u->len;
    if (inject == FULL_PATH && u->flags & URB_DIR_IN) *count = sizeof reply;
    if (inject == LONG) ++*count;
    if (inject == SHORT && *count) --*count;
    return inject == STATUS;
}

static void control_cases(void)
{
    const aoa_phone selected = {0x1234, 0x5678, 1};
    ev_qnx_usb x = bench(0);
    uint8_t data[4] = {0};
    assert(ev_qnx_control(&x, 0x40, 53, 0, 0, NULL, 0, 1000) < 0);
    assert(ev_qnx_control(&x, 0x40, 52, 0, 0, data, 1, 1000) < 0);
    assert(ev_qnx_control(&x, 0x40, 51, 0, 0, data, 2, 1000) < 0);
    assert(ev_qnx_control(&x, 0xc0, 51, 1, 0, data, 2, 1000) < 0);
    assert(ev_qnx_control(&x, 0xc0, 54, 0, 0, data, 2, 1000) < 0);
    assert(ev_qnx_control(&x, 0xc0, 51, 0, 0, data, 2, 0) < 0);
    x.authorised = 0;
    assert(aoa_negotiate(&selected, ev_qnx_control, &x) == AOA_IO && calls == 0);
    x.authorised = 1;
    assert(aoa_negotiate(&selected, ev_qnx_control, &x) == AOA_REENUMERATE);
    assert(x.retired && calls == 8);
    assert(aoa_negotiate(&selected, ev_qnx_control, &x) == AOA_IO && calls == 8);
    x = bench(0);
    inject = BAD_VERSION;
    assert(aoa_negotiate(&selected, ev_qnx_control, &x) == AOA_UNSUPPORTED);
    assert(x.retired && calls == 1);
    x = bench(0);
    assert(ev_qnx_control(&x, 0xc0, 51, 0, 0, data, 2, 1000) == 2);
    assert(ev_qnx_control(&x, 0x40, 52, 0, 0, data, 1, 1000) < 0); /* no final NUL */
    assert(ev_qnx_control(&x, 0x40, 52, 0, 0, data, 4, 1000) < 0); /* embedded NUL */
    assert(ev_qnx_control(&x, 0x40, 52, 0, 1, data, 2, 1000) < 0);
    assert(calls == 1);
    x = bench(0);
    inject = SHORT;
    assert(aoa_negotiate(&selected, ev_qnx_control, &x) == AOA_IO && x.retired);
}

static void bulk_cases(void)
{
    uint8_t b[1024] = {0};
    ev_qnx_usb x = bench(1);
    assert(ev_qnx_bulk(NULL, 2, b, 4, 100) < 0);
    assert(ev_qnx_bulk(&x, 2, b, 4, 5001) < 0);
    assert(ev_qnx_bulk(&x, 2, b, 513, 100) < 0);
    assert(ev_qnx_bulk(&x, 0x82, b, 4, 100) < 0);
    assert(ev_qnx_bulk(&x, 2, NULL, 4, 100) < 0);
    input.owner = &other;
    assert(ev_qnx_bulk(&x, 2, b, 4, 100) < 0);
    input.owner = &phone;
    input.number = 0x83;
    assert(ev_qnx_bulk(&x, 0x81, b, 4, 100) < 0 && !calls);
    input.number = 0x81;
    assert(ev_qnx_bulk(&x, 0x81, b, 512, 100) == 512);
    assert(b[511] == 0x7f && !b[512]);
    input.number = 1;
    inject = SHORT;
    assert(ev_qnx_bulk(&x, 0x81, b + 512, 4, 100) == 3);
    assert(b[514] == 0x7f && b[515] == 0 && !x.retired);
    b[0] = 42;
    assert(ev_qnx_bulk(&x, 2, b, 4, 100) == 3 && shared[0] == 42 && x.retired);
    for (int fault = SETUP; fault <= LONG; ++fault) {
        x = bench(1);
        inject = (enum injected)fault;
        assert(ev_qnx_bulk(&x, 0x81, b, 4, 100) < 0 && x.retired && b[0] == 42);
        assert(ev_qnx_bulk(&x, 2, b, 4, 100) < 0);
        assert(calls == (fault == SETUP ? 0 : 1));
    }
}

static void adapter_integration(void)
{
    static const uint8_t cfg[] = {
        9,2,32,0,1,1,0,0x80,50, 9,4,0,0,2,255,255,0,0,
        7,5,0x81,2,0,2,0, 7,5,2,2,0,2,0
    };
    uint8_t bytes[EV_MAX_RESPONSE];
    for (int scenario=0;scenario<5;++scenario) {
        ev_wired s;
        ev_qnx_binding initial = {{{0x1234,0x3210,1},7,12},{0}};
        ev_qnx_binding next = {{{0x18d1,0x2d00,1},7,13},{0}};
        ev_wired_init(&s);
        initial.io = bench(0);
        assert(ev_qnx_begin(&s,&initial) == EV_OK);
        assert(calls == 8 && initial.io.retired);
        assert(ev_wired_attach(&s,&next.attachment,cfg,sizeof cfg) == EV_OK);
        next.io = bench(1);
        inject = FULL_PATH;
        if (scenario != 1) next.io.capacity=sizeof shared;
        if (scenario == 2) next.io.address_in=0x82;
        if (scenario == 3) next.attachment.instance++;
        if (scenario == 4) next.io.authorised=0;
        if (!scenario) {
            assert(ev_qnx_version(&s,&next,bytes)==EV_OK);
            assert(s.phase==EV_VERSION_ACCEPTED && s.version.minor==7 && calls==2);
        } else {
            assert(ev_qnx_version(&s,&next,bytes)<0);
            assert(s.phase==EV_STOPPED && !calls);
        }
        assert(next.io.retired);
    }
}

int main(void)
{
    control_cases();
    bulk_cases();
    adapter_integration();
    return 0;
}
