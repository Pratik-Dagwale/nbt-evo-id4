#include "stream.h"
#include "link.h"
#include "../discovery.h"
#include <string.h>

enum {
    CONTROL = 0, VIDEO = 3, ENCRYPTED = 8, CONTROL_MSG = 4,
    FIRST = 1, LAST = 2, WHOLE = 3,
    MAX_RECORDS = 128, MAX_READS = 4096
};

typedef struct {
    ev_link *link;
    ev_tls_client *client;
    ev_stream_workspace *w;
    size_t pos, end;
    unsigned frames, reads;
} stream;

/* The transport can split a header or coalesce several frames. Consume
 * only the requested bytes and keep the remainder within this exchange. */
static ev_result take(stream *s, uint8_t *to, size_t length)
{
    ev_link *x = s->link;
    while (length) {
        size_t n;
        unsigned ms;
        ev_result e = ev_link_check(x,&ms);
        if (e != EV_OK) return e;
        if (s->pos == s->end) {
            int count;
            if (++s->reads > MAX_READS) return EV_TRANSPORT;
            count = x->bulk(x->context,x->s->pipes.bulk_in,s->w->io.rx,EV_TLS_FRAME,ms);
            if (count <= 0 || count > EV_TLS_FRAME) return EV_TRANSPORT;
            e = ev_link_check(x,&ms);
            if (e != EV_OK) return e;
            s->pos = 0;
            s->end = (size_t)count;
        }
        n = s->end - s->pos;
        if (n > length) n = length;
        memcpy(to,s->w->io.rx + s->pos,n);
        s->pos += n;
        to += n;
        length -= n;
    }
    return EV_OK;
}

static ev_result send_bytes(stream *s, uint8_t *data, uint16_t count)
{
    unsigned ms;
    ev_link *x = s->link;
    ev_result e = ev_link_check(x,&ms);
    if (e != EV_OK) return e;
    if (x->bulk(x->context,x->s->pipes.bulk_out,data,count,ms) != count)
        return EV_TRANSPORT;
    return ev_link_check(x,&ms);
}

static ev_result send_message(stream *s, uint8_t channel, int control,
                              const uint8_t *data, size_t size)
{
    uint8_t *p = s->w->io.tx;
    size_t wire;
    if (!ev_tls_seal_record(s->client,data,size,p+4,EV_TLS_FRAME-4,&wire))
        return EV_TLS_ERROR;
    p[0] = channel;
    p[1] = ENCRYPTED | WHOLE | (control ? CONTROL_MSG : 0);
    p[2] = (uint8_t)(wire >> 8);
    p[3] = (uint8_t)wire;
    return send_bytes(s,p,(uint16_t)(wire+4));
}

/* The outer header is not protected by TLS. Validate the channel, flags,
 * fragment order and declared total independently of each record tag. */
static ev_result receive_message(stream *s, uint8_t channel, int control, size_t *length)
{
    const uint8_t flags = ENCRYPTED | (control ? CONTROL_MSG : 0);
    size_t used = 0, total = sizeof s->w->message;
    uint8_t *p = s->w->packet;
    *length = 0;
    for (;;) {
        size_t wire, plain;
        uint8_t part;
        unsigned ms;
        ev_result e;
        if (++s->frames > MAX_RECORDS) return EV_FRAMING;
        e = take(s,p,4);
        if (e != EV_OK) return e;
        if (p[0] != channel || (p[1] & ~WHOLE) != flags) return EV_FRAMING;
        part = p[1] & WHOLE;
        if ((!used && !(part & FIRST)) || (used && (part & FIRST))) return EV_FRAMING;
        wire = ((size_t)p[2] << 8) | p[3];
        if (wire <= EV_TLS_RECORD_OVERHEAD ||
            wire > EV_TLS_RECORD_LIMIT + EV_TLS_RECORD_OVERHEAD) return EV_FRAMING;
        if (part == FIRST) {
            if (channel != VIDEO || control) return EV_FRAMING;
            e = take(s,p,4);
            if (e != EV_OK) return e;
            total = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
                    ((uint32_t)p[2] << 8) | p[3];
            if (total < 3 || total > sizeof s->w->message) return EV_FRAMING;
        }
        if (wire - EV_TLS_RECORD_OVERHEAD > total - used) return EV_FRAMING;
        e = take(s,p,wire);
        if (e != EV_OK) return e;
        if (!ev_tls_open_record(s->client,p,wire,s->w->message + used,total-used,&plain))
            return EV_TLS_ERROR;
        used += plain;
        if (part != WHOLE && used >= 2 && (s->w->message[0] || s->w->message[1] > 1))
            return EV_FRAMING; /* only media may be split */
        if (part & LAST) {
            if (used < 2 || (part == LAST && total != used)) return EV_FRAMING;
            *length = used;
            return ev_link_check(s->link,&ms);
        }
        if (used >= total) return EV_FRAMING;
    }
}

