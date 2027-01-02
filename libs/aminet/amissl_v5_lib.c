/* Clean-room AmiSSL v5.27 (SYS:Libs/AmiSSL/amissl_v5.library)
 * Real TLS 1.2 / TLS 1.3 + X.509 + Crypto backed by Mbed TLS 3.6.2 (non-PIC m68k).
 * Exact 5,356-slot AmiSSL v5 FD LVO table (-30..-32130). 0 B ROM cost.
 */
#include "aminet_lib_common.h"

/* mbedTLS 3.6.2 headers (from build/m68k-sysroot/usr/include) */
#include "mbedtls/ssl.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/pk.h"
#include "mbedtls/md.h"
#include "mbedtls/sha1.h"
#include "mbedtls/sha256.h"
#include "mbedtls/sha512.h"
#include "mbedtls/cipher.h"
#include "mbedtls/gcm.h"
#include "mbedtls/chachapoly.h"
#include "mbedtls/pkcs5.h"
#include "mbedtls/base64.h"
#include "mbedtls/bignum.h"
#include "mbedtls/error.h"
#include "psa/crypto.h"

/* Extra shim declarations */
extern void *malloc(unsigned long sz);
extern void *calloc(unsigned long n, unsigned long sz);
extern void  free(void *p);
extern int   strcmp(const char *a, const char *b);
extern int   strncmp(const char *a, const char *b, unsigned long n);
extern unsigned long strlen(const char *s);
extern char *strncpy(char *d, const char *s, unsigned long n);
extern char *strchr(const char *s, int c);

/* AmiSSL tags */
#define AmiSSL_SocketBase   (TAG_USER + 0x01U)
#define AmiSSL_ErrNoPtr     (TAG_USER + 0x0BU)

/* OpenSSL constants */
#define OSSL_SSL_ERROR_NONE        0
#define OSSL_SSL_ERROR_SSL         1
#define OSSL_SSL_ERROR_WANT_READ   2
#define OSSL_SSL_ERROR_WANT_WRITE  3
#define OSSL_SSL_ERROR_ZERO_RETURN 6
#define OSSL_SSL_ERROR_SYSCALL     5

#define OSSL_SSL_VERIFY_NONE       0
#define OSSL_SSL_VERIFY_PEER       1

#define OSSL_CTRL_SET_MODE                 33
#define OSSL_CTRL_OPTIONS                  32
#define OSSL_CTRL_SET_TLSEXT_HOSTNAME      55
#define OSSL_CTRL_SET_MIN_PROTO_VERSION    123
#define OSSL_CTRL_SET_MAX_PROTO_VERSION    124

#define OSSL_TLS1_2_VERSION 0x0303
#define OSSL_TLS1_3_VERSION 0x0304

#define OSSL_CTRL_GCM_SET_IVLEN  0x09
#define OSSL_CTRL_GCM_GET_TAG    0x10
#define OSSL_CTRL_GCM_SET_TAG    0x11

#define OSSL_BIO_CTRL_EOF        2
#define OSSL_BIO_CTRL_INFO       3
#define OSSL_BIO_CTRL_PENDING    10
#define OSSL_BIO_CTRL_FLUSH      11
#define OSSL_BIO_CTRL_SET_CLOSE  9

/* Library state */
struct AmiSSLLibBase {
    struct Library lib;
    struct Library *sysbase;
    struct Library *dosbase;
    struct Library *sockbase;
    int            *errno_ptr;
    int             mbed_inited;
    int             last_err;
    mbedtls_entropy_context  entropy;
    mbedtls_ctr_drbg_context drbg;
};

static struct AmiSSLLibBase *g_as = NULL;

/* ---------------- Hooks exported to amissl_libc_shim.c ---------------- */
void *amissl_sys_alloc(unsigned long sz) {
    if (!g_sysbase) return NULL;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = sz;
    r.d[1] = MEMF_PUBLIC | MEMF_CLEAR;
    return (void *)(uintptr_t)__amiga_lvo_call(g_sysbase, -684, &r); /* AllocVec */
}

void amissl_sys_free(void *p) {
    if (!g_sysbase || !p) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)p;
    __amiga_lvo_call(g_sysbase, -690, &r); /* FreeVec */
}

static struct Library *as_dos(void) {
    if (g_as && !g_as->dosbase) g_as->dosbase = am_OpenLibrary("dos.library", 37);
    return g_as ? g_as->dosbase : NULL;
}

unsigned long amissl_dos_open(const char *path, long mode) {
    struct Library *dos = as_dos();
    if (!dos || !path) return 0;
    return (unsigned long)am_dos_Open(dos, path, (LONG)mode);
}

long amissl_dos_close(unsigned long fh) {
    struct Library *dos = as_dos();
    if (!dos || !fh) return -1;
    return (long)am_dos_Close(dos, (BPTR)fh);
}

long amissl_dos_read(unsigned long fh, void *buf, long len) {
    struct Library *dos = as_dos();
    if (!dos || !fh) return -1;
    return (long)am_dos_Read(dos, (BPTR)fh, buf, (LONG)len);
}

long amissl_dos_write(unsigned long fh, const void *buf, long len) {
    struct Library *dos = as_dos();
    if (!dos || !fh) return -1;
    return (long)am_dos_Write(dos, (BPTR)fh, buf, (LONG)len);
}

long amissl_dos_seek(unsigned long fh, long pos, long mode) {
    struct Library *dos = as_dos();
    if (!dos || !fh) return -1;
    return (long)am_dos_Seek(dos, (BPTR)fh, (LONG)pos, (LONG)mode);
}

void amissl_dos_datestamp(unsigned long ds[3]) {
    struct Library *dos = as_dos();
    if (!dos) { ds[0] = 17800UL; ds[1] = 720UL; ds[2] = 100UL; return; }
    am_dos_DateStamp(dos, ds);
}

int amissl_dos_delete(const char *path) {
    struct Library *dos = as_dos();
    if (!dos || !path) return -1;
    return am_dos_DeleteFile(dos, path) ? 0 : -1;
}

int amissl_dos_rename(const char *oldp, const char *newp) {
    struct Library *dos = as_dos();
    if (!dos || !oldp || !newp) return -1;
    return am_dos_Rename(dos, oldp, newp) ? 0 : -1;
}

int amissl_dos_stat(const char *path, unsigned long *sz_out, int *is_dir_out) {
    struct Library *dos = as_dos();
    if (!dos || !path) return -1;
    BPTR lk = am_dos_Lock(dos, path, -2 /* ACCESS_READ */);
    if (!lk) return -1;
    UBYTE fib[260]; memset(fib, 0, sizeof(fib));
    LONG ok = am_dos_Examine(dos, lk, fib);
    am_dos_UnLock(dos, lk);
    if (!ok) return -1;
    if (sz_out) *sz_out = (unsigned long)am_rd32be(fib + 124);
    if (is_dir_out) *is_dir_out = (am_rd32be(fib + 4) > 0) ? 1 : 0;
    return 0;
}

long amissl_dos_puts(const char *s, long len) {
    struct Library *dos = as_dos();
    if (!dos || !s || len <= 0) return 0;
    am_regs_t r; memset(&r, 0, sizeof(r));
    BPTR out = (BPTR)__amiga_lvo_call(dos, -60 /* Output */, &r);
    if (!out) return 0;
    return (long)am_dos_Write(dos, out, s, (LONG)len);
}

extern int amissl_is_heap_ptr(const void *p);

typedef struct {
    BPTR  lock;
    UBYTE fib[260];
    int   examined;
    char  ent[128]; /* dirent-compatible stub: d_name at offset 19 on Linux m68k, keep simple name buffer */
} amissl_dir_t;

void *amissl_dos_opendir(const char *name) {
    struct Library *dos = as_dos();
    if (!dos || !name) return NULL;
    BPTR lk = am_dos_Lock(dos, name, -2 /* ACCESS_READ */);
    if (!lk) return NULL;
    amissl_dir_t *d = (amissl_dir_t *)calloc(1, sizeof(amissl_dir_t));
    if (!d) { am_dos_UnLock(dos, lk); return NULL; }
    d->lock = lk;
    if (!am_dos_Examine(dos, lk, d->fib) || am_rd32be(d->fib + 4) <= 0) {
        am_dos_UnLock(dos, lk);
        free(d);
        return NULL;
    }
    return d;
}

