/* Deterministic transport tests. Never opens any device. */
#include "../wired.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const ev_attachment phone = {{0x1234, 0x5678, 1}, 1, 10};
static const ev_attachment android = {{0x18d1, 0x2d00, 1}, 1, 11};
static const uint8_t cfg[] = {
    9,2,32,0,1,1,0,0x80,50, 9,4,0,0,2,255,255,0,0,
    7,5,0x82,2,0,2,0, 7,5,0x03,2,0,2,0
};
static const uint8_t reply[] = {0,3,0,8,0,2,0,1,0,7,0,0};

typedef struct {
    uint64_t now;
    unsigned controls, writes, reads, slice, delay;
    size_t used, len;
    uint8_t input[EV_MAX_RESPONSE];
    int short_write, disconnect, overrun, late, control_failure;
} fixture;

static uint64_t tick(void *arg) { return ((fixture *)arg)->now; }
static int control(void *arg, uint8_t dir, uint8_t req, uint16_t value, uint16_t index,
                   uint8_t *data, uint16_t len, unsigned timeout)
{
    fixture *f = arg;
    assert(timeout == 1000 && value == 0);
    ++f->controls;
    if (f->control_failure) return -1;
    if (req == 51) {
        assert(dir == 0xc0 && len == 2);
        data[0] = 2;
        data[1] = 0;
    } else if (req == 52) {
        assert(dir == 0x40 && index < 6 && len > 0 && !data[len-1]);
    } else {
        assert(req == 53 && dir == 0x40 && !len && !data);
    }
    return len;
}
static int bulk(void *arg, uint8_t ep, uint8_t *data, uint16_t len, unsigned timeout)
{
    const uint8_t offered[] = {0,3,0,6,0,1,0,1,0,6};
    fixture *f = arg;
    size_t n;
    assert(timeout && timeout <= EV_EXCHANGE_MS);
    if (ep == 3) {
        assert(!f->reads && !f->writes);
        ++f->writes;
        assert(len == sizeof offered && memcmp(data, offered, len) == 0);
        return f->short_write ? len - 1 : len;
    }
    assert(ep == 0x82 && f->writes == 1);
    ++f->reads;
    assert(timeout == EV_EXCHANGE_MS - (f->reads-1) * f->delay);
    if (f->disconnect) return -1;
    if (f->overrun) return len+1;
    n = f->len - f->used;
    if (n > f->slice) n = f->slice;
    assert(n <= len);
    memcpy(data, f->input+f->used, n);
    f->used += n;
    f->now += f->late ? timeout : f->delay;
    return (int)n;
}
static void prepare(ev_wired *s, fixture *f)
{
    ev_wired_init(s);
    memset(f,0,sizeof *f);
    f->now = 123456;
    f->len = f->slice = sizeof reply;
    memcpy(f->input, reply, sizeof reply);
}
static void begin(ev_wired *s, fixture *f)
{
    prepare(s,f);
    assert(ev_wired_begin(s,&phone,control,f,tick,f) == EV_OK);
    assert(f->controls == 8 && s->phase == EV_WAIT_ACCESSORY);
}
static void connect_pair(ev_wired *s, fixture *f)
{
    begin(s,f);
    assert(ev_wired_attach(s,&android,cfg,sizeof cfg) == EV_OK);
    assert(s->phase == EV_NEED_PIPES && s->pipes.bulk_in == 0x82);
    assert(s->pipes.bulk_out == 3 && !f->reads && !f->writes);
}

static void successful(void)
{
    ev_wired s;
    fixture f;
    uint8_t scratch[EV_MAX_RESPONSE];
    unsigned count;
    for (count = 1; count <= sizeof reply; ++count) {
        size_t i;
        connect_pair(&s,&f);
        f.slice = count;
        f.delay = 3;
        memset(scratch,0xaa,sizeof scratch);
        assert(ev_wired_exchange(&s,&android,bulk,&f,scratch) == EV_OK);
        assert(s.phase == EV_VERSION_ACCEPTED && s.version.major == 1);
        assert(s.version.minor == 7 && s.version.status == 0);
        assert(!s.version.extension_size && f.writes == 1 && f.used == sizeof reply);
        for (i = 0; i < sizeof scratch; ++i) assert(!scratch[i]);
        assert(ev_wired_exchange(&s,&android,bulk,&f,scratch) == EV_ORDER);
        assert(f.writes == 1);
        ev_wired_stop(&s);
        assert(s.phase == EV_STOPPED && !s.port && !s.instance && !s.clock);
    }
    connect_pair(&s,&f);
    f.len = EV_MAX_RESPONSE;
    f.input[2] = 0x0f;
    f.input[3] = 0xfc;
    f.slice = 512;
    assert(ev_wired_exchange(&s,&android,bulk,&f,scratch) == EV_OK);
    assert(s.version.extension_size == EV_MAX_RESPONSE-12 && f.reads == 8);
}

