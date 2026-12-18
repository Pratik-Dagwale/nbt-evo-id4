#ifndef EVOBENCH_VIDEO_H
#define EVOBENCH_VIDEO_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { EV_VIDEO_MESSAGE_LIMIT = 262144 };

/* Off-screen sink, provisioned before opening the channel. Return exactly 1
 * after consuming the bytes synchronously. Do not retain the data pointer,
 * re-enter the receiver or use the callback to acquire a display. */
typedef int (*ev_video_sink)(void *ctx, const uint8_t *data, size_t size,
                             uint64_t timestamp, int timed);

typedef struct {
    uint32_t session;
    int stage, timed_slice;
} ev_video;

/* Single owner per secure session. Treat the fields as read-only. */
void ev_video_init(ev_video *v);

/* Accept one reassembled, decrypted channel 3 message including its BE16 ID.
 * control is 1 for channel open and 0 otherwise. Supply a ready sink on
 * every call, with separate message and reply buffers. Only reply_len bytes
 * are valid. The caller must protect those bytes and send them in order.
 * Return 1 to continue, 2 for an accepted stop after timed slice delivery,
 * or 0 for terminal failure. Both 0 and 2 require a new session.
 * Framing checks cannot certify H.264 correctness or decoder readiness. */
int ev_video_handle(ev_video *v, int control, const uint8_t *msg, size_t len,
                    ev_video_sink sink, void *ctx, uint8_t reply[32],
                    size_t *reply_len);

#ifdef __cplusplus
}
#endif
#endif
