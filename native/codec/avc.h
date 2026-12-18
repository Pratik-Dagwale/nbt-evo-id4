#ifndef EVOBENCH_AVC_H
#define EVOBENCH_AVC_H

#include "../output.h"
#include "../video.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ev_avc ev_avc;

/* Host samples fresh evidence and updates the guard before returning the
 * current grant and monotonic time. Return exactly 1 if verified. Called
 * immediately before decode and again before output. No re-entry. */
typedef int (*ev_avc_grant_fn)(void *ctx, ev_output_grant *grant, uint64_t *now_ms);

/* Optional software decoder for a controlled off-screen bench peer.
 * One owner, one exclusive guard, one authenticated session. Keep guard
 * and ctx alive through destroy. No acquisition or rendering at create.
 * A NULL result leaves responsibility for the guard with the host. */
ev_avc *ev_avc_create(ev_presentation *guard, ev_avc_grant_fn sample,
                      ev_output_fn render, void *ctx);

/* ev_video_sink callback. Each timed message must contain one complete
 * Annex B access unit. The first picture must be IDR. Pass SPS and PPS in
 * it, or as one untimed Annex B pair of at most 4096 bytes beforehand.
 * Only progressive 1280x720 8-bit I420 with no frame delay or reordering.
 * A return of 0 terminates the session. Do not feed arbitrary media. */
int ev_avc_sink(void *decoder, const uint8_t *data, size_t size,
                uint64_t timestamp, int timed);

/* Finish once on clean stream completion. Returns 1 only after at least
 * one frame, an empty decoder drain and successful handback. Destroy on
 * every path. An unfinished session is aborted without draining. */
int ev_avc_finish(ev_avc *decoder);
void ev_avc_destroy(ev_avc *decoder);

#ifdef __cplusplus
}
#endif
#endif