void *amissl_dos_readdir(void *dir) {
    struct Library *dos = as_dos();
    amissl_dir_t *d = (amissl_dir_t *)dir;
    if (!dos || !d || !d->lock) return NULL;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = d->lock;
    r.d[2] = (ULONG)(uintptr_t)d->fib;
    if (!__amiga_lvo_call(dos, -108 /* ExNext */, &r)) return NULL;
    memset(d->ent, 0, sizeof(d->ent));
    /* Copy filename (fib_FileName at offset 8) into dirent d_name (offset 11 for m68k/generic callers) */
    const char *fn = (const char *)(d->fib + 8);
    strncpy(d->ent + 11, fn, 108);
    return d->ent;
}

int amissl_dos_closedir(void *dir) {
    struct Library *dos = as_dos();
    amissl_dir_t *d = (amissl_dir_t *)dir;
    if (!d) return -1;
    if (dos && d->lock) am_dos_UnLock(dos, d->lock);
    free(d);
    return 0;
}

static struct Library *as_sock(void) {
    if (!g_as) return NULL;
    if (!g_as->sockbase) g_as->sockbase = am_OpenLibrary("bsdsocket.library", 4);
    return g_as->sockbase;
}

static void as_ensure_mbed(void) {
    if (!g_as || g_as->mbed_inited) return;
    g_as->mbed_inited = 1;
    mbedtls_entropy_init(&g_as->entropy);
    mbedtls_ctr_drbg_init(&g_as->drbg);
    const unsigned char pers[] = "AmI x64-AmiSSL-v5.27";
    mbedtls_ctr_drbg_seed(&g_as->drbg, mbedtls_entropy_func, &g_as->entropy, pers, sizeof(pers) - 1);
    (void)psa_crypto_init();
}

/* ---------------- Internal Wrapper Structs ---------------- */
typedef struct { int is_server; } as_method_t;
static const as_method_t g_meth_client = { 0 };
static const as_method_t g_meth_server = { 1 };

typedef struct {
    mbedtls_x509_crt certs;
    int loaded;
} as_store_t;

typedef struct {
    int               is_server;
    int               verify_mode;
    int               verify_depth;
    int               min_proto;
    int               max_proto;
    ULONG             options;
    as_store_t        store;
    mbedtls_x509_crt  own_cert;
    mbedtls_pk_context own_key;
    int               has_own_cert;
    int               has_own_key;
    void             *ex_data[4];
    char              cipher_list[128];
    char              ciphersuites[128];
    char              alpn_buf[128];
    ULONG             alpn_len;
} as_ctx_t;

typedef struct {
    int                fd;
    int                is_server;
    int                handshake_done;
    int                last_mbed_err;
    long               verify_result;
    as_ctx_t          *ctx;
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config  conf;
    char               sni[128];
    void              *rbio;
    void              *wbio;
    void              *ex_data[4];
    char               cipher_name[64];
} as_ssl_t;

typedef struct {
    int   is_mem;
    int   fd;
    int   close_flag;
    const unsigned char *ro_buf;
    unsigned char *rw_buf;
    ULONG len;
    ULONG cap;
    ULONG pos;
} as_bio_t;

typedef struct {
    mbedtls_md_context_t ctx;
    int started;
} as_md_ctx_t;

typedef struct {
    int mode; /* 1=md5,2=sha1,3=sha224,4=sha256,5=sha384,6=sha512 */
    mbedtls_md_type_t type;
} as_md_desc_t;

static const as_md_desc_t g_md_md5    = { 1, MBEDTLS_MD_MD5 };
static const as_md_desc_t g_md_sha1   = { 2, MBEDTLS_MD_SHA1 };
static const as_md_desc_t g_md_sha224 = { 3, MBEDTLS_MD_SHA224 };
static const as_md_desc_t g_md_sha256 = { 4, MBEDTLS_MD_SHA256 };
static const as_md_desc_t g_md_sha384 = { 5, MBEDTLS_MD_SHA384 };
static const as_md_desc_t g_md_sha512 = { 6, MBEDTLS_MD_SHA512 };

typedef struct {
    mbedtls_cipher_type_t type;
    int is_gcm;
    int is_chacha;
    int key_bits;
} as_cipher_desc_t;

static const as_cipher_desc_t g_cip_aes128_cbc = { MBEDTLS_CIPHER_AES_128_CBC, 0, 0, 128 };
static const as_cipher_desc_t g_cip_aes192_cbc = { MBEDTLS_CIPHER_AES_192_CBC, 0, 0, 192 };
static const as_cipher_desc_t g_cip_aes256_cbc = { MBEDTLS_CIPHER_AES_256_CBC, 0, 0, 256 };
static const as_cipher_desc_t g_cip_aes128_ecb = { MBEDTLS_CIPHER_AES_128_ECB, 0, 0, 128 };
static const as_cipher_desc_t g_cip_aes256_ecb = { MBEDTLS_CIPHER_AES_256_ECB, 0, 0, 256 };
static const as_cipher_desc_t g_cip_aes128_ctr = { MBEDTLS_CIPHER_AES_128_CTR, 0, 0, 128 };
static const as_cipher_desc_t g_cip_aes256_ctr = { MBEDTLS_CIPHER_AES_256_CTR, 0, 0, 256 };
static const as_cipher_desc_t g_cip_aes128_gcm = { MBEDTLS_CIPHER_AES_128_GCM, 1, 0, 128 };
static const as_cipher_desc_t g_cip_aes256_gcm = { MBEDTLS_CIPHER_AES_256_GCM, 1, 0, 256 };
static const as_cipher_desc_t g_cip_chacha     = { MBEDTLS_CIPHER_CHACHA20_POLY1305, 0, 1, 256 };

typedef struct {
    const as_cipher_desc_t *desc;
    mbedtls_cipher_context_t ctx;
    int enc;
    int init_ok;
    int padding;
    unsigned char tag[16];
    int tag_len;
} as_cip_ctx_t;

static char g_err_buf[160];

/* ---------------- Custom bsdsocket.library BIO callbacks for mbedTLS ---------------- */
static int as_bio_send(void *ctx, const unsigned char *buf, size_t len) {
    as_ssl_t *s = (as_ssl_t *)ctx;
    struct Library *sb = as_sock();
    if (!s || !sb || s->fd < 0) return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = (ULONG)s->fd;
    r.a[0] = (ULONG)(uintptr_t)buf;
    r.d[1] = (ULONG)len;
    r.d[2] = 0;
    LONG n = (LONG)__amiga_lvo_call(sb, -66, &r); /* send */
    if (n < 0) {
        am_regs_t er; memset(&er, 0, sizeof(er));
        LONG e = (LONG)__amiga_lvo_call(sb, -162, &er); /* Errno */
        if (e == 11 || e == 35) return MBEDTLS_ERR_SSL_WANT_WRITE;
        return MBEDTLS_ERR_SSL_CONN_EOF;
    }
    return (int)n;
}

static int as_bio_recv(void *ctx, unsigned char *buf, size_t len) {
    as_ssl_t *s = (as_ssl_t *)ctx;
    struct Library *sb = as_sock();
    if (!s || !sb || s->fd < 0) return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = (ULONG)s->fd;
    r.a[0] = (ULONG)(uintptr_t)buf;
    r.d[1] = (ULONG)len;
    r.d[2] = 0;
    LONG n = (LONG)__amiga_lvo_call(sb, -78, &r); /* recv */
    if (n < 0) {
        am_regs_t er; memset(&er, 0, sizeof(er));
        LONG e = (LONG)__amiga_lvo_call(sb, -162, &er); /* Errno */
        if (e == 11 || e == 35) return MBEDTLS_ERR_SSL_WANT_READ;
        return MBEDTLS_ERR_SSL_CONN_EOF;
    }
    if (n == 0) return 0;
    return (int)n;
}

/* ---------------- AmiSSL lifecycle ---------------- */
LONG c_amissl_InternalInitAmiSSL(APTR init) { (void)init; as_ensure_mbed(); return 0; }

