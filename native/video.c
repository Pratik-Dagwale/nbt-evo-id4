#include "video.h"

/* The supported bench subset is one H.264 output on channel 3, config 0.
 * No display focus, audio routing, USB or vehicle API in this module. */
enum { CLOSED, WAIT_OPEN, WAIT_SETUP, WAIT_START, STREAMING };
enum { MEDIA_TIMED=0, MEDIA=1, OPEN=7, SETUP=0x8000, START=0x8001, STOP=0x8002 };

void ev_video_init(ev_video *v)
{
    if (v) *v = (ev_video){0, WAIT_OPEN, 0};
}

/* Only fields 1 and 2 as nonnegative signed-32-range varints are needed.
 * Value 0 is also the proto3 default for an omitted field. Reject unknown
 * tags, duplicates, non-minimal encodings, overflow and truncation. */
static int fields(const uint8_t *p, size_t n, uint32_t *first, uint32_t *second)
{
    unsigned seen = 0;
    *first = 0;
    if (second) *second = 0;
    while (n) {
        unsigned tag = *p++, bit, shift = 0;
        uint32_t value = 0;
        --n;
        if (tag == 8) bit = 1;
        else if (tag == 16 && second) bit = 2;
        else return 0;
        if (seen & bit) return 0;
        seen |= bit;
        for (;;) {
            unsigned b;
            if (!n) return 0;
            b = *p++;
            --n;
            if ((shift == 28 && b > 7) || (shift && !b)) return 0;
            value |= (uint32_t)(b & 127) << shift;
            if (!(b & 128)) break;
            shift += 7;
        }
        if (bit == 1) *first = value;
        else *second = value;
    }
    return 1;
}

static size_t prefix(const uint8_t *p, size_t n)
{
    if (n < 3 || p[0] || p[1]) return 0;
    if (p[2] == 1) return 3;
    return n >= 4 && !p[2] && p[3] == 1 ? 4 : 0;
}

/* Require complete start-coded units. No RBSP or slice decoding here.
 * A timestamp on parameter sets alone cannot complete the bench test. */
static int annex_b(const uint8_t *p, size_t n, int *slice)
{
    size_t i = 0;
    *slice = 0;
    for (;;) {
        size_t code = prefix(p+i, n-i), start;
        unsigned type;
        if (!code || n-i < code+2) return 0;
        i += code;
        type = p[i] & 31;
        if ((p[i] & 128) || !type || type > 12) return 0;
        if (type == 1 || type == 5) *slice = 1;
        start = ++i;
        while (i < n && !prefix(p+i, n-i)) ++i;
        if (i == start) return 0;
        if (i == n) return 1;
    }
}

static size_t ack(uint8_t *reply, uint32_t session)
{
    size_t at = 0;
    reply[at++] = 0x80;
    reply[at++] = 4;
    reply[at++] = 8;
    do {
        uint8_t b = (uint8_t)(session & 127);
        session >>= 7;
        reply[at++] = (uint8_t)(b | (session ? 128 : 0));
    } while (session);
    reply[at++] = 16;
    reply[at++] = 1;
    return at;
}

int ev_video_handle(ev_video *v, int control, const uint8_t *msg, size_t len,
                    ev_video_sink sink, void *ctx, uint8_t reply[32],
                    size_t *reply_len)
{
    static const uint8_t opened[] = {0,8, 8,0};
    static const uint8_t configured[] = {0x80,3, 8,2, 16,1, 24,0};
    uint32_t a, b;
    unsigned id;
    size_t i;
    int stage;
    if (reply_len) *reply_len = 0;
    if (!v) return 0;
    stage = v->stage;
    v->stage = CLOSED; /* A rejected message ends this session. */
    if (!sink || !msg || !reply || !reply_len || len < 2 ||
        len > EV_VIDEO_MESSAGE_LIMIT) return 0;
    id = ((unsigned)msg[0] << 8) | msg[1];
    msg += 2;
    len -= 2;
    if (control != (id == OPEN)) return 0;
    switch (stage) {
    case WAIT_OPEN:
        if (id != OPEN || !fields(msg,len,&a,&b) || b != 3) return 0;
        for (i=0; i<sizeof opened; ++i) reply[i] = opened[i];
        *reply_len = sizeof opened;
        v->stage = WAIT_SETUP;
        return 1;
    case WAIT_SETUP:
        if (id != SETUP || !fields(msg,len,&a,NULL) || a) return 0;
        for (i=0; i<sizeof configured; ++i) reply[i] = configured[i];
        *reply_len = sizeof configured;
        v->stage = WAIT_START;
        return 1;
    case WAIT_START:
        if (id != START || !fields(msg,len,&a,&b) || !a || b) return 0;
        v->session = a;
        v->stage = STREAMING;
        return 1;
    case STREAMING:
        if (id == STOP) return !len && v->timed_slice ? 2 : 0;
        if (id == MEDIA || id == MEDIA_TIMED) {
            uint64_t timestamp = 0;
            int slice, timed = id == MEDIA_TIMED;
            if (timed) {
                if (len < 8) return 0;
                for (i=0; i<8; ++i) timestamp = (timestamp << 8) | msg[i];
                msg += 8;
                len -= 8;
            }
            if (!annex_b(msg,len,&slice) ||
                sink(ctx,msg,len,timestamp,timed) != 1) return 0;
            if (timed && slice) v->timed_slice = 1;
            *reply_len = ack(reply,v->session);
            v->stage = STREAMING;
            return 1;
        }
        return 0;
    default:
        return 0;
    }
}
