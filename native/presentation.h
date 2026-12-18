#ifndef EVO_PRESENTATION_H
#define EVO_PRESENTATION_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Every bit is affirmative evidence from the platform, never a default.
 * Omit the bit on uncertainty. Reverse and camera are independent. */
enum {
    EV_LINK_LIVE        = 1u << 0,
    EV_SESSION_READY    = 1u << 1, /* authenticated AA service, beyond TLS */
    EV_DISPLAY_GRANTED  = 1u << 2, /* revocable, OEM-controlled layer */
    EV_CAMERA_CLEAR     = 1u << 3,
    EV_REVERSE_CLEAR    = 1u << 4,
    EV_PARKING_CLEAR    = 1u << 5,
    EV_WARNINGS_CLEAR   = 1u << 6,
    EV_CALL_CLEAR       = 1u << 7,
    EV_CONTROLS_GRANTED = 1u << 8,
    EV_AUDIO_GRANTED    = 1u << 9,
    EV_VIDEO_READY      = 1u << 10,
    EV_ALL_CLEAR        = (1u << 11) - 1u,
    EV_FRESH_MS         = 100 /* bench limit only */
};

typedef struct {
    uint64_t link;       /* unique nonzero handle per projection session */
    uint64_t sampled_ms; /* time of oldest signal in the set */
    unsigned confirmed;
    int select;          /* local button level, 0 or 1 */
} ev_evidence;

/* Must synchronously hide, flush queued frames and release input and
 * audio. Return 1 only after all resources are back under OEM control.
 * Never re-enter. The OEM layer must independently enforce pre-emption. */
typedef int (*ev_release_fn)(void *context);

typedef struct {
    ev_release_fn release;
    void *context;
    uint64_t link, sampled_ms, last_ms, generation, earliest_ms;
    int ready, active, fault;
} ev_presentation;

/* Single owner. Initialise once per host lifetime before any presentation.
 * Acquire no resources until a new ticket is issued. A nonzero ticket
 * identifies one activation. Tag work when it enters the queue. */
void ev_present_init(ev_presentation *p, ev_release_fn release, void *context);
uint64_t ev_present_update(ev_presentation *p, const ev_evidence *input, uint64_t now_ms);

/* Check before EVERY presentation, control dispatch or audio operation.
 * The host must also tick the watchdog while idle and deliver OEM events
 * immediately. Missing or stale state cancels the activation. */
int ev_present_allowed(ev_presentation *p, uint64_t ticket, uint64_t now_ms);
void ev_present_tick(ev_presentation *p, uint64_t now_ms);
void ev_present_stop(ev_presentation *p, uint64_t now_ms);

#ifdef __cplusplus
}
#endif
#endif