LONG c_amissl_InitAmiSSLA(struct TagItem *tags) {
    const struct TagItem *t = tags;
    int hops = 0;
    while (t && hops++ < 64) {
        if (t->ti_Tag == TAG_DONE) break;
        if (t->ti_Tag == TAG_IGNORE) { t++; continue; }
        if (t->ti_Tag == TAG_MORE) { t = (const struct TagItem *)(uintptr_t)t->ti_Data; continue; }
        if (t->ti_Tag == TAG_SKIP) { t += 1 + t->ti_Data; continue; }
        if (t->ti_Tag == AmiSSL_SocketBase && t->ti_Data && g_as) {
            g_as->sockbase = (struct Library *)(uintptr_t)t->ti_Data;
        } else if (t->ti_Tag == AmiSSL_ErrNoPtr && g_as) {
            g_as->errno_ptr = (int *)(uintptr_t)t->ti_Data;
        }
        t++;
    }
    as_ensure_mbed();
    return 0;
}

void c_amissl_CleanupAmiSSLA(struct TagItem *tags) {
    (void)tags;
    if (g_as && g_as->mbed_inited) {
        mbedtls_ctr_drbg_free(&g_as->drbg);
        mbedtls_entropy_free(&g_as->entropy);
        g_as->mbed_inited = 0;
    }
}
ULONG c_amissl_SSL_CIPHER_get_mac(APTR c) { (void)c; return (ULONG)(uintptr_t)"AEAD"; }
ULONG c_amissl_SSL_CIPHER_get_encryption(APTR c) { (void)c; return (ULONG)(uintptr_t)"AES"; }
ULONG c_amissl_SSL_CIPHER_get_authentication(APTR c) { (void)c; return (ULONG)(uintptr_t)"ECDHE"; }
ULONG c_amissl_SSL_CIPHER_get_key_exchange(APTR c) { (void)c; return (ULONG)(uintptr_t)"ECDHE"; }

/* ---------------- OpenSSL init / version / error ---------------- */
LONG c_amissl_OPENSSL_init_ssl(ULONG opts, APTR settings) { (void)opts; (void)settings; as_ensure_mbed(); return 1; }
LONG c_amissl_OPENSSL_init_crypto(ULONG opts, APTR settings) { (void)opts; (void)settings; as_ensure_mbed(); return 1; }
ULONG c_amissl_OpenSSL_version(LONG type) {
    switch (type) {
        case 0: return (ULONG)(uintptr_t)"OpenSSL 3.6.2 (AmiSSL 5.27 / Mbed TLS 3.6.2)";
        case 1: return (ULONG)(uintptr_t)"compiler: m68k-linux-gnu-gcc -m68060";
        case 2: return (ULONG)(uintptr_t)"built on: AmI x64 AmigaOS 68060";
        case 3: return (ULONG)(uintptr_t)"platform: amissl-m68k";
        default: return (ULONG)(uintptr_t)"AmiSSL 5.27";
    }
}
ULONG c_amissl_OpenSSL_version_num(void) { return 0x30600020UL; }
ULONG c_amissl_ERR_get_error(void) { ULONG e = g_as ? (ULONG)g_as->last_err : 0; if (g_as) g_as->last_err = 0; return e; }
ULONG c_amissl_ERR_peek_error(void) { return g_as ? (ULONG)g_as->last_err : 0; }
void  c_amissl_ERR_clear_error(void) { if (g_as) g_as->last_err = 0; }
ULONG c_amissl_ERR_error_string(ULONG e, char *buf) {
    char *dst = buf ? buf : g_err_buf;
    mbedtls_strerror(-(int)e, dst, 128);
    return (ULONG)(uintptr_t)dst;
}
void c_amissl_ERR_error_string_n(ULONG e, char *buf, ULONG len) {
    if (buf && len) mbedtls_strerror(-(int)e, buf, (size_t)len);
}
ULONG c_amissl_ERR_reason_error_string(ULONG e) {
    mbedtls_strerror(-(int)e, g_err_buf, sizeof(g_err_buf));
    return (ULONG)(uintptr_t)g_err_buf;
}

/* ---------------- TLS Methods & SSL_CTX ---------------- */
ULONG c_amissl_TLS_client_method(void) { return (ULONG)(uintptr_t)&g_meth_client; }
ULONG c_amissl_TLS_method(void)        { return (ULONG)(uintptr_t)&g_meth_client; }
ULONG c_amissl_TLS_server_method(void) { return (ULONG)(uintptr_t)&g_meth_server; }

ULONG c_amissl_SSL_CTX_new(const as_method_t *meth) {
    as_ensure_mbed();
    as_ctx_t *ctx = (as_ctx_t *)calloc(1, sizeof(as_ctx_t));
    if (!ctx) return 0;
    ctx->is_server = meth ? meth->is_server : 0;
    ctx->verify_mode = OSSL_SSL_VERIFY_NONE;
    ctx->verify_depth = 10;
    ctx->min_proto = OSSL_TLS1_2_VERSION;
    ctx->max_proto = OSSL_TLS1_3_VERSION;
    mbedtls_x509_crt_init(&ctx->store.certs);
    mbedtls_x509_crt_init(&ctx->own_cert);
    mbedtls_pk_init(&ctx->own_key);
    return (ULONG)(uintptr_t)ctx;
}

void c_amissl_SSL_CTX_free(as_ctx_t *ctx) {
    if (!ctx) return;
    mbedtls_x509_crt_free(&ctx->store.certs);
    mbedtls_x509_crt_free(&ctx->own_cert);
    mbedtls_pk_free(&ctx->own_key);
    free(ctx);
}

LONG c_amissl_SSL_CTX_ctrl(as_ctx_t *ctx, LONG cmd, LONG larg, APTR parg) {
    (void)parg;
    if (!ctx) return 0;
    if (cmd == OSSL_CTRL_SET_MIN_PROTO_VERSION) { ctx->min_proto = (int)larg; return 1; }
    if (cmd == OSSL_CTRL_SET_MAX_PROTO_VERSION) { ctx->max_proto = (int)larg; return 1; }
    if (cmd == OSSL_CTRL_OPTIONS) { ctx->options |= (ULONG)larg; return (LONG)ctx->options; }
    if (cmd == OSSL_CTRL_SET_MODE) return 1;
    return 1;
}

ULONG c_amissl_SSL_CTX_set_options(as_ctx_t *ctx, ULONG op) { if (!ctx) return 0; ctx->options |= op; return ctx->options; }
ULONG c_amissl_SSL_CTX_clear_options(as_ctx_t *ctx, ULONG op) { if (!ctx) return 0; ctx->options &= ~op; return ctx->options; }
ULONG c_amissl_SSL_CTX_get_options(as_ctx_t *ctx) { return ctx ? ctx->options : 0; }
void  c_amissl_SSL_CTX_set_verify(as_ctx_t *ctx, LONG mode, APTR cb) { (void)cb; if (ctx) ctx->verify_mode = (int)mode; }
void  c_amissl_SSL_CTX_set_verify_depth(as_ctx_t *ctx, LONG depth) { if (ctx) ctx->verify_depth = (int)depth; }

LONG c_amissl_SSL_CTX_load_verify_locations(as_ctx_t *ctx, const char *cafile, const char *capath) {
    (void)capath;
    if (!ctx || !cafile) return 0;
    int rc = mbedtls_x509_crt_parse_file(&ctx->store.certs, cafile);
    if (rc == 0) ctx->store.loaded = 1;
    return (rc >= 0) ? 1 : 0;
}

LONG c_amissl_SSL_CTX_set_default_verify_paths(as_ctx_t *ctx) {
    if (!ctx) return 0;
    if (c_amissl_SSL_CTX_load_verify_locations(ctx, "AmiSSL:Certs/ca-bundle.crt", NULL)) return 1;
    if (c_amissl_SSL_CTX_load_verify_locations(ctx, "SYS:AmiSSL/Certs/ca-bundle.crt", NULL)) return 1;
    return 1;
}

LONG c_amissl_SSL_CTX_use_certificate_file(as_ctx_t *ctx, const char *file, LONG type) {
    (void)type;
    if (!ctx || !file) return 0;
    if (mbedtls_x509_crt_parse_file(&ctx->own_cert, file) == 0) { ctx->has_own_cert = 1; return 1; }
    return 0;
}

LONG c_amissl_SSL_CTX_use_PrivateKey_file(as_ctx_t *ctx, const char *file, LONG type) {
    (void)type;
    if (!ctx || !file) return 0;
    as_ensure_mbed();
    if (mbedtls_pk_parse_keyfile(&ctx->own_key, file, NULL, mbedtls_ctr_drbg_random, &g_as->drbg) == 0) {
        ctx->has_own_key = 1;
        return 1;
    }
    return 0;
}

