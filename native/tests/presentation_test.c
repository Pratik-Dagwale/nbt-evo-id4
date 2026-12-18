#include "../presentation.h"
#include <assert.h>
#include <stdio.h>

typedef struct {
    ev_presentation guard;
    ev_evidence state;
    int releases, fail;
} fixture;

static int give_back(void *opaque)
{
    fixture *f = opaque;
    assert(!f->guard.active);
    ++f->releases;
    return !f->fail;
}

static uint64_t sample(fixture *f, uint64_t now, int select, unsigned confirmed)
{
    f->state.sampled_ms = now;
    f->state.confirmed = confirmed;
    f->state.select = select;
    return ev_present_update(&f->guard, &f->state, now);
}

static uint64_t start(fixture *f)
{
    const fixture empty = {0};
    uint64_t t;
    *f = empty;
    f->state.link = 32;
    ev_present_init(&f->guard, give_back, f);
    assert(!sample(f, 1, 1, EV_ALL_CLEAR));
    assert(!sample(f, 2, 0, EV_ALL_CLEAR));
    t = sample(f, 3, 1, EV_ALL_CLEAR);
    assert(t && ev_present_allowed(&f->guard,t,3));
    assert(!ev_present_allowed(&f->guard,0,3));
    assert(!f->releases);
    return t;
}

static void camera(void)
{
    fixture f;
    uint64_t a = start(&f), b;
    assert(!sample(&f,4,0,EV_ALL_CLEAR & ~EV_REVERSE_CLEAR));
    assert(f.releases == 1);
    /* The camera can retain the layer even after leaving reverse. */
    assert(!sample(&f,5,0,EV_ALL_CLEAR & ~EV_CAMERA_CLEAR));
    assert(!sample(&f,6,1,EV_ALL_CLEAR & ~EV_DISPLAY_GRANTED));
    assert(!sample(&f,7,1,EV_ALL_CLEAR));
    assert(!sample(&f,8,0,EV_ALL_CLEAR));
    b = sample(&f,9,1,EV_ALL_CLEAR);
    assert(b && b != a);
    assert(!ev_present_allowed(&f.guard,a,10));
    assert(ev_present_allowed(&f.guard,b,10));
    assert(sample(&f,11,0,EV_ALL_CLEAR) == b);
    ev_present_stop(&f.guard,11);
    ev_present_stop(&f.guard,11);
    assert(!ev_present_allowed(&f.guard,b,11) && f.releases == 2);
}

static void priorities(void)
{
    fixture f;
    unsigned i;
    for (i = 0; i <= EV_ALL_CLEAR + 1; ++i) {
        uint64_t a = start(&f);
        if (i == EV_ALL_CLEAR) {
            assert(sample(&f,4,0,i)==a && !f.releases);
            ev_present_stop(&f.guard,11);
            continue;
        }
        assert(!sample(&f,4,0,i));
        assert(!ev_present_allowed(&f.guard,a,4));
        assert(f.releases == 1);
        assert(!sample(&f,5,1,EV_ALL_CLEAR));
    }
    start(&f);
    assert(!ev_present_update(&f.guard,NULL,4) && f.releases==1);
    start(&f);
    f.state.link++;
    assert(!sample(&f,4,0,EV_ALL_CLEAR) && f.releases==1);
    start(&f);
    f.state.link=0;
    assert(!sample(&f,4,0,EV_ALL_CLEAR) && f.releases==1);
    start(&f);
    assert(!sample(&f,4,-1,EV_ALL_CLEAR) && f.releases==1);
    start(&f);
    f.fail=1;
    assert(!sample(&f,4,0,EV_ALL_CLEAR & ~EV_CALL_CLEAR));
    assert(f.guard.fault && f.releases==1);
    assert(!sample(&f,5,0,EV_ALL_CLEAR) && !sample(&f,6,1,EV_ALL_CLEAR));
    ev_present_init(&f.guard,NULL,NULL);
    assert(!sample(&f,7,0,EV_ALL_CLEAR) && !sample(&f,8,1,EV_ALL_CLEAR));
    ev_present_init(&f.guard,give_back,&f);
    f.guard.generation=UINT64_MAX;
    assert(!sample(&f,9,0,EV_ALL_CLEAR) && !sample(&f,10,1,EV_ALL_CLEAR));
    assert(f.guard.fault);
}

static void freshness(void)
{
    fixture f;
    uint64_t a = start(&f);
    assert(ev_present_allowed(&f.guard,a,2+EV_FRESH_MS));
    assert(!ev_present_allowed(&f.guard,a,3+EV_FRESH_MS));
    assert(f.releases==1);
    start(&f);
    assert(!sample(&f,3+EV_FRESH_MS,1,EV_ALL_CLEAR) && f.releases==1);
    start(&f);
    ev_present_tick(&f.guard,3+EV_FRESH_MS);
    assert(f.releases==1);
    start(&f);
    assert(!sample(&f,6,0,0));
    assert(!sample(&f,6,0,EV_ALL_CLEAR)); /* delayed evidence */
    assert(!sample(&f,7,1,EV_ALL_CLEAR));
    start(&f);
    f.state.sampled_ms=2;
    assert(!ev_present_update(&f.guard,&f.state,4) && f.releases==1);
    start(&f);
    f.state.sampled_ms=5;
    assert(!ev_present_update(&f.guard,&f.state,4) && f.releases==1);
    start(&f);
    ev_present_tick(&f.guard,2);
    assert(f.guard.fault && f.releases==1);
    start(&f);
    ev_present_tick(&f.guard,UINT64_MAX);
    assert(f.guard.fault && f.releases==1);
}

static void stale_buttons(void)
{
    fixture f={0};
    f.state.link=42;
    assert(!sample(&f,1,0,EV_ALL_CLEAR));
    assert(!sample(&f,2,1,EV_ALL_CLEAR) && f.guard.fault);
    start(&f);
    ev_present_stop(&f.guard,10);
    /* A sample produced before stop but delivered after stop must fail. */
    f.state.sampled_ms=8;
    f.state.select=0;
    assert(!ev_present_update(&f.guard,&f.state,11));
    assert(!sample(&f,12,1,EV_ALL_CLEAR));
    assert(!sample(&f,13,0,EV_ALL_CLEAR));
    assert(!sample(&f,13,1,EV_ALL_CLEAR));
    assert(!sample(&f,14,1,EV_ALL_CLEAR));
    assert(!sample(&f,15,0,EV_ALL_CLEAR));
    assert(sample(&f,16,1,EV_ALL_CLEAR));
    ev_present_stop(&f.guard,17);
    assert(f.releases==2);
}

int main(void)
{
    stale_buttons();
    camera();
    priorities();
    freshness();
    puts("Presentation guard passed all 2048 signal combinations and interruption tests.");
    return 0;
}
