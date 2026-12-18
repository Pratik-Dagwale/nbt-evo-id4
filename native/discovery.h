#ifndef EVOBENCH_DISCOVERY_H
#define EVOBENCH_DISCOVERY_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* One decrypted control message, including its big-endian message ID.
 * Accept only the six known, optional, length-delimited request fields.
 * Check outer framing and text encoding. Treat icons and session data
 * as opaque. Nothing is retained, logged or echoed. The caller owns the
 * decrypted buffer and must clear it when done. */
int ev_discovery_request(const uint8_t *data, size_t len);

/* Fixed bench offer, including the message ID. Video only, no vehicle
 * data. Returns the bytes written or 0 with the buffer untouched. The
 * transport must verify the session and encrypt this message before use. */
size_t ev_discovery_response(uint8_t *out, size_t capacity);

#ifdef __cplusplus
}
#endif
#endif