LONG c_amissl_SSL_CTX_set_cipher_list(as_ctx_t *ctx, const char *str) {
    if (!ctx || !str) return 0;
    strncpy(ctx->cipher_list, str, sizeof(ctx->cipher_list) - 1);
    ctx->cipher_list[sizeof(ctx->cipher_list) - 1] = '\0';
    return 1;
}
LONG c_amissl_SSL_CTX_set_ciphersuites(as_ctx_t *ctx, const char *str) {
    if (!ctx || !str) return 0;
    strncpy(ctx->ciphersuites, str, sizeof(ctx->ciphersuites) - 1);
    ctx->ciphersuites[sizeof(ctx->ciphersuites) - 1] = '\0';
    return 1;
}
LONG c_amissl_SSL_CTX_set_alpn_protos(as_ctx_t *ctx, const unsigned char *p, ULONG l) {
    if (!ctx || !p || l == 0) return 1;
    ULONG n = l < sizeof(ctx->alpn_buf) ? l : (ULONG)sizeof(ctx->alpn_buf);
    memcpy(ctx->alpn_buf, p, n);
    ctx->alpn_len = n;
    return 0;
}
ULONG c_amissl_SSL_CTX_get_cert_store(as_ctx_t *ctx) { return ctx ? (ULONG)(uintptr_t)&ctx->store : 0; }
LONG c_amissl_SSL_CTX_set_ex_data(as_ctx_t *ctx, LONG idx, APTR data) {
    if (!ctx || idx < 0 || idx >= 4) return 0;
    ctx->ex_data[idx] = data; return 1;
}
ULONG c_amissl_SSL_CTX_get_ex_data(as_ctx_t *ctx, LONG idx) {
    return (ctx && idx >= 0 && idx < 4) ? (ULONG)(uintptr_t)ctx->ex_data[idx] : 0;
}

/* ---------------- SSL connection object ---------------- */
ULONG c_amissl_SSL_new(as_ctx_t *ctx) {
    if (!ctx) return 0;
    as_ensure_mbed();
    as_ssl_t *s = (as_ssl_t *)calloc(1, sizeof(as_ssl_t));
    if (!s) return 0;
    s->ctx = ctx;
    s->fd = -1;
    s->is_server = ctx->is_server;
    mbedtls_ssl_init(&s->ssl);
    mbedtls_ssl_config_init(&s->conf);
    int endpoint = s->is_server ? MBEDTLS_SSL_IS_SERVER : MBEDTLS_SSL_IS_CLIENT;
    if (mbedtls_ssl_config_defaults(&s->conf, endpoint, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT) != 0) {
        free(s); return 0;
    }
    mbedtls_ssl_conf_rng(&s->conf, mbedtls_ctr_drbg_random, &g_as->drbg);
    if (ctx->verify_mode == OSSL_SSL_VERIFY_NONE) {
        mbedtls_ssl_conf_authmode(&s->conf, MBEDTLS_SSL_VERIFY_NONE);
    } else {
        mbedtls_ssl_conf_authmode(&s->conf, MBEDTLS_SSL_VERIFY_REQUIRED);
        mbedtls_ssl_conf_ca_chain(&s->conf, &ctx->store.certs, NULL);
    }
    if (ctx->has_own_cert && ctx->has_own_key) {
        mbedtls_ssl_conf_own_cert(&s->conf, &ctx->own_cert, &ctx->own_key);
    }
    if (mbedtls_ssl_setup(&s->ssl, &s->conf) != 0) {
        mbedtls_ssl_config_free(&s->conf);
        mbedtls_ssl_free(&s->ssl);
        free(s);
        return 0;
    }
    return (ULONG)(uintptr_t)s;
}

void c_amissl_SSL_free(as_ssl_t *s) {
    if (!s) return;
    mbedtls_ssl_free(&s->ssl);
    mbedtls_ssl_config_free(&s->conf);
    free(s);
}

LONG c_amissl_SSL_set_fd(as_ssl_t *s, LONG fd) {
    if (!s || fd < 0) return 0;
    s->fd = (int)fd;
    mbedtls_ssl_set_bio(&s->ssl, s, as_bio_send, as_bio_recv, NULL);
    return 1;
}

LONG c_amissl_SSL_get_fd(as_ssl_t *s) { return s ? s->fd : -1; }

void c_amissl_SSL_set_bio(as_ssl_t *s, as_bio_t *rbio, as_bio_t *wbio) {
    if (!s) return;
    s->rbio = rbio; s->wbio = wbio;
    if (rbio && !rbio->is_mem && rbio->fd >= 0) c_amissl_SSL_set_fd(s, rbio->fd);
}

void c_amissl_SSL_set_connect_state(as_ssl_t *s) { if (s) s->is_server = 0; }
void c_amissl_SSL_set_accept_state(as_ssl_t *s)  { if (s) s->is_server = 1; }

LONG c_amissl_SSL_ctrl(as_ssl_t *s, LONG cmd, LONG larg, APTR parg) {
    (void)larg;
    if (!s) return 0;
    if (cmd == OSSL_CTRL_SET_TLSEXT_HOSTNAME && parg) {
        const char *hn = (const char *)parg;
        strncpy(s->sni, hn, sizeof(s->sni) - 1);
        s->sni[sizeof(s->sni) - 1] = '\0';
        return (mbedtls_ssl_set_hostname(&s->ssl, s->sni) == 0) ? 1 : 0;
    }
    return 1;
}

LONG c_amissl_SSL_connect(as_ssl_t *s) {
    if (!s || s->fd < 0) return -1;
    int rc;
    while ((rc = mbedtls_ssl_handshake(&s->ssl)) != 0) {
        if (rc == MBEDTLS_ERR_SSL_WANT_READ || rc == MBEDTLS_ERR_SSL_WANT_WRITE) {
            s->last_mbed_err = rc;
            continue;
        }
        s->last_mbed_err = rc;
        if (g_as) g_as->last_err = -rc;
        return -1;
    }
    s->handshake_done = 1;
    s->last_mbed_err = 0;
    s->verify_result = (LONG)mbedtls_ssl_get_verify_result(&s->ssl);
    return 1;
}

LONG c_amissl_SSL_accept(as_ssl_t *s) { return c_amissl_SSL_connect(s); }

LONG c_amissl_SSL_read(as_ssl_t *s, void *buf, LONG num) {
    if (!s || !buf || num <= 0) return -1;
    int rc = mbedtls_ssl_read(&s->ssl, (unsigned char *)buf, (size_t)num);
    if (rc < 0) {
        s->last_mbed_err = rc;
        if (rc == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) return 0;
        if (g_as) g_as->last_err = -rc;
        return -1;
    }
    s->last_mbed_err = 0;
    return rc;
}

LONG c_amissl_SSL_write(as_ssl_t *s, const void *buf, LONG num) {
    if (!s || !buf || num <= 0) return -1;
    int rc = mbedtls_ssl_write(&s->ssl, (const unsigned char *)buf, (size_t)num);
    if (rc < 0) {
        s->last_mbed_err = rc;
        if (g_as) g_as->last_err = -rc;
        return -1;
    }
    s->last_mbed_err = 0;
    return rc;
}

LONG c_amissl_SSL_pending(as_ssl_t *s) {
    return s ? (LONG)mbedtls_ssl_get_bytes_avail(&s->ssl) : 0;
}

LONG c_amissl_SSL_shutdown(as_ssl_t *s) {
    if (!s) return -1;
    (void)mbedtls_ssl_close_notify(&s->ssl);
    return 1;
}

LONG c_amissl_SSL_get_error(as_ssl_t *s, LONG ret) {
    if (ret > 0) return OSSL_SSL_ERROR_NONE;
    if (!s) return OSSL_SSL_ERROR_SSL;
    if (ret == 0 || s->last_mbed_err == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) return OSSL_SSL_ERROR_ZERO_RETURN;
    if (s->last_mbed_err == MBEDTLS_ERR_SSL_WANT_READ) return OSSL_SSL_ERROR_WANT_READ;
    if (s->last_mbed_err == MBEDTLS_ERR_SSL_WANT_WRITE) return OSSL_SSL_ERROR_WANT_WRITE;
    return OSSL_SSL_ERROR_SSL;
}

