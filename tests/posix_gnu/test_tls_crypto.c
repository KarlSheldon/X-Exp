#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int g_pass = 0;
static int g_fail = 0;

static const char *g_tag =
#if defined(TEST_OPENSSL)
    "OPENSSL";
#elif defined(TEST_LIBRESSL)
    "LIBRESSL";
#elif defined(TEST_GNUTLS)
    "GNUTLS";
#else
    "TLS";
#endif

static void check(int ok, const char *name) {
    if (ok) {
        g_pass++;
    } else {
        g_fail++;
        printf("FAIL [%s]: %s\n", g_tag, name);
        fflush(stdout);
    }
}

/* ========================================================================= */
/* OpenSSL 3.0.15                                                            */
/* ========================================================================= */
#if defined(TEST_OPENSSL)
#include <openssl/bio.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/kdf.h>
#include <openssl/pem.h>
#include <openssl/rand.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>

static int evp_aead_roundtrip(const EVP_CIPHER *cipher, const char *label) {
    unsigned char key[32], iv[12], aad[8] = "AMIGAAD", tag[16];
    const unsigned char pt[] = "OpenSSL 3.0 AEAD test payload on MC68060!";
    unsigned char ct[128], dec[128];
    int len = 0, ct_len = 0, dec_len = 0;
    RAND_bytes(key, sizeof(key));
    RAND_bytes(iv, sizeof(iv));

    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    int ok = ctx &&
        EVP_EncryptInit_ex(ctx, cipher, NULL, NULL, NULL) == 1 &&
        EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_AEAD_SET_IVLEN, (int)sizeof(iv), NULL) == 1 &&
        EVP_EncryptInit_ex(ctx, NULL, NULL, key, iv) == 1 &&
        EVP_EncryptUpdate(ctx, NULL, &len, aad, (int)sizeof(aad)) == 1 &&
        EVP_EncryptUpdate(ctx, ct, &len, pt, (int)sizeof(pt)) == 1;
    ct_len = len;
    if (ok) ok = (EVP_EncryptFinal_ex(ctx, ct + ct_len, &len) == 1);
    ct_len += len;
    if (ok) ok = (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_AEAD_GET_TAG, 16, tag) == 1);
    EVP_CIPHER_CTX_free(ctx);

    if (ok) {
        ctx = EVP_CIPHER_CTX_new();
        ok = ctx &&
            EVP_DecryptInit_ex(ctx, cipher, NULL, NULL, NULL) == 1 &&
            EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_AEAD_SET_IVLEN, (int)sizeof(iv), NULL) == 1 &&
            EVP_DecryptInit_ex(ctx, NULL, NULL, key, iv) == 1 &&
            EVP_DecryptUpdate(ctx, NULL, &len, aad, (int)sizeof(aad)) == 1 &&
            EVP_DecryptUpdate(ctx, dec, &len, ct, ct_len) == 1;
        dec_len = len;
        if (ok) ok = (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_AEAD_SET_TAG, 16, tag) == 1);
        if (ok) ok = (EVP_DecryptFinal_ex(ctx, dec + dec_len, &len) == 1);
        dec_len += len;
        EVP_CIPHER_CTX_free(ctx);
    }
    ok = ok && dec_len == (int)sizeof(pt) && memcmp(pt, dec, sizeof(pt)) == 0;
    check(ok, label);
    return ok;
}

