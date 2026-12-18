#include "../discovery.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void request_tests(void)
{
    const uint8_t message[] = {
        0, 5,
        34, 3, 'T', 'e', 's',
        10, 1, 0xff,
        18, 0,
        26, 2, 0xfe, 0xff,
        42, 1, 'B',
        50, 4, 10, 2, 'A', 'B'
    };
    uint8_t tag[] = {0,5,0,0};
    const uint8_t duplicate[] = {0,5,34,0,18,0,34,0};
    const uint8_t overlong[] = {0,5,10,0x80,0};
    const uint8_t overflow[] = {0,5,10,0x80,0x80,0};
    const uint8_t incomplete[] = {0,5,10,0x80};
    static uint8_t largest[16001] = {0,5,10,0xfb,0x7c};
    size_t i;
    assert(!ev_discovery_request(NULL,2));
    assert(!ev_discovery_request(message,0));
    assert(!ev_discovery_request(message,1));
    for (i = 2; i <= sizeof message; ++i) {
        /* Only truncations at complete field boundaries remain valid. */
        int boundary = i==2 || i==7 || i==10 || i==12 || i==16 || i==19 || i==25;
        assert(ev_discovery_request(message,i) == boundary);
    }
    for (i = 0; i < 256; ++i) {
        int accepted = i==10 || i==18 || i==26 || i==34 || i==42 || i==50;
        tag[2] = (uint8_t)i;
        assert(ev_discovery_request(tag,sizeof tag) == accepted);
    }
    tag[0] = 1;
    assert(!ev_discovery_request(tag,2));
    tag[0] = 0;
    tag[1] = 6;
    assert(!ev_discovery_request(tag,2));
    assert(!ev_discovery_request(duplicate,sizeof duplicate));
    assert(!ev_discovery_request(overlong,sizeof overlong));
    assert(!ev_discovery_request(overflow,sizeof overflow));
    assert(!ev_discovery_request(incomplete,sizeof incomplete));
    assert(!ev_discovery_request(largest,15999));
    assert(ev_discovery_request(largest,16000));
    ++largest[3];
    assert(!ev_discovery_request(largest,sizeof largest));
}

static void text_tests(void)
{
    const uint8_t valid[] = {0,5,34,13,0xc2,0x80,0xe0,0xa0,0x80,
                             0xf0,0x90,0x80,0x80,0xf4,0x8f,0xbf,0xbf};
    const uint8_t invalid[][4] = {
        {0x80,0,0,0}, {0xc0,0x80,0,0}, {0xe0,0x9f,0xbf,0}, {0xed,0xa0,0x80,0},
        {0xf0,0x8f,0xbf,0xbf}, {0xf4,0x90,0x80,0x80}, {0xf5,0x80,0x80,0x80},
        {0xd0,0x20,0,0}, {0,0,0,0xe0}
    };
    uint8_t data[] = {0,5,42,4,0,0,0,0};
    size_t i;
    assert(ev_discovery_request(valid,sizeof valid));
    for (i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        memcpy(data+4,invalid[i],4);
        assert(!ev_discovery_request(data,sizeof data));
    }
}

static void response_tests(void)
{
    uint8_t buffer[36];
    const uint8_t *p = buffer+1;
    size_t i, j;
    assert(!ev_discovery_response(NULL,sizeof buffer));
    memset(buffer,0xa5,sizeof buffer);
    for (i = 0; i < 34; ++i) {
        assert(!ev_discovery_response(buffer+1,i));
        for (j = 0; j < sizeof buffer; ++j) assert(buffer[j]==0xa5);
    }
    assert(ev_discovery_response(buffer+1,34)==34);
    assert(buffer[0]==0xa5 && buffer[35]==0xa5);
    assert(!p[0] && p[1]==6);
    /* Check nesting against the actual end of the video descriptor. */
    assert(p[2]==10 && 4+p[3]==24 && p[4]==8 && p[5]==3);
    assert(p[6]==26 && 8+p[7]==24 && p[8]==8 && p[9]==3);
    assert(p[10]==34 && 12+p[11]==24);
    assert(p[12]==8 && p[13]==2 && p[14]==16 && p[15]==1);
    assert(p[16]==24 && !p[17] && p[18]==32 && p[21]==40);
    assert((p[19]&128) && (p[19]&127)+128*p[20]==240);
    assert((p[22]&128) && (p[22]&127)+128*p[23]==160);
    assert(p[24]==18 && p[25]==8 && !memcmp(p+26,"EvoBench",8));
    assert(!ev_discovery_request(p,34));
}

int main(void)
{
    request_tests();
    text_tests();
    response_tests();
    puts("Discovery request bounds, text and fixed video descriptor passed.");
    return 0;
}