ULONG c_amissl_SSL_get_current_cipher(as_ssl_t *s) {
    if (!s || !s->handshake_done) return 0;
    const char *cs = mbedtls_ssl_get_ciphersuite(&s->ssl);
    if (!cs) return 0;
    strncpy(s->cipher_name, cs, sizeof(s->cipher_name) - 1);
    return (ULONG)(uintptr_t)s->cipher_name;
}
ULONG c_amissl_SSL_CIPHER_get_name(const char *c) { return (ULONG)(uintptr_t)(c ? c : "NONE"); }
LONG  c_amissl_SSL_CIPHER_get_bits(const char *c, int *alg_bits) {
    (void)c; if (alg_bits) *alg_bits = 256; return 256;
}
ULONG c_amissl_SSL_get_version(as_ssl_t *s) {
    if (!s) return (ULONG)(uintptr_t)"unknown";
    return (ULONG)(uintptr_t)mbedtls_ssl_get_version(&s->ssl);
}
static mbedtls_x509_crt *as_x509_clone(const mbedtls_x509_crt *src) {
    if (!src || !src->raw.p || src->raw.len == 0) return NULL;
    mbedtls_x509_crt *copy = (mbedtls_x509_crt *)calloc(1, sizeof(mbedtls_x509_crt));
    if (!copy) return NULL;
    mbedtls_x509_crt_init(copy);
    if (mbedtls_x509_crt_parse_der(copy, src->raw.p, src->raw.len) != 0) {
        mbedtls_x509_crt_free(copy);
        free(copy);
        return NULL;
    }
    return copy;
}
ULONG c_amissl_SSL_get1_peer_certificate(as_ssl_t *s) {
    if (!s) return 0;
    const mbedtls_x509_crt *peer = mbedtls_ssl_get_peer_cert(&s->ssl);
    return (ULONG)(uintptr_t)as_x509_clone(peer);
}
LONG c_amissl_SSL_get_verify_result(as_ssl_t *s) { return s ? s->verify_result : 1; }
ULONG c_amissl_SSL_state_string_long(as_ssl_t *s) {
    return (ULONG)(uintptr_t)((s && s->handshake_done) ? "SSL negotiation finished successfully" : "before SSL initialization");
}
LONG c_amissl_SSL_set_ex_data(as_ssl_t *s, LONG idx, APTR d) {
    if (!s || idx < 0 || idx >= 4) return 0; s->ex_data[idx] = d; return 1;
}
ULONG c_amissl_SSL_get_ex_data(as_ssl_t *s, LONG idx) {
    return (s && idx >= 0 && idx < 4) ? (ULONG)(uintptr_t)s->ex_data[idx] : 0;
}

/* ---------------- BIO ---------------- */
static int g_bio_mem_tag = 1, g_bio_sock_tag = 2;
ULONG c_amissl_BIO_s_mem(void)    { return (ULONG)(uintptr_t)&g_bio_mem_tag; }
ULONG c_amissl_BIO_s_socket(void) { return (ULONG)(uintptr_t)&g_bio_sock_tag; }
ULONG c_amissl_BIO_new(const int *meth) {
    as_bio_t *b = (as_bio_t *)calloc(1, sizeof(as_bio_t));
    if (!b) return 0;
    b->is_mem = (meth == &g_bio_mem_tag);
    b->fd = -1;
    return (ULONG)(uintptr_t)b;
}
LONG c_amissl_BIO_free(as_bio_t *b) {
    if (!b) return 0;
    if (b->rw_buf) free(b->rw_buf);
    free(b);
    return 1;
}
void c_amissl_BIO_free_all(as_bio_t *b) { c_amissl_BIO_free(b); }
ULONG c_amissl_BIO_new_mem_buf(const void *buf, LONG len) {
    as_bio_t *b = (as_bio_t *)calloc(1, sizeof(as_bio_t));
    if (!b) return 0;
    b->is_mem = 1;
    b->ro_buf = (const unsigned char *)buf;
    b->len = (len < 0) ? (ULONG)strlen((const char *)buf) : (ULONG)len;
    return (ULONG)(uintptr_t)b;
}
ULONG c_amissl_BIO_new_socket(LONG sock, LONG close_flag) {
    as_bio_t *b = (as_bio_t *)calloc(1, sizeof(as_bio_t));
    if (!b) return 0;
    b->is_mem = 0; b->fd = (int)sock; b->close_flag = (int)close_flag;
    return (ULONG)(uintptr_t)b;
}
LONG c_amissl_BIO_read(as_bio_t *b, void *out, LONG len) {
    if (!b || !out || len <= 0 || !b->is_mem) return -1;
    const unsigned char *src = b->ro_buf ? b->ro_buf : b->rw_buf;
    if (!src || b->pos >= b->len) return 0;
    ULONG take = (b->len - b->pos < (ULONG)len) ? (b->len - b->pos) : (ULONG)len;
    memcpy(out, src + b->pos, take);
    b->pos += take;
    return (LONG)take;
}
LONG c_amissl_BIO_write(as_bio_t *b, const void *in, LONG len) {
    if (!b || !in || len <= 0 || !b->is_mem) return -1;
    ULONG need = b->len + (ULONG)len;
    if (need > b->cap) {
        ULONG nc = need + 256U;
        unsigned char *nb = (unsigned char *)malloc(nc);
        if (!nb) return -1;
        if (b->rw_buf && b->len) memcpy(nb, b->rw_buf, b->len);
        if (b->rw_buf) free(b->rw_buf);
        b->rw_buf = nb; b->cap = nc;
    }
    memcpy(b->rw_buf + b->len, in, (ULONG)len);
    b->len += (ULONG)len;
    return len;
}
LONG c_amissl_BIO_puts(as_bio_t *b, const char *s) {
    return s ? c_amissl_BIO_write(b, s, (LONG)strlen(s)) : 0;
}
LONG c_amissl_BIO_ctrl(as_bio_t *b, LONG cmd, LONG larg, APTR parg) {
    (void)larg;
    if (!b) return 0;
    if (cmd == OSSL_BIO_CTRL_PENDING) return (LONG)(b->len - b->pos);
    if (cmd == OSSL_BIO_CTRL_EOF) return (b->pos >= b->len) ? 1 : 0;
    if (cmd == OSSL_BIO_CTRL_FLUSH) return 1;
    if (cmd == OSSL_BIO_CTRL_INFO && parg) {
        *(const unsigned char **)parg = b->ro_buf ? b->ro_buf : b->rw_buf;
        return (LONG)b->len;
    }
    if (cmd == OSSL_BIO_CTRL_SET_CLOSE) { b->close_flag = (int)larg; return 1; }
    return 0;
}

/* ---------------- X.509 ---------------- */
void c_amissl_X509_free(APTR x) {
    if (!x || !amissl_is_heap_ptr(x)) return;
    mbedtls_x509_crt_free((mbedtls_x509_crt *)x);
    free(x);
}
ULONG c_amissl_X509_dup(const mbedtls_x509_crt *x) { return (ULONG)(uintptr_t)as_x509_clone(x); }
ULONG c_amissl_X509_get_subject_name(const mbedtls_x509_crt *x) { return x ? (ULONG)(uintptr_t)&x->subject : 0; }
ULONG c_amissl_X509_get_issuer_name(const mbedtls_x509_crt *x)  { return x ? (ULONG)(uintptr_t)&x->issuer : 0; }
ULONG c_amissl_X509_NAME_oneline(const mbedtls_x509_name *n, char *buf, LONG size) {
    if (!n || !buf || size <= 0) return 0;
    mbedtls_x509_dn_gets(buf, (size_t)size, n);
    return (ULONG)(uintptr_t)buf;
}
ULONG c_amissl_X509_verify_cert_error_string(LONG n) {
    return (ULONG)(uintptr_t)(n == 0 ? "ok" : "certificate verification failed");
}
LONG c_amissl_X509_STORE_add_cert(as_store_t *st, const mbedtls_x509_crt *x) {
    if (!st || !x || !x->raw.p || x->raw.len == 0) return 0;
    return (mbedtls_x509_crt_parse_der(&st->certs, x->raw.p, x->raw.len) == 0) ? 1 : 0;
}
LONG c_amissl_X509_STORE_load_locations(as_store_t *st, const char *file, const char *path) {
    (void)path;
    if (!st || !file) return 0;
    return (mbedtls_x509_crt_parse_file(&st->certs, file) >= 0) ? 1 : 0;
}
ULONG c_amissl_PEM_read_bio_X509(as_bio_t *b, APTR x, APTR cb, APTR u) {
    (void)x; (void)cb; (void)u;
    if (!b || !b->is_mem) return 0;
    const unsigned char *src = b->ro_buf ? b->ro_buf : b->rw_buf;
    if (!src || b->len == 0) return 0;
    mbedtls_x509_crt *crt = (mbedtls_x509_crt *)calloc(1, sizeof(mbedtls_x509_crt));
    if (!crt) return 0;
    mbedtls_x509_crt_init(crt);
    if (mbedtls_x509_crt_parse(crt, src, (size_t)b->len + 1) != 0) { free(crt); return 0; }
    return (ULONG)(uintptr_t)crt;
}
ULONG c_amissl_d2i_X509(APTR out, const unsigned char **in, LONG len) {
    (void)out;
    if (!in || !*in || len <= 0) return 0;
    mbedtls_x509_crt *crt = (mbedtls_x509_crt *)calloc(1, sizeof(mbedtls_x509_crt));
    if (!crt) return 0;
    mbedtls_x509_crt_init(crt);
    if (mbedtls_x509_crt_parse_der(crt, *in, (size_t)len) != 0) { free(crt); return 0; }
    *in += len;
    return (ULONG)(uintptr_t)crt;
}
LONG c_amissl_i2d_X509(const mbedtls_x509_crt *x, unsigned char **out) {
    if (!x) return 0;
    if (out && *out) { memcpy(*out, x->raw.p, x->raw.len); *out += x->raw.len; }
    return (LONG)x->raw.len;
}

