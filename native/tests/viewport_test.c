#include "../viewport.h"
#include <assert.h>
#include <stdio.h>

static void check(ev_video_rect r, uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
    assert(r.x == x && r.y == y && r.width == w && r.height == h);
}

static void reject(uint32_t w, uint32_t h, int agreed, uint32_t mw, uint32_t mh,
                   uint32_t dw, uint32_t dh)
{
    ev_viewport v = {{2, 2, 4, 4}, {2, 2, 4, 4}};
    assert(!ev_viewport_fit(w, h, agreed, mw, mh, dw, dh, &v));
    check(v.source, 0, 0, 0, 0);
    check(v.destination, 0, 0, 0, 0);
}

int main(void)
{
    ev_viewport v;
    uint32_t w, h;
    /* Candidate wide display. Only agreed padding may be removed. */
    assert(ev_viewport_fit(1280, 720, 1, 0, 240, 1280, 480, &v));
    check(v.source, 0, 120, 1280, 480);
    check(v.destination, 0, 0, 1280, 480);
    assert(ev_viewport_fit(1280, 720, 0, 0, 0, 1280, 480, &v));
    check(v.source, 0, 0, 1280, 720);
    check(v.destination, 214, 0, 852, 480);
    assert(ev_viewport_fit(800, 480, 1, 80, 0, 600, 600, &v));
    check(v.source, 40, 0, 720, 480);
    check(v.destination, 0, 100, 600, 400);
    assert(ev_viewport_fit(1920, 1080, 0, 0, 0, 4096, 4096, &v));
    check(v.destination, 0, 896, 4096, 2304);

    assert(!ev_viewport_fit(800, 480, 0, 0, 0, 800, 480, NULL));
    reject(1280, 480, 0, 0, 0, 1280, 480);
    reject(1280, 720, 0, 0, 240, 1280, 480);
    reject(1280, 720, 2, 0, 240, 1280, 480);
    reject(1280, 720, 1, 2, 0, 1280, 480);
    reject(1280, 720, 1, 0, 239, 1280, 480);
    reject(1280, 720, 1, 0, 720, 1280, 480);
    reject(1280, 720, 1, UINT32_MAX, 0, 1280, 480);
    reject(1280, 720, 0, 0, 0, 1280, 0);
    reject(1280, 720, 0, 0, 0, 1279, 480);
    reject(1280, 720, 0, 0, 0, 1280, UINT32_MAX);
    reject(1280, 720, 0, 0, 0, 4098, 480);
    reject(1280, 720, 0, 0, 0, 2, 480);

    /* Exercise every symmetric chroma-aligned crop on the 720p stream. */
    for (w = 4; w <= 1280; w += 4) {
        for (h = 4; h <= 720; h += 4) {
            ev_video_rect d;
            assert(ev_viewport_fit(1280, 720, 1, 1280-w, 720-h, 1280, 480, &v));
            check(v.source, (1280-w)/2, (720-h)/2, w, h);
            d = v.destination;
            assert(d.width && d.height && !(d.x%2 || d.y%2 || d.width%2 || d.height%2));
            assert(1280 - 2*d.x - d.width <= 2 && 480 - 2*d.y - d.height <= 2);
            if (1280*h > 480*w) {
                assert(d.height == 480 && 480*w - d.width*h < 2*h);
            } else {
                assert(d.width == 1280 && 1280*h - d.height*w < 2*w);
            }
        }
    }
    puts("Viewport tests passed including 57600 aligned margin combinations.");
    return 0;
}
