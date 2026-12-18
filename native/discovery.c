#include "discovery.h"

/* Accept UTF-8 scalar values only. No decoding or copying to C strings. */
static int valid_text(const uint8_t *p, size_t n)
{
    while (n) {
        uint8_t lead = *p++;
        unsigned count;
        --n;
        if (lead < 0x80) continue;
        if (lead < 0xc2 || lead > 0xf4) return 0;
        count = lead < 0xe0 ? 1u : lead < 0xf0 ? 2u : 3u;
        if (count > n) return 0;
        /* Reject overlong forms, surrogates and values above U+10FFFF. */
        if ((lead == 0xe0 && *p < 0xa0) || (lead == 0xed && *p >= 0xa0) ||
            (lead == 0xf0 && *p < 0x90) || (lead == 0xf4 && *p >= 0x90))
            return 0;
        n -= count;
        while (count) {
            if ((*p++ & 0xc0) != 0x80) return 0;
            --count;
        }
    }
    return 1;
}

int ev_discovery_request(const uint8_t *data, size_t len)
{
    size_t pos = 2;
    unsigned seen = 0;
    if (!data || len < 2 || len > 16000 || data[0] != 0 || data[1] != 5)
        return 0;
    while (pos < len) {
        uint8_t key = data[pos++];
        unsigned field = key >> 3;
        size_t size;
        if ((key & 7u) != 2 || !field || field > 6 || (seen & (1u << field)))
            return 0;
        seen |= 1u << field;
        /* At this size limit a canonical length needs at most two bytes. */
        if (pos == len) return 0;
        size = data[pos++];
        if (size & 0x80) {
            if (pos == len || !data[pos] || data[pos] >= 0x80) return 0;
            size = (size & 0x7f) | ((size_t)data[pos++] << 7);
        }
        if (size > len - pos) return 0;
        if ((field == 4 || field == 5) && !valid_text(data + pos, size))
            return 0;
        pos += size;
    }
    return 1;
}

size_t ev_discovery_response(uint8_t *out, size_t capacity)
{
    /* Fixed protobuf layout following the OpenAuto community reference.
     * Only the synthetic 1280 x 480 profile is represented here. */
    static const uint8_t response[] = {
        0x00, 0x06,             /* ServiceDiscoveryResponse */
        0x0a, 20,               /* ChannelDescriptor */
          0x08, 3,              /* Video channel 3 */
          0x1a, 16,             /* AVChannel */
            0x08, 3,            /* H.264 */
            0x22, 12,           /* VideoConfig */
              0x08, 2,          /* 1280 x 720 */
              0x10, 1,          /* 30 fps in this profile */
              0x18, 0,          /* No horizontal margins */
              0x20, 0xf0, 1,    /* 240 total vertical margin pixels */
              0x28, 0xa0, 1,    /* 160 dpi */
        0x12, 8, 'E','v','o','B','e','n','c','h'
    };
    size_t i;
    if (!out || capacity < sizeof response) return 0;
    for (i = 0; i < sizeof response; ++i) out[i] = response[i];
    return sizeof response;
}
