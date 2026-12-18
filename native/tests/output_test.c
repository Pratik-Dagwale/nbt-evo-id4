#include "../output.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Offline only. Evidence, callback and layer tokens are test doubles. */
static uint8_t storage[(1920 + 64) * 1080 * 3 / 2];

typedef struct {
    ev_presentation guard;
    ev_output_grant grant;
    ev_decoded_frame frame;
    int renders, releases, result, fail_release;
    FILE *sink;
    size_t bytes_read;
    uint32_t sum;
} fixture;

static int release(void *ctx)
{
    fixture *f = ctx;
    assert(!f->guard.active);
    ++f->releases;
    return !f->fail_release;
}

static uint64_t sample(fixture *f, uint64_t now, unsigned flags, int select)
{
    ev_evidence e = {f->grant.link, now, flags, select};
    return ev_present_update(&f->guard, &e, now);
}

static void activate(fixture *f, uint64_t now)
{
    assert(!sample(f, now, EV_ALL_CLEAR, 0));
    f->grant.ticket = sample(f, now + 1, EV_ALL_CLEAR, 1);
    assert(f->grant.ticket);
    assert(ev_output_queue(&f->guard, &f->grant, now + 2, &f->frame.tag));
}

static void prepare(fixture *f, ev_pixel_format format, uint32_t w, uint32_t h,
                    uint32_t pad_x, uint32_t pad_y, size_t extra)
{
    const fixture empty = {0};
    size_t stride = w + extra;
    size_t y = stride * h;
    size_t c = y / 4;
    assert(y + 2 * c <= sizeof storage);
    *f = empty;
    f->result = 1;
    f->grant = (ev_output_grant){77, 0, 12, 1280, 480, w, h,
                                 pad_x || pad_y, pad_x, pad_y};
    ev_present_init(&f->guard, release, f);
    activate(f, 10);
    f->frame.width = w;
    f->frame.height = h;
    f->frame.format = format;
    /* Report exactly the bytes needed, without final row padding. */
    f->frame.planes[0] = (ev_plane){storage, y - extra, stride};
    if (format == EV_I420) {
        f->frame.planes[1] = (ev_plane){storage + y, c - extra / 2, stride / 2};
        f->frame.planes[2] = (ev_plane){storage + y + c, c - extra / 2, stride / 2};
    } else {
        f->frame.planes[1] = (ev_plane){storage + y, 2 * c - extra, stride};
    }
}

static int consume(void *ctx, const ev_output_view *v)
{
    fixture *f = ctx;
    ev_video_rect s = v->viewport.source;
    ev_video_rect d = v->viewport.destination;
    unsigned i;
    ++f->renders;
    assert(f->guard.active && v->surface == f->grant.surface);
    assert(v->format == f->frame.format);
    assert(2 * s.x == f->grant.total_margin_w && 2 * s.y == f->grant.total_margin_h);
    assert(2 * s.x + s.width == f->frame.width && 2 * s.y + s.height == f->frame.height);
    assert(d.x + d.width <= 1280 && d.y + d.height <= 480);
    if (s.width == 1280 && s.height == 480)
        assert(!d.x && !d.y && d.width == 1280 && d.height == 480);
    if (s.width == 1280 && s.height == 720)
        assert(d.x == 214 && !d.y && d.width == 852 && d.height == 480);
    for (i = 0; i < 3; ++i) {
        const ev_plane *a = &f->frame.planes[i], *b = &v->planes[i];
        size_t step = i == 0 ? 1 : 2;
        size_t channels = i && v->format == EV_NV12 ? 2 : 1;
        size_t start = (s.y / step) * a->stride + (s.x / step) * channels;
        size_t width = (s.width / step) * channels;
        size_t height = s.height / step;
        size_t x, y;
        if (i == 2 && v->format == EV_NV12) {
            assert(!b->data && !b->bytes && !b->stride);
            continue;
        }
        assert(b->data == a->data + start && b->stride == a->stride);
        assert(b->bytes == (height - 1) * a->stride + width);
        assert(start + b->bytes <= a->bytes);
        for (y = 0; y < height; ++y) {
            const uint8_t *row = b->data + y * b->stride;
            if (f->sink && fwrite(row, 1, width, f->sink) != width) return 0;
            for (x = 0; x < width; ++x) f->sum += row[x];
        }
        f->bytes_read += width * height;
    }
    return f->result;
}

