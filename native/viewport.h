#ifndef EVOBENCH_VIEWPORT_H
#define EVOBENCH_VIEWPORT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t x, y, width, height;
} ev_video_rect;

typedef struct {
    ev_video_rect source, destination;
} ev_viewport;

/* Fit a negotiated video frame into a confirmed drawable surface. Supply
 * total symmetric padding in pixels, zero if no margins were agreed.
 * Both rectangles are aligned for 4:2:0. The scaled axis rounds down by
 * less than two pixels and centring can differ by one pixel. A renderer
 * must clear any uncovered area of its own layer. No display I/O here.
 * Returns 1 on success or 0 with the output cleared on invalid input. */
int ev_viewport_fit(uint32_t coded_w, uint32_t coded_h, int margins_agreed,
                    uint32_t total_margin_w, uint32_t total_margin_h,
                    uint32_t display_w, uint32_t display_h, ev_viewport *out);

#ifdef __cplusplus
}
#endif
#endif
