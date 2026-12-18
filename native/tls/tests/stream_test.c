/* The server uses the OpenSSL API directly, not the receiver's codec.
 * The only file mode is a private test pattern created by check.sh. */
#include "peer.h"
#include "../stream.h"
#include <stdlib.h>
#ifdef EV_QNX_USB_TEST_ONLY
#include "../../qnx/tests/video_test.h"
#endif

enum { PATTERN_FRAMES=30 };
#ifdef EV_AVC_BENCH
#include "decoded.h"
static enum interruption mode;
#endif

enum case_id {
    BASIC, SPLIT_READS, MULTIPART, BAD_TRUST, NO_SINK, TAMPER, PLAIN,
    AUTH_SHORT, BAD_REQUEST, WRONG_FLAGS, CHANGED_DEVICE, TIME_BUDGET,
    REJECT_SINK, STALE_DURING_SINK, ACK_FAILED, WRONG_TOTAL, BAD_LAST,
    INTERLEAVED, EXTRA_AT_STOP, BAD_SLICE, BAD_TAG_AT_END, PATTERN
};

typedef struct {
    test_session transport;
    enum case_id which;
    unsigned step, deliveries, acks;
    size_t used, offset, size;
    uint8_t pending[EV_VIDEO_MESSAGE_LIMIT + 2048];
    uint8_t media[EV_VIDEO_MESSAGE_LIMIT];
#ifdef EV_AVC_BENCH
    monitor display;
#endif
} peer;

static void queue(peer *p, unsigned channel, unsigned flags,
                  const uint8_t *input, size_t len, size_t total)
{
    uint8_t *w = p->pending+p->used;
    size_t n, header = total ? 8 : 4;
    SSL *tls = p->transport.peer;
    assert(p->used+header+len+EV_TLS_RECORD_OVERHEAD <= sizeof p->pending);
    assert(SSL_write_ex(tls,input,len,&n) == 1 && n == len);
    assert(BIO_read_ex(SSL_get_wbio(tls),w+header,len+EV_TLS_RECORD_OVERHEAD,&n)==1);
    assert(n == len+EV_TLS_RECORD_OVERHEAD && !BIO_ctrl_pending(SSL_get_wbio(tls)));
    w[0]=(uint8_t)channel;
    w[1]=(uint8_t)flags;
    w[2]=(uint8_t)(n>>8);
    w[3]=(uint8_t)n;
    if (total) {
        w[4]=(uint8_t)(total>>24);
        w[5]=(uint8_t)(total>>16);
        w[6]=(uint8_t)(total>>8);
        w[7]=(uint8_t)total;
    }
    p->used += n+header;
}

static void expect(peer *p, unsigned channel, unsigned flags, const uint8_t *wire,
                   size_t len, const uint8_t *expected, size_t size)
{
    uint8_t plain[128];
    size_t n;
    SSL *ssl=p->transport.peer;
    assert(len>4 && wire[0]==channel && wire[1]==flags && wire[2]*256u+wire[3]+4==len);
    assert(BIO_write_ex(SSL_get_rbio(ssl),wire+4,len-4,&n)==1 && n==len-4);
    assert(SSL_read_ex(ssl,plain,sizeof plain,&n)==1 && n==size);
    assert(!memcmp(plain,expected,n) && !SSL_has_pending(ssl));
}

static void media(peer *p)
{
    const uint8_t start[]={0x80,1,8,1};
    size_t pos=0, limit=EV_TLS_RECORD_LIMIT;
    if (!p->acks) queue(p,3,11,start,sizeof start,0);
    if (p->which==PATTERN) {
        char path[32];
        unsigned i;
        FILE *file;
        uint64_t stamp=1000000ULL+(1000000ULL*p->acks)/30;
        assert(p->acks<PATTERN_FRAMES);
        assert(snprintf(path,sizeof path,"frame-%u.au",p->acks)>0);
        file=fopen(path,"rb");
        assert(file);
        for (i=0;i<8;++i) p->media[2+i]=(uint8_t)(stamp>>(56-8*i));
        p->size=10+fread(p->media+10,1,sizeof p->media-10,file);
        assert(p->size>10 && feof(file) && !ferror(file) && !fclose(file));
        if (!p->acks) assert(p->size>EV_TLS_RECORD_LIMIT);
    }
    if (p->which==MULTIPART || p->which==WRONG_TOTAL ||
        p->which==INTERLEAVED || p->which==BAD_LAST ||
        p->which==BAD_TAG_AT_END) limit=6;
    while (pos<p->size) {
        size_t count=p->size-pos, total=0;
        unsigned flags, channel=3;
        if (count>limit) count=limit;
        flags=8u | (!pos ? 1u : 0u) | (pos+count==p->size ? 2u : 0u);
        if (flags==9) total=p->size+(p->which==WRONG_TOTAL);
        if (pos && p->which==INTERLEAVED) channel=4;
        if (flags==10 && p->which==BAD_LAST) flags=11;
        queue(p,channel,flags,p->media+pos,count,total);
        pos+=count;
    }
    if (p->which==BAD_TAG_AT_END) p->pending[p->used-1]^=1;
}