/* ---------------- Random ---------------- */
LONG c_amissl_RAND_bytes(unsigned char *buf, LONG num) {
    if (!buf || num <= 0) return 0;
    as_ensure_mbed();
    return (mbedtls_ctr_drbg_random(&g_as->drbg, buf, (size_t)num) == 0) ? 1 : 0;
}
void c_amissl_RAND_seed(const void *buf, LONG num) {
    as_ensure_mbed();
    if (buf && num > 0) (void)mbedtls_ctr_drbg_update(&g_as->drbg, (const unsigned char *)buf, (size_t)num);
}
LONG c_amissl_RAND_status(void) { as_ensure_mbed(); return 1; }

/* ---------------- Digests (SHA/MD5/EVP_MD) ---------------- */
static ULONG as_md_one_shot(mbedtls_md_type_t type, const unsigned char *d, ULONG n, unsigned char *md, ULONG *sz) {
    const mbedtls_md_info_t *info = mbedtls_md_info_from_type(type);
    if (!info || !md) return 0;
    if (mbedtls_md(info, d, (size_t)n, md) != 0) return 0;
    if (sz) *sz = (ULONG)mbedtls_md_get_size(info);
    return (ULONG)(uintptr_t)md;
}
ULONG c_amissl_SHA1(const unsigned char *d, ULONG n, unsigned char *md)   { return as_md_one_shot(MBEDTLS_MD_SHA1, d, n, md, NULL); }
ULONG c_amissl_SHA224(const unsigned char *d, ULONG n, unsigned char *md) { return as_md_one_shot(MBEDTLS_MD_SHA224, d, n, md, NULL); }
ULONG c_amissl_SHA256(const unsigned char *d, ULONG n, unsigned char *md) { return as_md_one_shot(MBEDTLS_MD_SHA256, d, n, md, NULL); }
ULONG c_amissl_SHA384(const unsigned char *d, ULONG n, unsigned char *md) { return as_md_one_shot(MBEDTLS_MD_SHA384, d, n, md, NULL); }
ULONG c_amissl_SHA512(const unsigned char *d, ULONG n, unsigned char *md) { return as_md_one_shot(MBEDTLS_MD_SHA512, d, n, md, NULL); }

ULONG c_amissl_EVP_md5(void)    { return (ULONG)(uintptr_t)&g_md_md5; }
ULONG c_amissl_EVP_sha1(void)   { return (ULONG)(uintptr_t)&g_md_sha1; }
ULONG c_amissl_EVP_sha224(void) { return (ULONG)(uintptr_t)&g_md_sha224; }
ULONG c_amissl_EVP_sha256(void) { return (ULONG)(uintptr_t)&g_md_sha256; }
ULONG c_amissl_EVP_sha384(void) { return (ULONG)(uintptr_t)&g_md_sha384; }
ULONG c_amissl_EVP_sha512(void) { return (ULONG)(uintptr_t)&g_md_sha512; }

ULONG c_amissl_EVP_MD_CTX_new(void) {
    as_md_ctx_t *c = (as_md_ctx_t *)calloc(1, sizeof(as_md_ctx_t));
    if (c) mbedtls_md_init(&c->ctx);
    return (ULONG)(uintptr_t)c;
}
void c_amissl_EVP_MD_CTX_free(as_md_ctx_t *c) {
    if (!c) return; mbedtls_md_free(&c->ctx); free(c);
}
LONG c_amissl_EVP_MD_CTX_reset(as_md_ctx_t *c) {
    if (!c) return 0; mbedtls_md_free(&c->ctx); mbedtls_md_init(&c->ctx); c->started = 0; return 1;
}
LONG c_amissl_EVP_DigestInit_ex(as_md_ctx_t *c, const as_md_desc_t *t, APTR impl) {
    (void)impl;
    if (!c || !t) return 0;
    const mbedtls_md_info_t *info = mbedtls_md_info_from_type(t->type);
    if (!info) return 0;
    if (c->started) { mbedtls_md_free(&c->ctx); mbedtls_md_init(&c->ctx); }
    if (mbedtls_md_setup(&c->ctx, info, 0) != 0) return 0;
    if (mbedtls_md_starts(&c->ctx) != 0) return 0;
    c->started = 1;
    return 1;
}
LONG c_amissl_EVP_DigestUpdate(as_md_ctx_t *c, const void *d, ULONG cnt) {
    if (!c || !c->started) return 0;
    return (mbedtls_md_update(&c->ctx, (const unsigned char *)d, (size_t)cnt) == 0) ? 1 : 0;
}
LONG c_amissl_EVP_DigestFinal_ex(as_md_ctx_t *c, unsigned char *md, ULONG *sz) {
    if (!c || !c->started || !md) return 0;
    int rc = mbedtls_md_finish(&c->ctx, md);
    if (rc == 0 && sz) *sz = (ULONG)mbedtls_md_get_size(mbedtls_md_info_from_ctx(&c->ctx));
    return (rc == 0) ? 1 : 0;
}
LONG c_amissl_EVP_Digest(const void *d, ULONG cnt, unsigned char *md, ULONG *sz, const as_md_desc_t *t, APTR impl) {
    (void)impl;
    if (!t) return 0;
    return as_md_one_shot(t->type, (const unsigned char *)d, cnt, md, sz) ? 1 : 0;
}

/* ---------------- HMAC & PBKDF2 ---------------- */
ULONG c_amissl_HMAC(const as_md_desc_t *evp_md, const void *key, LONG key_len,
                           const unsigned char *data, ULONG data_len,
                           unsigned char *md, ULONG *md_len) {
    if (!evp_md || !key || !md) return 0;
    const mbedtls_md_info_t *info = mbedtls_md_info_from_type(evp_md->type);
    if (!info) return 0;
    if (mbedtls_md_hmac(info, (const unsigned char *)key, (size_t)key_len,
                        data, (size_t)data_len, md) != 0) return 0;
    if (md_len) *md_len = (ULONG)mbedtls_md_get_size(info);
    return (ULONG)(uintptr_t)md;
}

LONG c_amissl_PKCS5_PBKDF2_HMAC(const char *pass, LONG passlen,
                                       const unsigned char *salt, LONG saltlen,
                                       LONG iter, const as_md_desc_t *digest,
                                       LONG keylen, unsigned char *out) {
    if (!digest || !out || keylen <= 0) return 0;
    return (mbedtls_pkcs5_pbkdf2_hmac_ext(digest->type,
                                          (const unsigned char *)(pass ? pass : ""),
                                          (size_t)(passlen > 0 ? passlen : 0),
                                          salt ? salt : (const unsigned char *)"",
                                          (size_t)(saltlen > 0 ? saltlen : 0),
                                          (unsigned int)(iter > 0 ? iter : 1),
                                          (uint32_t)keylen, out) == 0) ? 1 : 0;
}

