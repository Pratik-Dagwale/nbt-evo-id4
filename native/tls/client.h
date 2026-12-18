#ifndef EVOBENCH_TLS_CLIENT_H
#define EVOBENCH_TLS_CLIENT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Offline host experiment, OpenSSL 3, TLS 1.2. No sockets, USB or AAP.
 * Caller owns the files, timing, transport and destruction of this object.
 * Single owner. Do not reuse an object for a new connection. */
typedef struct ev_tls_client ev_tls_client;

/* All parameters required. PEM trust anchors, PEM client certificate chain,
 * matching PEM key and exact ASCII DNS SAN of a controlled test server.
 * No default roots, wildcard matching, CN fallback or password prompt. */
ev_tls_client *ev_tls_create(const char *ca_file, const char *cert_file,
                             const char *key_file, const char *peer_name);
void ev_tls_destroy(ev_tls_client *tls);

/* First call with zero input bytes emits ClientHello. Subsequent calls
 * consume nonempty peer bytes (256 KiB cumulative maximum). A partial
 * input record can generate zero output. On 0 (continue) or 1 (complete)
 * deliver all *out_len bytes, including any final output. On -1 (failure)
 * discard the session. Capacity must fit the entire generated flight.
 * The caller must enforce a deadline. This step accepts handshake data only.
 * Completion proves the peer identity and local client signature exchange.
 * Tests must independently check that the server verified the client. */
int ev_tls_step(ev_tls_client *tls, const uint8_t *in, size_t in_len,
                uint8_t *out, size_t capacity, size_t *out_len);

/* One complete TLS 1.2 AES-GCM application record per call. The overhead
 * includes the five-byte record header. Supply distinct buffers. Only use
 * after a successful handshake and delivery of the final flight. Open takes
 * a wire record and returns plaintext. Seal does the reverse. A result of
 * 1 means *out_len bytes were produced. Any failure returns 0 with no
 * output and permanently invalidates the client, as does restarting the
 * handshake. Never retry a partial transport write on the same session. */
enum { EV_TLS_RECORD_LIMIT = 16384, EV_TLS_RECORD_OVERHEAD = 29 };
int ev_tls_open_record(ev_tls_client *tls, const uint8_t *in, size_t in_len,
                       uint8_t *out, size_t capacity, size_t *out_len);
int ev_tls_seal_record(ev_tls_client *tls, const uint8_t *in, size_t in_len,
                       uint8_t *out, size_t capacity, size_t *out_len);

#ifdef __cplusplus
}
#endif
#endif