static int server_write(peer *p, const uint8_t *wire, uint16_t n)
{
    const uint8_t auth[]={0,3,0,4,0,4,8,0};
    uint8_t request[]={0,5,34,1,'a',42,1,'b'};
    const uint8_t offer[]={0,6,10,20,8,3,26,16,8,3,34,12,8,2,16,1,24,0,
                           32,240,1,40,160,1,18,8,'E','v','o','B','e','n','c','h'};
    const uint8_t open_msg[]={0,7,8,0,16,3},opened[]={0,8,8,0};
    const uint8_t setup[]={0x80,0},configured[]={0x80,3,8,2,16,1,24,0};
    const uint8_t focus[]={0x80,8,8,1},ack[]={0x80,4,8,1,16,1},stop[]={0x80,2};
    assert(p->used==p->offset);
    p->offset=p->used=0;
    switch (p->step++) {
    case 0:
        assert(SSL_is_init_finished(p->transport.peer));
        assert(SSL_get0_peer_certificate(p->transport.peer));
        assert(SSL_get_verify_result(p->transport.peer)==X509_V_OK);
        assert(n==sizeof auth && !memcmp(wire,auth,n));
        if (p->which==AUTH_SHORT) return n-1;
        if (p->which==BAD_REQUEST) request[3]=255;
        queue(p,0,11,request,sizeof request,0);
        if (p->which==TAMPER) p->pending[p->used-1]^=1;
        if (p->which==PLAIN) p->pending[1]=3;
        break;
    case 1:
        expect(p,0,11,wire,n,offer,sizeof offer);
        queue(p,3,p->which==WRONG_FLAGS ? 11 : 15,open_msg,sizeof open_msg,0);
        break;
    case 2:
        expect(p,3,15,wire,n,opened,sizeof opened);
        queue(p,3,11,setup,sizeof setup,0);
        break;
    case 3:
        expect(p,3,11,wire,n,configured,sizeof configured);
        break;
    case 4:
        expect(p,3,11,wire,n,focus,sizeof focus);
        media(p);
        break;
    default:
        assert(p->step==6+p->acks && p->deliveries==1+p->acks);
        expect(p,3,11,wire,n,ack,sizeof ack);
        if (p->which==ACK_FAILED) return n-1;
        ++p->acks;
        if (p->which==PATTERN && p->acks<PATTERN_FRAMES) {
            p->transport.now+=33;
            media(p);
            break;
        }
        queue(p,3,11,stop,sizeof stop,0);
        if (p->which==EXTRA_AT_STOP) queue(p,3,11,stop,sizeof stop,0);
        break;
    }
    return n;
}

static int bulk_io(void *ctx, uint8_t ep, uint8_t *buf, uint16_t len, unsigned ms)
{
    peer *p=ctx;
    size_t n;
    test_session *t=&p->transport;
    assert(ms && ms<=EV_TLS_DEADLINE_MS);
    if (t->sent<2 || t->offset<t->size) return transfer(t,ep,buf,len,ms);
    if (ep==3) return server_write(p,buf,len);
    assert(ep==0x82 && p->offset<p->used);
    n=p->used-p->offset;
    if (n>len) n=len;
    if (p->which==SPLIT_READS) n=1;
    if (p->which==TIME_BUDGET) t->now+=ms;
    if (p->which==CHANGED_DEVICE) ++t->d.instance;
    memcpy(buf,p->pending+p->offset,n);
    p->offset+=n;
    return (int)n;
}

static int consume(void *ctx,const uint8_t *data,size_t n,uint64_t time,int timed)
{
    peer *p=ctx;
    assert(timed && time==(p->which==PATTERN ?
           1000000ULL+(1000000ULL*p->deliveries)/30 : 0x0102030405060708ULL));
    assert(n==p->size-10 && !memcmp(data,p->media+10,n));
    assert(p->acks==p->deliveries);
    ++p->deliveries;
    if (p->which==STALE_DURING_SINK) p->transport.now+=EV_TLS_DEADLINE_MS;
    if (p->which==PATTERN) {
        FILE *f;
#ifdef EV_AVC_BENCH
        if (!ev_avc_sink(p->display.decoder,data,n,time,timed)) return 0;
        if (mode!=NORMAL) return 1;
#endif
        f=fopen("received.264",p->acks?"ab":"wb");
        assert(f && fwrite(data,1,n,f)==n && !fclose(f));
    }
    return p->which!=REJECT_SINK;
}

