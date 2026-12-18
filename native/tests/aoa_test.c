/* In-memory fixtures only. This test never discovers a USB device. */
#include "../aoa.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    unsigned calls, version, fail_call;
    int excess;
} script;

static int control(void *ctx, uint8_t type, uint8_t request, uint16_t value,
                   uint16_t index, uint8_t *data, uint16_t length, unsigned timeout)
{
    static const char *const expected[] = {
        "Android", "Android Auto", "EvoBench wired development", "2.0.1", "", ""
    };
    script *s = (script *)ctx;
    unsigned step = ++s->calls;
    assert(step <= 8 && value == 0 && timeout == 1000);
    if (step == 1) {
        assert(type == 0xc0 && request == 51 && index == 0 && length == 2 && data);
        data[0] = (uint8_t)s->version;
        data[1] = (uint8_t)(s->version >> 8);
    } else if (step < 8) {
        assert(type == 0x40 && request == 52 && index == step-2);
        assert(data && length == strlen(expected[index]) + 1 && length <= 256);
        assert(memcmp(data, expected[index], length) == 0);
        memset(data, 0xab, length); /* ensure next transfer does not reuse data */
    } else {
        assert(type == 0x40 && request == 53 && !index && !length && !data);
    }
    return step == s->fail_call ? length + s->excess : length;
}

static void negotiation(void)
{
    aoa_phone p = {0x1234, 0x5678, 0};
    script s = {0, 2, 0, 0};
    unsigned v, fail;
    int n;
    assert(!aoa_is_accessory(NULL));
    assert(aoa_negotiate(NULL, control, &s) == AOA_INVALID);
    assert(aoa_negotiate(&p, control, &s) == AOA_DENIED);
    p.authorised = -1;
    assert(aoa_negotiate(&p, control, &s) == AOA_DENIED);
    p.authorised = 1;
    assert(aoa_negotiate(&p, NULL, &s) == AOA_INVALID);
    p.pid = 0xffff;
    assert(aoa_negotiate(&p, control, &s) == AOA_INVALID);
    p.pid = 0x2d00;
    assert(!aoa_is_accessory(&p)); /* wrong vendor */
    p.vid = 0;
    assert(aoa_negotiate(&p, control, &s) == AOA_INVALID);
    p.vid = 0x18d1;
    for (p.pid = 0x2d00; p.pid <= 0x2d05; ++p.pid) {
        int usable = p.pid <= 0x2d01;
        assert(aoa_is_accessory(&p) == usable);
        assert(aoa_negotiate(&p, control, &s) == (usable ? AOA_READY : AOA_UNSUPPORTED));
        p.authorised = 0;
        assert(aoa_negotiate(&p, control, &s) == AOA_DENIED);
        p.authorised = 1;
    }
    assert(!s.calls);
    p.pid = 0x4ee1;
    for (v = 0; v < 5; ++v) {
        int supported = v == 1 || v == 2;
        s.calls = 0;
        s.version = v == 4 ? 0x0100 : v; /* reversed byte order stays unsupported */
        assert(aoa_negotiate(&p, control, &s) ==
               (supported ? AOA_REENUMERATE : AOA_UNSUPPORTED));
        assert(s.calls == (supported ? 8u : 1u));
    }
    s.version = 2;
    for (fail = 1; fail <= 8; ++fail) {
        s.fail_call = fail;
        for (n = -2; n <= 1; ++n) {
            if (n == 0) continue;
            s.calls = 0;
            s.excess = n == -2 ? -100 : n; /* failure, short or oversized */
            assert(aoa_negotiate(&p, control, &s) == AOA_IO);
            assert(s.calls == fail);
        }
    }
}

static const uint8_t simple[] = {
    9, 2, 32, 0, 1, 1, 0, 0x80, 50,
    9, 4, 0, 0, 2, 0xff, 0xff, 0, 0,
    7, 5, 0x03, 2, 64, 0, 0,
    7, 5, 0x83, 2, 64, 0, 0
};

static const uint8_t composite[] = {
    9, 2, 55, 0, 2, 1, 0, 0xc0, 50,
    9, 4, 0, 0, 2, 0xff, 0xff, 0, 0,
    7, 5, 0x81, 2, 0, 2, 0,
    7, 5, 0x02, 2, 0, 2, 0,
    9, 4, 1, 0, 2, 0xff, 0x42, 1, 0,
    7, 5, 0x83, 2, 0, 2, 0,
    7, 5, 0x04, 2, 0, 2, 0
};

static const uint8_t superspeed[] = {
    9, 2, 79, 0, 2, 1, 0, 0x80, 50,
    9, 4, 0, 0, 2, 0xff, 0xff, 0, 0,
    7, 5, 0x85, 2, 0, 4, 0, 6, 0x30, 0, 0, 0, 0,
    7, 5, 0x06, 2, 0, 4, 0, 6, 0x30, 0, 0, 0, 0,
    9, 4, 1, 0, 2, 0xff, 0x42, 1, 0,
    7, 5, 0x87, 2, 0, 4, 0, 6, 0x30, 0, 0, 0, 0,
    7, 5, 0x08, 2, 0, 4, 0, 6, 0x30, 0, 0, 0, 0
};

