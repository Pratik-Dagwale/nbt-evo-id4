#include "wired.h"

static uint16_t be16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static ev_result fail(ev_wired *s, ev_result reason)
{
    s->phase = EV_STOPPED;
    s->result = reason;
    return reason;
}

void ev_wired_init(ev_wired *s)
{
    const ev_wired empty = {0};
    if (s) *s = empty;
}

void ev_wired_stop(ev_wired *s)
{
    if (!s) return;
    ev_wired_init(s);
    s->phase = EV_STOPPED;
}

/* The fixed time budget includes all reads, not just the most recent read. */
static ev_result remaining(ev_wired *s, unsigned limit, unsigned *ms)
{
    uint64_t now = s->clock(s->clock_context);
    if (now == UINT64_MAX || now < s->last) return EV_CLOCK;
    s->last = now;
    if (now - s->since >= limit) return EV_TIMEOUT;
    *ms = limit - (unsigned)(now - s->since);
    return EV_OK;
}

static int selected(const ev_attachment *d)
{
    return d && d->port && d->instance && d->phone.authorised == 1;
}

ev_result ev_wired_begin(ev_wired *s, const ev_attachment *d,
                         aoa_control_fn control, void *control_context,
                         ev_clock_fn clock, void *clock_context)
{
    aoa_result result;
    if (!s) return EV_INVALID;
    if (s->phase != EV_IDLE) return fail(s, EV_ORDER);
    if (!control || !clock) return fail(s, EV_INVALID);
    if (!selected(d)) return fail(s, EV_UNSELECTED);
    if (aoa_is_accessory(&d->phone)) return fail(s, EV_ACCESSORY_MODE);
    s->last = clock(clock_context);
    if (s->last == UINT64_MAX) return fail(s, EV_CLOCK);
    s->phase = EV_CONTROL;
    s->port = d->port;
    s->instance = d->instance;
    s->clock = clock;
    s->clock_context = clock_context;
    result = aoa_negotiate(&d->phone, control, control_context);
    if (result != AOA_REENUMERATE) {
        if (result == AOA_UNSUPPORTED) return fail(s, EV_UNSUPPORTED);
        if (result == AOA_INVALID) return fail(s, EV_INVALID);
        return fail(s, EV_TRANSPORT);
    }
    s->since = clock(clock_context);
    if (s->since == UINT64_MAX || s->since < s->last) return fail(s, EV_CLOCK);
    s->last = s->since;
    s->phase = EV_WAIT_ACCESSORY;
    return EV_OK;
}

ev_result ev_wired_attach(ev_wired *s, const ev_attachment *d,
                          const uint8_t *configuration, size_t length)
{
    unsigned ms;
    ev_result e;
    if (!s) return EV_INVALID;
    if (s->phase != EV_WAIT_ACCESSORY) return fail(s, EV_ORDER);
    if (!selected(d)) return fail(s, EV_UNSELECTED);
    if (s->port != d->port || s->instance == d->instance || !aoa_is_accessory(&d->phone))
        return fail(s, EV_WRONG_DEVICE);
    e = remaining(s, EV_ATTACH_MS, &ms);
    if (e != EV_OK) return fail(s, e);
    if (aoa_parse_config(&d->phone, configuration, length, &s->pipes) != AOA_READY)
        return fail(s, EV_DESCRIPTOR);
    s->instance = d->instance;
    s->pid = d->phone.pid;
    s->phase = EV_NEED_PIPES;
    return EV_OK;
}

ev_result ev_parse_version(const uint8_t *p, size_t n, ev_version *out)
{
    size_t size;
    const ev_version empty = {0};
    if (!out) return EV_INVALID;
    *out = empty;
    if (!p) return EV_INVALID;
    if (n > EV_MAX_RESPONSE) return EV_FRAMING;
    if (n < 4) return EV_MORE;
    /* Channel zero, FIRST | LAST, then the network-order payload length.
     * No fragmented, encrypted or out-of-sequence messages here. */
    if (p[0] != 0 || p[1] != 3) return EV_FRAMING;
    size = (size_t)be16(p + 2) + 4;
    if (size < 12 || size > EV_MAX_RESPONSE || n > size) return EV_FRAMING;
    if (n >= 6 && be16(p + 4) != 2) return EV_FRAMING;
    if (n < size) return EV_MORE;
    out->major = be16(p + 6);
    out->minor = be16(p + 8);
    out->status = be16(p + 10);
    out->extension_size = (uint16_t)(n - 12);
    if (out->status) return EV_VERSION_REFUSED;
    if (out->major != 1) return EV_UNSUPPORTED;
    /* Minor versions may differ. An optional tail is not interpreted.
     * Negotiation beyond the version response is outside this module. */
    return EV_OK;
}

void ev_version_request(uint8_t out[EV_VERSION_REQUEST_SIZE])
{
    /* Channel, flags, payload size, VERSION_REQUEST, major 1, minor 6. */
    static const uint8_t offer[EV_VERSION_REQUEST_SIZE] = {0,3, 0,6, 0,1, 0,1, 0,6};
    size_t i;
    if (out)
        for (i = 0; i < sizeof offer; ++i) out[i] = offer[i];
}

static ev_result exchange(ev_wired *s, ev_bulk_fn bulk, void *ctx, uint8_t *buffer)
{
    uint8_t request[EV_VERSION_REQUEST_SIZE];
    unsigned ms;
    size_t used = 0;
    int count;
    ev_result e = remaining(s, EV_ATTACH_MS, &ms);
    if (e != EV_OK) return e;
    s->since = s->last;
    ev_version_request(request);
    count = bulk(ctx, s->pipes.bulk_out, request, sizeof(request), EV_EXCHANGE_MS);
    /* Never resend a partially delivered message. */
    if (count != EV_VERSION_REQUEST_SIZE) return EV_TRANSPORT;
    for (;;) {
        uint16_t room = (uint16_t)(EV_MAX_RESPONSE - used);
        e = remaining(s, EV_EXCHANGE_MS, &ms);
        if (e != EV_OK) return e;
        if (!room) return EV_FRAMING;
        count = bulk(ctx, s->pipes.bulk_in, buffer + used, room, ms);
        if (count <= 0 || count > room) return EV_TRANSPORT;
        used += (size_t)count;
        e = remaining(s, EV_EXCHANGE_MS, &ms);
        if (e != EV_OK) return e;
        e = ev_parse_version(buffer, used, &s->version);
        if (e != EV_MORE) return e;
    }
}

ev_result ev_wired_exchange(ev_wired *s, const ev_attachment *d,
                             ev_bulk_fn bulk, void *ctx,
                             uint8_t scratch[EV_MAX_RESPONSE])
{
    ev_result e;
    size_t i;
    if (!s) return EV_INVALID;
    if (s->phase != EV_NEED_PIPES) return fail(s, EV_ORDER);
    if (!bulk || !scratch) return fail(s, EV_INVALID);
    if (!selected(d)) return fail(s, EV_UNSELECTED);
    if (s->port != d->port || s->instance != d->instance ||
        s->pid != d->phone.pid || !aoa_is_accessory(&d->phone))
        return fail(s, EV_WRONG_DEVICE);
    s->phase = EV_EXCHANGING;
    e = exchange(s, bulk, ctx, scratch);
    for (i = 0; i < EV_MAX_RESPONSE; ++i) ((volatile uint8_t *)scratch)[i] = 0;
    if (e != EV_OK) return fail(s, e);
    s->phase = EV_VERSION_ACCEPTED;
    return EV_OK;
}
