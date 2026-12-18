#include "receiver.h"
#include <time.h>

static uint64_t milliseconds(void *unused)
{
    struct timespec t;
    (void)unused;
    if (clock_gettime(CLOCK_MONOTONIC, &t) || t.tv_sec < 0 || t.tv_nsec < 0 ||
        t.tv_nsec >= 1000000000L) return UINT64_MAX;
    return (uint64_t)t.tv_sec * 1000u + (uint64_t)t.tv_nsec / 1000000u;
}

static ev_result reject(ev_wired *s, ev_qnx_binding *b, ev_result reason)
{
    if (s) {
        ev_wired_stop(s);
        s->result = reason;
    }
    if (b) b->io.retired = 1;
    return reason;
}

ev_result ev_qnx_begin(ev_wired *s, ev_qnx_binding *b)
{
    ev_result result;
    if (!s || !b || b->io.capacity < 32) return reject(s, b, EV_INVALID);
    if (b->io.authorised != 1 || b->io.retired)
        return reject(s, b, EV_UNSELECTED);
    result = ev_wired_begin(s, &b->attachment, ev_qnx_control, &b->io,
                            milliseconds, NULL);
    b->io.retired = 1;
    return result;
}

ev_result ev_qnx_version(ev_wired *s, ev_qnx_binding *b,
                         uint8_t scratch[EV_MAX_RESPONSE])
{
    ev_result result;
    if (!s || !b || !scratch) return reject(s, b, EV_INVALID);
    if (s->phase != EV_NEED_PIPES) return reject(s, b, EV_ORDER);
    if (b->io.authorised != 1 || b->io.retired)
        return reject(s, b, EV_UNSELECTED);
    /* Refuse to send even the first request unless there is room for a
     * full reply. Never assume that the USB OUT address is 1. */
    if (b->io.capacity < EV_MAX_RESPONSE || b->io.shared == scratch)
        return reject(s, b, EV_INVALID);
    if (b->io.address_in != s->pipes.bulk_in ||
        b->io.address_out != s->pipes.bulk_out)
        return reject(s, b, EV_WRONG_DEVICE);
    result = ev_wired_exchange(s, &b->attachment, ev_qnx_bulk, &b->io, scratch);
    b->io.retired = 1;
    return result;
}
