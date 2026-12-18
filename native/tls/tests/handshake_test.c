/* Both endpoints run in memory. No sockets, live USB or real identities. */
#include "../handshake.h"

#include <assert.h>
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <stdio.h>
#include <string.h>

enum scenario {
    FULL, SPLIT, SHORT, DISCONNECT, TIMEOUT, CLOCK_ERROR,
    CHANGED, DESELECT, PREMATURE, MATCH_17, TOO_OLD, TOO_NEW,
    EXTENDED_16, EXTENDED_17, UNTRUSTED,
    WRONG_CHANNEL, ENCRYPTED, WRONG_ID, EMPTY, OVERSIZE, TRAILING, TOO_MANY
};

typedef struct {
    uint64_t now;
    ev_attachment d;
    SSL *peer;
    enum scenario mode;
    unsigned sent, reads;
    uint8_t reply[EV_TLS_FRAME];
    size_t offset, size;
} test_session;

static uint64_t tick(void *ctx) { return ((test_session *)ctx)->now; }

static SSL *new_server(void)
{
    SSL_CTX *ctx = SSL_CTX_new(TLS_server_method());
    SSL *peer;
    assert(ctx);
    SSL_CTX_set_verify(ctx,SSL_VERIFY_PEER | SSL_VERIFY_FAIL_IF_NO_PEER_CERT,NULL);
    assert(SSL_CTX_load_verify_locations(ctx,"ca.pem",NULL)==1);
    assert(SSL_CTX_use_certificate_chain_file(ctx,"server.pem")==1);
    assert(SSL_CTX_use_PrivateKey_file(ctx,"server.key",SSL_FILETYPE_PEM)==1);
    peer=SSL_new(ctx);
    SSL_CTX_free(ctx);
    assert(peer);
    SSL_set0_rbio(peer,BIO_new(BIO_s_mem()));
    SSL_set0_wbio(peer,BIO_new(BIO_s_mem()));
    assert(SSL_get_rbio(peer) && SSL_get_wbio(peer));
    SSL_set_accept_state(peer);
    return peer;
}

static int control(void *ctx, uint8_t type, uint8_t req, uint16_t value,
                   uint16_t index, uint8_t *data, uint16_t len, unsigned ms)
{
    (void)ctx; (void)type; (void)value; (void)index; (void)ms;
    if (req==51) {
        assert(len==2);
        data[0]=2; data[1]=0;
    }
    return len;
}

static int version(void *ctx, uint8_t ep, uint8_t *p, uint16_t len, unsigned ms)
{
    const uint8_t offer[]={0,3,0,6,0,1,0,1,0,6};
    const uint8_t answer[]={0,3,0,8,0,2,0,1,0,6,0,0};
    enum scenario mode=((test_session *)ctx)->mode;
    (void)ms;
    if (ep==3) {
        assert(len==sizeof offer && !memcmp(p,offer,len));
        return len;
    }
    assert(ep==0x82 && len>=sizeof answer);
    memcpy(p,answer,sizeof answer);
    if (mode==MATCH_17 || mode==EXTENDED_17) p[9]=7;
    if (mode==TOO_OLD) p[9]=5;
    if (mode==TOO_NEW) p[9]=8;
    if (mode==EXTENDED_16 || mode==EXTENDED_17) {
        assert(len>sizeof answer);
        ++p[3];
        p[sizeof answer]=0xa5;
        return sizeof answer+1;
    }
    return sizeof answer;
}

static void server_step(test_session *f, const uint8_t *p, uint16_t len)
{
    size_t n;
    int status;
    uint8_t *b=f->reply;
    assert(len>=7 && !p[0] && p[1]==3 && p[2]*256+p[3]+4==len);
    assert(!p[4] && p[5]==3);
    assert(BIO_write_ex(SSL_get_rbio(f->peer),p+6,len-6,&n)==1);
    assert(n==(size_t)len-6);
    ERR_clear_error();
    status=SSL_do_handshake(f->peer);
    assert(status==1 || SSL_get_error(f->peer,status)==SSL_ERROR_WANT_READ);
    assert(BIO_read_ex(SSL_get_wbio(f->peer),b+6,sizeof f->reply-7,&n)==1);
    assert(n && !BIO_ctrl_pending(SSL_get_wbio(f->peer)));
    b[0]=0; b[1]=3; b[2]=(uint8_t)((n+2)>>8); b[3]=(uint8_t)(n+2);
    b[4]=0; b[5]=3;
    f->offset=0;
    f->size=n+6;
    switch (f->mode) {
    case WRONG_CHANNEL: b[0]=1; break;
    case ENCRYPTED: b[1]=11; break;
    case WRONG_ID: b[5]=4; break;
    case EMPTY: b[2]=0; b[3]=2; f->size=6; break;
    case OVERSIZE: b[2]=b[3]=255; break;
    case TRAILING: b[f->size++]=0; break;
    default: break;
    }
}