static int submit(fixture *f, uint64_t now)
{
    return ev_output_submit(&f->guard, &f->grant, &f->frame, now, consume, f);
}

static void accept(ev_pixel_format format, uint32_t w, uint32_t h,
                   uint32_t pad_x, uint32_t pad_y, size_t extra)
{
    fixture f;
    prepare(&f, format, w, h, pad_x, pad_y, extra);
    assert(submit(&f, 13));
    assert(f.renders == 1 && !f.releases);
    assert(f.bytes_read == (w - pad_x) * (h - pad_y) * 3 / 2);
    assert(f.sum == f.bytes_read * 37);
    ev_present_stop(&f.guard, 14);
    assert(f.releases == 1);
}

static void start(fixture *f)
{
    prepare(f, EV_I420, 1280, 720, 0, 240, 32);
}

static void reject(fixture *f)
{
    assert(!submit(f, 13));
    assert(!f->renders && f->releases == 1 && !f->guard.active);
}

static void malformed(void)
{
    fixture f;
    unsigned i;
    for (i = 0; i < 3; ++i) {
        start(&f); f.frame.planes[i].data = NULL; reject(&f);
        start(&f); f.frame.planes[i].bytes--; reject(&f);
        start(&f); f.frame.planes[i].stride = 0; reject(&f);
        start(&f); f.frame.planes[i].stride = i ? 639 : 1279; reject(&f);
        start(&f); f.frame.planes[i].stride = SIZE_MAX; reject(&f);
        start(&f); f.frame.planes[i].bytes = SIZE_MAX; reject(&f);
    }
    prepare(&f, EV_NV12, 1280, 720, 0, 240, 0);
    f.frame.planes[1].stride = 640; reject(&f);
    prepare(&f, EV_NV12, 1280, 720, 0, 240, 0);
    f.frame.planes[1].bytes--; reject(&f);
    prepare(&f, EV_NV12, 1280, 720, 0, 240, 0);
    f.frame.planes[2].data = storage; reject(&f);
    start(&f); f.frame.format = (ev_pixel_format)77; reject(&f);
    start(&f); f.frame.width = UINT32_MAX; reject(&f);
    start(&f); f.frame.height = 0; reject(&f);
    start(&f); f.grant.link++; reject(&f);
    start(&f); f.frame.tag.grant.link++; reject(&f);
    start(&f); f.frame.tag.grant.ticket = 0; reject(&f);
    start(&f); f.grant.surface = 0; reject(&f);
    start(&f); f.grant.surface++; reject(&f);
    start(&f); f.grant.display_w = 0; reject(&f);
    start(&f); f.grant.display_h = 720; reject(&f);
    start(&f); f.grant.total_margin_h = 0; reject(&f);
    start(&f); f.frame.tag.queued_ms = 14; reject(&f);
    start(&f); f.grant.margins_agreed = 0;
    assert(!ev_output_queue(&f.guard, &f.grant, 13, &f.frame.tag));
    assert(!f.frame.tag.grant.ticket && !f.frame.tag.queued_ms && f.releases == 1);
    start(&f);
    assert(!ev_output_submit(&f.guard, NULL, &f.frame, 13, consume, &f));
    assert(!f.renders && f.releases == 1);
    start(&f);
    assert(!ev_output_submit(&f.guard, &f.grant, NULL, 13, consume, &f));
    assert(!f.renders && f.releases == 1);
    start(&f);
    assert(!ev_output_submit(&f.guard, &f.grant, &f.frame, 13, NULL, &f));
    assert(!f.renders && f.releases == 1);
}

