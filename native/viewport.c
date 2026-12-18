#include "viewport.h"

static uint32_t even(uint32_t value)
{
    return value - value % 2;
}

int ev_viewport_fit(uint32_t coded_w, uint32_t coded_h, int margins_agreed,
                    uint32_t total_margin_w, uint32_t total_margin_h,
                    uint32_t display_w, uint32_t display_h, ev_viewport *out)
{
    const ev_viewport empty = {0};
    uint32_t w, h, dw, dh;
    if (!out) return 0;
    *out = empty;
    if (!((coded_w == 800 && coded_h == 480) ||
          (coded_w == 1280 && coded_h == 720) ||
          (coded_w == 1920 && coded_h == 1080))) return 0;
    if (margins_agreed != 0 && margins_agreed != 1) return 0;
    if (!margins_agreed && (total_margin_w || total_margin_h)) return 0;
    if (total_margin_w >= coded_w || total_margin_h >= coded_h ||
        total_margin_w % 4 || total_margin_h % 4) return 0;
    if (!display_w || !display_h || display_w > 4096 || display_h > 4096 ||
        display_w % 2 || display_h % 2) return 0;

    /* Products are bounded by 4096 * 1920 after the checks above. */
    w = coded_w - total_margin_w;
    h = coded_h - total_margin_h;
    dw = display_w;
    dh = display_h;
    if (dw * h > dh * w) dw = even(dh * w / h);
    else dh = even(dw * h / w);
    if (!dw || !dh) return 0;
    out->source = (ev_video_rect){total_margin_w / 2, total_margin_h / 2, w, h};
    out->destination = (ev_video_rect){even((display_w - dw) / 2),
                                      even((display_h - dh) / 2), dw, dh};
    return 1;
}