typedef struct {
    ev_link *link;
    ev_video_sink sink;
    void *context;
    ev_result result;
} delivery;

/* Checking only at frame receipt misses time spent validating a large
 * access unit. Check again just before the host sees any bytes. */
static int deliver(void *ctx, const uint8_t *data, size_t n, uint64_t time, int timed)
{
    delivery *d = ctx;
    unsigned ms;
    d->result = ev_link_check(d->link,&ms);
    if (d->result != EV_OK) return 0;
    if (d->sink(d->context,data,n,time,timed) != 1) {
        d->result = EV_TRANSPORT;
        return 0;
    }
    return 1;
}

static ev_result video_session(stream *s, ev_video_sink sink, void *ctx)
{
    /* The only unencrypted post-handshake message. Reachable only after
     * verified mutual TLS on the same attachment and a successful final write. */
    uint8_t auth[] = {0,3,0,4,0,4,8,0};
    const uint8_t focus[] = {0x80,8,8,1};
    uint8_t reply[64];
    uint8_t *msg = s->w->message;
    ev_video video;
    delivery target = {s->link,sink,ctx,EV_OK};
    size_t length, n;
    int control = 1;
    ev_result e = send_bytes(s,auth,sizeof auth);
    if (e != EV_OK) return e;
    e = receive_message(s,CONTROL,0,&length);
    if (e != EV_OK) return e;
    if (!ev_discovery_request(msg,length)) return EV_FRAMING;
    memset(msg,0,length);
    n = ev_discovery_response(reply,sizeof reply);
    if (!n) return EV_INVALID;
    e = send_message(s,CONTROL,0,reply,n);
    if (e != EV_OK) return e;
    ev_video_init(&video);
    for (;;) {
        int state;
        unsigned ms;
        e = receive_message(s,VIDEO,control,&length);
        if (e != EV_OK) return e;
        state = ev_video_handle(&video,control,msg,length,deliver,&target,reply,&n);
        if (!state) return target.result != EV_OK ? target.result : EV_FRAMING;
        e = ev_link_check(s->link,&ms);
        if (e != EV_OK) return e;
        /* End at STOP. Reject a buffered suffix without waiting for EOF. */
        if (state == 2) return s->pos == s->end ? EV_OK : EV_FRAMING;
        if (n) {
            e = send_message(s,VIDEO,control,reply,n);
            if (e != EV_OK) return e;
            if (n >= 2 && reply[0] == 0x80 && reply[1] == 3) {
                /* The caller committed an off-screen sink before entry.
                 * This is protocol focus, never a BMW display grant. */
                e = send_message(s,VIDEO,0,focus,sizeof focus);
                if (e != EV_OK) return e;
            }
        }
        control = 0;
    }
}

ev_result ev_tls_video_exchange(ev_wired *session, const ev_attachment *current,
                                ev_bulk_fn bulk, void *context, ev_tls_client *client,
                                ev_stream_workspace *work, ev_video_sink sink,
                                void *sink_context)
{
    ev_link link = {session,current,bulk,context,0};
    stream s = {&link,client,work,0,0,0,0};
    ev_result result = EV_INVALID;
    if (work && sink) {
        result = ev_link_handshake(&link,client,&work->io);
        if (result == EV_OK) result = video_session(&s,sink,sink_context);
    }
    return ev_link_end(session,client,work,sizeof *work,result);
}
