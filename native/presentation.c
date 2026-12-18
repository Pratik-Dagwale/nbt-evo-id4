#include "presentation.h"

void ev_present_init(ev_presentation *p, ev_release_fn release, void *context)
{
    const ev_presentation zero = {0};
    if (!p) return;
    *p = zero;
    p->release = release;
    p->context = context;
    p->fault = !release;
}

static void revoke(ev_presentation *p)
{
    int held;
    if (!p) return;
    held = p->active;
    p->active = p->ready = 0;
    p->link = 0;
    if (p->last_ms != UINT64_MAX) p->earliest_ms = p->last_ms + 1;
    if (held && (!p->release || p->release(p->context) != 1))
        p->fault = 1;
}

void ev_present_tick(ev_presentation *p, uint64_t now)
{
    if (!p) return;
    if (!p->release || now == UINT64_MAX || now < p->last_ms) p->fault = 1;
    p->last_ms = now;
    if (p->fault || (p->link && (now < p->sampled_ms ||
        now - p->sampled_ms >= EV_FRESH_MS)))
        revoke(p);
}

void ev_present_stop(ev_presentation *p, uint64_t now)
{
    ev_present_tick(p, now);
    revoke(p);
}

uint64_t ev_present_update(ev_presentation *p, const ev_evidence *e, uint64_t now)
{
    if (!p) return 0;
    /* A fresh update arriving after a gap cannot keep the old lease. */
    ev_present_tick(p, now);
    if (p->fault || !e || !e->link || e->sampled_ms > now ||
        e->sampled_ms < p->earliest_ms ||
        now - e->sampled_ms >= EV_FRESH_MS || e->sampled_ms < p->sampled_ms ||
        e->confirmed != EV_ALL_CLEAR || (e->select != 0 && e->select != 1)) {
        revoke(p);
        /* Ignore delayed evidence from before this interruption. */
        p->sampled_ms = now;
        return 0;
    }
    if (p->link && p->link != e->link) {
        revoke(p);
        p->sampled_ms = now;
        return 0;
    }
    p->link = e->link;
    if (!p->active) {
        /* Require a release and new press after a known clear state.
         * Holding the button during reverse can never cause a restart. */
        if (!e->select) p->ready = 1;
        else if (p->ready) {
            if (e->sampled_ms == p->sampled_ms) {
                /* A replay cannot be the next independent button edge. */
                revoke(p);
                return 0;
            }
            if (p->generation == UINT64_MAX) {
                p->fault = 1;
                revoke(p);
                return 0;
            }
            ++p->generation;
            p->active = 1;
            p->ready = 0;
        }
    }
    p->sampled_ms = e->sampled_ms;
    return p->active ? p->generation : 0;
}

int ev_present_allowed(ev_presentation *p, uint64_t ticket, uint64_t now)
{
    ev_present_tick(p, now);
    return p && p->active && ticket && ticket == p->generation;
}