/* ---------------- Symmetric Ciphers (AES / GCM / ChaCha20-Poly1305) ---------------- */
ULONG c_amissl_EVP_aes_128_cbc(void) { return (ULONG)(uintptr_t)&g_cip_aes128_cbc; }
ULONG c_amissl_EVP_aes_192_cbc(void) { return (ULONG)(uintptr_t)&g_cip_aes192_cbc; }
ULONG c_amissl_EVP_aes_256_cbc(void) { return (ULONG)(uintptr_t)&g_cip_aes256_cbc; }
ULONG c_amissl_EVP_aes_128_ecb(void) { return (ULONG)(uintptr_t)&g_cip_aes128_ecb; }
ULONG c_amissl_EVP_aes_256_ecb(void) { return (ULONG)(uintptr_t)&g_cip_aes256_ecb; }
ULONG c_amissl_EVP_aes_128_ctr(void) { return (ULONG)(uintptr_t)&g_cip_aes128_ctr; }
ULONG c_amissl_EVP_aes_256_ctr(void) { return (ULONG)(uintptr_t)&g_cip_aes256_ctr; }
ULONG c_amissl_EVP_aes_128_gcm(void) { return (ULONG)(uintptr_t)&g_cip_aes128_gcm; }
ULONG c_amissl_EVP_aes_256_gcm(void) { return (ULONG)(uintptr_t)&g_cip_aes256_gcm; }
ULONG c_amissl_EVP_chacha20_poly1305(void) { return (ULONG)(uintptr_t)&g_cip_chacha; }

ULONG c_amissl_EVP_CIPHER_CTX_new(void) {
    as_cip_ctx_t *c = (as_cip_ctx_t *)calloc(1, sizeof(as_cip_ctx_t));
    if (c) { mbedtls_cipher_init(&c->ctx); c->padding = 1; c->tag_len = 16; }
    return (ULONG)(uintptr_t)c;
}
void c_amissl_EVP_CIPHER_CTX_free(as_cip_ctx_t *c) {
    if (!c) return; mbedtls_cipher_free(&c->ctx); free(c);
}
LONG c_amissl_EVP_CIPHER_CTX_reset(as_cip_ctx_t *c) {
    if (!c) return 0; mbedtls_cipher_free(&c->ctx); mbedtls_cipher_init(&c->ctx);
    c->init_ok = 0; c->padding = 1; return 1;
}
LONG c_amissl_EVP_CIPHER_CTX_set_padding(as_cip_ctx_t *c, LONG pad) {
    if (!c) return 0;
    c->padding = (int)pad;
    if (c->init_ok && !c->desc->is_gcm && !c->desc->is_chacha) {
        mbedtls_cipher_set_padding_mode(&c->ctx, pad ? MBEDTLS_PADDING_PKCS7 : MBEDTLS_PADDING_NONE);
    }
    return 1;
}
LONG c_amissl_EVP_CIPHER_CTX_ctrl(as_cip_ctx_t *c, LONG type, LONG arg, APTR ptr) {
    if (!c) return 0;
    if (type == OSSL_CTRL_GCM_SET_IVLEN) return 1;
    if (type == OSSL_CTRL_GCM_SET_TAG && ptr && arg > 0 && arg <= 16) {
        memcpy(c->tag, ptr, (size_t)arg); c->tag_len = (int)arg; return 1;
    }
    if (type == OSSL_CTRL_GCM_GET_TAG && ptr && arg > 0 && arg <= 16) {
        memcpy(ptr, c->tag, (size_t)arg); return 1;
    }
    return 1;
}

LONG c_amissl_EVP_CipherInit_ex(as_cip_ctx_t *c, const as_cipher_desc_t *desc, APTR impl,
                                       const unsigned char *key, const unsigned char *iv, LONG enc) {
    (void)impl;
    if (!c) return 0;
    if (desc) {
        c->desc = desc;
        mbedtls_cipher_free(&c->ctx);
        mbedtls_cipher_init(&c->ctx);
        const mbedtls_cipher_info_t *info = mbedtls_cipher_info_from_type(desc->type);
        if (!info || mbedtls_cipher_setup(&c->ctx, info) != 0) return 0;
    }
    if (!c->desc) return 0;
    c->enc = enc ? 1 : 0;
    if (key) {
        if (mbedtls_cipher_setkey(&c->ctx, key, c->desc->key_bits,
                                  c->enc ? MBEDTLS_ENCRYPT : MBEDTLS_DECRYPT) != 0) return 0;
    }
    if (iv && c->desc->type != MBEDTLS_CIPHER_AES_128_ECB && c->desc->type != MBEDTLS_CIPHER_AES_256_ECB) {
        size_t ivl = (c->desc->is_gcm || c->desc->is_chacha) ? 12 : 16;
        if (mbedtls_cipher_set_iv(&c->ctx, iv, ivl) != 0) return 0;
    }
    if (!c->desc->is_gcm && !c->desc->is_chacha && c->desc->type != MBEDTLS_CIPHER_AES_128_CTR && c->desc->type != MBEDTLS_CIPHER_AES_256_CTR) {
        mbedtls_cipher_set_padding_mode(&c->ctx, c->padding ? MBEDTLS_PADDING_PKCS7 : MBEDTLS_PADDING_NONE);
    }
    mbedtls_cipher_reset(&c->ctx);
    c->init_ok = 1;
    return 1;
}

LONG c_amissl_EVP_EncryptInit_ex(as_cip_ctx_t *c, const as_cipher_desc_t *d, APTR impl, const unsigned char *k, const unsigned char *iv) {
    return c_amissl_EVP_CipherInit_ex(c, d, impl, k, iv, 1);
}
LONG c_amissl_EVP_DecryptInit_ex(as_cip_ctx_t *c, const as_cipher_desc_t *d, APTR impl, const unsigned char *k, const unsigned char *iv) {
    return c_amissl_EVP_CipherInit_ex(c, d, impl, k, iv, 0);
}
LONG c_amissl_EVP_CipherUpdate(as_cip_ctx_t *c, unsigned char *out, int *outl, const unsigned char *in, LONG inl) {
    if (!c || !c->init_ok || !out || !outl) return 0;
    size_t ol = 0;
    if (mbedtls_cipher_update(&c->ctx, in, (size_t)inl, out, &ol) != 0) return 0;
    *outl = (int)ol;
    return 1;
}
LONG c_amissl_EVP_EncryptUpdate(as_cip_ctx_t *c, unsigned char *out, int *outl, const unsigned char *in, LONG inl) {
    return c_amissl_EVP_CipherUpdate(c, out, outl, in, inl);
}
LONG c_amissl_EVP_DecryptUpdate(as_cip_ctx_t *c, unsigned char *out, int *outl, const unsigned char *in, LONG inl) {
    return c_amissl_EVP_CipherUpdate(c, out, outl, in, inl);
}
LONG c_amissl_EVP_CipherFinal_ex(as_cip_ctx_t *c, unsigned char *out, int *outl) {
    if (!c || !c->init_ok || !out || !outl) return 0;
    size_t ol = 0;
    if (mbedtls_cipher_finish(&c->ctx, out, &ol) != 0) return 0;
    *outl = (int)ol;
    return 1;
}
LONG c_amissl_EVP_EncryptFinal_ex(as_cip_ctx_t *c, unsigned char *out, int *outl) {
    return c_amissl_EVP_CipherFinal_ex(c, out, outl);
}
LONG c_amissl_EVP_DecryptFinal_ex(as_cip_ctx_t *c, unsigned char *out, int *outl) {
    return c_amissl_EVP_CipherFinal_ex(c, out, outl);
}

/* ---------------- Base64 ---------------- */
LONG c_amissl_EVP_EncodeBlock(unsigned char *t, const unsigned char *f, LONG n) {
    size_t ol = 0;
    if (mbedtls_base64_encode(t, (size_t)(n * 2 + 8), &ol, f, (size_t)n) != 0) return -1;
    return (LONG)ol;
}
LONG c_amissl_EVP_DecodeBlock(unsigned char *t, const unsigned char *f, LONG n) {
    size_t ol = 0;
    if (mbedtls_base64_decode(t, (size_t)(n + 4), &ol, f, (size_t)n) != 0) return -1;
    return (LONG)ol;
}

