#include "link.h"

ev_result ev_link_check(ev_link *x, unsigned *budget)
{
    ev_wired *s = x->s;
    const ev_attachment *d = x->device;
    uint64_t now;
    if (s->phase != EV_VERSION_ACCEPTED || s->result != EV_OK) return EV_ORDER;
    if (!d || d->phone.authorised != 1) return EV_UNSELECTED;
    if (!d->instance || !d->port || d->port != s->port ||
        d->instance != s->instance || d->phone.pid != s->pid ||
        !aoa_is_accessory(&d->phone)) return EV_WRONG_DEVICE;
    now = s->clock(s->clock_context);
    if (now == UINT64_MAX || now < s->last) return EV_CLOCK;
    s->last = now;
    if (now - x->start >= EV_TLS_DEADLINE_MS) return EV_TIMEOUT;
    *budget = EV_TLS_DEADLINE_MS - (unsigned)(now - x->start);
    return EV_OK;
}

/* A single unencrypted AAP control message may span several reads. Reject
 * multiplexing, AAP-level fragmentation and coalesced frames in this subset. */
static ev_result receive(ev_link *x, uint8_t *p, size_t *size)
{
    size_t used = 0, expected = 0;
    for (;;) {
        unsigned ms;
        uint16_t room = (uint16_t)(EV_TLS_FRAME - used);
        int n;
        ev_result e = ev_link_check(x, &ms);
        if (e != EV_OK) return e;
        n = x->bulk(x->context, x->s->pipes.bulk_in, p + used, room, ms);
        if (n <= 0 || n > room) return EV_TRANSPORT;
        used += (size_t)n;
        if (used < 4) continue;
        if (p[0] != 0 || p[1] != 3) return EV_FRAMING;
        expected = 4u + ((size_t)p[2] << 8) + p[3];
        if (expected < 7 || expected > EV_TLS_FRAME || used > expected)
            return EV_FRAMING;
        if (used < 6) continue;
        if (p[4] != 0 || p[5] != 3) return EV_FRAMING;
        if (used == expected) {
            *size = used - 6;
            return ev_link_check(x, &ms);
        }
    }
}

static ev_result ev_link_run(ev_link *x, ev_tls_client *client, ev_tls_workspace *work)
{
    uint8_t *tx = work->tx;
    const ev_version *reply = &x->s->version;
    size_t input = 0, output = 0;
    unsigned frames = 0, ms;
    ev_result e = ev_link_check(x, &ms);
    if (e != EV_OK) return e;
    /* A 1.6 offer can receive a 1.7 match. Keep the bench restricted to
     * these two bare replies until extension semantics are implemented. */
    if (reply->status) return EV_VERSION_REFUSED;
    if (reply->major != 1 || (reply->minor != 6 && reply->minor != 7))
        return EV_UNSUPPORTED;
    if (reply->extension_size) return EV_VERSION_EXTENSION;
    for (;;) {
        int done = ev_tls_step(client, input ? work->rx + 6 : NULL, input,
                               tx + 6, EV_TLS_FRAME - 6, &output);
        if (done < 0 || (!frames && (done || !output))) return EV_TLS_ERROR;
        e = ev_link_check(x, &ms);
        if (e != EV_OK) return e;
        if (output) {
            uint16_t count = (uint16_t)(output + 6);
            tx[0] = 0;
            tx[1] = 3;
            tx[2] = (uint8_t)((output + 2) >> 8);
            tx[3] = (uint8_t)(output + 2);
            tx[4] = 0;
            tx[5] = 3;
            if (x->bulk(x->context, x->s->pipes.bulk_out, tx, count, ms) != count)
                return EV_TRANSPORT;
            e = ev_link_check(x, &ms);
            if (e != EV_OK) return e;
        }
        if (done) return EV_OK;
        if (++frames > EV_TLS_MAX_FRAMES) return EV_FRAMING;
        e = receive(x, work->rx, &input);
        if (e != EV_OK) return e;
    }
}

ev_result ev_link_handshake(ev_link *x, ev_tls_client *client, ev_tls_workspace *work)
{
    if (!x || !x->s) return EV_INVALID;
    if (x->s->phase != EV_VERSION_ACCEPTED) return EV_ORDER;
    if (!x->s->clock || !client || !x->bulk || !work) return EV_INVALID;
    x->start = x->s->last;
    return ev_link_run(x,client,work);
}

ev_result ev_link_end(ev_wired *s, ev_tls_client *client, void *work,
                      size_t size, ev_result result)
{
    if (work) {
        size_t i;
        volatile uint8_t *p = (volatile uint8_t *)work;
        for (i = 0; i < size; ++i) p[i] = 0;
    }
    ev_tls_retire(client);
    if (s) {
        ev_wired_stop(s);
        s->result = result;
    }
    return result;
}

ev_result ev_tls_exchange(ev_wired *s, const ev_attachment *current,
                          ev_bulk_fn bulk, void *context, ev_tls_client *client,
                          ev_tls_workspace *work)
{
    ev_link x = {s,current,bulk,context,0};
    ev_result r = ev_link_handshake(&x,client,work);
    return ev_link_end(s,client,work,sizeof *work,r);
}
