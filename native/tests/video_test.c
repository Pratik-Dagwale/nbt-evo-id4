#include "../video.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const uint8_t open_msg[] = {0,7,8,0,16,3};
static const uint8_t setup[] = {0x80,0};
static const uint8_t start[] = {0x80,1,8,1};
static const uint8_t param[] = {0,1,0,0,1,0x67,0x42,0,0,0,1,0x68,0x88};
static const uint8_t frame[] = {0,0,1,2,3,4,5,6,7,8,0,0,0,1,0x65,0x88};
static const uint8_t stop[] = {0x80,2};
static const uint8_t opened[] = {0,8,8,0};
static const uint8_t configured[] = {0x80,3,8,2,16,1,24,0};
static const uint8_t ack[] = {0x80,4,8,1,16,1};

typedef struct {
    ev_video v;
    uint8_t reply[33];
    size_t n, bytes;
    int ok, calls, timed;
    uint64_t stamp;
    const uint8_t *expect;
} fixture;

static int consume(void *ctx, const uint8_t *data, size_t size, uint64_t timestamp, int timed)
{
    fixture *f = ctx;
    assert(data == f->expect && !f->n);
    ++f->calls;
    f->stamp = timestamp;
    f->timed = timed;
    f->bytes = size;
    return f->ok;
}

static int send_msg(fixture *f, int control, const uint8_t *p, size_t n)
{
    int r;
    f->reply[32] = 0xab;
    f->n = 999;
    r = ev_video_handle(&f->v,control,p,n,consume,f,f->reply,&f->n);
    assert(f->reply[32]==0xab && f->n<=32);
    assert(r==1 || !f->n);
    return r;
}

static void check_reply(fixture *f, const uint8_t *p, size_t n)
{
    assert(f->n == n && !memcmp(f->reply,p,n));
}

static void begin(fixture *f, int steps)
{
    *f = (fixture){0};
    f->ok = 1;
    ev_video_init(&f->v);
    if (steps == 0) return;
    assert(send_msg(f,1,open_msg,sizeof open_msg)==1);
    check_reply(f,opened,sizeof opened);
    if (steps == 1) return;
    assert(send_msg(f,0,setup,sizeof setup)==1);
    check_reply(f,configured,sizeof configured);
    if (steps == 2) return;
    assert(send_msg(f,0,start,sizeof start)==1 && !f->n);
}

static void happy(void)
{
    fixture f;
    begin(&f,3);
    f.expect = param+2;
    assert(send_msg(&f,0,param,sizeof param)==1);
    assert(f.calls==1 && !f.timed && !f.stamp && f.bytes==sizeof param-2);
    check_reply(&f,ack,sizeof ack);
    f.expect = frame+10;
    assert(send_msg(&f,0,frame,sizeof frame)==1);
    assert(f.calls==2 && f.timed==1 && f.stamp==UINT64_C(0x0102030405060708));
    assert(f.bytes==sizeof frame-10);
    check_reply(&f,ack,sizeof ack);
    assert(send_msg(&f,0,stop,sizeof stop)==2);
    assert(!send_msg(&f,0,frame,sizeof frame) && f.calls==2);
}

