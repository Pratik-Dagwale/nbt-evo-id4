#include "client.h"
#include "link.h"

#include <openssl/crypto.h>
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#include <stdlib.h>
#include <string.h>

#if !defined(OPENSSL_VERSION_MAJOR) || OPENSSL_VERSION_MAJOR != 3
#error "The offline TLS experiment requires OpenSSL 3"
#endif

enum { MAX_PEER_BYTES = 256 * 1024 };

struct ev_tls_client {
    SSL *ssl;
    size_t received;
    enum { TLS_NEW, TLS_HANDSHAKING, TLS_READY, TLS_FAILED } phase;
    int requested;
    int signed_proof;
};

static int dns_name(const char *name)
{
    size_t i, label = 0;
    int alphabetic = 0;
    if (!name || !*name || strlen(name) > 253) return 0;
    for (i = 0; name[i]; ++i) {
        unsigned char c = (unsigned char)name[i];
        if (c == '.') {
            if (!label || name[i - 1] == '-') return 0;
            label = 0;
            alphabetic = 0;
            continue;
        }
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'))
            alphabetic = 1;
        else if (!(c >= '0' && c <= '9') && !(label && c == '-'))
            return 0;
        if (++label > 63) return 0;
    }
    return label && alphabetic && name[i - 1] != '-';
}

static int no_password(char *buf, int len, int writing, void *arg)
{
    (void)buf;
    (void)len;
    (void)writing;
    (void)arg;
    return -1;
}

/* Observe complete OpenSSL handshake messages, never retain the payload.
 * SSL_VERIFY_PEER alone does not require a server to ask for our key. */
static void observe(int writing, int version, int type, const void *buf,
                    size_t length, SSL *ssl, void *arg)
{
    ev_tls_client *tls = arg;
    const unsigned char *message = buf;
    (void)version;
    (void)ssl;
    if (type != SSL3_RT_HANDSHAKE || length < 4) return;
    if (!writing && message[0] == SSL3_MT_CERTIFICATE_REQUEST)
        tls->requested = 1;
    if (writing && message[0] == SSL3_MT_CERTIFICATE_VERIFY && tls->requested)
        tls->signed_proof = 1;
}

static int ca_bundle(SSL_CTX *ctx, const char *file)
{
    const STACK_OF(X509_OBJECT) *objects;
    int i, count = 0;
    if (SSL_CTX_load_verify_locations(ctx, file, NULL) != 1) return 0;
    objects = X509_STORE_get0_objects(SSL_CTX_get_cert_store(ctx));
    for (i = 0; i < sk_X509_OBJECT_num(objects); ++i) {
        X509 *cert = X509_OBJECT_get0_X509(sk_X509_OBJECT_value(objects, i));
        if (!cert) continue;
        if (X509_check_ca(cert) != 1) return 0;
        ++count;
    }
    return count > 0;
}

static int configure(SSL_CTX *ctx, const char *ca, const char *cert,
                     const char *key)
{
    X509 *leaf;
    /* In TLS 1.2, server Finished follows the client's certificate proof.
     * Never infer server acceptance from a TLS 1.3 client-side Finished. */
    SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, NULL);
    SSL_CTX_set_default_passwd_cb(ctx, no_password);
    SSL_CTX_set_options(ctx, SSL_OP_NO_COMPRESSION | SSL_OP_NO_RENEGOTIATION |
                             SSL_OP_NO_TICKET);
    if (SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION) != 1 ||
        SSL_CTX_set_max_proto_version(ctx, TLS1_2_VERSION) != 1 ||
        SSL_CTX_set_cipher_list(ctx, "ECDHE+AESGCM") != 1 ||
        X509_VERIFY_PARAM_set_flags(SSL_CTX_get0_param(ctx),
                                    X509_V_FLAG_X509_STRICT) != 1 ||
        !ca_bundle(ctx, ca) ||
        SSL_CTX_use_certificate_chain_file(ctx, cert) != 1 ||
        SSL_CTX_use_PrivateKey_file(ctx, key, SSL_FILETYPE_PEM) != 1 ||
        SSL_CTX_check_private_key(ctx) != 1)
        return 0;
    leaf = SSL_CTX_get0_certificate(ctx);
    return leaf && X509_check_ca(leaf) == 0 &&
           X509_check_purpose(leaf, X509_PURPOSE_SSL_CLIENT, 0) == 1 &&
           X509_cmp_current_time(X509_get0_notBefore(leaf)) < 0 &&
           X509_cmp_current_time(X509_get0_notAfter(leaf)) > 0;
}

