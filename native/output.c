#include "output.h"

static int give_back(ev_presentation *guard, uint64_t now)
{
    ev_present_stop(guard, now);
    return 0;
}

static int current(ev_presentation *guard, const ev_output_grant *grant,
                   uint64_t now, ev_viewport *viewport)
{
    if (!ev_present_allowed(guard, grant ? grant->ticket : 0, now)) {
        if (guard && guard->active) return give_back(guard, now);
        return 0;
    }
    if (!grant || !grant->surface || !grant->link || grant->link != guard->link ||
        !ev_viewport_fit(grant->coded_w, grant->coded_h, grant->margins_agreed,
                         grant->total_margin_w, grant->total_margin_h,
                         grant->display_w, grant->display_h, viewport))
        return give_back(guard, now);
    return 1;
}

static int same_grant(const ev_output_grant *a, const ev_output_grant *b)
{
    return a->link == b->link && a->ticket == b->ticket &&
           a->surface == b->surface && a->display_w == b->display_w &&
           a->display_h == b->display_h && a->coded_w == b->coded_w &&
           a->coded_h == b->coded_h && a->margins_agreed == b->margins_agreed &&
           a->total_margin_w == b->total_margin_w &&
           a->total_margin_h == b->total_margin_h;
}

int ev_output_queue(ev_presentation *guard, const ev_output_grant *grant,
                    uint64_t now, ev_output_tag *tag)
{
    const ev_output_tag empty = {0};
    ev_viewport viewport;
    if (!tag) return give_back(guard, now);
    *tag = empty;
    if (!current(guard, grant, now, &viewport)) return 0;
    tag->grant = *grant;
    tag->queued_ms = now;
    return 1;
}

/* Dimensions and crop have already passed ev_viewport_fit. Luma is one
 * byte per pixel. Each 2x2 group has one byte per planar chroma component
 * or one interleaved UV pair. A final row needs no trailing padding. */
static int crop(const ev_decoded_frame *frame, ev_output_view *view, unsigned i)
{
    const ev_plane *plane = &frame->planes[i];
    const ev_video_rect *src = &view->viewport.source;
    size_t dx = i && frame->format == EV_I420 ? 2u : 1u;
    size_t dy = i ? 2u : 1u;
    size_t row = frame->width / dx;
    size_t rows = frame->height / dy;
    size_t offset;
    if (!plane->data || plane->stride < row || plane->bytes < row ||
        plane->bytes > PTRDIFF_MAX ||
        rows - 1 > (plane->bytes - row) / plane->stride)
        return 0;
#ifdef UINTPTR_MAX
    if (plane->bytes - 1 > UINTPTR_MAX - (uintptr_t)plane->data) return 0;
#endif
    /* The complete coded extent fits. Every aligned subrectangle lies
     * inside it, so neither the offset nor the span can overflow. */
    offset = (src->y / dy) * plane->stride + src->x / dx;
    view->planes[i].data = plane->data + offset;
    view->planes[i].stride = plane->stride;
    view->planes[i].bytes = (src->height / dy - 1) * plane->stride + src->width / dx;
    return 1;
}

int ev_output_submit(ev_presentation *guard, const ev_output_grant *grant,
                     const ev_decoded_frame *frame, uint64_t now,
                     ev_output_fn render, void *context)
{
    ev_output_view view = {0};
    unsigned i, count;
    if (!current(guard, grant, now, &view.viewport)) return 0;
    /* A late decoder completion from a revoked activation cannot present
     * and must not tear down a newer activation. Never inspect its planes. */
    if (frame && frame->tag.grant.ticket && frame->tag.grant.ticket != grant->ticket)
        return 0;
    if (!render || !frame || !same_grant(grant, &frame->tag.grant) ||
        frame->tag.queued_ms < guard->earliest_ms || now < frame->tag.queued_ms ||
        now - frame->tag.queued_ms >= EV_FRESH_MS ||
        frame->width != grant->coded_w || frame->height != grant->coded_h)
        return give_back(guard, now);

    if (frame->format == EV_I420) count = 3;
    else if (frame->format == EV_NV12 && !frame->planes[2].data &&
             !frame->planes[2].bytes && !frame->planes[2].stride) count = 2;
    else return give_back(guard, now);

    view.surface = grant->surface;
    view.format = frame->format;
    for (i = 0; i < count; ++i)
        if (!crop(frame, &view, i)) return give_back(guard, now);
    if (render(context, &view) != 1) return give_back(guard, now);
    return 1;
}
