#ifndef EVOBENCH_QNX_VIDEO_H
#define EVOBENCH_QNX_VIDEO_H

#include "receiver.h"
#include "../tls/stream.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Optional controlled bench only. After ev_qnx_begin and ev_wired_attach,
 * choose this OR ev_qnx_version on a fresh, independently verified binding.
 * The host must guarantee exclusive ownership, DDK handle lifetimes and the
 * direction of each pipe as specified in usb_io.h. No concurrent mutation.
 * Use a dedicated usbd_alloc buffer of at least EV_TLS_FRAME bytes, a fresh
 * TLS client and a disjoint, non-stack workspace. The synchronous sink is
 * for off-screen analysis only. No physical display or vehicle interfaces.
 *
 * All exits retire the supplied binding, wired session and TLS client.
 * A valid disjoint workspace is wiped on exit. Aliased storage and DDK
 * memory with uncertain completion must be cleared by the owner once safe.
 * Destroy the client. Never retry with the same binding. A successful result
 * has the limited meaning documented by ev_tls_video_exchange. */
ev_result ev_qnx_video(ev_wired *session, ev_qnx_binding *accessory,
                       ev_tls_client *client, ev_stream_workspace *work,
                       ev_video_sink sink, void *sink_context);

#ifdef __cplusplus
}
#endif
#endif
