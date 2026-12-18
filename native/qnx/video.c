#include "video.h"
#include "../tls/link.h"

/* One stack-local transaction. Pin the original handles for the DDK call
 * and compare them with the owner's binding at each I/O and sink boundary.
 * A change, including replacement by equivalent pipes, is terminal. */
typedef struct {
    ev_wired *session;
    ev_qnx_binding *owner;
    ev_qnx_binding pinned;
    ev_video_sink sink;
    void *context;
    ev_result fault;
} transaction;

static int overlaps(const void *a, size_t an, const void *b, size_t bn)
{
    uintptr_t x = (uintptr_t)a, y = (uintptr_t)b;
    return x <= y ? y - x < an : x - y < bn;
}

static ev_result check(const transaction *t)
{
    const ev_wired *s = t->session;
    const ev_attachment *d = &t->owner->attachment;
    const ev_attachment *first = &t->pinned.attachment;
    const ev_qnx_usb *io = &t->owner->io, *p = &t->pinned.io;
    if (t->fault != EV_OK) return t->fault;
    if (io->retired || io->authorised != 1 || d->phone.authorised != 1)
        return EV_UNSELECTED;
    if (!d->port || !d->instance || !aoa_is_accessory(&d->phone) ||
        d->port != first->port || d->instance != first->instance ||
        d->phone.pid != first->phone.pid || d->phone.pid != s->pid ||
        d->port != s->port || d->instance != s->instance)
        return EV_WRONG_DEVICE;
    if (!s->clock || !io->urb || !io->shared || io->capacity < EV_TLS_FRAME ||
        io->urb != p->urb || io->shared != p->shared || io->capacity != p->capacity)
        return EV_INVALID;
    if (s->pipes.configuration != 1 || s->pipes.interface_number != 0 ||
        io->device != p->device || io->bulk_in != p->bulk_in ||
        io->bulk_out != p->bulk_out || io->address_in != p->address_in ||
        io->address_out != p->address_out || io->address_in != s->pipes.bulk_in ||
        io->address_out != s->pipes.bulk_out || !ev_qnx_bulk_bound(io))
        return EV_WRONG_DEVICE;
    return EV_OK;
}

static int bulk(void *ctx, uint8_t ep, uint8_t *bytes, uint16_t n, unsigned ms)
{
    transaction *t = ctx;
    ev_qnx_usb *io = &t->pinned.io;
    int count;
    size_t i;
    t->fault = check(t);
    if (t->fault != EV_OK) return -1;
    count = ev_qnx_bulk(io, ep, bytes, n, ms);
    /* Never touch DDK memory when completion is uncertain. */
    if (count < 0) {
        t->fault = EV_TRANSPORT;
        return -1;
    }
    for (i = 0; i < n; ++i) ((volatile uint8_t *)io->shared)[i] = 0;
    t->fault = io->retired || !count ? EV_TRANSPORT : check(t);
    return t->fault == EV_OK ? count : -1;
}

static int consume(void *ctx, const uint8_t *data, size_t n, uint64_t time, int timed)
{
    transaction *t = ctx;
    int accepted;
    t->fault = check(t);
    if (t->fault != EV_OK) return 0;
    accepted = t->sink(t->context, data, n, time, timed);
    t->fault = check(t);
    return t->fault == EV_OK && accepted == 1;
}

ev_result ev_qnx_video(ev_wired *s, ev_qnx_binding *b, ev_tls_client *client,
                       ev_stream_workspace *work, ev_video_sink sink, void *context)
{
    transaction t;
    ev_result result = EV_INVALID;
    /* Refuse partial as well as exact overlap. Never wipe an invalid
     * workspace alias that might still belong to the driver or owner. */
    if (work && s && overlaps(work, sizeof *work, s, sizeof *s)) work = NULL;
    if (work && b && overlaps(work, sizeof *work, b, sizeof *b)) work = NULL;
    if (work && b && b->io.shared &&
        overlaps(work, sizeof *work, b->io.shared, b->io.capacity))
        work = NULL;
    if (!s || !b || !work || !client || !sink) goto reject;
    if (s->phase != EV_NEED_PIPES || s->result != EV_OK) {
        result = EV_ORDER;
        goto reject;
    }
    if (!b->io.shared ||
        overlaps(b->io.shared, b->io.capacity, s, sizeof *s) ||
        overlaps(b->io.shared, b->io.capacity, b, sizeof *b)) goto reject;
    t.session = s;
    t.owner = b;
    t.pinned = *b;
    t.sink = sink;
    t.context = context;
    t.fault = EV_OK;
    result = check(&t);
    if (result != EV_OK) goto reject;
    result = ev_wired_exchange(s, &b->attachment, bulk, &t, work->io.rx);
    if (t.fault != EV_OK) result = t.fault;
    if (result != EV_OK) goto reject;
    /* The TLS path consumes the session and wipes the workspace itself. */
    result = ev_tls_video_exchange(s, &b->attachment, bulk, &t, client, work,
                                   consume, &t);
    b->io.retired = 1;
    if (t.fault != EV_OK) {
        result = t.fault;
        s->result = result;
    }
    return result;

reject:
    if (b) b->io.retired = 1;
    return ev_link_end(s, client, work, sizeof *work, result);
}
