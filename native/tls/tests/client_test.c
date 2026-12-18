#include "../client.h"

#include <openssl/err.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(expr) do {                                                    \
    if (!(expr)) {                                                          \
        fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #expr);      \
        ERR_print_errors_fp(stderr);                                        \
        exit(1);                                                            \
    }                                                                       \
} while (0)

static ev_tls_client *create(const char *ca, const char *peer)
{
    return ev_tls_create(ca, "client.pem", "client.key", peer);
}

static SSL *server(const char *cert, const char *key, const char *trust)
{
    SSL_CTX *ctx = SSL_CTX_new(TLS_server_method());
    SSL *ssl;
    BIO *input, *output;
    CHECK(ctx);
    CHECK(SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION) == 1);
    CHECK(SSL_CTX_set_max_proto_version(ctx, TLS1_2_VERSION) == 1);
    CHECK(SSL_CTX_use_certificate_chain_file(ctx, cert) == 1);
    CHECK(SSL_CTX_use_PrivateKey_file(ctx, key, SSL_FILETYPE_PEM) == 1);
    CHECK(SSL_CTX_check_private_key(ctx) == 1);
    if (trust) {
        CHECK(SSL_CTX_load_verify_locations(ctx, trust, NULL) == 1);
        SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER | SSL_VERIFY_FAIL_IF_NO_PEER_CERT,
                           NULL);
    }
    ssl = SSL_new(ctx);
    SSL_CTX_free(ctx);
    CHECK(ssl);
    input = BIO_new(BIO_s_mem());
    output = BIO_new(BIO_s_mem());
    CHECK(input && output);
    SSL_set0_rbio(ssl, input);
    SSL_set0_wbio(ssl, output);
    SSL_set_accept_state(ssl);
    return ssl;
}

enum expected { SUCCESS, CLIENT_REJECTS, SERVER_REJECTS };

/* Exercise both TLS endpoints in memory. A rejection must be explicit
 * (no early EOF, loop limit, or stuck state counts as a negative test). */
static void exchange(ev_tls_client *client, SSL *peer, enum expected expected,
                     size_t fragment, int append_junk)
{
    uint8_t from_client[16384], from_peer[16384];
    size_t client_bytes, server_bytes, offset, block, n;
    int c, s = 0, round;
    CHECK(client && peer);
    c = ev_tls_step(client, NULL, 0, from_client, sizeof from_client, &client_bytes);
    CHECK(c == 0 && client_bytes > 0);
    for (round = 0; round < 5 && c == 0; ++round) {
        BIO *output = SSL_get_wbio(peer);
        CHECK(client_bytes > 0);
        CHECK(BIO_write_ex(SSL_get_rbio(peer), from_client, client_bytes, &n) == 1);
        CHECK(n == client_bytes);
        ERR_clear_error();
        s = SSL_do_handshake(peer);
        if (s != 1) {
            int err = SSL_get_error(peer, s);
            if (err != SSL_ERROR_WANT_READ) {
                CHECK(err == SSL_ERROR_SSL && expected == SERVER_REJECTS);
                CHECK(SSL_get_verify_result(peer) != X509_V_OK);
                s = -1;
            } else {
                s = 0;
            }
        }
        CHECK(BIO_ctrl_pending(output) < sizeof from_peer);
        CHECK(BIO_read_ex(output, from_peer, sizeof from_peer, &server_bytes) == 1);
        CHECK(server_bytes > 0);
        if (s == 1 && append_junk) from_peer[server_bytes++] = 0x17;
        client_bytes = 0;
        offset = 0;
        while (offset < server_bytes && c == 0) {
            block = server_bytes - offset;
            if (block > fragment) block = fragment;
            c = ev_tls_step(client, from_peer + offset, block,
                            from_client + client_bytes,
                            sizeof from_client - client_bytes, &n);
            if (c == -1) CHECK(!n);
            client_bytes += n;
            offset += block;
        }
    }
    if (expected == SUCCESS) {
        X509 *presented = SSL_get0_peer_certificate(peer);
        CHECK(c == 1 && s == 1 && !client_bytes);
        CHECK(SSL_is_init_finished(peer) && SSL_version(peer) == TLS1_2_VERSION);
        CHECK(presented && SSL_get_verify_result(peer) == X509_V_OK);
        CHECK(X509_check_host(presented, "receiver.test", 0,
                              X509_CHECK_FLAG_NEVER_CHECK_SUBJECT, NULL) == 1);
    } else {
        CHECK(c == -1);
        if (expected == SERVER_REJECTS) CHECK(s == -1);
    }
    CHECK(ev_tls_step(client, NULL, 0, from_client, sizeof from_client, &n) == -1);
    CHECK(!n);
    ev_tls_destroy(client);
    SSL_free(peer);
}