static const char k_test_rsa2048_pem[] =
    "-----BEGIN PRIVATE KEY-----\n"
    "MIIEvQIBADANBgkqhkiG9w0BAQEFAASCBKcwggSjAgEAAoIBAQD7fdNIeXFwqcQ/\n"
    "IXiCKCSknVRLIXF7r1ypHww/t1PMlkxDAcKmYphrJp0d3FFu6b+v1z85n4l0a+of\n"
    "yw3FHf04fIL91pZF/1pPnwM9x0AoHyxQbELpkedQD5Xpfrh927kMLdEXumMljtzq\n"
    "bmj6gfdK5Z5xqbV7gYbJIfvhH+sTYS8QG7YW4vEZXPxnXSi/bFe9iujHei53ajLn\n"
    "3AzN3w9TKYogiT6jrozzHyealh8TGccGYo8Xoh/k5O0UU1A76WNIXFlVI/twIMXA\n"
    "MxiIX2NWMseEqPpMmW+mZinyuYo8hqs65xxyaBU9ocOQDpwFUp6Ih24D8mppLU2R\n"
    "aYeSmMIhAgMBAAECggEACFKa1jhVUDtWCBl6oaK5dQx92Hn+sESr5i7lsArIRlTS\n"
    "U5oFz+LNv3yze2RUpOfYakskclWSGMe6I5uL1PJP9HluY6nL0aeIh2pa6EWlR7lM\n"
    "X/b35JSUWUUYGsuQ8x1Si5F37MyZcQnqzAP5C71BqqQHBnpCzBe2bFvoYtlfEAY5\n"
    "BfjL8wwpH75jX5zGQOeJt5mjtrUxXKYdSG7e6GWSrjUeZXFI3494fb2NS5w8UEjv\n"
    "5byUpe1nHzY/YQF9HX9EwbEqpjqzgz8s1OgWkkG4o4W/aJj/10Asv1UcEGW/8q8Z\n"
    "6Q6dIkQbN6qg9gQP2MPDS/ab+OekystegdugjGOfqQKBgQD/BeBv5ITWZ2azaqVS\n"
    "L1U3mlpuLrxDUd+vml3O+5Su6dvFOok65ZAEfMqsUPV/ilefzyjcEkruBmLn/e28\n"
    "EA1rHHLFHntqurx5mmRa4oNeVdqawZhceEWbj9mVjq/kH7+Xvi2yG33vmEru9a3K\n"
    "lcbEuHSgXLwn8vDX/v8fImKDtQKBgQD8dHwp8hB+wvAnMIS0ghGVSpdFTUTdVeEo\n"
    "w326pu8vUI9ESouTCWe6lTYBJAeFIZDF5PT/EwbYj8EKT2du885TdQtvQstgf0AN\n"
    "G17xnyLffweps5LgVS5uVyGw1ikzzXOnK7CZZBYtJfUU72aPHrzjMIobFT86DJ1K\n"
    "ra+MdP3gPQKBgH04sX+/wcpVc4RdtVepjjqDPCwmHqMfrKpZLf7YYaWRhyxNFd0p\n"
    "o5HQhOQfzKwXjfcWjYWiJdDCqgYoFXfmmfAiQ+iukwNRNgKv4N8PolnL5k9fCCU/\n"
    "mU5NUBWzvoJRZI5p/54ZCbmAGitDz1ZOPQ+TUxD6+BjVnZUxzKvJAn6RAoGBALHB\n"
    "Tx+1ulmW5sOhTP9QShMlRyfbxS5XZsduBpwjKGzXO1kpZ+drCud8Yl8hQE5EGQzO\n"
    "LpdfjUV0ysZ4rGqaLl/jHN8FV/AlCTNxX0Of+k0Fw56Au11LfPriTO2XjcFU2ycN\n"
    "AzauG1NE07Ee88a4LOWG6ucw6aj08td/PgkW4x89AoGAWbnPD85dd84Zm81e63AO\n"
    "VBPlHfin8yzK7HvVaJe5bRXiqlMkXBGNtikyZh4nucZL38rXNdK7ZWLY1Mg4G7I0\n"
    "4oWMEwJgvGBmExjA5d8LCCH6upgeUWhDHDClyR3AXYxtOKatI/uyf/8a9rpG+Z29\n"
    "UmTwKgpPrUczHmnqcGMp12s=\n"
    "-----END PRIVATE KEY-----\n";

static EVP_PKEY *gen_rsa_or_ec(int is_rsa) {
    EVP_PKEY_CTX *pctx = EVP_PKEY_CTX_new_id(is_rsa ? EVP_PKEY_RSA : EVP_PKEY_EC, NULL);
    EVP_PKEY *pkey = NULL;
    if (!pctx) return NULL;
    if (EVP_PKEY_keygen_init(pctx) <= 0) { EVP_PKEY_CTX_free(pctx); return NULL; }
    if (is_rsa) {
        if (EVP_PKEY_CTX_set_rsa_keygen_bits(pctx, 1024) <= 0) { EVP_PKEY_CTX_free(pctx); return NULL; }
    } else {
        if (EVP_PKEY_CTX_set_ec_paramgen_curve_nid(pctx, NID_X9_62_prime256v1) <= 0) {
            EVP_PKEY_CTX_free(pctx); return NULL;
        }
    }
    if (EVP_PKEY_keygen(pctx, &pkey) <= 0) pkey = NULL;
    EVP_PKEY_CTX_free(pctx);
    return pkey;
}

static EVP_PKEY *gen_simple(int id) {
    EVP_PKEY_CTX *pctx = EVP_PKEY_CTX_new_id(id, NULL);
    EVP_PKEY *pkey = NULL;
    if (!pctx) return NULL;
    if (EVP_PKEY_keygen_init(pctx) <= 0 || EVP_PKEY_keygen(pctx, &pkey) <= 0) pkey = NULL;
    EVP_PKEY_CTX_free(pctx);
    return pkey;
}

static int sign_verify_test(EVP_PKEY *pkey, const EVP_MD *md, const char *label) {
    const unsigned char msg[] = "Verify signature message";
    EVP_MD_CTX *mctx = EVP_MD_CTX_new();
    size_t siglen = 0;
    unsigned char sig[512];
    int ok = mctx &&
        EVP_DigestSignInit(mctx, NULL, md, NULL, pkey) == 1 &&
        EVP_DigestSign(mctx, NULL, &siglen, msg, sizeof(msg)) == 1 &&
        siglen <= sizeof(sig) &&
        EVP_DigestSign(mctx, sig, &siglen, msg, sizeof(msg)) == 1;
    EVP_MD_CTX_free(mctx);
    if (ok) {
        mctx = EVP_MD_CTX_new();
        ok = mctx &&
            EVP_DigestVerifyInit(mctx, NULL, md, NULL, pkey) == 1 &&
            EVP_DigestVerify(mctx, sig, siglen, msg, sizeof(msg)) == 1;
        EVP_MD_CTX_free(mctx);
    }
    check(ok, label);
    return ok;
}