static void check_cleared(const aoa_endpoints *ep)
{
    assert(!ep->configuration && !ep->interface_number &&
           !ep->bulk_in && !ep->bulk_out &&
           !ep->in_packet_size && !ep->out_packet_size);
}

static void descriptors(void)
{
    static const struct { unsigned pos; uint8_t value; } invalid[] = {
        {0, 8}, {1, 1}, {2, 54}, {3, 1}, {4, 1}, {5, 2}, {7, 0},
        {9, 0}, {10, 5}, {11, 2}, {12, 1}, {13, 1}, {14, 0}, {15, 0x42},
        {16, 1}, {18, 255}, {19, 4}, {20, 0}, {20, 0x80}, {20, 0xf1},
        {21, 3}, {22, 1}, {23, 4}, {23, 0}, {27, 0x82}, {30, 1},
        {34, 0}, {38, 0xff}, {39, 0}, {43, 0x81}, {50, 2}, {51, 3}
    };
    aoa_phone p = {0x18d1, 0x2d00, 1};
    aoa_endpoints ep;
    uint8_t copy[sizeof superspeed + 1];
    size_t i;
    assert(aoa_parse_config(&p, simple, sizeof simple, &ep) == AOA_READY);
    assert(ep.configuration == 1 && !ep.interface_number);
    assert(ep.bulk_in == 0x83 && ep.bulk_out == 3);
    assert(ep.in_packet_size == 64 && ep.out_packet_size == 64);
    memcpy(copy, simple, sizeof simple);
    for (i = 8; i <= 64; i *= 2) {
        copy[22] = (uint8_t)i;
        assert(aoa_parse_config(&p, copy, sizeof simple, &ep) == AOA_READY);
        assert(ep.out_packet_size == i && ep.in_packet_size == 64);
    }
    memcpy(copy, superspeed, 44);
    copy[2] = 44;
    copy[4] = 1;
    assert(aoa_parse_config(&p, copy, 44, &ep) == AOA_READY);
    assert(ep.bulk_in == 0x85 && ep.bulk_out == 6 && ep.in_packet_size == 1024);
    assert(aoa_parse_config(&p, NULL, 0, &ep) == AOA_INVALID);
    check_cleared(&ep);
    assert(aoa_parse_config(&p, simple, sizeof simple, NULL) == AOA_INVALID);
    assert(aoa_parse_config(&p, composite, sizeof composite, &ep) == AOA_BAD_DESCRIPTOR);
    p.pid = 0x2d01;
    assert(aoa_parse_config(&p, simple, sizeof simple, &ep) == AOA_BAD_DESCRIPTOR);
    assert(aoa_parse_config(&p, composite, sizeof composite, &ep) == AOA_READY);
    assert(ep.bulk_in == 0x81 && ep.bulk_out == 2 && !ep.interface_number);
    assert(ep.in_packet_size == 512 && ep.out_packet_size == 512);
    assert(aoa_parse_config(&p, superspeed, sizeof superspeed, &ep) == AOA_READY);
    assert(ep.bulk_in == 0x85 && ep.bulk_out == 6 && !ep.interface_number);
    assert(ep.in_packet_size == 1024 && ep.out_packet_size == 1024);
    p.authorised = 0;
    assert(aoa_parse_config(&p, composite, sizeof composite, &ep) == AOA_DENIED);
    check_cleared(&ep);
    p.authorised = 1;
    p.pid = 0x2d03;
    assert(aoa_parse_config(&p, composite, sizeof composite, &ep) == AOA_UNSUPPORTED);
    p.pid = 0x2d01;
    for (i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        memcpy(copy, composite, sizeof composite);
        copy[invalid[i].pos] = invalid[i].value;
        assert(aoa_parse_config(&p, copy, sizeof composite, &ep) == AOA_BAD_DESCRIPTOR);
        check_cleared(&ep);
    }
    memcpy(copy, superspeed, sizeof superspeed);
    for (i = 0; i < sizeof superspeed; ++i) {
        copy[2] = (uint8_t)i;
        assert(aoa_parse_config(&p, copy, i, &ep) == AOA_BAD_DESCRIPTOR);
        check_cleared(&ep);
    }
    copy[2] = sizeof copy;
    assert(aoa_parse_config(&p, copy, sizeof copy, &ep) == AOA_BAD_DESCRIPTOR);
    for (i = 25; i < 31; ++i) {
        memcpy(copy, superspeed, sizeof superspeed);
        copy[i] = 0xff;
        assert(aoa_parse_config(&p, copy, sizeof superspeed, &ep) == AOA_BAD_DESCRIPTOR);
    }
    memcpy(copy, composite, sizeof composite);
    copy[2] = sizeof composite + 1;
    assert(aoa_parse_config(&p, copy, sizeof composite + 1, &ep) == AOA_BAD_DESCRIPTOR);
}

int main(void)
{
    negotiation();
    descriptors();
    puts("AOA negotiation and USB descriptor tests passed");
    return 0;
}