ev_tls_client *ev_tls_create(const char *ca_file, const char *cert_file,
                             const char *key_file, const char *peer_name)
{
    ev_tls_client *tls;
    SSL_CTX *ctx;
    BIO *input, *output;
    if (!ca_file || !*ca_file || !cert_file || !*cert_file ||
        !key_file || !*key_file || !dns_name(peer_name))
        return NULL;
    tls = calloc(1, sizeof *tls);
    if (!tls) return NULL;
    ctx = SSL_CTX_new(TLS_client_method());
    if (ctx && configure(ctx, ca_file, cert_file, key_file))
        tls->ssl = SSL_new(ctx);
    SSL_CTX_free(ctx);
    if (!tls->ssl) goto fail;
    SSL_set_hostflags(tls->ssl, X509_CHECK_FLAG_NEVER_CHECK_SUBJECT |
                                X509_CHECK_FLAG_NO_WILDCARDS);
    if (SSL_set1_host(tls->ssl, peer_name) != 1 ||
        SSL_set_tlsext_host_name(tls->ssl, peer_name) != 1)
        goto fail;
    input = BIO_new(BIO_s_mem());
    output = BIO_new(BIO_s_mem());
    if (!input || !output) {
        BIO_free(input);
        BIO_free(output);
        goto fail;
    }
    SSL_set0_rbio(tls->ssl, input);
    SSL_set0_wbio(tls->ssl, output);
    SSL_set_msg_callback_arg(tls->ssl, tls);
    SSL_set_msg_callback(tls->ssl, observe);
    SSL_set_connect_state(tls->ssl);
    return tls;
fail:
    ev_tls_destroy(tls);
    return NULL;
}

void ev_tls_retire(ev_tls_client *client)
{
    if (client) client->phase = TLS_FAILED;
}

void ev_tls_destroy(ev_tls_client *tls)
{
    if (!tls) return;
    SSL_free(tls->ssl);
    free(tls);
}

int ev_tls_step(ev_tls_client *tls, const uint8_t *in, size_t in_len,
                uint8_t *out, size_t capacity, size_t *out_len)
{
    SSL *ssl;
    BIO *input, *output;
    size_t n, pending;
    int status, expected;
    if (out_len) *out_len = 0;
    if (!tls) return -1;
    expected = in_len ? TLS_HANDSHAKING : TLS_NEW;
    if ((int)tls->phase != expected) {
        tls->phase = TLS_FAILED;
        return -1;
    }
    tls->phase = TLS_FAILED;
    if (!out_len || !out || !capacity || (!in && in_len) ||
        in_len > MAX_PEER_BYTES - tls->received)
        return -1;
    tls->received += in_len;
    ssl = tls->ssl;
    input = SSL_get_rbio(ssl);
    output = SSL_get_wbio(ssl);
    if (in_len && (BIO_write_ex(input, in, in_len, &n) != 1 || n != in_len))
        return -1;

    ERR_clear_error();
    status = SSL_do_handshake(ssl);
    if (status != 1) {
        if (SSL_get_error(ssl, status) != SSL_ERROR_WANT_READ) return -1;
        status = 0;
    } else if (!tls->signed_proof || !SSL_is_init_finished(ssl) ||
               SSL_session_reused(ssl) || !SSL_get0_peer_certificate(ssl) ||
               SSL_get_verify_result(ssl) != X509_V_OK ||
               !SSL_get0_peername(ssl) || BIO_ctrl_pending(input) ||
               SSL_has_pending(ssl)) {
        return -1;
    }
    pending = BIO_ctrl_pending(output);
    /* Do not release our second flight to a one-way TLS server. */
    if (in_len && pending && !tls->signed_proof) return -1;
    if (pending > capacity ||
        (pending && (BIO_read_ex(output, out, pending, &n) != 1 || n != pending)))
        return -1;
    *out_len = pending;
    tls->phase = status ? TLS_READY : TLS_HANDSHAKING;
    return status;
}

