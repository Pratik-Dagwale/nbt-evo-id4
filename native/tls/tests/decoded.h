#ifndef EV_DECODED_TEST_H
#define EV_DECODED_TEST_H
#include "../../codec/avc.h"

/* Only for the FFmpeg-backed, in-process encrypted stream test. */
enum interruption { NORMAL, CAMERA, REVERSE, WARNING, STALE, SURFACE, REJECT_RENDER };
enum { STOP_FRAME=12 };
typedef struct {
    ev_presentation guard;
    ev_avc *decoder;
    FILE *dest;
    enum interruption fault;
    unsigned samples, renders, releases;
} monitor;

static int release_view(void *context)
{
    monitor *m=context;
    assert(!m->guard.active && ++m->releases==1);
    return 1;
}

static int refresh(void *context, ev_output_grant *grant, uint64_t *now)
{
    monitor *m=context;
    unsigned frame=m->samples/2, before_submit=m->samples%2;
    ev_evidence event={17,10002+33*frame+before_submit,EV_ALL_CLEAR,0};
    uint64_t surface=15;
    ++m->samples;
    /* Deliver the interrupt after decode but before the renderer. */
    if (before_submit && frame+1==STOP_FRAME) {
        switch (m->fault) {
        case CAMERA: event.confirmed&=~EV_CAMERA_CLEAR; break;
        case REVERSE: event.confirmed&=~EV_REVERSE_CLEAR; break;
        case WARNING: event.confirmed&=~EV_WARNINGS_CLEAR; break;
        case STALE: event.sampled_ms+=EV_FRESH_MS; break;
        case SURFACE: surface++; break;
        default: break;
        }
    }
    *now=event.sampled_ms;
    *grant=(ev_output_grant){event.link,0,surface,1280,480,1280,720,1,0,240};
    grant->ticket=ev_present_update(&m->guard,&event,*now);
    return grant->ticket!=0;
}

static int render(void *context, const ev_output_view *view)
{
    monitor *m=context;
    const ev_video_rect *r=&view->viewport.source;
    unsigned i;
    assert(m->guard.active && !m->releases && view->surface==15);
    assert(view->format==EV_I420 && !r->x && r->y==120 && r->width==1280 && r->height==480);
    assert(m->samples==2*(m->renders+1));
    if (m->fault!=NORMAL && m->renders+1==STOP_FRAME) {
        assert(m->fault==REJECT_RENDER);
        return 0;
    }
    if (m->dest) for (i=0;i<3;i++) {
        const ev_plane *plane=&view->planes[i];
        size_t row, width=i?640:1280, height=i?240:480;
        assert(plane->stride>=width && plane->bytes==(height-1)*plane->stride+width);
        for (row=0;row<height;row++)
            assert(fwrite(plane->data+row*plane->stride,1,width,m->dest)==width);
    }
    ++m->renders;
    return 1;
}

static void begin_decode(monitor *m, enum interruption mode)
{
    ev_evidence e={17,10000,EV_ALL_CLEAR,0};
    m->fault=mode;
    ev_present_init(&m->guard,release_view,m);
    assert(!ev_present_update(&m->guard,&e,e.sampled_ms));
    e.select=1;
    e.sampled_ms++;
    assert(ev_present_update(&m->guard,&e,e.sampled_ms));
    m->decoder=ev_avc_create(&m->guard,refresh,render,m);
    assert(m->decoder && !m->samples && !m->renders);
    if (mode==NORMAL) {
        m->dest=fopen("inline.yuv","wb");
        assert(m->dest);
    }
}

static void finish_decode(monitor *m, unsigned acks)
{
    assert(m->renders==acks);
    if (m->fault==NORMAL) {
        assert(acks==PATTERN_FRAMES && m->samples==2*acks);
        assert(ev_avc_finish(m->decoder)==1);
        assert(!fclose(m->dest));
    } else {
        assert(acks==STOP_FRAME-1 && m->samples==2*STOP_FRAME);
    }
    assert(!m->guard.active && m->releases==1);
    assert(!ev_avc_finish(m->decoder));
    ev_avc_destroy(m->decoder);
    assert(m->releases==1);
}
/* Additional decoder tests run on the same private x264 output. */
static size_t load_unit(const char *path, uint8_t *buf)
{
    FILE *f=fopen(path,"rb");
    size_t len;
    assert(f);
    len=fread(buf,1,EV_VIDEO_MESSAGE_LIMIT,f);
    assert(len && feof(f) && !ferror(f) && !fclose(f));
    return len;
}

static void codec_cases(void)
{
    uint8_t *config=malloc(EV_VIDEO_MESSAGE_LIMIT), *idr=malloc(EV_VIDEO_MESSAGE_LIMIT);
    uint8_t *small=malloc(EV_VIDEO_MESSAGE_LIMIT);
    size_t cn, in, sn;
    unsigned i;
    assert(config && idr && small);
    cn=load_unit("config.bin",config);
    in=load_unit("idr.au",idr);
    sn=load_unit("small.264",small);
    for (i=0;i<8;++i) {
        monitor m={0};
        ev_avc *d;
        begin_decode(&m,CAMERA); /* first frame is clear, no output file */
        d=m.decoder;
        if (i<=3) {
            assert(ev_avc_sink(d,config,cn,0,0)==1 && !m.samples && !m.renders);
            if (i==0 || i==1) {
                assert(ev_avc_sink(d,idr,in,1,1)==1 && m.renders==1);
                if (i==0) assert(ev_avc_finish(d)==1);
                else assert(!ev_avc_sink(d,idr,in,1,1)); /* repeated timestamp */
            } else if (i==2) assert(!ev_avc_sink(d,config,cn,0,0));
            else assert(!ev_avc_finish(d)); /* no picture */
        } else if (i==4) assert(!ev_avc_sink(d,idr,in,1,1));
        else if (i==5) assert(!ev_avc_sink(d,small,sn,1,1));
        else if (i==6) assert(!ev_avc_sink(d,idr,in,0,0));
        else assert(!ev_avc_sink(d,config,cn,1,0));
        assert(m.renders==(i<=1 ? 1u : 0u) && m.releases==1 && !m.guard.active);
        assert(!ev_avc_sink(d,config,cn,0,0) && !ev_avc_finish(d));
        ev_avc_destroy(d);
        assert(m.releases==1);
    }
    free(small);
    free(idr);
    free(config);
    puts("Eight separate configuration, time and resolution decoder cases passed.");
}
#endif