static void interruptions(void)
{
    fixture f;
    ev_decoded_frame old;
    unsigned bit;
    for (bit = 1; bit <= EV_ALL_CLEAR; bit <<= 1) {
        start(&f);
        old = f.frame;
        assert(!sample(&f, 13, EV_ALL_CLEAR & ~bit, 0));
        assert(!submit(&f, 14) && !f.renders && f.releases == 1);
        activate(&f, 15);
        assert(!ev_output_submit(&f.guard, &f.grant, &old, 18, consume, &f));
        assert(!f.renders && f.releases == 1 && submit(&f, 19));
        ev_present_stop(&f.guard, 20);
        assert(f.releases == 2);
    }
    start(&f);
    old = f.frame;
    ++f.grant.link;
    assert(!sample(&f, 13, EV_ALL_CLEAR, 0));
    activate(&f, 14);
    assert(!ev_output_submit(&f.guard, &f.grant, &old, 17, consume, &f));
    assert(!f.renders && f.releases == 1 && submit(&f, 18));
    ev_present_stop(&f.guard, 19);
    start(&f);
    assert(!submit(&f, 11 + EV_FRESH_MS) && f.releases == 1 && !f.renders);
    start(&f);
    assert(sample(&f, 60, EV_ALL_CLEAR, 0) == f.grant.ticket);
    assert(!submit(&f, 12 + EV_FRESH_MS) && f.releases == 1 && !f.renders);
    start(&f);
    assert(!submit(&f, 11) && f.guard.fault && f.releases == 1 && !f.renders);
    start(&f);
    assert(!submit(&f, UINT64_MAX) && f.guard.fault && !f.renders);
    start(&f); f.result = 0;
    assert(!submit(&f, 13) && f.renders == 1 && f.releases == 1);
    assert(!submit(&f, 14) && f.renders == 1 && f.releases == 1);
    start(&f); f.result = 2; f.fail_release = 1;
    assert(!submit(&f, 13) && f.renders == 1 && f.releases == 1 && f.guard.fault);
}

/* Optional raw-frame exercise. Compare --frames output with an independent
 * crop. The wide layout and all grants here are test assumptions. */
static int read_i420(const char *path, const char *output)
{
    fixture f;
    const size_t n = 1280 * 720 * 3 / 2;
    unsigned i, count = output ? 30 : 1;
    FILE *file = fopen(path, "rb");
    int valid = 0;
    if (!file) return 1;
    prepare(&f, EV_I420, 1280, 720, 0, 240, 0);
    if (fseek(file, 0, SEEK_END) || ftell(file) != (long)(n * count) ||
        fseek(file, 0, SEEK_SET)) goto done;
    if (output) {
        if (!strcmp(path, output)) goto done;
        f.sink = fopen(output, "wb");
        if (!f.sink) goto done;
    }
    for (i = 0; i < count; ++i) {
        uint64_t now = 12 + i * 33;
        if (i && (sample(&f, now, EV_ALL_CLEAR, 0) != f.grant.ticket ||
                  !ev_output_queue(&f.guard, &f.grant, now, &f.frame.tag))) goto done;
        if (fread(storage, 1, n, file) != n || !submit(&f, now + 1)) goto done;
    }
    valid = fgetc(file) == EOF && !ferror(file) &&
            f.bytes_read == count * 1280 * 480 * 3 / 2;
done:
    ev_present_stop(&f.guard, 12 + count * 33);
    if (f.sink && fclose(f.sink)) valid = 0;
    if (fclose(file) || !valid) return 1;
    printf("Consumed %u I420 frame(s) off-screen with a centred 1280x480 view.\n", count);
    return 0;
}

int main(int argc, char **argv)
{
    ev_pixel_format formats[] = {EV_I420, EV_NV12};
    size_t i;
    if (argc == 3 && !strcmp(argv[1], "--i420")) return read_i420(argv[2], NULL);
    if (argc == 4 && !strcmp(argv[1], "--frames")) return read_i420(argv[2], argv[3]);
    if (argc != 1) return 1;
    memset(storage, 37, sizeof storage);
    for (i = 0; i < 2; ++i) {
        accept(formats[i], 1280, 720, 0, 240, 0);
        accept(formats[i], 1280, 720, 0, 0, 32);
        accept(formats[i], 800, 480, 80, 40, 64);
        accept(formats[i], 1920, 1080, 0, 0, 64);
    }
    malformed();
    interruptions();
    puts("Off-screen I420 and NV12 frame bounds, grants and interruption tests passed.");
    return 0;
}