static void verify(enum case_id which,ev_result expected)
{
    const ev_attachment first={{0x1234,0x5678,1},1,1};
    const ev_attachment accessory={{0x18d1,0x2d00,1},1,2};
    const uint8_t cfg[]={
        9,2,32,0,1,1,0,0x80,50, 9,4,0,0,2,255,255,0,0,
        7,5,0x82,2,0,2,0, 7,5,0x03,2,0,2,0
    };
    const uint8_t sample[]={0,0,1,2,3,4,5,6,7,8,0,0,0,1,0x65,0x88};
    ev_tls_client *client=ev_tls_create(which==BAD_TRUST?"other.pem":"ca.pem",
                                         "client.pem","client.key","bench.test");
    ev_wired s;
    ev_stream_workspace *w=malloc(sizeof *w);
    peer *p=calloc(1,sizeof *p);
    size_t i,n;
    assert(client && w && p);
    memset(w,0x5a,sizeof *w);
    p->which=which;
    p->transport.now=10000;
    p->transport.mode=MATCH_17;
    p->transport.d=accessory;
    p->transport.peer=new_server();
    memcpy(p->media,sample,sizeof sample);
    p->size=sizeof sample;
    if (which==BAD_SLICE) p->media[14]=0xe5;
#ifdef EV_AVC_BENCH
    if (which==PATTERN) begin_decode(&p->display,mode);
#endif
    ev_wired_init(&s);
    assert(ev_wired_begin(&s,&first,control,&p->transport,tick,&p->transport)==EV_OK);
    assert(ev_wired_attach(&s,&accessory,cfg,sizeof cfg)==EV_OK);
#ifdef EV_QNX_USB_TEST_ONLY
    assert(ev_qnx_test_video(&s,&p->transport.d,version,bulk_io,p,client,w,
                             which==NO_SINK?NULL:consume,p)==expected);
#else
    assert(ev_wired_exchange(&s,&accessory,version,&p->transport,w->io.rx)==EV_OK);
    assert(s.version.major==1 && s.version.minor==7 && !s.version.status &&
           !s.version.extension_size);
    assert(ev_tls_video_exchange(&s,&p->transport.d,bulk_io,p,client,w,
                                 which==NO_SINK?NULL:consume,p)==expected);
#endif
    assert(s.phase==EV_STOPPED && s.result==expected && !s.clock && !s.instance);
    for (i=0;i<sizeof *w;++i) assert(!((uint8_t *)w)[i]);
    assert(!ev_tls_seal_record(client,sample,sizeof sample,w->packet,sizeof w->packet,&n));
#ifdef EV_AVC_BENCH
    if (which==PATTERN) finish_decode(&p->display,p->acks);
    if (which==PATTERN && mode!=NORMAL) {
        assert(expected==EV_TRANSPORT && p->deliveries==STOP_FRAME && p->acks==STOP_FRAME-1);
    } else
#endif
    if (expected==EV_OK) {
        unsigned frames=which==PATTERN ? PATTERN_FRAMES:1;
        assert(p->step==5+frames && p->acks==frames && p->deliveries==frames);
        assert(p->offset==p->used);
    } else if (which==EXTRA_AT_STOP) {
        assert(p->acks==1 && p->deliveries==1);
    } else {
        assert(p->acks==0);
        if (which==BAD_TRUST || which==NO_SINK) assert(!p->step);
        assert(p->deliveries==(which==REJECT_SINK || which==STALE_DURING_SINK ||
                              which==ACK_FAILED ? 1u : 0u));
    }
    SSL_free(p->transport.peer);
    ev_tls_destroy(client);
    free(w);
    free(p);
}

int main(int argc,char **argv)
{
    if (argc==2 && !strcmp(argv[1],"--pattern")) {
        verify(PATTERN,EV_OK);
#ifdef EV_AVC_BENCH
        codec_cases();
        for (mode=CAMERA;mode<=REJECT_RENDER;++mode) verify(PATTERN,EV_TRANSPORT);
        puts("In-session decoding and six pre-emption and rendering failure tests passed.");
#endif
        puts("30 encrypted H.264 access units delivered intact and acknowledged in order.");
        return 0;
    }
    assert(argc==1);
    verify(BASIC,EV_OK);
    verify(SPLIT_READS,EV_OK);
    verify(MULTIPART,EV_OK);
    verify(BAD_TRUST,EV_TLS_ERROR);
    verify(NO_SINK,EV_INVALID);
    verify(TAMPER,EV_TLS_ERROR);
    verify(PLAIN,EV_FRAMING);
    verify(AUTH_SHORT,EV_TRANSPORT);
    verify(BAD_REQUEST,EV_FRAMING);
    verify(WRONG_FLAGS,EV_FRAMING);
    verify(CHANGED_DEVICE,EV_WRONG_DEVICE);
    verify(TIME_BUDGET,EV_TIMEOUT);
    verify(REJECT_SINK,EV_TRANSPORT);
    verify(STALE_DURING_SINK,EV_TIMEOUT);
    verify(ACK_FAILED,EV_TRANSPORT);
    verify(WRONG_TOTAL,EV_FRAMING);
    verify(BAD_LAST,EV_FRAMING);
    verify(INTERLEAVED,EV_FRAMING);
    verify(EXTRA_AT_STOP,EV_FRAMING);
    verify(BAD_SLICE,EV_FRAMING);
    verify(BAD_TAG_AT_END,EV_TLS_ERROR);
    puts("21 encrypted discovery and video scenarios passed using the 1.7 reply.");
    return 0;
}