static int transfer(void *ctx, uint8_t ep, uint8_t *p, uint16_t len, unsigned ms)
{
    test_session *f=ctx;
    size_t n;
    assert(ms && ms<=EV_TLS_DEADLINE_MS);
    if (ep==3) {
        assert(f->offset==f->size);
        ++f->sent;
        if (f->mode==SHORT) return len-1;
        server_step(f,p,len);
        return len;
    }
    assert(ep==0x82 && f->offset<f->size);
    ++f->reads;
    if (f->mode==DISCONNECT) return -1;
    if (f->mode==TIMEOUT) f->now+=ms;
    if (f->mode==CLOCK_ERROR) --f->now;
    if (f->mode==CHANGED) ++f->d.instance;
    if (f->mode==DESELECT) f->d.phone.authorised=0;
    if (f->mode==TOO_MANY) {
        /* Split one legitimate TLS flight over many tiny AAP messages. */
        assert(len>=7);
        if (!f->offset) f->offset=6;
        memcpy(p,f->reply,6);
        p[2]=0; p[3]=3;
        p[6]=f->reply[f->offset++];
        return 7;
    }
    n=f->size-f->offset;
    if (f->mode==SPLIT) n=1;
    assert(n<=len);
    memcpy(p,f->reply+f->offset,n);
    f->offset+=n;
    return (int)n;
}

static void verify(enum scenario mode, ev_result expected)
{
    const ev_attachment initial={{0x1234,0x5678,1},1,1};
    const ev_attachment accessory={{0x18d1,0x2d00,1},1,2};
    const uint8_t cfg[]={
        9,2,32,0,1,1,0,0x80,50, 9,4,0,0,2,255,255,0,0,
        7,5,0x82,2,0,2,0, 7,5,0x03,2,0,2,0
    };
    ev_tls_client *client=ev_tls_create(mode==UNTRUSTED?"other.pem":"ca.pem",
                                        "client.pem","client.key","bench.test");
    ev_wired s;
    ev_tls_workspace work;
    test_session f={0};
    size_t i;
    assert(client);
    f.now=10000;
    f.mode=mode;
    f.d=accessory;
    f.peer=new_server();
    memset(&work,0xaa,sizeof work);
    ev_wired_init(&s);
    assert(ev_wired_begin(&s,&initial,control,&f,tick,&f)==EV_OK);
    assert(ev_wired_attach(&s,&f.d,cfg,sizeof cfg)==EV_OK);
    if (mode!=PREMATURE)
        assert(ev_wired_exchange(&s,&f.d,version,&f,work.rx)==EV_OK);
    assert(ev_tls_exchange(&s,&f.d,transfer,&f,client,&work)==expected);
    assert(s.result==expected && s.phase==EV_STOPPED && !s.instance && !s.clock);
    for (i=0;i<sizeof work;++i) assert(!((uint8_t *)&work)[i]);
    if (expected==EV_OK) {
        assert(SSL_is_init_finished(f.peer) && SSL_get0_peer_certificate(f.peer));
        assert(SSL_get_verify_result(f.peer)==X509_V_OK && f.sent==2);
        assert(f.reads>=(mode==SPLIT?100u:2u));
    } else {
        assert(!SSL_is_init_finished(f.peer) && f.sent<=1);
        if (mode==PREMATURE || expected==EV_UNSUPPORTED ||
            expected==EV_VERSION_EXTENSION) assert(!f.sent && !f.reads);
        if (mode==TOO_MANY) assert(f.reads==EV_TLS_MAX_FRAMES);
    }
    assert(ev_tls_exchange(&s,&f.d,transfer,&f,client,&work)==EV_ORDER);
    ev_tls_destroy(client);
    SSL_free(f.peer);
}

int main(void)
{
    verify(FULL,EV_OK);
    verify(SPLIT,EV_OK);
    verify(SHORT,EV_TRANSPORT);
    verify(DISCONNECT,EV_TRANSPORT);
    verify(TIMEOUT,EV_TIMEOUT);
    verify(CLOCK_ERROR,EV_CLOCK);
    verify(CHANGED,EV_WRONG_DEVICE);
    verify(DESELECT,EV_UNSELECTED);
    verify(PREMATURE,EV_ORDER);
    verify(MATCH_17,EV_OK);
    verify(TOO_OLD,EV_UNSUPPORTED);
    verify(TOO_NEW,EV_UNSUPPORTED);
    verify(EXTENDED_16,EV_VERSION_EXTENSION);
    verify(EXTENDED_17,EV_VERSION_EXTENSION);
    verify(UNTRUSTED,EV_TLS_ERROR);
    verify(WRONG_CHANNEL,EV_FRAMING);
    verify(ENCRYPTED,EV_FRAMING);
    verify(WRONG_ID,EV_FRAMING);
    verify(EMPTY,EV_FRAMING);
    verify(OVERSIZE,EV_FRAMING);
    verify(TRAILING,EV_FRAMING);
    verify(TOO_MANY,EV_FRAMING);
    puts("22 in-memory framed TLS scenarios passed. No Android Auto identities.");
    return 0;
}
