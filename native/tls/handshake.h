#ifndef EVOBENCH_HANDSHAKE_H
#define EVOBENCH_HANDSHAKE_H

#include "../wired.h"
#include "client.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { EV_TLS_FRAME = 16384, EV_TLS_DEADLINE_MS = 5000, EV_TLS_MAX_FRAMES = 64 };

typedef struct {
    uint8_t rx[EV_TLS_FRAME], tx[EV_TLS_FRAME];
} ev_tls_workspace;

/* One controlled bench exchange over a synchronous transport. Call only
 * immediately after ev_wired_exchange, on the same selected attachment.
 * The owner must keep the device binding current and reject a different
 * connection inside each callback. No re-entry. Supply disjoint storage.
 * This consumes the wired session even on failure. Always destroy the
 * client afterwards. EV_OK is TLS completion with the bench server ONLY.
 * No AUTH_COMPLETE, service access, projection rights or vehicle I/O. */
ev_result ev_tls_exchange(ev_wired *session, const ev_attachment *current,
                          ev_bulk_fn bulk, void *context, ev_tls_client *client,
                          ev_tls_workspace *work);

#ifdef __cplusplus
}
#endif
#endif
