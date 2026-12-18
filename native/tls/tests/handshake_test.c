#include "peer.h"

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
