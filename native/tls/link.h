#ifndef EVOBENCH_TLS_LINK_H
#define EVOBENCH_TLS_LINK_H

#include "handshake.h"

/* Private transport shared by both bounded bench exchanges. */
typedef struct {
    ev_wired *s;
    const ev_attachment *device;
    ev_bulk_fn bulk;
    void *context;
    uint64_t start;
} ev_link;

ev_result ev_link_check(ev_link *x, unsigned *budget);
ev_result ev_link_handshake(ev_link *x, ev_tls_client *client, ev_tls_workspace *work);
ev_result ev_link_end(ev_wired *s, ev_tls_client *client, void *work,
                      size_t size, ev_result result);
void ev_tls_retire(ev_tls_client *client);
#endif