/* ---------------- BIGNUM ---------------- */
ULONG c_amissl_BN_new(void) {
    mbedtls_mpi *m = (mbedtls_mpi *)malloc(sizeof(mbedtls_mpi));
    if (m) mbedtls_mpi_init(m);
    return (ULONG)(uintptr_t)m;
}
void c_amissl_BN_free(mbedtls_mpi *m) {
    if (!m) return; mbedtls_mpi_free(m); free(m);
}
ULONG c_amissl_BN_bin2bn(const unsigned char *s, LONG len, mbedtls_mpi *ret) {
    mbedtls_mpi *m = ret ? ret : (mbedtls_mpi *)(uintptr_t)c_amissl_BN_new();
    if (!m) return 0;
    if (mbedtls_mpi_read_binary(m, s, (size_t)len) != 0) { if (!ret) c_amissl_BN_free(m); return 0; }
    return (ULONG)(uintptr_t)m;
}
LONG c_amissl_BN_bn2bin(const mbedtls_mpi *m, unsigned char *to) {
    if (!m || !to) return 0;
    size_t sz = mbedtls_mpi_size(m);
    if (mbedtls_mpi_write_binary(m, to, sz) != 0) return 0;
    return (LONG)sz;
}
LONG c_amissl_BN_num_bits(const mbedtls_mpi *m) { return m ? (LONG)mbedtls_mpi_bitlen(m) : 0; }
LONG c_amissl_BN_set_word(mbedtls_mpi *m, ULONG w) { return (m && mbedtls_mpi_lset(m, (mbedtls_mpi_sint)w) == 0) ? 1 : 0; }
LONG c_amissl_BN_hex2bn(mbedtls_mpi **a, const char *str) {
    if (!a || !str) return 0;
    mbedtls_mpi *m = *a ? *a : (mbedtls_mpi *)(uintptr_t)c_amissl_BN_new();
    if (!m || mbedtls_mpi_read_string(m, 16, str) != 0) return 0;
    *a = m;
    return (LONG)strlen(str);
}
ULONG c_amissl_BN_bn2hex(const mbedtls_mpi *m) {
    if (!m) return 0;
    char *buf = (char *)malloc(mbedtls_mpi_size(m) * 2 + 8);
    if (!buf) return 0;
    size_t ol = 0;
    mbedtls_mpi_write_string(m, 16, buf, mbedtls_mpi_size(m) * 2 + 8, &ol);
    return (ULONG)(uintptr_t)buf;
}

/* ---------------- CRYPTO_malloc / zalloc / free ---------------- */
ULONG c_amissl_CRYPTO_malloc(ULONG num, const char *file, LONG line) { (void)file; (void)line; return (ULONG)(uintptr_t)malloc(num); }
ULONG c_amissl_CRYPTO_zalloc(ULONG num, const char *file, LONG line) { (void)file; (void)line; return (ULONG)(uintptr_t)calloc(1, num); }
void  c_amissl_CRYPTO_free(APTR p, const char *file, LONG line) { (void)file; (void)line; free(p); }

/* ---------------- Additional OpenSSL 3 / AmiSSL v5 LVOs ---------------- */
void c_amissl_record_unimpl(void) {
    if (g_as) g_as->last_err = 0x00000124; /* ERR_R_UNSUPPORTED */
}
ULONG c_amissl_ERR_peek_last_error(void) { return g_as ? (ULONG)g_as->last_err : 0; }
void  c_amissl_ERR_set_error_data(char *data, LONG flags) {
    (void)flags;
    if (data) { strncpy(g_err_buf, data, sizeof(g_err_buf) - 1); g_err_buf[sizeof(g_err_buf) - 1] = '\0'; }
}
LONG  c_amissl_EVP_MD_get_size(const as_md_desc_t *md) {
    if (!md) return -1;
    switch (md->type) {
        case MBEDTLS_MD_MD5: return 16;
        case MBEDTLS_MD_SHA1: return 20;
        case MBEDTLS_MD_SHA224: return 28;
        case MBEDTLS_MD_SHA256: return 32;
        case MBEDTLS_MD_SHA384: return 48;
        case MBEDTLS_MD_SHA512: return 64;
        default: return 0;
    }
}
LONG c_amissl_EVP_CIPHER_get_key_length(const as_cipher_desc_t *c) { return c ? (c->key_bits / 8) : 0; }
LONG c_amissl_EVP_CIPHER_get_iv_length(const as_cipher_desc_t *c) { return c ? ((c->is_gcm || c->is_chacha) ? 12 : 16) : 0; }
LONG c_amissl_EVP_CIPHER_get_block_size(const as_cipher_desc_t *c) { return c ? ((c->is_gcm || c->is_chacha) ? 1 : 16) : 0; }
LONG c_amissl_SSL_CTX_set_default_verify_dir(as_ctx_t *ctx) { (void)ctx; return 1; }
LONG c_amissl_SSL_CTX_set_default_verify_file(as_ctx_t *ctx) { (void)ctx; return 1; }
LONG c_amissl_CRYPTO_realloc(APTR addr, ULONG num, const char *file, LONG line) {
    extern void *realloc(void *p, unsigned long sz);
    (void)file; (void)line;
    return (LONG)(uintptr_t)realloc(addr, num);
}
void c_amissl_OPENSSL_cleanse(APTR ptr, ULONG len) {
    volatile unsigned char *p = (volatile unsigned char *)ptr;
    while (p && len--) *p++ = 0;
}
LONG c_amissl_RAND_priv_bytes(unsigned char *buf, LONG num) {
    return c_amissl_RAND_bytes(buf, num);
}
LONG c_amissl_X509_get_version(const mbedtls_x509_crt *x) {
    return x ? (LONG)(x->version - 1) : 0;
}
ULONG c_amissl_X509_get_serialNumber(const mbedtls_x509_crt *x) {
    return x ? (ULONG)(uintptr_t)&x->serial : 0;
}
ULONG c_amissl_BIO_ctrl_pending(as_bio_t *b) {
    return b && b->len > b->pos ? (ULONG)(b->len - b->pos) : 0U;
}
LONG c_amissl_BIO_gets(as_bio_t *b, char *buf, LONG size) {
    if (!b || !buf || size <= 1 || !b->is_mem) return -1;
    const unsigned char *src = b->ro_buf ? b->ro_buf : b->rw_buf;
    if (!src || b->pos >= b->len) { buf[0] = '\0'; return 0; }
    LONG n = 0;
    while (n + 1 < size && b->pos < b->len) {
        char c = (char)src[b->pos++];
        buf[n++] = c;
        if (c == '\n') break;
    }
    buf[n] = '\0';
    return n;
}
LONG c_amissl_BIO_read_ex(as_bio_t *b, void *data, ULONG dlen, ULONG *readbytes) {
    LONG r = c_amissl_BIO_read(b, data, (LONG)dlen);
    if (r < 0) { if (readbytes) *readbytes = 0; return 0; }
    if (readbytes) *readbytes = (ULONG)r;
    return r > 0 ? 1 : 0;
}
LONG c_amissl_BIO_write_ex(as_bio_t *b, const void *data, ULONG dlen, ULONG *written) {
    LONG r = c_amissl_BIO_write(b, data, (LONG)dlen);
    if (r < 0) { if (written) *written = 0; return 0; }
    if (written) *written = (ULONG)r;
    return 1;
}

/* ---------------- Library Init & Generated 5,356-Slot LVO Table ---------------- */
struct Library *amissl_init(struct Library *lib, APTR seglist, struct Library *sysbase) {
    (void)seglist;
    g_sysbase = sysbase;
    g_as = (struct AmiSSLLibBase *)lib;
    g_as->sysbase = sysbase;
    g_as->dosbase = NULL;
    g_as->sockbase = NULL;
    g_as->errno_ptr = NULL;
    g_as->mbed_inited = 0;
    g_as->last_err = 0;
    lib->lib_Version = 5;
    lib->lib_Revision = 27;
    return lib;
}

AMINET_LIB_BASE_STUBS(amissl, amissl_init)
#include "amissl_v5_lvos.inc"
AMINET_LIB_ROMTAG_EX(amissl, "amissl_v5.library", "amissl_v5 5.27 (AmI x64 Mbed TLS 3.6.2)", 5, sizeof(struct AmiSSLLibBase))
