#ifndef EVOBENCH_TLS_STREAM_H
#define EVOBENCH_TLS_STREAM_H

#include "handshake.h"
#include "../video.h"

#ifdef __cplusplus
extern "C" {
#endif

/* One off-screen, video-only exchange with a controlled bench peer.
 * Caller allocates this large, disjoint workspace outside the thread stack.
 * The host owns the I/O timeout and must reject any changed attachment. */
typedef struct {
    ev_tls_workspace io;
    uint8_t packet[EV_TLS_RECORD_LIMIT + EV_TLS_RECORD_OVERHEAD + 8];
    uint8_t message[EV_VIDEO_MESSAGE_LIMIT];
} ev_stream_workspace;

/* Offer one 720p test channel. A sink must be ready to accept that format
 * before entry. The sink consumes the data synchronously, never re-enters
 * the library and must have NO connection to a physical display. EV_OK
 * requires a timed coded slice, successful ACK and clean AV stop. This
 * consumes both sessions. Call ev_tls_destroy regardless of outcome. */
ev_result ev_tls_video_exchange(ev_wired *session, const ev_attachment *current,
                                ev_bulk_fn bulk, void *context, ev_tls_client *client,
                                ev_stream_workspace *work, ev_video_sink sink,
                                void *sink_context);
#ifdef __cplusplus
}
#endif
#endif
