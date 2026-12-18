#include "aoa.h"

/* Android Open Accessory 1.0, compatible subset of 2.0.
 * https://source.android.com/docs/core/interaction/accessories/aoa
 * https://source.android.com/docs/core/interaction/accessories/aoa2 */
enum {
    USB_REQUEST_IN = 0xc0, USB_REQUEST_OUT = 0x40,
    GET_PROTOCOL = 51, SEND_STRING = 52, START_ACCESSORY = 53,
    CONTROL_TIMEOUT_MS = 1000,
    GOOGLE_VID = 0x18d1, AOA_ONLY = 0x2d00, AOA_WITH_ADB = 0x2d01
};

static uint16_t little16(const uint8_t *b)
{
    return (uint16_t)((uint16_t)b[0] | (uint16_t)((uint16_t)b[1] << 8));
}

static aoa_result selected(const aoa_phone *phone)
{
    if (!phone) return AOA_INVALID;
    if (phone->authorised != 1) return AOA_DENIED;
    if (!phone->vid || !phone->pid || phone->vid == 0xffff || phone->pid == 0xffff)
        return AOA_INVALID;
    return AOA_READY;
}

int aoa_is_accessory(const aoa_phone *phone)
{
    return phone && phone->vid == GOOGLE_VID &&
           (phone->pid == AOA_ONLY || phone->pid == AOA_WITH_ADB);
}

aoa_result aoa_negotiate(const aoa_phone *phone, aoa_control_fn transfer, void *ctx)
{
    /* Version must be supplied for compatibility with older Android devices.
     * Android uses the first two fields as app dispatch selectors. The
     * description identifies the test project. URI and serial are empty.
     * See github.com/mrmees/open-android-auto, 01-transport-setup.md, and
     * github.com/JanRi3D/OpenAuto, docs/protocol-reference.md. */
    static const char identity[6][32] = {
        "Android", "Android Auto", "EvoBench wired development", "2.0.1", "", ""
    };
    uint8_t buf[sizeof identity[0]] = {0};
    uint16_t version, i;
    aoa_result state = selected(phone);
    if (state != AOA_READY) return state;
    if (aoa_is_accessory(phone)) return AOA_READY;
    if (phone->vid == GOOGLE_VID && phone->pid >= 0x2d02 && phone->pid <= 0x2d05)
        return AOA_UNSUPPORTED; /* Existing audio modes are outside this profile. */
    if (!transfer) return AOA_INVALID;

    if (transfer(ctx, USB_REQUEST_IN, GET_PROTOCOL, 0, 0, buf, 2,
                 CONTROL_TIMEOUT_MS) != 2) return AOA_IO;
    version = little16(buf);
    if (version != 1 && version != 2) return AOA_UNSUPPORTED;

    for (i = 0; i < 6; ++i) {
        uint16_t n = 0;
        do {
            if (n >= sizeof buf) return AOA_INVALID;
            buf[n] = (uint8_t)identity[i][n];
        } while (buf[n++] != 0);
        if (transfer(ctx, USB_REQUEST_OUT, SEND_STRING, 0, i, buf, n,
                     CONTROL_TIMEOUT_MS) != n) return AOA_IO;
    }
    if (transfer(ctx, USB_REQUEST_OUT, START_ACCESSORY, 0, 0, NULL, 0,
                 CONTROL_TIMEOUT_MS) != 0) return AOA_IO;
    return AOA_REENUMERATE;
}

static unsigned bulk_speed(uint16_t packet)
{
    switch (packet) {
        case 8: case 16: case 32: case 64: return 1;
        case 512: return 2;
        case 1024: return 3;
        default: return 0;
    }
}

/* Deliberately narrow Android gadget layout. Only the default configuration,
 * alternate setting zero, one unambiguous pair of bulk endpoints per function
 * and no streams are supported. All descriptors are bounded by size. */
aoa_result aoa_parse_config(const aoa_phone *phone, const uint8_t *bytes,
                            size_t size, aoa_endpoints *out)
{
    size_t pos = 9;
    uint16_t used[2] = {0, 0};
    unsigned interfaces, iface, speed = 0;
    aoa_endpoints ep = {0};
    aoa_result state;
    if (!out) return AOA_INVALID;
    *out = ep;
    state = selected(phone);
    if (state != AOA_READY) return state;
    if (!bytes) return AOA_INVALID;
    if (!aoa_is_accessory(phone)) return AOA_UNSUPPORTED;
    interfaces = phone->pid == AOA_ONLY ? 1u : 2u;
    if (size < 9 || size > 79 || bytes[0] != 9 || bytes[1] != 2 ||
        little16(bytes + 2) != size || bytes[4] != interfaces || bytes[5] != 1 ||
        (bytes[7] & 0x9fu) != 0x80u)
        return AOA_BAD_DESCRIPTOR;
    ep.configuration = bytes[5];
    for (iface = 0; iface < interfaces; ++iface) {
        unsigned directions = 0, j;
        const uint8_t *d = bytes + pos;
        /* Platform accessory interface ff/ff/00. The optional ADB function
         * ff/42/01 is only validated for layout and address collisions. */
        if (size - pos < 9 || d[0] != 9 || d[1] != 4 || d[2] != iface ||
            d[3] != 0 || d[4] != 2 || d[5] != 0xff ||
            d[6] != (iface ? 0x42 : 0xff) || d[7] != (iface ? 1 : 0))
            return AOA_BAD_DESCRIPTOR;
        if (iface == 0) ep.interface_number = d[2];
        pos += 9;
        for (j = 0; j < 2; ++j) {
            uint8_t address;
            uint16_t packet, bit;
            unsigned direction, rate;
            d = bytes + pos;
            if (size - pos < 7 || d[0] != 7 || d[1] != 5 || d[3] != 2)
                return AOA_BAD_DESCRIPTOR;
            address = d[2];
            if (!(address & 15u) || (address & 0x70u)) return AOA_BAD_DESCRIPTOR;
            direction = address >> 7;
            bit = (uint16_t)(1u << (address & 15u));
            if ((used[direction] & bit) || (directions & (1u << direction)))
                return AOA_BAD_DESCRIPTOR;
            used[direction] |= bit;
            directions |= 1u << direction;
            packet = little16(d + 4);
            rate = bulk_speed(packet);
            if (!rate || (speed && rate != speed)) return AOA_BAD_DESCRIPTOR;
            speed = rate;
            pos += 7;
            if (speed == 3) {
                /* USB 3.x SuperSpeed endpoint companion, no bulk streams. */
                d = bytes + pos;
                if (size - pos < 6 || d[0] != 6 || d[1] != 0x30 ||
                    d[2] > 15 || d[3] != 0 || little16(d + 4) != 0)
                    return AOA_BAD_DESCRIPTOR;
                pos += 6;
            }
            if (iface == 0) {
                if (direction) {
                    ep.bulk_in = address;
                    ep.in_packet_size = packet;
                } else {
                    ep.bulk_out = address;
                    ep.out_packet_size = packet;
                }
            }
        }
    }
    if (pos != size) return AOA_BAD_DESCRIPTOR;
    *out = ep;
    return AOA_READY;
}
