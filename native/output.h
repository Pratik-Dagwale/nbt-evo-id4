#ifndef EVOBENCH_OUTPUT_H
#define EVOBENCH_OUTPUT_H

#include "presentation.h"
#include "viewport.h"
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The host supplies the current OEM grant on both calls. Never derive it
 * from the decoded frame. Use a unique, nonzero surface token per grant
 * and revoke the ticket on grant loss. Supply only confirmed dimensions
 * and explicitly negotiated padding as defined by ev_viewport_fit. */
typedef struct {
    uint64_t link, ticket, surface;
    uint32_t display_w, display_h;
    uint32_t coded_w, coded_h;
    int margins_agreed;
    uint32_t total_margin_w, total_margin_h;
} ev_output_grant;

typedef struct {
    ev_output_grant grant;
    uint64_t queued_ms;
} ev_output_tag;

typedef enum { EV_I420 = 1, EV_NV12 = 2 } ev_pixel_format;

typedef struct {
    const uint8_t *data;
    size_t bytes, stride;
} ev_plane;

/* Readable top-down 8-bit planes, each beginning at its first coded pixel.
 * bytes is the actual remaining allocation at data. Positive byte strides.
 * Supply Y, U, V for I420 or Y, UV, {0} for NV12. The host must pin each
 * allocation until submit returns and preserve the input's original tag
 * across decoder delays and reordering. */
typedef struct {
    ev_output_tag tag;
    ev_pixel_format format;
    uint32_t width, height;
    ev_plane planes[3];
} ev_decoded_frame;

/* Borrowed view. Each plane already starts at the visible origin.
 * source.x and source.y describe the original crop, do not apply twice.
 * bytes ends immediately after the last visible row's active pixels.
 * Read only active pixels per row, skipping any stride padding. */
typedef struct {
    uint64_t surface;
    ev_pixel_format format;
    ev_viewport viewport;
    ev_plane planes[3];
} ev_output_view;

/* Return exactly 1 on synchronous success. Never retain pointers, re-enter,
 * acquire a layer or enqueue later work here. The host must independently
 * enforce OEM priority and clear uncovered areas of its own layer. */
typedef int (*ev_output_fn)(void *context, const ev_output_view *view);

/* Single owner with presentation.h. Stamp before decoder submission,
 * submit only after decode. Pass the same monotonic host clock as the
 * guard, never the media timestamp. Both calls return 1 on success.
 * Old tickets are discarded. A failure on the live ticket returns the
 * layer through the guard. The independent watchdog remains mandatory. */
int ev_output_queue(ev_presentation *guard, const ev_output_grant *grant,
                    uint64_t now_ms, ev_output_tag *tag);
int ev_output_submit(ev_presentation *guard, const ev_output_grant *grant,
                     const ev_decoded_frame *frame, uint64_t now_ms,
                     ev_output_fn render, void *context);

#ifdef __cplusplus
}
#endif
#endif