/* This profile only negotiates uncompressed TLS 1.2 AES-GCM. RFC 5288
 * adds an eight-byte explicit nonce and sixteen-byte tag to the payload.
 * OpenSSL handles all cryptography, sequence numbers and tag checks. */
static int whole_record(const uint8_t *p, size_t len)
{
    return len > EV_TLS_RECORD_OVERHEAD &&
           len <= EV_TLS_RECORD_LIMIT + EV_TLS_RECORD_OVERHEAD &&
           p[0] == SSL3_RT_APPLICATION_DATA && p[1] == 3 && p[2] == 3 &&
           (((size_t)p[3] << 8) | p[4]) == len - 5;
}

static int at_boundary(SSL *ssl)
{
    return SSL_version(ssl) == TLS1_2_VERSION && SSL_is_init_finished(ssl) &&
           !SSL_get_shutdown(ssl) && !SSL_renegotiate_pending(ssl) &&
           !SSL_has_pending(ssl) && !BIO_ctrl_pending(SSL_get_rbio(ssl)) &&
           !BIO_ctrl_pending(SSL_get_wbio(ssl));
}

/* A failed or out-of-order operation must never advance to a usable state. */
static int begin_record(ev_tls_client *tls, const uint8_t *in,
                        uint8_t *out, size_t *out_len)
{
    int ready;
    if (out_len) *out_len = 0;
    if (!tls) return 0;
    ready = tls->phase == TLS_READY;
    tls->phase = TLS_FAILED;
    return ready && in && out && out_len && in != out && at_boundary(tls->ssl);
}

int ev_tls_open_record(ev_tls_client *tls, const uint8_t *in, size_t in_len,
                       uint8_t *out, size_t capacity, size_t *out_len)
{
    uint8_t *plain;
    size_t size, n;
    int ok;
    if (!begin_record(tls, in, out, out_len) || !whole_record(in, in_len))
        return 0;
    size = in_len - EV_TLS_RECORD_OVERHEAD;
    if (size > capacity ||
        BIO_write_ex(SSL_get_rbio(tls->ssl), in, in_len, &n) != 1 || n != in_len)
        return 0;
    plain = OPENSSL_malloc(size);
    if (!plain) return 0;
    ERR_clear_error();
    ok = SSL_read_ex(tls->ssl, plain, size, &n) == 1 && n == size &&
         at_boundary(tls->ssl);
    if (ok) {
        memcpy(out, plain, size);
        *out_len = size;
        tls->phase = TLS_READY;
    }
    OPENSSL_clear_free(plain, size);
    return ok;
}

int ev_tls_seal_record(ev_tls_client *tls, const uint8_t *in, size_t in_len,
                       uint8_t *out, size_t capacity, size_t *out_len)
{
    BIO *wire;
    size_t n, size;
    if (!begin_record(tls, in, out, out_len) || !in_len ||
        in_len > EV_TLS_RECORD_LIMIT) return 0;
    size = in_len + EV_TLS_RECORD_OVERHEAD;
    if (size > capacity) return 0;
    wire = SSL_get_wbio(tls->ssl);
    ERR_clear_error();
    if (SSL_write_ex(tls->ssl, in, in_len, &n) != 1 || n != in_len ||
        BIO_ctrl_pending(wire) != size ||
        BIO_read_ex(wire, out, size, &n) != 1 || n != size ||
        !whole_record(out, n) || !at_boundary(tls->ssl))
        return 0;
    *out_len = size;
    tls->phase = TLS_READY;
    return 1;
}