static void ownership(void)
{
    ev_wired s;
    fixture f;
    ev_attachment a;
    uint8_t scratch[EV_MAX_RESPONSE];
    unsigned i;
    prepare(&s,&f);
    assert(ev_wired_exchange(&s,&android,bulk,&f,scratch) == EV_ORDER);
    assert(!f.writes);
    prepare(&s,&f);
    assert(ev_wired_begin(&s,&android,control,&f,tick,&f) == EV_ACCESSORY_MODE);
    assert(!f.controls);
    for (i=0;i<3;++i) {
        prepare(&s,&f);
        a=phone;
        if (i==0) a.port=0;
        if (i==1) a.instance=0;
        if (i==2) a.phone.authorised=0;
        assert(ev_wired_begin(&s,&a,control,&f,tick,&f) == EV_UNSELECTED);
        assert(!f.controls);
    }
    for (i=0;i<4;++i) {
        begin(&s,&f);
        a=android;
        if (i==0) a.port++;
        if (i==1) a.instance=phone.instance;
        if (i==2) a.phone.vid++;
        if (i==3) a.phone.authorised=0;
        assert(ev_wired_attach(&s,&a,cfg,sizeof cfg)==(i==3?EV_UNSELECTED:EV_WRONG_DEVICE));
        assert(s.phase == EV_STOPPED && !f.writes);
        assert(ev_wired_attach(&s,&android,cfg,sizeof cfg) == EV_ORDER);
        connect_pair(&s,&f);
        assert(ev_wired_exchange(&s,&a,bulk,&f,scratch)==(i==3?EV_UNSELECTED:EV_WRONG_DEVICE));
        assert(!f.writes);
    }
    begin(&s,&f);
    assert(ev_wired_attach(&s,&android,cfg,sizeof cfg-1) == EV_DESCRIPTOR);
    prepare(&s,&f);
    f.now=UINT64_MAX;
    assert(ev_wired_begin(&s,&phone,control,&f,tick,&f) == EV_CLOCK && !f.controls);
    prepare(&s,&f);
    f.control_failure=1;
    assert(ev_wired_begin(&s,&phone,control,&f,tick,&f) == EV_TRANSPORT);
    assert(f.controls == 1 && !f.writes);
}

static void faults(void)
{
    ev_wired s;
    fixture f;
    uint8_t scratch[EV_MAX_RESPONSE];
    unsigned i;
    begin(&s,&f);
    f.now += EV_ATTACH_MS;
    assert(ev_wired_attach(&s,&android,cfg,sizeof cfg) == EV_TIMEOUT);
    begin(&s,&f);
    f.now--;
    assert(ev_wired_attach(&s,&android,cfg,sizeof cfg) == EV_CLOCK);
    connect_pair(&s,&f);
    f.now += EV_ATTACH_MS;
    assert(ev_wired_exchange(&s,&android,bulk,&f,scratch) == EV_TIMEOUT);
    assert(!f.writes);
    for (i=0; i<10; ++i) {
        ev_result expected=EV_TRANSPORT;
        connect_pair(&s,&f);
        switch(i) {
        case 0: f.short_write=1; break;
        case 1: f.overrun=1; break;
        case 2: f.disconnect=1; break;
        case 3: f.len=11; break;
        case 4: f.late=1; expected=EV_TIMEOUT; break;
        case 5: f.slice=1; f.delay=500; expected=EV_TIMEOUT; break;
        case 6: f.input[10]=0xff; expected=EV_VERSION_REFUSED; break;
        case 7: f.input[7]=2; expected=EV_UNSUPPORTED; break;
        case 8: f.input[5]=3; expected=EV_FRAMING; break;
        case 9: f.input[1]=0x0b; expected=EV_FRAMING; break;
        }
        assert(ev_wired_exchange(&s,&android,bulk,&f,scratch) == expected);
        assert(s.result==expected && s.phase==EV_STOPPED && f.writes==1);
        assert(ev_wired_exchange(&s,&android,bulk,&f,scratch)==EV_ORDER);
        assert(f.writes==1);
    }
}

static void parser(void)
{
    ev_version v;
    uint8_t test[sizeof reply + 1] = {0};
    size_t i;
    assert(ev_parse_version(NULL,0,&v)==EV_INVALID);
    assert(ev_parse_version(reply,sizeof reply,NULL)==EV_INVALID);
    for(i=0;i<sizeof reply;++i) assert(ev_parse_version(reply,i,&v)==EV_MORE);
    memcpy(test,reply,sizeof reply);
    assert(ev_parse_version(test,sizeof test,&v)==EV_FRAMING);
    assert(ev_parse_version(test,EV_MAX_RESPONSE+1u,&v)==EV_FRAMING);
    for (i=0;i<256;++i) {
        test[1]=(uint8_t)i;
        assert(ev_parse_version(test,sizeof reply,&v)==(i==3?EV_OK:EV_FRAMING));
    }
    test[1]=3;
    /* Exhaustively check the byte order and every possible size and status. */
    for (i=0;i<65536;++i) {
        ev_result expected = (i<8 || i>EV_MAX_RESPONSE-4) ? EV_FRAMING :
                              i==8 ? EV_OK : EV_MORE;
        test[2]=(uint8_t)(i>>8); test[3]=(uint8_t)i;
        assert(ev_parse_version(test,sizeof reply,&v)==expected);
    }
    test[2]=0; test[3]=8;
    for (i=0;i<65536;++i) {
        test[10]=(uint8_t)(i>>8); test[11]=(uint8_t)i;
        assert(ev_parse_version(test,sizeof reply,&v)==(i?EV_VERSION_REFUSED:EV_OK));
        assert(v.status==i);
    }
}
int main(void)
{
    successful();
    ownership();
    faults();
    parser();
    puts("Wired USB tests passed: selection, version exchange, errors, lengths and status values.");
    return 0;
}