static void bad_arguments(void)
{
    ev_tls_client *tls;
    size_t n = 47;
    uint8_t buf[4096] = { 0 };
    const char *invalid[] = { NULL, "", "127.0.0.1", ".test", "*.test",
                              "a..test", "-a.test", "a-.test", "a.test.",
                              "a/b.test", "a:44" };
    size_t i;
    ev_tls_destroy(NULL);
    CHECK(ev_tls_step(NULL, NULL, 0, buf, sizeof buf, &n) == -1 && n == 0);
    for (i = 0; i < sizeof invalid / sizeof *invalid; ++i)
        CHECK(!create("ca.pem", invalid[i]));
    CHECK(!create(NULL, "bench.test"));
    CHECK(!create("does-not-exist", "bench.test"));
    CHECK(!create("server.pem", "bench.test"));
    CHECK(!ev_tls_create("ca.pem", NULL, "client.key", "bench.test"));
    CHECK(!ev_tls_create("ca.pem", "client.pem", "", "bench.test"));
    CHECK(!ev_tls_create("ca.pem", "client.pem", "absent", "bench.test"));
    CHECK(!ev_tls_create("ca.pem", "absent", "client.key", "bench.test"));
    CHECK(!ev_tls_create("ca.pem", "client.pem", "server.key", "bench.test"));
    CHECK(!ev_tls_create("ca.pem", "server.pem", "server.key", "bench.test"));
    CHECK(!ev_tls_create("ca.pem", "ca.pem", "ca.key", "bench.test"));

    tls = create("ca.pem", "bench.test");
    CHECK(tls && ev_tls_step(tls, NULL, 0, buf, 1, &n) == -1 && !n);
    CHECK(ev_tls_step(tls, NULL, 0, buf, sizeof buf, &n) == -1 && !n);
    ev_tls_destroy(tls);

    tls = create("ca.pem", "bench.test");
    CHECK(tls && ev_tls_step(tls, buf, 1, buf, sizeof buf, &n) == -1 && !n);
    ev_tls_destroy(tls);

    tls = create("ca.pem", "bench.test");
    CHECK(tls && ev_tls_step(tls, NULL, 0, buf, sizeof buf, &n) == 0 && n);
    CHECK(ev_tls_step(tls, buf, SIZE_MAX, buf, sizeof buf, &n) == -1 && !n);
    ev_tls_destroy(tls);

    tls = create("ca.pem", "bench.test");
    CHECK(tls && ev_tls_step(tls, NULL, 0, buf, sizeof buf, &n) == 0 && n);
    CHECK(ev_tls_step(tls, NULL, 0, buf, sizeof buf, &n) == -1 && !n);
    ev_tls_destroy(tls);
}

int main(void)
{
    bad_arguments();
    exchange(create("ca.pem", "bench.test"),
             server("server.pem", "server.key", "ca.pem"), SUCCESS, 16384, 0);
    exchange(create("ca.pem", "bench.test"),
             server("server.pem", "server.key", "ca.pem"), SUCCESS, 1, 0);
    exchange(create("other.pem", "bench.test"),
             server("server.pem", "server.key", "ca.pem"), CLIENT_REJECTS, 16384, 0);
    exchange(create("ca.pem", "wrong.test"),
             server("server.pem", "server.key", "ca.pem"), CLIENT_REJECTS, 16384, 0);
    exchange(create("ca.pem", "bench.test"),
             server("cnonly.pem", "cnonly.key", "ca.pem"), CLIENT_REJECTS, 16384, 0);
    exchange(create("ca.pem", "bench.test"),
             server("wildcard.pem", "wildcard.key", "ca.pem"), CLIENT_REJECTS, 16384, 0);
    exchange(create("ca.pem", "bench.test"),
             server("server.pem", "server.key", "other.pem"), SERVER_REJECTS, 16384, 0);
    exchange(create("ca.pem", "bench.test"),
             server("server.pem", "server.key", NULL), CLIENT_REJECTS, 16384, 0);
    exchange(create("ca.pem", "bench.test"),
             server("server.pem", "server.key", "ca.pem"), CLIENT_REJECTS, 16384, 1);
    puts("TLS bench passed: verified both identities, byte fragmentation and refusals");
    return 0;
}