static X509 *make_self_signed(EVP_PKEY *pkey, const char *cn) {
    X509 *x = X509_new();
    if (!x) return NULL;
    X509_set_version(x, 2);
    ASN1_INTEGER_set(X509_get_serialNumber(x), 1);
    X509_gmtime_adj(X509_get_notBefore(x), 0);
    X509_gmtime_adj(X509_get_notAfter(x), 3600 * 24 * 365);
    X509_set_pubkey(x, pkey);
    X509_NAME *name = X509_get_subject_name(x);
    X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC, (const unsigned char *)cn, -1, -1, 0);
    X509_set_issuer_name(x, name);
    if (X509_sign(x, pkey, EVP_sha256()) <= 0) { X509_free(x); return NULL; }
    return x;
}

int main(void) {
    const char *ver = OpenSSL_version(OPENSSL_VERSION);
    printf("[OPENSSL] %s\n", ver); fflush(stdout);
    check(ver && strstr(ver, "OpenSSL 3.0.15") != NULL, "OpenSSL version 3.0.15");

    printf("[OPENSSL] step: AEAD\n"); fflush(stdout);
    evp_aead_roundtrip(EVP_aes_256_gcm(), "AES-256-GCM AEAD");
    evp_aead_roundtrip(EVP_chacha20_poly1305(), "ChaCha20-Poly1305 AEAD");

    /* Digests */
    printf("[OPENSSL] step: digests+HMAC+HKDF+PBKDF2\n"); fflush(stdout);
    unsigned char d[64];
    unsigned int dl = 0;
    check(EVP_Digest("abc", 3, d, &dl, EVP_sha256(), NULL) == 1 && dl == 32 &&
          d[0] == 0xba && d[1] == 0x78 && d[2] == 0x16 && d[3] == 0xbf, "SHA-256 vector");
    check(EVP_Digest("abc", 3, d, &dl, EVP_sha3_256(), NULL) == 1 && dl == 32, "SHA3-256");
    check(EVP_Digest("abc", 3, d, &dl, EVP_blake2b512(), NULL) == 1 && dl == 64, "BLAKE2b-512");

    /* HMAC */
    unsigned char mac[32];
    unsigned int ml = 0;
    check(HMAC(EVP_sha256(), "key", 3, (const unsigned char *)"msg", 3, mac, &ml) != NULL && ml == 32, "HMAC-SHA256");

    /* HKDF */
    unsigned char okm[32];
    size_t okm_len = sizeof(okm);
    EVP_PKEY_CTX *kctx = EVP_PKEY_CTX_new_id(EVP_PKEY_HKDF, NULL);
    int hkdf_ok = kctx &&
        EVP_PKEY_derive_init(kctx) > 0 &&
        EVP_PKEY_CTX_set_hkdf_md(kctx, EVP_sha256()) > 0 &&
        EVP_PKEY_CTX_set1_hkdf_salt(kctx, (const unsigned char *)"salt", 4) > 0 &&
        EVP_PKEY_CTX_set1_hkdf_key(kctx, (const unsigned char *)"ikm", 3) > 0 &&
        EVP_PKEY_CTX_add1_hkdf_info(kctx, (const unsigned char *)"info", 4) > 0 &&
        EVP_PKEY_derive(kctx, okm, &okm_len) > 0 && okm_len == 32;
    EVP_PKEY_CTX_free(kctx);
    check(hkdf_ok, "HKDF-SHA256");

    /* PBKDF2 */
    unsigned char dk[32];
    check(PKCS5_PBKDF2_HMAC("password", 8, (const unsigned char *)"salt", 4, 1000, EVP_sha256(), 32, dk) == 1,
          "PBKDF2-HMAC-SHA256");

    /* RSA-2048 (loaded from embedded throwaway test key), EC P-256, Ed25519 */
    printf("[OPENSSL] step: RSA-2048\n"); fflush(stdout);
    BIO *rbio = BIO_new_mem_buf(k_test_rsa2048_pem, -1);
    EVP_PKEY *rsa = rbio ? PEM_read_bio_PrivateKey(rbio, NULL, NULL, NULL) : NULL;
    BIO_free(rbio);
    if (rsa) { sign_verify_test(rsa, EVP_sha256(), "RSA-2048 sign/verify"); EVP_PKEY_free(rsa); }
    else check(0, "RSA-2048 load");

    printf("[OPENSSL] step: EC-P256\n"); fflush(stdout);
    EVP_PKEY *ec = gen_rsa_or_ec(0);
    if (ec) { sign_verify_test(ec, EVP_sha256(), "ECDSA P-256 sign/verify"); }
    else check(0, "EC P-256 keygen");

    printf("[OPENSSL] step: Ed25519\n"); fflush(stdout);
    EVP_PKEY *ed = gen_simple(EVP_PKEY_ED25519);
    if (ed) { sign_verify_test(ed, NULL, "Ed25519 sign/verify"); EVP_PKEY_free(ed); }
    else check(0, "Ed25519 keygen");

    /* X25519 key agreement */
    printf("[OPENSSL] step: X25519\n"); fflush(stdout);
    EVP_PKEY *xa = gen_simple(EVP_PKEY_X25519);
    EVP_PKEY *xb = gen_simple(EVP_PKEY_X25519);
    unsigned char sa[32], sb[32];
    size_t lsa = 32, lsb = 32;
    int xok = 0;
    if (xa && xb) {
        EVP_PKEY_CTX *ca = EVP_PKEY_CTX_new(xa, NULL);
        EVP_PKEY_CTX *cb = EVP_PKEY_CTX_new(xb, NULL);
        if (ca && cb &&
            EVP_PKEY_derive_init(ca) > 0 && EVP_PKEY_derive_set_peer(ca, xb) > 0 &&
            EVP_PKEY_derive(ca, sa, &lsa) > 0 &&
            EVP_PKEY_derive_init(cb) > 0 && EVP_PKEY_derive_set_peer(cb, xa) > 0 &&
            EVP_PKEY_derive(cb, sb, &lsb) > 0) {
            xok = (lsa == 32 && lsb == 32 && memcmp(sa, sb, 32) == 0);
        }
        EVP_PKEY_CTX_free(ca);
        EVP_PKEY_CTX_free(cb);
    }
    EVP_PKEY_free(xa);
    EVP_PKEY_free(xb);
    check(xok, "X25519 key agreement");

    /* X.509 self-signed + CA bundle load + TLS 1.3 BIO pair handshake */
    printf("[OPENSSL] step: X509+CA\n"); fflush(stdout);
    X509 *cert = ec ? make_self_signed(ec, "localhost") : NULL;
    check(cert && X509_verify(cert, ec) == 1, "X509 self-signed verify");

    SSL_CTX *cctx = SSL_CTX_new(TLS_client_method());
    SSL_CTX *sctx = SSL_CTX_new(TLS_server_method());
    check(access("/etc/ssl/certs/ca-certificates.crt", R_OK) == 0 &&
          cctx && SSL_CTX_load_verify_locations(cctx, "/etc/ssl/certs/ca-fast.crt", NULL) == 1,
          "Load CA bundle (ca-fast.crt) + full bundle present");

    printf("[OPENSSL] step: TLS1.3 handshake\n"); fflush(stdout);

    int tls_ok = 0;
    if (cctx && sctx && cert && ec) {
        SSL_CTX_set_min_proto_version(cctx, TLS1_3_VERSION);
        SSL_CTX_set_min_proto_version(sctx, TLS1_3_VERSION);
        SSL_CTX_set_verify(cctx, SSL_VERIFY_NONE, NULL);
        SSL_CTX_use_certificate(sctx, cert);
        SSL_CTX_use_PrivateKey(sctx, ec);
        SSL *cli = SSL_new(cctx);
        SSL *srv = SSL_new(sctx);
        BIO *cbio = NULL, *sbio = NULL;
        BIO_new_bio_pair(&cbio, 0, &sbio, 0);
        SSL_set_bio(cli, cbio, cbio);
        SSL_set_bio(srv, sbio, sbio);
        SSL_set_connect_state(cli);
        SSL_set_accept_state(srv);
        int cdone = 0, sdone = 0;
        for (int i = 0; i < 64 && (!cdone || !sdone); i++) {
            if (!cdone && SSL_do_handshake(cli) == 1) cdone = 1;
            if (!sdone && SSL_do_handshake(srv) == 1) sdone = 1;
        }
        if (cdone && sdone) {
            const char *msg = "Hello TLS 1.3 OpenSSL!";
            char rbuf[64] = {0};
            int wn = SSL_write(cli, msg, (int)strlen(msg));
            int rn = SSL_read(srv, rbuf, sizeof(rbuf) - 1);
            tls_ok = (wn == (int)strlen(msg) && rn == wn && strcmp(rbuf, msg) == 0 &&
                      strcmp(SSL_get_version(cli), "TLSv1.3") == 0);
        }
        SSL_free(cli);
        SSL_free(srv);
    }
    check(tls_ok, "TLS 1.3 BIO pair handshake + roundtrip");

    SSL_CTX_free(cctx);
    SSL_CTX_free(sctx);
    X509_free(cert);
    EVP_PKEY_free(ec);

    printf("[OPENSSL-TEST] SUMMARY: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}

/* ========================================================================= */
/* LibreSSL 3.9.2 + libtls                                                   */
/* ========================================================================= */
#elif defined(TEST_LIBRESSL)
#include <openssl/bio.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rand.h>
#include <openssl/x509.h>
#include <tls.h>

typedef struct {
    unsigned char data[65536];
    size_t rpos;
    size_t wpos;
} mem_ring_t;

typedef struct {
    mem_ring_t *in;
    mem_ring_t *out;
} tls_pair_t;

static ssize_t ring_read(struct tls *ctx, void *buf, size_t buflen, void *cb_arg) {
    (void)ctx;
    tls_pair_t *p = (tls_pair_t *)cb_arg;
    size_t avail = p->in->wpos - p->in->rpos;
    if (avail == 0) return TLS_WANT_POLLIN;
    size_t take = avail < buflen ? avail : buflen;
    memcpy(buf, p->in->data + p->in->rpos, take);
    p->in->rpos += take;
    if (p->in->rpos == p->in->wpos) p->in->rpos = p->in->wpos = 0;
    return (ssize_t)take;
}

static ssize_t ring_write(struct tls *ctx, const void *buf, size_t buflen, void *cb_arg) {
    (void)ctx;
    tls_pair_t *p = (tls_pair_t *)cb_arg;
    size_t space = sizeof(p->out->data) - p->out->wpos;
    if (space == 0) return TLS_WANT_POLLOUT;
    size_t take = space < buflen ? space : buflen;
    memcpy(p->out->data + p->out->wpos, buf, take);
    p->out->wpos += take;
    return (ssize_t)take;
}

static int make_pem_cert_and_key(unsigned char **cert_pem, size_t *cert_len,
                                 unsigned char **key_pem, size_t *key_len,
                                 EVP_PKEY **out_key) {
    EVP_PKEY_CTX *pctx = EVP_PKEY_CTX_new_id(EVP_PKEY_EC, NULL);
    EVP_PKEY *pkey = NULL;
    if (!pctx || EVP_PKEY_keygen_init(pctx) <= 0 ||
        EVP_PKEY_CTX_set_ec_paramgen_curve_nid(pctx, NID_X9_62_prime256v1) <= 0 ||
        EVP_PKEY_keygen(pctx, &pkey) <= 0) {
        if (pctx) EVP_PKEY_CTX_free(pctx);
        return 0;
    }
    EVP_PKEY_CTX_free(pctx);

    X509 *x = X509_new();
    X509_set_version(x, 2);
    ASN1_INTEGER_set(X509_get_serialNumber(x), 1);
    X509_gmtime_adj(X509_get_notBefore(x), 0);
    X509_gmtime_adj(X509_get_notAfter(x), 3600 * 24 * 365);
    X509_set_pubkey(x, pkey);
    X509_NAME *name = X509_get_subject_name(x);
    X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC, (const unsigned char *)"localhost", -1, -1, 0);
    X509_set_issuer_name(x, name);
    X509_sign(x, pkey, EVP_sha256());

    BIO *cb = BIO_new(BIO_s_mem());
    BIO *kb = BIO_new(BIO_s_mem());
    PEM_write_bio_X509(cb, x);
    PEM_write_bio_PrivateKey(kb, pkey, NULL, NULL, 0, NULL, NULL);
    BUF_MEM *cm = NULL, *km = NULL;
    BIO_get_mem_ptr(cb, &cm);
    BIO_get_mem_ptr(kb, &km);
    *cert_pem = (unsigned char *)malloc(cm->length);
    *key_pem = (unsigned char *)malloc(km->length);
    memcpy(*cert_pem, cm->data, cm->length);
    memcpy(*key_pem, km->data, km->length);
    *cert_len = cm->length;
    *key_len = km->length;
    BIO_free(cb);
    BIO_free(kb);
    X509_free(x);
    *out_key = pkey;
    return 1;
}

int main(void) {
    const char *ver = OpenSSL_version(OPENSSL_VERSION);
    printf("[LIBRESSL] %s\n", ver); fflush(stdout);
    check(ver && strstr(ver, "LibreSSL 3.9.2") != NULL, "LibreSSL version 3.9.2");

    /* AES-256-GCM + SHA-256 */
    printf("[LIBRESSL] step: SHA256+GCM\n"); fflush(stdout);
    unsigned char d[32];
    unsigned int dl = 0;
    check(EVP_Digest("abc", 3, d, &dl, EVP_sha256(), NULL) == 1 && dl == 32 &&
          d[0] == 0xba && d[1] == 0x78, "LibreSSL SHA-256 vector");

    unsigned char key[32], iv[12], tag[16], ct[64], dec[64];
    const unsigned char pt[] = "LibreSSL AES-GCM check";
    int len = 0, ct_len = 0, dec_len = 0;
    RAND_bytes(key, sizeof(key));
    RAND_bytes(iv, sizeof(iv));
    EVP_CIPHER_CTX *ec = EVP_CIPHER_CTX_new();
    int aok = ec && EVP_EncryptInit_ex(ec, EVP_aes_256_gcm(), NULL, key, iv) == 1 &&
        EVP_EncryptUpdate(ec, ct, &len, pt, (int)sizeof(pt)) == 1;
    ct_len = len;
    if (aok) aok = EVP_EncryptFinal_ex(ec, ct + ct_len, &len) == 1;
    ct_len += len;
    if (aok) aok = EVP_CIPHER_CTX_ctrl(ec, EVP_CTRL_GCM_GET_TAG, 16, tag) == 1;
    EVP_CIPHER_CTX_free(ec);
    if (aok) {
        ec = EVP_CIPHER_CTX_new();
        aok = ec && EVP_DecryptInit_ex(ec, EVP_aes_256_gcm(), NULL, key, iv) == 1 &&
            EVP_DecryptUpdate(ec, dec, &len, ct, ct_len) == 1;
        dec_len = len;
        if (aok) aok = EVP_CIPHER_CTX_ctrl(ec, EVP_CTRL_GCM_SET_TAG, 16, tag) == 1;
        if (aok) aok = EVP_DecryptFinal_ex(ec, dec + dec_len, &len) == 1;
        dec_len += len;
        EVP_CIPHER_CTX_free(ec);
    }
    check(aok && dec_len == (int)sizeof(pt) && memcmp(pt, dec, sizeof(pt)) == 0, "LibreSSL AES-256-GCM");

    /* Generate cert/key + ECDSA sign/verify */
    printf("[LIBRESSL] step: EC-P256+PEM\n"); fflush(stdout);
    unsigned char *cert_pem = NULL, *key_pem = NULL;
    size_t cert_len = 0, key_len = 0;
    EVP_PKEY *pkey = NULL;
    int cok = make_pem_cert_and_key(&cert_pem, &cert_len, &key_pem, &key_len, &pkey);
    check(cok && pkey && cert_len > 0 && key_len > 0, "LibreSSL EC P-256 self-signed PEM");

    if (pkey) {
        const unsigned char msg[] = "ecdsa test";
        unsigned char sig[128];
        size_t slen = sizeof(sig);
        EVP_MD_CTX *mc = EVP_MD_CTX_new();
        int sok = mc && EVP_DigestSignInit(mc, NULL, EVP_sha256(), NULL, pkey) == 1 &&
            EVP_DigestSign(mc, sig, &slen, msg, sizeof(msg)) == 1;
        EVP_MD_CTX_free(mc);
        if (sok) {
            mc = EVP_MD_CTX_new();
            sok = mc && EVP_DigestVerifyInit(mc, NULL, EVP_sha256(), NULL, pkey) == 1 &&
                EVP_DigestVerify(mc, sig, slen, msg, sizeof(msg)) == 1;
            EVP_MD_CTX_free(mc);
        }
        check(sok, "LibreSSL ECDSA P-256 sign/verify");
    }

    /* libtls API + in-memory TLS 1.3 handshake */
    printf("[LIBRESSL] step: libtls+TLS1.3\n"); fflush(stdout);
    check(tls_init() == 0, "libtls tls_init");
    struct tls_config *ccfg = tls_config_new();
    struct tls_config *scfg = tls_config_new();
    check(access("/etc/ssl/certs/ca-certificates.crt", R_OK) == 0 &&
          ccfg && tls_config_set_ca_file(ccfg, "/etc/ssl/certs/ca-fast.crt") == 0,
          "libtls set_ca_file (ca-fast.crt) + full bundle present");
    tls_config_set_protocols(ccfg, TLS_PROTOCOL_TLSv1_3);
    tls_config_set_protocols(scfg, TLS_PROTOCOL_TLSv1_3);
    tls_config_insecure_noverifycert(ccfg);
    tls_config_insecure_noverifyname(ccfg);
    int kpair_ok = (scfg && cok && tls_config_set_keypair_mem(scfg, cert_pem, cert_len, key_pem, key_len) == 0);
    check(kpair_ok, "libtls set_keypair_mem");

    struct tls *cli = tls_client();
    struct tls *srv = tls_server();
    struct tls *srv_conn = NULL;
    static mem_ring_t c2s, s2c;
    memset(&c2s, 0, sizeof(c2s));
    memset(&s2c, 0, sizeof(s2c));
    tls_pair_t cp = { &s2c, &c2s };
    tls_pair_t sp = { &c2s, &s2c };

    int hs_ok = 0;
    if (cli && srv && kpair_ok && tls_configure(cli, ccfg) == 0 && tls_configure(srv, scfg) == 0) {
        if (tls_connect_cbs(cli, ring_read, ring_write, &cp, "localhost") == 0 &&
            tls_accept_cbs(srv, &srv_conn, ring_read, ring_write, &sp) == 0) {
            int cd = 0, sd = 0;
            for (int i = 0; i < 64 && (!cd || !sd); i++) {
                if (!cd) { int r = tls_handshake(cli); if (r == 0) cd = 1; }
                if (!sd) { int r = tls_handshake(srv_conn); if (r == 0) sd = 1; }
            }
            if (cd && sd) {
                const char *msg = "Hello libtls TLS 1.3!";
                char rbuf[64] = {0};
                ssize_t wn = tls_write(cli, msg, strlen(msg));
                ssize_t rn = tls_read(srv_conn, rbuf, sizeof(rbuf) - 1);
                hs_ok = (wn == (ssize_t)strlen(msg) && rn == wn && strcmp(rbuf, msg) == 0);
            }
        }
    }
    check(hs_ok, "libtls TLS 1.3 handshake + roundtrip");

    if (srv_conn) tls_free(srv_conn);
    if (cli) tls_free(cli);
    if (srv) tls_free(srv);
    if (ccfg) tls_config_free(ccfg);
    if (scfg) tls_config_free(scfg);
    free(cert_pem);
    free(key_pem);
    if (pkey) EVP_PKEY_free(pkey);

    printf("[LIBRESSL-TEST] SUMMARY: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}

/* ========================================================================= */
/* GnuTLS 3.8.7                                                              */
/* ========================================================================= */
#elif defined(TEST_GNUTLS)
#include <errno.h>
#include <gnutls/abstract.h>
#include <gnutls/crypto.h>
#include <gnutls/gnutls.h>
#include <gnutls/x509.h>
#include <time.h>

typedef struct {
    unsigned char data[65536];
    size_t rpos;
    size_t wpos;
} gt_ring_t;

typedef struct {
    gt_ring_t *in;
    gt_ring_t *out;
    gnutls_session_t session;
} gt_pair_t;

static ssize_t gt_pull(gnutls_transport_ptr_t ptr, void *buf, size_t len) {
    gt_pair_t *p = (gt_pair_t *)ptr;
    size_t avail = p->in->wpos - p->in->rpos;
    if (avail == 0) { gnutls_transport_set_errno(p->session, EAGAIN); return -1; }
    size_t take = avail < len ? avail : len;
    memcpy(buf, p->in->data + p->in->rpos, take);
    p->in->rpos += take;
    if (p->in->rpos == p->in->wpos) p->in->rpos = p->in->wpos = 0;
    return (ssize_t)take;
}

static ssize_t gt_push(gnutls_transport_ptr_t ptr, const void *buf, size_t len) {
    gt_pair_t *p = (gt_pair_t *)ptr;
    size_t space = sizeof(p->out->data) - p->out->wpos;
    if (space == 0) { gnutls_transport_set_errno(p->session, EAGAIN); return -1; }
    size_t take = space < len ? space : len;
    memcpy(p->out->data + p->out->wpos, buf, take);
    p->out->wpos += take;
    return (ssize_t)take;
}

static int gt_aead_test(gnutls_cipher_algorithm_t alg, const char *label) {
    unsigned char key[32], nonce[12], aad[8] = "GNTLAAD", ct[128], dec[128];
    const unsigned char pt[] = "GnuTLS AEAD roundtrip test!";
    gnutls_rnd(GNUTLS_RND_RANDOM, key, sizeof(key));
    gnutls_rnd(GNUTLS_RND_RANDOM, nonce, sizeof(nonce));
    gnutls_datum_t kd = { key, sizeof(key) };
    gnutls_aead_cipher_hd_t hd = NULL;
    size_t ct_len = sizeof(ct), dec_len = sizeof(dec);
    int ok = gnutls_aead_cipher_init(&hd, alg, &kd) == 0 &&
        gnutls_aead_cipher_encrypt(hd, nonce, sizeof(nonce), aad, sizeof(aad), 16, pt, sizeof(pt), ct, &ct_len) == 0 &&
        gnutls_aead_cipher_decrypt(hd, nonce, sizeof(nonce), aad, sizeof(aad), 16, ct, ct_len, dec, &dec_len) == 0 &&
        dec_len == sizeof(pt) && memcmp(pt, dec, sizeof(pt)) == 0;
    if (hd) gnutls_aead_cipher_deinit(hd);
    check(ok, label);
    return ok;
}

int main(void) {
    check(gnutls_global_init() == 0, "gnutls_global_init");
    const char *ver = gnutls_check_version("3.8.0");
    printf("[GNUTLS] %s\n", ver ? ver : "NULL"); fflush(stdout);
    check(ver != NULL, "gnutls_check_version 3.8.0");

    printf("[GNUTLS] step: AEAD\n"); fflush(stdout);
    gt_aead_test(GNUTLS_CIPHER_AES_256_GCM, "GnuTLS AES-256-GCM AEAD");
    gt_aead_test(GNUTLS_CIPHER_CHACHA20_POLY1305, "GnuTLS ChaCha20-Poly1305 AEAD");

    printf("[GNUTLS] step: digests+HMAC+HKDF\n"); fflush(stdout);
    unsigned char digest[32], mac[32], prk[32], okm[32];
    check(gnutls_hash_fast(GNUTLS_DIG_SHA256, "abc", 3, digest) == 0 &&
          digest[0] == 0xba && digest[1] == 0x78 && digest[2] == 0x16 && digest[3] == 0xbf,
          "GnuTLS SHA-256 vector");
    check(gnutls_hmac_fast(GNUTLS_MAC_SHA256, "key", 3, "msg", 3, mac) == 0, "GnuTLS HMAC-SHA256");

    gnutls_datum_t ikm = { (unsigned char *)"ikm", 3 };
    gnutls_datum_t salt = { (unsigned char *)"salt", 4 };
    gnutls_datum_t info = { (unsigned char *)"info", 4 };
    gnutls_datum_t prkd = { prk, sizeof(prk) };
    check(gnutls_hkdf_extract(GNUTLS_MAC_SHA256, &ikm, &salt, prk) == 0 &&
          gnutls_hkdf_expand(GNUTLS_MAC_SHA256, &prkd, &info, okm, sizeof(okm)) == 0,
          "GnuTLS HKDF-SHA256");

    /* ECDSA P-256 + Ed25519 sign/verify */
    printf("[GNUTLS] step: EC-P256+Ed25519\n"); fflush(stdout);
    gnutls_privkey_t ec_priv = NULL, ed_priv = NULL;
    gnutls_pubkey_t ec_pub = NULL, ed_pub = NULL;
    gnutls_datum_t data = { (unsigned char *)"sign me", 7 }, sig = { NULL, 0 };
    int ec_ok = gnutls_privkey_init(&ec_priv) == 0 &&
        gnutls_privkey_generate(ec_priv, GNUTLS_PK_ECDSA, GNUTLS_CURVE_TO_BITS(GNUTLS_ECC_CURVE_SECP256R1), 0) == 0 &&
        gnutls_pubkey_init(&ec_pub) == 0 &&
        gnutls_pubkey_import_privkey(ec_pub, ec_priv, 0, 0) == 0 &&
        gnutls_privkey_sign_data(ec_priv, GNUTLS_DIG_SHA256, 0, &data, &sig) == 0 &&
        gnutls_pubkey_verify_data2(ec_pub, GNUTLS_SIGN_ECDSA_SHA256, 0, &data, &sig) >= 0;
    gnutls_free(sig.data); sig.data = NULL;
    check(ec_ok, "GnuTLS ECDSA P-256 sign/verify");

    int ed_ok = gnutls_privkey_init(&ed_priv) == 0 &&
        gnutls_privkey_generate(ed_priv, GNUTLS_PK_EDDSA_ED25519, 0, 0) == 0 &&
        gnutls_pubkey_init(&ed_pub) == 0 &&
        gnutls_pubkey_import_privkey(ed_pub, ed_priv, 0, 0) == 0 &&
        gnutls_privkey_sign_data2(ed_priv, GNUTLS_SIGN_EDDSA_ED25519, 0, &data, &sig) == 0 &&
        gnutls_pubkey_verify_data2(ed_pub, GNUTLS_SIGN_EDDSA_ED25519, 0, &data, &sig) >= 0;
    gnutls_free(sig.data); sig.data = NULL;
    check(ed_ok, "GnuTLS Ed25519 sign/verify");

    /* Self-signed X.509 cert + verify */
    printf("[GNUTLS] step: X509+trust\n"); fflush(stdout);
    gnutls_x509_crt_t crt = NULL;
    gnutls_x509_privkey_t xpriv = NULL;
    gnutls_x509_crt_init(&crt);
    gnutls_x509_privkey_init(&xpriv);
    int xok = 0;
    if (gnutls_x509_privkey_generate(xpriv, GNUTLS_PK_ECDSA, GNUTLS_CURVE_TO_BITS(GNUTLS_ECC_CURVE_SECP256R1), 0) == 0) {
        time_t now = time(NULL);
        unsigned char serial[4] = { 1, 2, 3, 4 };
        gnutls_x509_crt_set_dn_by_oid(crt, GNUTLS_OID_X520_COMMON_NAME, 0, "localhost", 9);
        gnutls_x509_crt_set_key(crt, xpriv);
        gnutls_x509_crt_set_serial(crt, serial, sizeof(serial));
        gnutls_x509_crt_set_activation_time(crt, now - 60);
        gnutls_x509_crt_set_expiration_time(crt, now + 3600 * 24 * 365);
        gnutls_x509_crt_set_version(crt, 3);
        xok = (gnutls_x509_crt_sign2(crt, crt, xpriv, GNUTLS_DIG_SHA256, 0) == 0);
        unsigned int vout = 0;
        if (xok) xok = (gnutls_x509_crt_verify(crt, &crt, 1, 0, &vout) == 0 && vout == 0);
    }
    check(xok, "GnuTLS X509 self-signed verify");

    /* System trust load */
    gnutls_certificate_credentials_t ccred = NULL, scred = NULL;
    gnutls_certificate_allocate_credentials(&ccred);
    gnutls_certificate_allocate_credentials(&scred);
    int trust_n = gnutls_certificate_set_x509_system_trust(ccred);
    check(trust_n >= 0, "GnuTLS system trust store load");

    /* TLS 1.3 in-memory handshake */
    printf("[GNUTLS] step: TLS1.3 handshake\n"); fflush(stdout);
    int tls_ok = 0;
    if (xok && gnutls_certificate_set_x509_key(scred, &crt, 1, xpriv) == 0) {
        gnutls_session_t cli = NULL, srv = NULL;
        gnutls_init(&cli, GNUTLS_CLIENT | GNUTLS_NONBLOCK);
        gnutls_init(&srv, GNUTLS_SERVER | GNUTLS_NONBLOCK);
        gnutls_priority_set_direct(cli, "NORMAL:-VERS-ALL:+VERS-TLS1.3", NULL);
        gnutls_priority_set_direct(srv, "NORMAL:-VERS-ALL:+VERS-TLS1.3", NULL);
        gnutls_credentials_set(cli, GNUTLS_CRD_CERTIFICATE, ccred);
        gnutls_credentials_set(srv, GNUTLS_CRD_CERTIFICATE, scred);
        static gt_ring_t c2s, s2c;
        memset(&c2s, 0, sizeof(c2s));
        memset(&s2c, 0, sizeof(s2c));
        gt_pair_t cp = { &s2c, &c2s, cli };
        gt_pair_t sp = { &c2s, &s2c, srv };
        gnutls_transport_set_ptr(cli, &cp);
        gnutls_transport_set_push_function(cli, gt_push);
        gnutls_transport_set_pull_function(cli, gt_pull);
        gnutls_transport_set_ptr(srv, &sp);
        gnutls_transport_set_push_function(srv, gt_push);
        gnutls_transport_set_pull_function(srv, gt_pull);
        int cd = 0, sd = 0;
        for (int i = 0; i < 64 && (!cd || !sd); i++) {
            if (!cd && gnutls_handshake(cli) == GNUTLS_E_SUCCESS) cd = 1;
            if (!sd && gnutls_handshake(srv) == GNUTLS_E_SUCCESS) sd = 1;
        }
        if (cd && sd) {
            const char *msg = "Hello GnuTLS TLS 1.3!";
            char rbuf[64] = {0};
            ssize_t wn = gnutls_record_send(cli, msg, strlen(msg));
            ssize_t rn = gnutls_record_recv(srv, rbuf, sizeof(rbuf) - 1);
            tls_ok = (wn == (ssize_t)strlen(msg) && rn == wn && strcmp(rbuf, msg) == 0 &&
                      gnutls_protocol_get_version(cli) == GNUTLS_TLS1_3);
        }
        gnutls_deinit(cli);
        gnutls_deinit(srv);
    }
    check(tls_ok, "GnuTLS TLS 1.3 handshake + roundtrip");

    gnutls_certificate_free_credentials(ccred);
    gnutls_certificate_free_credentials(scred);
    gnutls_x509_crt_deinit(crt);
    gnutls_x509_privkey_deinit(xpriv);
    gnutls_privkey_deinit(ec_priv);
    gnutls_pubkey_deinit(ec_pub);
    gnutls_privkey_deinit(ed_priv);
    gnutls_pubkey_deinit(ed_pub);
    gnutls_global_deinit();

    printf("[GNUTLS-TEST] SUMMARY: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
#endif
