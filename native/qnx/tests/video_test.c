/* The same private TLS peer, protocol assertions and media bytes run through
 * the adapter. Only this translation unit implements the test DDK functions. */
#include "video_test.h"
#include "usbdi_double.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum fault {
    CLEAN, ORDER, RETIRED, UNAUTHORISED, NO_CLOCK, SMALL, ALIAS, NO_URB,
    OWNER, NUMBER, ADDRESS, MIXED, STALE, USED_VERSION,
    REVOKE, RETIRE, UNPLUG, REBIND, NEW_PIPE, RESIZE, NEW_ADDRESS,
    SHORT_VERSION, FAILED_DDK
};

static struct {
    ev_attachment *current;
    ev_bulk_fn version, stream;
    void *peer;
    struct usbd_device device, other;
    struct usbd_pipe in, out, replacement;
    struct usbd_urb urb;
    ev_qnx_binding binding;
    uint8_t shared[EV_TLS_FRAME];
    enum fault fault;
    unsigned calls, actual;
} rig;

static void reset(enum fault fault)
{
    ev_qnx_usb *io = &rig.binding.io;
    rig.in = (struct usbd_pipe){&rig.device, 2};
    rig.out = (struct usbd_pipe){&rig.device, 3};
    rig.replacement = rig.out;
    rig.binding.attachment = *rig.current;
    *io = (ev_qnx_usb){0};
    io->device = &rig.device;
    io->bulk_in = &rig.in;
    io->bulk_out = &rig.out;
    io->address_in = 0x82;
    io->address_out = 3;
    io->urb = &rig.urb;
    io->shared = rig.shared;
    io->capacity = sizeof rig.shared;
    io->authorised = 1;
    memset(rig.shared, 0, sizeof rig.shared);
    rig.calls = rig.actual = 0;
    rig.fault = fault;
}

struct usbd_device *usbd_pipe_device(struct usbd_pipe *p) { return p->owner; }
uint32_t usbd_pipe_endpoint(struct usbd_pipe *p) { return p->number; }

int usbd_setup_vendor(struct usbd_urb *u, uint32_t flags, uint16_t request,
                      uint16_t type, uint16_t value, uint16_t index, void *p, uint32_t n)
{
    (void)u; (void)flags; (void)request; (void)type;
    (void)value; (void)index; (void)p; (void)n;
    assert(0); /* A new control transfer here would be a second mode switch. */
    return -1;
}

int usbd_setup_bulk(struct usbd_urb *u, uint32_t flags, void *p, uint32_t n)
{
    assert(u == &rig.urb && p == rig.shared && n && n <= sizeof rig.shared);
    *u = (struct usbd_urb){flags, 0, 0, p, n};
    return 0;
}

int usbd_io(struct usbd_urb *u, struct usbd_pipe *p,
            void (*fn)(struct usbd_urb *, struct usbd_pipe *, void *),
            void *handle, uint32_t ms)
{
    ev_qnx_usb *io = &rig.binding.io;
    int count;
    uint8_t ep;
    ev_bulk_fn peer_io = rig.calls < 2 ? rig.version : rig.stream;
    assert(!fn && !handle && u == &rig.urb && ms && ms <= 5000);
    if (p == &rig.in) {
        assert(u->flags == (URB_DIR_IN | URB_SHORT_XFER_OK));
        ep = 0x82;
    } else {
        assert(p == &rig.out && u->flags == URB_DIR_OUT);
        ep = 3;
    }
    ++rig.calls;
    if (rig.fault == FAILED_DDK) {
        rig.shared[0] = 0xfe; /* Unknown completion. Must stay untouched. */
        return -1;
    }
    count = peer_io(rig.peer, ep, u->buf, (uint16_t)u->len, ms);
    if (count < 0) return -1;
    rig.actual = (unsigned)count;
    rig.binding.attachment = *rig.current;
    switch (rig.fault) {
    case REVOKE: if (rig.calls == 2) io->authorised = 0; break;
    case RETIRE: io->retired = 1; break;
    case UNPLUG: ++rig.binding.attachment.instance; break;
    case REBIND: if (rig.calls == 2) rig.in.owner = &rig.other; break;
    case NEW_PIPE: io->bulk_out = &rig.replacement; break;
    case RESIZE: ++io->capacity; break;
    case NEW_ADDRESS: io->address_out = 4; break;
    case SHORT_VERSION: --rig.actual; break;
    default: break;
    }
    return 0;
}

