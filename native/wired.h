#ifndef EVOBENCH_WIRED_H
#define EVOBENCH_WIRED_H

#include "aoa.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Wired Android Auto development library. Single owner, no background work.
 * Callbacks must be synchronous, must not re-enter the library and must
 * enforce the supplied timeout on their own USB handle. A negative transfer
 * result, disconnect or ambiguous device identity is terminal. */
typedef int (*ev_bulk_fn)(void *context, uint8_t endpoint, uint8_t *data,
                          uint16_t length, unsigned timeout_ms);
typedef uint64_t (*ev_clock_fn)(void *context); /* monotonic ms or UINT64_MAX on error */

typedef enum {
    EV_IDLE = 0, EV_CONTROL, EV_WAIT_ACCESSORY, EV_NEED_PIPES,
    EV_EXCHANGING, EV_VERSION_ACCEPTED, EV_STOPPED
} ev_phase;

typedef enum {
    EV_OK = 0, EV_MORE = 1, EV_INVALID = -1, EV_ORDER = -2, EV_UNSELECTED = -3,
    EV_WRONG_DEVICE = -4, EV_ACCESSORY_MODE = -5, EV_DESCRIPTOR = -6,
    EV_TIMEOUT = -7, EV_TRANSPORT = -8, EV_FRAMING = -9,
    EV_VERSION_REFUSED = -10, EV_UNSUPPORTED = -11, EV_CLOCK = -12,
    EV_TLS_ERROR = -13, EV_VERSION_EXTENSION = -14
} ev_result;

typedef struct {
    aoa_phone phone;
    /* Nonzero transient tokens from the host. Same hub chain / port across
     * re-enumeration, different instance per USB connection. Never use VINs,
     * serials or USB addresses as tokens. The host must independently confirm
     * the selected phone after reconnect. A port alone is not authentication. */
    uint64_t port;
    uint64_t instance;
} ev_attachment;

typedef struct {
    uint16_t major, minor, status, extension_size;
} ev_version;

enum {
    EV_VERSION_REQUEST_SIZE = 10,
    EV_MAX_RESPONSE = 4096,
    EV_ATTACH_MS = 10000,
    EV_EXCHANGE_MS = 5000
};

/* Initialise with ev_wired_init. Treat the fields as read-only. The host
 * retains all physical handles and closes them on every exit. */
typedef struct {
    ev_phase phase;
    ev_result result;
    ev_clock_fn clock;
    void *clock_context;
    uint64_t port, instance, since, last;
    uint16_t pid;
    aoa_endpoints pipes;
    ev_version version;
} ev_wired;

void ev_wired_init(ev_wired *s);
void ev_wired_stop(ev_wired *s);

/* Begin only on an explicitly selected Android phone in normal USB mode.
 * EV_OK means the phone has been asked to change USB mode. Retire the
 * original handle. No pre-existing accessory is adopted. */
ev_result ev_wired_begin(ev_wired *s, const ev_attachment *device,
                         aoa_control_fn control, void *control_context,
                         ev_clock_fn clock, void *clock_context);

/* Submit the complete, active configuration from the newly selected device.
 * On success the host may open only s->pipes on the authorised interface. */
ev_result ev_wired_attach(ev_wired *s, const ev_attachment *device,
                          const uint8_t *configuration, size_t length);

/* Send one version request, read a bounded reply, then stop before TLS.
 * Success confirms version exchange only. No display or authentication.
 * The scratch buffer is overwritten and cleared. It must be disjoint from
 * the USB driver's own transfer buffers and the ev_wired structure. */
ev_result ev_wired_exchange(ev_wired *s, const ev_attachment *device,
                             ev_bulk_fn bulk, void *bulk_context,
                             uint8_t scratch[EV_MAX_RESPONSE]);

/* Same offer on the accessory path and the optional developer server path.
 * No transport, session or device state is changed by this encoder. */
void ev_version_request(uint8_t out[EV_VERSION_REQUEST_SIZE]);

/* The prefix parser accepts exactly one unencrypted, single-frame version
 * reply. Split USB reads are fine. Multiple protocol frames are rejected. */
ev_result ev_parse_version(const uint8_t *bytes, size_t length, ev_version *out);

#ifdef __cplusplus
}
#endif
#endif
