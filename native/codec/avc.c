#include "avc.h"

#include <errno.h>
#include <libavcodec/avcodec.h>
#include <libavutil/buffer.h>
#include <libavutil/error.h>
#include <libavutil/frame.h>
#include <stdlib.h>
#include <string.h>

enum { WIDTH = 1280, HEIGHT = 720, CONFIG_LIMIT = 4096 };

struct ev_avc {
    AVCodecContext *codec;
    AVPacket *packet;
    AVFrame *frame, *extra;
    ev_presentation *guard;
    ev_avc_grant_fn sample;
    ev_output_fn render;
    void *ctx;
    uint64_t link, ticket, surface, last_stamp;
    int64_t token;
    int ended;
    size_t config_size;
    uint8_t config[CONFIG_LIMIT];
};

/* Do not select hardware-backed surfaces or request format conversion. */
static enum AVPixelFormat choose_i420(AVCodecContext *codec,
                                      const enum AVPixelFormat *formats)
{
    (void)codec;
    while (*formats != AV_PIX_FMT_NONE && *formats != AV_PIX_FMT_YUV420P)
        ++formats;
    return *formats;
}

static int handback(ev_avc *d)
{
    ev_presentation *g = d->guard;
    d->ended = 1;
    /* A late decoder must never cancel a subsequent activation. */
    if (d->ticket && (d->ticket != g->generation || d->link != g->link ||
                      !g->active)) return 0;
    ev_present_stop(g, g->last_ms);
    return !g->fault;
}

static void dispose(ev_avc *d)
{
    av_packet_free(&d->packet);
    av_frame_free(&d->frame);
    av_frame_free(&d->extra);
    avcodec_free_context(&d->codec);
    free(d);
}

ev_avc *ev_avc_create(ev_presentation *guard, ev_avc_grant_fn sample,
                      ev_output_fn render, void *ctx)
{
    const AVCodec *codec;
    ev_avc *d;
    if (!guard || !guard->release || guard->fault || !sample || !render) return NULL;
    codec = avcodec_find_decoder_by_name("h264");
    if (!codec || codec->id != AV_CODEC_ID_H264) return NULL;
    d = calloc(1, sizeof *d);
    if (!d) return NULL;
    d->guard = guard;
    d->sample = sample;
    d->render = render;
    d->ctx = ctx;
    if (guard->active) {
        d->ticket = guard->generation;
        d->link = guard->link;
    }
    d->codec = avcodec_alloc_context3(codec);
    d->packet = av_packet_alloc();
    d->frame = av_frame_alloc();
    d->extra = av_frame_alloc();
    if (!d->codec || !d->packet || !d->frame || !d->extra) goto fail;
    d->codec->thread_count = 1;
    d->codec->thread_type = 0;
    d->codec->max_pixels = WIDTH * HEIGHT;
    d->codec->apply_cropping = 0;
    d->codec->get_format = choose_i420;
    d->codec->err_recognition = AV_EF_EXPLODE | AV_EF_BITSTREAM | AV_EF_BUFFER;
    d->codec->pkt_timebase = (AVRational){1, 30};
    if (avcodec_open2(d->codec, codec, NULL) < 0) goto fail;
    return d;
fail:
    dispose(d);
    return NULL;
}

/* ev_video_handle checks Annex B framing. Narrow the bench subset further
 * to a single progressive picture per packet. For the supported raster
 * order the first slice starts at first_mb_in_slice = 0 (one '1' bit). */
static int one_picture(const uint8_t *data, size_t n, int first, int have_config)
{
    size_t i;
    unsigned type = 0, sps = 0, pps = 0, units = 0;
    if (!data || n < 5 || n > EV_VIDEO_MESSAGE_LIMIT - 10 ||
        data[0] || data[1] || (data[2] != 1 && (data[2] || data[3] != 1)))
        return 0;
    for (i = 2; i < n; ++i) {
        unsigned nal;
        if (data[i] != 1 || data[i-1] || data[i-2]) continue;
        if (++units > 128 || n - i < 3 || (data[i+1] & 0x80)) return 0;
        nal = data[i+1] & 31;
        if (nal == 1 || nal == 5) {
            if (type && (type != nal || (data[i+2] & 0x80))) return 0;
            if (!type && !(data[i+2] & 0x80)) return 0;
            type = nal;
        } else if (nal == 7 && !type) sps = 1;
        else if (nal == 8 && !type) pps = 1;
        else if (nal == 9 && units == 1) continue;
        else if (nal != 6 && nal != 12) return 0;
    }
    if (have_config && (sps || pps)) return 0;
    return type && (!first || (type == 5 && (have_config || (sps && pps))));
}

/* An encoder may supply one separate untimed SPS/PPS pair. Accept
 * exactly two start-coded units in that order and no media bytes. This
 * checks the envelope only. The decoder validates syntax at the IDR. */
static size_t start_code(const uint8_t *p, size_t n)
{
    if (n < 3 || p[0] || p[1]) return 0;
    if (p[2] == 1) return 3;
    return n >= 4 && !p[2] && p[3] == 1 ? 4 : 0;
}