int usbd_urb_status(struct usbd_urb *u, uint32_t *status, uint32_t *count)
{
    assert(u == &rig.urb);
    *status = USBD_STATUS_CMP;
    *count = rig.actual;
    return 0;
}

static void rejected(const ev_wired *attached, ev_stream_workspace *w,
                     ev_video_sink sink, void *context)
{
    int i;
    for (i = ORDER; i <= FAILED_DDK; ++i) {
        ev_wired s = *attached;
        ev_qnx_binding *b = &rig.binding;
        ev_tls_client *c = ev_tls_create("ca.pem", "client.pem", "client.key", "bench.test");
        ev_result expected = EV_WRONG_DEVICE;
        size_t n;
        unsigned calls = i >= REVOKE ? 1 : 0;
        assert(c && sink);
        reset((enum fault)i);
        memset(w, 0xa5, sizeof *w);
        switch (rig.fault) {
        case ORDER: s.phase = EV_IDLE; expected = EV_ORDER; break;
        case RETIRED: b->io.retired = 1; expected = EV_UNSELECTED; break;
        case UNAUTHORISED: b->attachment.phone.authorised = 0; expected = EV_UNSELECTED; break;
        case NO_CLOCK: s.clock = NULL; expected = EV_INVALID; break;
        case SMALL: --b->io.capacity; expected = EV_INVALID; break;
        case ALIAS: b->io.shared = w->message + 7; expected = EV_INVALID; break;
        case NO_URB: b->io.urb = NULL; expected = EV_INVALID; break;
        case OWNER: rig.out.owner = &rig.other; break;
        case NUMBER: rig.in.number = 0x83; break;
        case ADDRESS: b->io.address_out = 4; break;
        case MIXED: b->io.control = &rig.in; break;
        case STALE: ++b->attachment.instance; break;
        case USED_VERSION:
            assert(ev_qnx_version(&s,b,w->io.rx) == EV_OK && b->io.retired);
            calls = 2;
            expected = EV_ORDER;
            break;
        case REVOKE: calls = 2; expected = EV_UNSELECTED; break;
        case REBIND: calls = 2; break;
        case RETIRE: expected = EV_UNSELECTED; break;
        case RESIZE: expected = EV_INVALID; break;
        case SHORT_VERSION: case FAILED_DDK: expected = EV_TRANSPORT; break;
        default: break;
        }
        assert(ev_qnx_video(&s,b,c,w,sink,context) == expected);
        assert(rig.calls == calls && b->io.retired);
        assert(s.phase == EV_STOPPED && !s.clock && !s.instance && s.result == expected);
        if (i == FAILED_DDK) assert(rig.shared[0] == 0xfe);
        for (n = 0; n < sizeof *w; ++n)
            assert(((uint8_t *)w)[n] == (i == ALIAS ? 0xa5 : 0));
        assert(ev_tls_step(c,NULL,0,w->io.tx,sizeof w->io.tx,&n) < 0);
        ev_tls_destroy(c);
    }
    printf("%d QNX binding and transfer rejection cases passed.\n", FAILED_DDK);
}

ev_result ev_qnx_test_video(ev_wired *s, ev_attachment *current, ev_bulk_fn version,
                            ev_bulk_fn stream, void *peer, ev_tls_client *client,
                            ev_stream_workspace *work, ev_video_sink sink, void *context)
{
    static int tested;
    ev_result result;
    size_t i;
    rig.current = current;
    rig.version = version;
    rig.stream = stream;
    rig.peer = peer;
    if (!tested && sink) {
        rejected(s, work, sink, context);
        tested = 1;
    }
    reset(CLEAN);
    result = ev_qnx_video(s, &rig.binding, client, work, sink, context);
    assert(rig.binding.io.retired && (sink ? rig.calls > 2 : !rig.calls));
    for (i = 0; i < sizeof rig.shared; ++i) assert(!rig.shared[i]);
    return result;
}