static void variants(void)
{
    const uint8_t alt_open[] = {0,7,16,3};
    const uint8_t alt_setup[] = {0x80,0,8,0};
    const uint8_t alt_start[] = {0x80,1,16,0,8,255,255,255,255,7};
    const uint8_t alt_ack[] = {0x80,4,8,255,255,255,255,7,16,1};
    const uint8_t timed_param[] = {0,0,0,0,0,0,0,0,0,0,0,0,1,0x67,1};
    static uint8_t largest[EV_VIDEO_MESSAGE_LIMIT];
    fixture f;
    begin(&f,0);
    assert(send_msg(&f,1,alt_open,sizeof alt_open)==1);
    assert(send_msg(&f,0,alt_setup,sizeof alt_setup)==1);
    assert(send_msg(&f,0,alt_start,sizeof alt_start)==1);
    f.expect = timed_param+10;
    assert(send_msg(&f,0,timed_param,sizeof timed_param)==1);
    check_reply(&f,alt_ack,sizeof alt_ack);
    assert(f.timed && !f.stamp);
    assert(!send_msg(&f,0,stop,sizeof stop)); /* No timed slice. */
    begin(&f,3);
    memset(largest,0x55,sizeof largest);
    memcpy(largest,frame,sizeof frame);
    largest[14] = 0x41;
    f.expect = largest+10;
    assert(send_msg(&f,0,largest,sizeof largest)==1 && f.bytes==sizeof largest-10);
    assert(send_msg(&f,0,stop,sizeof stop)==2);
}

static void reject(int steps, int control, const uint8_t *p, size_t n)
{
    fixture f;
    begin(&f,steps);
    assert(!send_msg(&f,control,p,n));
    assert(!send_msg(&f,1,open_msg,sizeof open_msg));
    assert(!send_msg(&f,0,setup,sizeof setup));
    assert(!send_msg(&f,0,start,sizeof start) && !f.calls);
}

#define BAD(steps,control,...) do {\
    const uint8_t bytes[] = {__VA_ARGS__};\
    reject(steps,control,bytes,sizeof bytes);\
} while (0)

static void failures(void)
{
    fixture f;
    size_t n;
    for (n=0; n<sizeof frame; ++n) reject(3,0,frame,n);
    reject(0,1,NULL,0);
    reject(0,0,open_msg,sizeof open_msg);
    reject(0,2,open_msg,sizeof open_msg);
    reject(1,1,open_msg,sizeof open_msg);
    reject(1,1,setup,sizeof setup);
    reject(1,0,start,sizeof start);
    reject(2,0,frame,sizeof frame);
    reject(3,0,start,sizeof start);
    reject(3,0,stop,sizeof stop);
    reject(3,0,frame,EV_VIDEO_MESSAGE_LIMIT+1u);
    BAD(0,1,0,7,16,1);
    BAD(0,1,0,7,16,3,16,3);
    BAD(0,1,0,7,16,0x83,0);
    BAD(1,0,0x80,0,8,1);
    BAD(1,0,0x80,0,16,0);
    BAD(2,0,0x80,1,8,0);
    BAD(2,0,0x80,1,8,1,16,2);
    BAD(2,0,0x80,1,8,0x81);
    BAD(2,0,0x80,1,8,0xff,0xff,0xff,0xff,8);
    BAD(2,0,0x80,1,8,1,8,2);
    BAD(3,0,0,1,0,0,1,0xe5,1);
    BAD(3,0,0,1,0,0,1,0,1);
    BAD(3,0,0,1,0,0,1,0x65,0,0,1,0x65,1);
    BAD(3,0,0,1,0,0,1,0x65,1,0,0,1);
    BAD(3,0,0,1,0,0,2,0x65,1);
    BAD(3,0,0x80,8);
    begin(&f,3);
    f.expect = frame+10;
    f.ok = -1;
    assert(!send_msg(&f,0,frame,sizeof frame) && f.calls==1);
    assert(!send_msg(&f,0,frame,sizeof frame) && f.calls==1);
    begin(&f,3);
    assert(!ev_video_handle(&f.v,0,frame,sizeof frame,NULL,&f,f.reply,&f.n) && !f.n);
    begin(&f,3);
    assert(!ev_video_handle(&f.v,0,frame,sizeof frame,consume,&f,NULL,&f.n) && !f.n);
    assert(!ev_video_handle(NULL,0,frame,sizeof frame,consume,&f,f.reply,NULL));
}

int main(void)
{
    happy();
    variants();
    failures();
    puts("Video channel passed ordering, framing, timestamps, bounds and sink refusal tests.");
    return 0;
}