static int save_config(ev_avc *d, const uint8_t *data, size_t n)
{
    size_t pos = 0;
    unsigned type;
    if (!data || !n || n > CONFIG_LIMIT || d->token || d->config_size) return 0;
    for (type = 7; type <= 8; ++type) {
        size_t prefix = start_code(data + pos, n - pos), start;
        if (!prefix || n - pos < prefix + 2) return 0;
        pos += prefix;
        if ((data[pos] & 0x9f) != type || !(data[pos] & 0x60)) return 0;
        start = ++pos;
        while (pos < n && !start_code(data + pos, n - pos)) ++pos;
        if (pos - start < (type == 7 ? 4u : 1u)) return 0;
    }
    if (pos != n) return 0;
    memcpy(d->config, data, n);
    d->config_size = n;
    return 1;
}

static int sample_grant(ev_avc *d, ev_output_grant *g, uint64_t *now)
{
    *g = (ev_output_grant){0};
    *now = UINT64_MAX;
    if (d->sample(d->ctx, g, now) != 1) return 0;
    if (d->ticket && (d->ticket != g->ticket || d->link != g->link)) return 0;
    if (d->surface && d->surface != g->surface) return 0;
    return g->coded_w == WIDTH && g->coded_h == HEIGHT;
}

/* One pending token owns the original tag. A missing, extra, delayed,
 * reordered or corrupt frame fails before the host sees its pixels. */
static int decode(ev_avc *d, const uint8_t *data, size_t size, ev_decoded_frame *out)
{
    AVFrame *f = d->frame;
    int i;
    size_t lead = 0;
    /* Preserve any access unit delimiter at the head of the picture. */
    if (d->config_size) {
        size_t prefix = start_code(data, size);
        if (prefix && (data[prefix] & 31) == 9) {
            lead = prefix + 1;
            while (lead < size && !start_code(data + lead, size - lead)) ++lead;
            if (lead == size) return 0;
        }
    }
    if (size > EV_VIDEO_MESSAGE_LIMIT - 10 - d->config_size ||
        av_new_packet(d->packet, (int)(size + d->config_size)) < 0) return 0;
    memcpy(d->packet->data, data, lead);
    memcpy(d->packet->data + lead, d->config, d->config_size);
    memcpy(d->packet->data + lead + d->config_size, data + lead, size - lead);
    memset(d->config, 0, d->config_size);
    d->config_size = 0;
    d->packet->pts = d->packet->dts = ++d->token;
    if (avcodec_send_packet(d->codec, d->packet) != 0 ||
        avcodec_receive_frame(d->codec, f) != 0 ||
        avcodec_receive_frame(d->codec, d->extra) != AVERROR(EAGAIN) ||
        f->pts != d->token || d->codec->has_b_frames || f->decode_error_flags ||
        (f->flags & (AV_FRAME_FLAG_CORRUPT | AV_FRAME_FLAG_DISCARD |
                     AV_FRAME_FLAG_INTERLACED)) ||
        (d->token == 1 && !(f->flags & AV_FRAME_FLAG_KEY)) ||
        (f->pict_type != AV_PICTURE_TYPE_I && f->pict_type != AV_PICTURE_TYPE_P) ||
        f->width != WIDTH || f->height != HEIGHT || f->format != AV_PIX_FMT_YUV420P ||
        f->crop_top || f->crop_bottom || f->crop_left || f->crop_right)
        return 0;

    out->width = WIDTH;
    out->height = HEIGHT;
    out->format = EV_I420;
    for (i = 0; i < 3; ++i) {
        AVBufferRef *buf = av_frame_get_plane_buffer(f, i);
        uintptr_t offset;
        if (!buf || !buf->data || !f->data[i] || f->linesize[i] <= 0 ||
            (uintptr_t)f->data[i] < (uintptr_t)buf->data) return 0;
        offset = (uintptr_t)f->data[i] - (uintptr_t)buf->data;
        if (offset >= buf->size) return 0;
        out->planes[i] = (ev_plane){f->data[i], buf->size - offset,
                                    (size_t)f->linesize[i]};
    }
    return 1;
}

int ev_avc_sink(void *decoder, const uint8_t *data, size_t size,
                uint64_t timestamp, int timed)
{
    ev_avc *d = decoder;
    ev_decoded_frame frame = {0};
    ev_output_grant grant;
    uint64_t now;
    int ok = 0;
    if (!d || d->ended) return 0;
    if (!timed) {
        if (!timestamp && save_config(d, data, size)) return 1;
        goto done;
    }
    if (timed != 1 || d->token == INT64_MAX ||
        (d->token && timestamp <= d->last_stamp) ||
        !one_picture(data, size, !d->token, d->config_size != 0) ||
        !sample_grant(d, &grant, &now) ||
        !ev_output_queue(d->guard, &grant, now, &frame.tag)) goto done;
    d->ticket = grant.ticket;
    d->link = grant.link;
    d->surface = grant.surface;
    d->last_stamp = timestamp;
    if (!decode(d, data, size, &frame) || !sample_grant(d, &grant, &now)) goto done;
    ok = ev_output_submit(d->guard, &grant, &frame, now, d->render, d->ctx);
done:
    av_frame_unref(d->frame);
    av_frame_unref(d->extra);
    av_packet_unref(d->packet);
    if (!ok) handback(d);
    return ok;
}

int ev_avc_finish(ev_avc *d)
{
    int ok;
    if (!d || d->ended) return 0;
    ok = d->token && avcodec_send_packet(d->codec, NULL) == 0 &&
         avcodec_receive_frame(d->codec, d->extra) == AVERROR_EOF;
    av_frame_unref(d->extra);
    return handback(d) && ok;
}

void ev_avc_destroy(ev_avc *d)
{
    if (!d) return;
    if (!d->ended) handback(d);
    dispose(d);
}
