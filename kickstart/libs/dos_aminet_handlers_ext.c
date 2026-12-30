/* Clean-room Aminet-compatible DOS device handlers (Wave 2).
 * Linked into .extrom (0x00E00000) to preserve tight .text ROM space.
 * Pure C11 freestanding: no __attribute__, no VLAs, no 64-bit div/mod.
 *
 * Aliases / Streams:
 *   RCON:, APPCON:, SPHINX:, GMC:, RRAW: -> console
 *   NULL:                                -> real null sink
 *   EMPTY:                               -> 0-byte EOF reader / discard writer
 *   PSPRT:, PLOT:, NPAR:                 -> printer spool
 *   PLAY:                                -> PCM audio playback via narrator_play_pcm16
 *   RAWDISK:, DSK:                       -> raw disk/partition access via DEV:
 *   BLA:, CMD:, EXEC:                    -> command stdout capture pipe
 *   AUX2:, SD-AUX:                       -> serial AUX stream
 *   TTY:                                 -> TCP host/port stream or serial AUX
 *   STDIO:, STDIN:, STDOUT:              -> active CLI console stream
 *   DBOX:, CLOUD:                        -> virtual cloud store under /ram/Cloud/
 *
 * Functional Virtual/Transform/Network/Archive Handlers:
 *   DBG:, DEBUG:, SYSLOG:, LOG:          -> 16 KB kernel/app log ring buffer
 *   TEE:                                 -> console + up to 4 target files
 *   CRYPT:                               -> SHA-256 CTR stream encrypt/decrypt
 *   XFH:, XPK:, GZ:, GZIP:               -> transparent gzip / XFH1 DEFLATE
 *   ARC:, TAR:, LHA:, ZIP:, XAD:         -> archive VFS listing & member read
 *   TAPE:, BTN:, MWTAPE:                 -> 128 KB sequential virtual tape reel
 *   UDP:                                 -> live UDP datagram socket stream
 *   WEBDAV:                              -> HTTP/HTTPS WebDAV resource reader
 *   PROC:                                -> live tasks/devices/libs/mem/cpu/uptime
 *   HASH:                                -> streaming SHA-256 / MD5 / CRC-32
 *   B64:                                 -> Base64 encode / decode transform
 *   SORT:                                -> line sort (+REV, +UNIQUE)
 *   TIME:, DATE:                         -> live formatted UTC timestamp
 */
#include "dos_aminet_handlers_ext.h"
#include "datatypes/datatypes.h"
#include "devices/narrator_synth.h"
#include "k68_net.h"
#include "rexx/storage.h"

extern void dos_set_ioerr(LONG err);
extern int  dos_ext_open(const char *name, LONG mode, int *is_con, int *is_raw,
                         int *is_nil, int *is_prt, uint64_t *size_out);
extern BOOL wb_cx_is_active(const char *name);
extern void wb_app_aerion(const char *arg);
extern struct MsgPort *exec_find_port(const char *name);

#define ERR_NO_FREE_STORE    103
#define ERR_OBJECT_NOT_FOUND 205
#define ERR_FILE_PROTECTED   223
#define ERR_READ_PROTECTED   224

#define MODE_READWRITE 1004L
#define MODE_OLDFILE   1005L
#define MODE_NEWFILE   1006L

#define OFFSET_BEGINNING (-1L)
#define OFFSET_CURRENT    0L
#define OFFSET_END        1L

#define EXT2_MAX          24
#define EXT2_BUF_CAP      65536U
#define EXT2_SYSLOG_CAP   16384U
#define EXT2_TAPE_CAP     131072U
#define EXT2_TEE_MAX      4

enum {
    E2_NONE = 0,
    E2_EMPTY,
    E2_DBG,
    E2_SYSLOG,
    E2_TEE,
    E2_CRYPT,
    E2_XFH,      /* 0=XFH1, 1=GZIP */
    E2_ARC,
    E2_TAPE,
    E2_UDP,
    E2_PROC,
    E2_HASH,     /* 0=SHA256, 1=MD5, 2=CRC32 */
    E2_B64,      /* 0=ENC, 1=DEC */
    E2_SORT,     /* bit0=rev, bit1=unique */
    E2_STATIC_RD,/* TIME:/DATE:/WEBDAV:/BLA:/CMD:/EXEC: */
    E2_STDIO,
    E2_AUXSER,
    E2_PLAY,
    E2_CLOUD,
    E2_MAILTO,
    E2_DEV_DELEG
};

/* ==================== SHA-256 (RFC 6234) ==================== */
typedef struct {
    uint32_t h[8];
    uint32_t len_lo;
    uint32_t len_hi;
    uint8_t  buf[64];
    uint32_t buflen;
} sha256_ctx_t;

static const uint32_t k_sha256_k[64] = {
    0x428a2f98U,0x71374491U,0xb5c0fbcfU,0xe9b5dba5U,0x3956c25bU,0x59f111f1U,0x923f82a4U,0xab1c5ed5U,
    0xd807aa98U,0x12835b01U,0x243185beU,0x550c7dc3U,0x72be5d74U,0x80deb1feU,0x9bdc06a7U,0xc19bf174U,
    0xe49b69c1U,0xefbe4786U,0x0fc19dc6U,0x240ca1ccU,0x2de92c6fU,0x4a7484aaU,0x5cb0a9dcU,0x76f988daU,
    0x983e5152U,0xa831c66dU,0xb00327c8U,0xbf597fc7U,0xc6e00bf3U,0xd5a79147U,0x06ca6351U,0x14292967U,
    0x27b70a85U,0x2e1b2138U,0x4d2c6dfcU,0x53380d13U,0x650a7354U,0x766a0abbU,0x81c2c92eU,0x92722c85U,
    0xa2bfe8a1U,0xa81a664bU,0xc24b8b70U,0xc76c51a3U,0xd192e819U,0xd6990624U,0xf40e3585U,0x106aa070U,
    0x19a4c116U,0x1e376c08U,0x2748774cU,0x34b0bcb5U,0x391c0cb3U,0x4ed8aa4aU,0x5b9cca4fU,0x682e6ff3U,
    0x748f82eeU,0x78a5636fU,0x84c87814U,0x8cc70208U,0x90befffaU,0xa4506cebU,0xbef9a3f7U,0xc67178f2U
};

static uint32_t rotr32(uint32_t x, uint32_t n) { return (x >> n) | (x << (32U - n)); }
static uint32_t rotl32(uint32_t x, uint32_t n) { return (x << n) | (x >> (32U - n)); }

static void sha256_init(sha256_ctx_t *c) {
    c->h[0] = 0x6a09e667U; c->h[1] = 0xbb67ae85U;
    c->h[2] = 0x3c6ef372U; c->h[3] = 0xa54ff53aU;
    c->h[4] = 0x510e527fU; c->h[5] = 0x9b05688cU;
    c->h[6] = 0x1f83d9abU; c->h[7] = 0x5be0cd19U;
    c->len_lo = 0U; c->len_hi = 0U; c->buflen = 0U;
}

static void sha256_block(sha256_ctx_t *c, const uint8_t blk[64]) {
    uint32_t w[64];
    for (int i = 0; i < 16; i++) {
        w[i] = ((uint32_t)blk[i * 4] << 24) | ((uint32_t)blk[i * 4 + 1] << 16) |
               ((uint32_t)blk[i * 4 + 2] << 8) | (uint32_t)blk[i * 4 + 3];
    }
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = c->h[0], b = c->h[1], cc = c->h[2], d = c->h[3];
    uint32_t e = c->h[4], f = c->h[5], g = c->h[6], h = c->h[7];
    for (int i = 0; i < 64; i++) {
        uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + S1 + ch + k_sha256_k[i] + w[i];
        uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & cc) ^ (b & cc);
        uint32_t t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = cc; cc = b; b = a; a = t1 + t2;
    }
    c->h[0] += a; c->h[1] += b; c->h[2] += cc; c->h[3] += d;
    c->h[4] += e; c->h[5] += f; c->h[6] += g; c->h[7] += h;
}

static void sha256_update(sha256_ctx_t *c, const uint8_t *d, uint32_t n) {
    uint32_t prev = c->len_lo;
    c->len_lo += n;
    if (c->len_lo < prev) c->len_hi++;
    while (n > 0U) {
        uint32_t take = 64U - c->buflen;
        if (take > n) take = n;
        k68_memcpy(c->buf + c->buflen, d, take);
        c->buflen += take; d += take; n -= take;
        if (c->buflen == 64U) {
            sha256_block(c, c->buf);
            c->buflen = 0U;
        }
    }
}

static void sha256_final(sha256_ctx_t *c, uint8_t out[32]) {
    uint32_t bits_lo = c->len_lo << 3;
    uint32_t bits_hi = (c->len_hi << 3) | (c->len_lo >> 29);
    uint8_t pad = 0x80U;
    uint8_t zero = 0U;
    sha256_ctx_t tmp = *c;
    tmp.buf[tmp.buflen++] = pad;
    if (tmp.buflen > 56U) {
        while (tmp.buflen < 64U) tmp.buf[tmp.buflen++] = zero;
        sha256_block(&tmp, tmp.buf);
        tmp.buflen = 0U;
    }
    while (tmp.buflen < 56U) tmp.buf[tmp.buflen++] = zero;
    tmp.buf[56] = (uint8_t)(bits_hi >> 24); tmp.buf[57] = (uint8_t)(bits_hi >> 16);
    tmp.buf[58] = (uint8_t)(bits_hi >> 8);  tmp.buf[59] = (uint8_t)(bits_hi);
    tmp.buf[60] = (uint8_t)(bits_lo >> 24); tmp.buf[61] = (uint8_t)(bits_lo >> 16);
    tmp.buf[62] = (uint8_t)(bits_lo >> 8);  tmp.buf[63] = (uint8_t)(bits_lo);
    sha256_block(&tmp, tmp.buf);
    for (int i = 0; i < 8; i++) {
        out[i * 4]     = (uint8_t)(tmp.h[i] >> 24);
        out[i * 4 + 1] = (uint8_t)(tmp.h[i] >> 16);
        out[i * 4 + 2] = (uint8_t)(tmp.h[i] >> 8);
        out[i * 4 + 3] = (uint8_t)(tmp.h[i]);
    }
}

/* ==================== MD5 (RFC 1321) ==================== */
typedef struct {
    uint32_t h[4];
    uint32_t len_lo;
    uint32_t len_hi;
    uint8_t  buf[64];
    uint32_t buflen;
} md5_ctx_t;

static const uint8_t k_md5_s[64] = {
    7,12,17,22,7,12,17,22,7,12,17,22,7,12,17,22,
    5, 9,14,20,5, 9,14,20,5, 9,14,20,5, 9,14,20,
    4,11,16,23,4,11,16,23,4,11,16,23,4,11,16,23,
    6,10,15,21,6,10,15,21,6,10,15,21,6,10,15,21
};
static const uint32_t k_md5_k[64] = {
    0xd76aa478U,0xe8c7b756U,0x242070dbU,0xc1bdceeeU,0xf57c0fafU,0x4787c62aU,0xa8304613U,0xfd469501U,
    0x698098d8U,0x8b44f7afU,0xffff5bb1U,0x895cd7beU,0x6b901122U,0xfd987193U,0xa679438eU,0x49b40821U,
    0xf61e2562U,0xc040b340U,0x265e5a51U,0xe9b6c7aaU,0xd62f105dU,0x02441453U,0xd8a1e681U,0xe7d3fbc8U,
    0x21e1cde6U,0xc33707d6U,0xf4d50d87U,0x455a14edU,0xa9e3e905U,0xfcefa3f8U,0x676f02d9U,0x8d2a4c8aU,
    0xfffa3942U,0x8771f681U,0x6d9d6122U,0xfde5380cU,0xa4beea44U,0x4bdecfa9U,0xf6bb4b60U,0xbebfbc70U,
    0x289b7ec6U,0xeaa127faU,0xd4ef3085U,0x04881d05U,0xd9d4d039U,0xe6db99e5U,0x1fa27cf8U,0xc4ac5665U,
    0xf4292244U,0x432aff97U,0xab9423a7U,0xfc93a039U,0x655b59c3U,0x8f0ccc92U,0xffeff47dU,0x85845dd1U,
    0x6fa87e4fU,0xfe2ce6e0U,0xa3014314U,0x4e0811a1U,0xf7537e82U,0xbd3af235U,0x2ad7d2bbU,0xeb86d391U
};

static void md5_init(md5_ctx_t *c) {
    c->h[0] = 0x67452301U; c->h[1] = 0xefcdab89U;
    c->h[2] = 0x98badcfeU; c->h[3] = 0x10325476U;
    c->len_lo = 0U; c->len_hi = 0U; c->buflen = 0U;
}

static void md5_block(md5_ctx_t *c, const uint8_t blk[64]) {
    uint32_t m[16];
    for (int i = 0; i < 16; i++) {
        m[i] = (uint32_t)blk[i * 4] | ((uint32_t)blk[i * 4 + 1] << 8) |
               ((uint32_t)blk[i * 4 + 2] << 16) | ((uint32_t)blk[i * 4 + 3] << 24);
    }
    uint32_t a = c->h[0], b = c->h[1], cc = c->h[2], d = c->h[3];
    for (int i = 0; i < 64; i++) {
        uint32_t f, g;
        if (i < 16)      { f = (b & cc) | ((~b) & d); g = (uint32_t)i; }
        else if (i < 32) { f = (d & b) | ((~d) & cc); g = (uint32_t)((5 * i + 1) & 15); }
        else if (i < 48) { f = b ^ cc ^ d;            g = (uint32_t)((3 * i + 5) & 15); }
        else             { f = cc ^ (b | (~d));       g = (uint32_t)((7 * i) & 15); }
        uint32_t tmp = d;
        d = cc; cc = b;
        b = b + rotl32(a + f + k_md5_k[i] + m[g], k_md5_s[i]);
        a = tmp;
    }
    c->h[0] += a; c->h[1] += b; c->h[2] += cc; c->h[3] += d;
}

static void md5_update(md5_ctx_t *c, const uint8_t *d, uint32_t n) {
    uint32_t prev = c->len_lo;
    c->len_lo += n;
    if (c->len_lo < prev) c->len_hi++;
    while (n > 0U) {
        uint32_t take = 64U - c->buflen;
        if (take > n) take = n;
        k68_memcpy(c->buf + c->buflen, d, take);
        c->buflen += take; d += take; n -= take;
        if (c->buflen == 64U) {
            md5_block(c, c->buf);
            c->buflen = 0U;
        }
    }
}

static void md5_final(md5_ctx_t *c, uint8_t out[16]) {
    uint32_t bits_lo = c->len_lo << 3;
    uint32_t bits_hi = (c->len_hi << 3) | (c->len_lo >> 29);
    md5_ctx_t tmp = *c;
    tmp.buf[tmp.buflen++] = 0x80U;
    if (tmp.buflen > 56U) {
        while (tmp.buflen < 64U) tmp.buf[tmp.buflen++] = 0U;
        md5_block(&tmp, tmp.buf);
        tmp.buflen = 0U;
    }
    while (tmp.buflen < 56U) tmp.buf[tmp.buflen++] = 0U;
    for (int i = 0; i < 4; i++) tmp.buf[56 + i] = (uint8_t)((bits_lo >> (i * 8)) & 0xFFU);
    for (int i = 0; i < 4; i++) tmp.buf[60 + i] = (uint8_t)((bits_hi >> (i * 8)) & 0xFFU);
    md5_block(&tmp, tmp.buf);
    for (int i = 0; i < 4; i++) {
        out[i * 4]     = (uint8_t)(tmp.h[i] & 0xFFU);
        out[i * 4 + 1] = (uint8_t)((tmp.h[i] >> 8) & 0xFFU);
        out[i * 4 + 2] = (uint8_t)((tmp.h[i] >> 16) & 0xFFU);
        out[i * 4 + 3] = (uint8_t)((tmp.h[i] >> 24) & 0xFFU);
    }
}

static void to_hex_lower(const uint8_t *in, uint32_t n, char *out) {
    static const char hx[] = "0123456789abcdef";
    for (uint32_t i = 0; i < n; i++) {
        out[i * 2]     = hx[(in[i] >> 4) & 0x0FU];
        out[i * 2 + 1] = hx[in[i] & 0x0FU];
    }
    out[n * 2] = '\n';
    out[n * 2 + 1] = '\0';
}

/* ==================== Shared State ==================== */
typedef struct {
    int      in_use;
    int      kind;
    LONG     mode;
    int      sub;          /* flags/subtype */
    int      finalized;
    int      dirty;
    int      sock_fd;
    int      norew;
    int      deleg_id;     /* for RAWDISK:/DSK: -> DEV: */
    uint8_t *buf;
    uint32_t len;
    uint32_t cap;
    char     path[192];
    char     mailto_uri[256];
    char     key[64];
    /* TEE: targets */
    char     tee_paths[EXT2_TEE_MAX][128];
    uint32_t tee_pos[EXT2_TEE_MAX];
    int      tee_cnt;
    /* HASH: state */
    sha256_ctx_t sha;
    md5_ctx_t    md5;
    uint32_t     crc;
    char         digest[72];
    uint32_t     digest_len;
} e2_handle_t;

static e2_handle_t g_e2[EXT2_MAX];
static uint8_t    *g_syslog_buf = NULL;
static uint32_t    g_syslog_len = 0U;
static uint8_t    *g_tape_buf   = NULL;
static uint32_t    g_tape_pos   = 0U;
static uint32_t    g_tape_end   = 0U;

/* ==================== MAILTO: Device Handler & Queue ==================== */
static uint32_t g_mailto_seq = 0U;
static uint32_t g_mailto_count = 0U;
static char     g_mailto_last_uri[256];
static char     g_mailto_last_status[128] = "Idle (ready)";

static int e2_hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static void e2_url_decode(const char *src, size_t slen, char *dst, size_t dsz) {
    size_t di = 0;
    for (size_t i = 0; i < slen && di + 1 < dsz; i++) {
        if (src[i] == '%' && i + 2 < slen) {
            int hi = e2_hex_val(src[i + 1]);
            int lo = e2_hex_val(src[i + 2]);
            if (hi >= 0 && lo >= 0) {
                dst[di++] = (char)((hi << 4) | lo);
                i += 2;
                continue;
            }
        }
        dst[di++] = (src[i] == '+') ? ' ' : src[i];
    }
    dst[di] = '\0';
}

int dos_mailto_get_status(char *out, size_t cap) {
    if (!out || cap == 0) return -1;
    BOOL cx_on = wb_cx_is_active("MailtoHandler");
    BOOL aerion_on = (exec_find_port("AERION.1") != NULL);
    k68_snprintf(out, cap,
                 "Handler:    MAILTO: v47.1\n"
                 "Commodity:  MailtoHandler (%s)\n"
                 "Client:     Aerion (AERION.1 %s)\n"
                 "Dispatched: %lu\n"
                 "QueueDir:   RAM:mailto_queue\n"
                 "LastURI:    %s\n"
                 "LastStatus: %s\n",
                 cx_on ? "Active" : "Inactive",
                 aerion_on ? "Running" : "Standby",
                 (unsigned long)g_mailto_count,
                 g_mailto_last_uri[0] ? g_mailto_last_uri : "(none)",
                 g_mailto_last_status[0] ? g_mailto_last_status : "Idle");
    return 0;
}

int dos_mailto_dispatch(const char *uri, const char *body, uint32_t body_len) {
    if (!uri) uri = "";
    while (*uri == ' ' || *uri == '\t') uri++;
    const char *rest = uri;
    if (k68_strnicmp(rest, "mailto:", 7) == 0) rest += 7;

    char full_uri[256];
    k68_snprintf(full_uri, sizeof(full_uri), "mailto:%s", rest);
    k68_strncpy(g_mailto_last_uri, full_uri, sizeof(g_mailto_last_uri) - 1);
    g_mailto_last_uri[sizeof(g_mailto_last_uri) - 1] = '\0';

    char to[160], cc[128], bcc[128], subj[160], qbody[256];
    to[0] = cc[0] = bcc[0] = subj[0] = qbody[0] = '\0';

    const char *q = k68_strchr(rest, '?');
    size_t to_len = q ? (size_t)(q - rest) : k68_strlen(rest);
    e2_url_decode(rest, to_len, to, sizeof(to));
    if (q) {
        const char *p = q + 1;
        while (*p) {
            const char *amp = k68_strchr(p, '&');
            size_t plen = amp ? (size_t)(amp - p) : k68_strlen(p);
            const char *eq = NULL;
            for (size_t k = 0; k < plen; k++) {
                if (p[k] == '=') { eq = p + k; break; }
            }
            if (eq) {
                size_t kl = (size_t)(eq - p);
                const char *val = eq + 1;
                size_t vl = plen - kl - 1U;
                if (kl == 7 && k68_strnicmp(p, "subject", 7) == 0) e2_url_decode(val, vl, subj, sizeof(subj));
                else if (kl == 2 && k68_strnicmp(p, "cc", 2) == 0) e2_url_decode(val, vl, cc, sizeof(cc));
                else if (kl == 3 && k68_strnicmp(p, "bcc", 3) == 0) e2_url_decode(val, vl, bcc, sizeof(bcc));
                else if (kl == 4 && k68_strnicmp(p, "body", 4) == 0) e2_url_decode(val, vl, qbody, sizeof(qbody));
            }
            if (!amp) break;
            p = amp + 1;
        }
    }

    (void)vfs_mkdir("/ram/mailto_queue");
    uint32_t seq = ++g_mailto_seq;
    char qpath[96];
    k68_snprintf(qpath, sizeof(qpath), "/ram/mailto_queue/msg_%04lu.mailto", (unsigned long)seq);

    uint32_t hdr_cap = 1024U;
    uint32_t extra = (body && body_len > 0U) ? (body_len < 16384U ? body_len : 16384U) : 0U;
    uint8_t *qdata = (uint8_t *)k68_malloc(hdr_cap + extra + 4U);
    if (qdata) {
        k68_snprintf((char *)qdata, hdr_cap,
                     "URI=%s\nTO=%s\nCC=%s\nBCC=%s\nSUBJECT=%s\nBODY:\n",
                     full_uri, to, cc, bcc, subj);
        uint32_t pos = (uint32_t)k68_strlen((const char *)qdata);
        if (qbody[0]) {
            uint32_t qb = (uint32_t)k68_strlen(qbody);
            if (pos + qb < hdr_cap + extra) {
                k68_memcpy(qdata + pos, qbody, qb);
                pos += qb;
                if (extra > 0U) qdata[pos++] = '\n';
            }
        }
        if (extra > 0U && body) {
            k68_memcpy(qdata + pos, body, extra);
            pos += extra;
        }
        (void)vfs_write_all(qpath, qdata, pos);
        k68_free(qdata);
    }

    g_mailto_count++;
    BOOL cx_on = wb_cx_is_active("MailtoHandler");
    if (!cx_on) {
        k68_snprintf(g_mailto_last_status, sizeof(g_mailto_last_status),
                     "Queued (MailtoHandler disabled): %s", qpath);
        return 1;
    }

    if (exec_find_port("AERION.1") != NULL) {
        char cmd[320];
        char rbuf[128];
        rbuf[0] = '\0';
        k68_snprintf(cmd, sizeof(cmd), "MAILTO %s", full_uri);
        int rc = arexx_send_to_port_ex("AERION.1", cmd, 1, rbuf, sizeof(rbuf));
        if (rc == 0) {
            k68_snprintf(g_mailto_last_status, sizeof(g_mailto_last_status),
                         "Dispatched to AERION.1 (%s)", rbuf[0] ? rbuf : "OK");
            return 0;
        }
    }

    char arg[144];
    k68_snprintf(arg, sizeof(arg), "--mailto-file %s", qpath);
    wb_app_aerion(arg);
    k68_snprintf(g_mailto_last_status, sizeof(g_mailto_last_status),
                 "Queued & launched Aerion (%s)", qpath);
    return 0;
}

static int e2_starts(const char *s, const char *pfx) {
    return k68_strnicmp(s, pfx, k68_strlen(pfx)) == 0;
}

static int e2_alloc(void) {
    for (int i = 0; i < EXT2_MAX; i++) {
        if (!g_e2[i].in_use) {
            k68_memset(&g_e2[i], 0, sizeof(g_e2[i]));
            g_e2[i].in_use = 1;
            g_e2[i].sock_fd = -1;
            g_e2[i].deleg_id = -1;
            g_e2[i].crc = 0xFFFFFFFFU;
            return i;
        }
    }
    return -1;
}

static void e2_buf_append(e2_handle_t *h, const uint8_t *src, uint32_t n) {
    if (!h || !src || n == 0U || h->len >= EXT2_BUF_CAP) return;
    if (n > EXT2_BUF_CAP - h->len) n = EXT2_BUF_CAP - h->len;
    if (h->len + n > h->cap) {
        uint32_t ncap = h->cap ? (h->cap << 1) : 4096U;
        while (ncap < h->len + n && ncap < EXT2_BUF_CAP) ncap <<= 1;
        if (ncap > EXT2_BUF_CAP) ncap = EXT2_BUF_CAP;
        uint8_t *nb = (uint8_t *)k68_malloc(ncap);
        if (!nb) return;
        if (h->buf && h->len > 0U) k68_memcpy(nb, h->buf, h->len);
        if (h->buf) k68_free(h->buf);
        h->buf = nb;
        h->cap = ncap;
    }
    k68_memcpy(h->buf + h->len, src, n);
    h->len += n;
}

static void syslog_append_raw(const uint8_t *src, uint32_t n) {
    if (!g_syslog_buf) {
        g_syslog_buf = (uint8_t *)k68_malloc(EXT2_SYSLOG_CAP);
        if (!g_syslog_buf) return;
    }
    if (n >= EXT2_SYSLOG_CAP) {
        k68_memcpy(g_syslog_buf, src + (n - EXT2_SYSLOG_CAP), EXT2_SYSLOG_CAP);
        g_syslog_len = EXT2_SYSLOG_CAP;
        return;
    }
    if (g_syslog_len + n > EXT2_SYSLOG_CAP) {
        uint32_t drop = (g_syslog_len + n) - EXT2_SYSLOG_CAP;
        uint32_t keep = g_syslog_len - drop;
        if (keep > 0U) k68_memcpy(g_syslog_buf, g_syslog_buf + drop, keep);
        g_syslog_len = keep;
    }
    k68_memcpy(g_syslog_buf + g_syslog_len, src, n);
    g_syslog_len += n;
}

/* ==================== Classification & DosList Hooks ==================== */

static const char *const k_e2_nonfs[] = {
    "RCON:", "RRAW:", "APPCON:", "SPHINX:", "GMC:",
    "NULL:", "EMPTY:", "PSPRT:", "PLOT:", "NPAR:", "PLAY:",
    "RAWDISK:", "DSK:", "BLA:", "CMD:", "EXEC:",
    "AUX2:", "SD-AUX:", "TTY:", "STDIO:", "STDIN:", "STDOUT:",
    "DBOX:", "CLOUD:", "DBG:", "DEBUG:", "SYSLOG:", "LOG:",
    "TEE:", "CRYPT:", "XFH:", "XPK:", "GZ:", "GZIP:",
    "ARC:", "TAR:", "LHA:", "ZIP:", "XAD:",
    "TAPE:", "BTN:", "MWTAPE:", "UDP:", "WEBDAV:",
    "PROC:", "HASH:", "B64:", "SORT:", "TIME:", "DATE:",
    "MAILTO:",
    NULL
};

static const struct { const char *name; int cls; } k_e2_devs[] = {
    { "RCON", 2 }, { "RRAW", 2 }, { "APPCON", 2 }, { "SPHINX", 2 }, { "GMC", 2 },
    { "NULL", 1 }, { "EMPTY", 3 }, { "PSPRT", 3 }, { "PLOT", 3 }, { "NPAR", 3 }, { "PLAY", 3 },
    { "RAWDISK", 3 }, { "DSK", 3 }, { "BLA", 3 }, { "CMD", 3 }, { "EXEC", 3 },
    { "AUX2", 2 }, { "SD-AUX", 2 }, { "TTY", 2 }, { "STDIO", 2 }, { "STDIN", 2 }, { "STDOUT", 2 },
    { "DBOX", 3 }, { "CLOUD", 3 }, { "DBG", 3 }, { "DEBUG", 3 }, { "SYSLOG", 3 }, { "LOG", 3 },
    { "TEE", 3 }, { "CRYPT", 3 }, { "XFH", 3 }, { "XPK", 3 }, { "GZ", 3 }, { "GZIP", 3 },
    { "ARC", 3 }, { "TAR", 3 }, { "LHA", 3 }, { "ZIP", 3 }, { "XAD", 3 },
    { "TAPE", 3 }, { "BTN", 3 }, { "MWTAPE", 3 }, { "UDP", 3 }, { "WEBDAV", 3 },
    { "PROC", 3 }, { "HASH", 3 }, { "B64", 3 }, { "SORT", 3 }, { "TIME", 3 }, { "DATE", 3 },
    { "MAILTO", 3 },
    { NULL, 0 }
};

int dos_ext2_is_nonfs(const char *name) {
    if (!name) return 0;
    for (int i = 0; k_e2_nonfs[i]; i++) {
        if (e2_starts(name, k_e2_nonfs[i])) return 1;
    }
    return 0;
}

int dos_ext2_device_class(const char *dev) {
    if (!dev || !dev[0]) return 0;
    for (int i = 0; k_e2_devs[i].name; i++) {
        if (k68_stricmp(dev, k_e2_devs[i].name) == 0) return k_e2_devs[i].cls;
    }
    return 0;
}

void dos_ext2_push_doslist(void (*push_fn)(const char *name, LONG type, APTR task, BPTR startup),
                           int (*has_fn)(const char *name),
                           APTR con_t, APTR fs_t) {
    if (!push_fn || !has_fn) return;
    for (int i = 0; k_e2_devs[i].name; i++) {
        if (!has_fn(k_e2_devs[i].name)) {
            APTR t = (k_e2_devs[i].cls == 1) ? NULL : ((k_e2_devs[i].cls == 2) ? con_t : fs_t);
            push_fn(k_e2_devs[i].name, 0L, t, 0);
        }
    }
}

/* ==================== Helpers: Archive Split, Crypt, Base64, Sort, Proc, Time ==================== */

static int e2_is_arc_pfx(const char *name, const char **rest_out, const char **hint_out) {
    static const struct { const char *pfx; const char *hint; } k_arc[] = {
        { "ARC:", NULL }, { "TAR:", "tar" }, { "LHA:", "lha" },
        { "ZIP:", "zip" }, { "XAD:", NULL },
    };
    for (int i = 0; i < 5; i++) {
        if (e2_starts(name, k_arc[i].pfx)) {
            if (rest_out) *rest_out = name + k68_strlen(k_arc[i].pfx);
            if (hint_out) *hint_out = k_arc[i].hint;
            return 1;
        }
    }
    return 0;
}

static int e2_split_arc_path(const char *spec, char *arc_px_out, size_t arc_sz,
                             const char **member_out) {
    /* Try full spec first, then peel trailing /segments until vfs_stat hits a regular file. */
    size_t slen = k68_strlen(spec);
    if (slen == 0 || slen >= 190) return -1;
    char cand[192];
    k68_memcpy(cand, spec, slen + 1);
    while (1) {
        char px[192];
        dos_resolve_path(cand, px, sizeof(px));
        fs_stat_t st;
        if (vfs_stat(px, &st) == 0 && !(st.mode & FS_MODE_IFDIR)) {
            k68_strncpy(arc_px_out, px, arc_sz - 1);
            arc_px_out[arc_sz - 1] = '\0';
            size_t cl = k68_strlen(cand);
            const char *m = spec + cl;
            while (*m == '/') m++;
            if (member_out) *member_out = m;
            return 0;
        }
        /* Find last '/' not preceded by ':' */
        int cut = -1;
        for (int i = (int)k68_strlen(cand) - 1; i > 0; i--) {
            if (cand[i] == '/') { cut = i; break; }
        }
        if (cut <= 0) break;
        cand[cut] = '\0';
    }
    return -1;
}

static void e2_crypt_xor(const char *key, uint8_t *data, uint32_t len, uint32_t start_off) {
    uint32_t klen = (uint32_t)k68_strlen(key);
    uint32_t done = 0U;
    while (done < len) {
        uint32_t abs_pos = start_off + done;
        uint32_t blk_idx = abs_pos >> 5;
        uint32_t blk_off = abs_pos & 31U;
        uint8_t ctr[4];
        ctr[0] = (uint8_t)(blk_idx >> 24); ctr[1] = (uint8_t)(blk_idx >> 16);
        ctr[2] = (uint8_t)(blk_idx >> 8);  ctr[3] = (uint8_t)(blk_idx);
        sha256_ctx_t sc;
        sha256_init(&sc);
        sha256_update(&sc, (const uint8_t *)key, klen);
        sha256_update(&sc, ctr, 4U);
        uint8_t ks[32];
        sha256_final(&sc, ks);
        while (blk_off < 32U && done < len) {
            data[done++] ^= ks[blk_off++];
        }
    }
}

static uint32_t e2_b64_encode(const uint8_t *in, uint32_t len, uint8_t *out, uint32_t cap) {
    static const char tbl[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    uint32_t oi = 0U;
    for (uint32_t i = 0U; i < len && oi + 4U < cap; i += 3U) {
        uint32_t a = in[i];
        uint32_t b = (i + 1U < len) ? in[i + 1U] : 0U;
        uint32_t c = (i + 2U < len) ? in[i + 2U] : 0U;
        uint32_t v = (a << 16) | (b << 8) | c;
        out[oi++] = (uint8_t)tbl[(v >> 18) & 63U];
        out[oi++] = (uint8_t)tbl[(v >> 12) & 63U];
        out[oi++] = (i + 1U < len) ? (uint8_t)tbl[(v >> 6) & 63U] : (uint8_t)'=';
        out[oi++] = (i + 2U < len) ? (uint8_t)tbl[v & 63U] : (uint8_t)'=';
    }
    return oi;
}

static int e2_b64_val(uint8_t c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return 26 + (c - 'a');
    if (c >= '0' && c <= '9') return 52 + (c - '0');
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

static uint32_t e2_b64_decode(const uint8_t *in, uint32_t len, uint8_t *out, uint32_t cap) {
    uint32_t oi = 0U;
    uint32_t acc = 0U;
    int bits = 0;
    for (uint32_t i = 0U; i < len && oi < cap; i++) {
        if (in[i] == '=') break;
        int v = e2_b64_val(in[i]);
        if (v < 0) continue;
        acc = (acc << 6) | (uint32_t)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out[oi++] = (uint8_t)((acc >> bits) & 0xFFU);
        }
    }
    return oi;
}

static int e2_cmp_line(const char *a, uint32_t al, const char *b, uint32_t bl) {
    uint32_t m = (al < bl) ? al : bl;
    for (uint32_t i = 0U; i < m; i++) {
        if ((uint8_t)a[i] != (uint8_t)b[i]) return (int)(uint8_t)a[i] - (int)(uint8_t)b[i];
    }
    return (al < bl) ? -1 : ((al > bl) ? 1 : 0);
}

static void e2_sort_buf(e2_handle_t *h) {
    if (!h->buf || h->len == 0U) return;
    /* Split into up to 512 line slices */
    uint32_t starts[512], lens[512];
    int nlines = 0;
    uint32_t pos = 0U;
    while (pos < h->len && nlines < 512) {
        uint32_t s = pos;
        while (pos < h->len && h->buf[pos] != '\n') pos++;
        starts[nlines] = s;
        lens[nlines] = pos - s;
        if (pos < h->len && h->buf[pos] == '\n') pos++;
        nlines++;
    }
    int rev = (h->sub & 1) != 0;
    int uniq = (h->sub & 2) != 0;
    /* Insertion sort */
    for (int i = 1; i < nlines; i++) {
        uint32_t ss = starts[i], sl = lens[i];
        int j = i - 1;
        while (j >= 0) {
            int c = e2_cmp_line((const char *)h->buf + starts[j], lens[j],
                                (const char *)h->buf + ss, sl);
            if (rev ? (c >= 0) : (c <= 0)) break;
            starts[j + 1] = starts[j];
            lens[j + 1] = lens[j];
            j--;
        }
        starts[j + 1] = ss;
        lens[j + 1] = sl;
    }
    uint8_t *out = (uint8_t *)k68_malloc(h->len + 2U);
    if (!out) return;
    uint32_t oi = 0U;
    for (int i = 0; i < nlines; i++) {
        if (uniq && i > 0 &&
            lens[i] == lens[i - 1] &&
            e2_cmp_line((const char *)h->buf + starts[i], lens[i],
                        (const char *)h->buf + starts[i - 1], lens[i - 1]) == 0) {
            continue;
        }
        k68_memcpy(out + oi, h->buf + starts[i], lens[i]);
        oi += lens[i];
        out[oi++] = '\n';
    }
    k68_free(h->buf);
    h->buf = out;
    h->cap = h->len + 2U;
    h->len = oi;
}

static void e2_format_utc(uint32_t secs, char *out, size_t out_sz) {
    /* Howard Hinnant civil_from_days in 32-bit signed arithmetic */
    uint32_t days = secs / 86400U;
    uint32_t tod  = secs % 86400U;
    uint32_t hh   = tod / 3600U;
    uint32_t mm   = (tod % 3600U) / 60U;
    uint32_t ss   = tod % 60U;
    int32_t z = (int32_t)days + 719468;
    int32_t era = (z >= 0 ? z : z - 146096) / 146097;
    uint32_t doe = (uint32_t)(z - era * 146097);
    uint32_t yoe = (doe - doe / 1460U + doe / 36524U - doe / 146096U) / 365U;
    int32_t y = (int32_t)yoe + era * 400;
    uint32_t doy = doe - (365U * yoe + yoe / 4U - yoe / 100U);
    uint32_t mp = (5U * doy + 2U) / 153U;
    uint32_t d = doy - (153U * mp + 2U) / 5U + 1U;
    uint32_t m = mp + (mp < 10U ? 3U : (uint32_t)-9);
    if (m <= 2U) y++;
    k68_snprintf(out, out_sz, "%04ld-%02lu-%02lu %02lu:%02lu:%02lu UTC\n",
                 (long)y, (unsigned long)m, (unsigned long)d,
                 (unsigned long)hh, (unsigned long)mm, (unsigned long)ss);
}

static void e2_list_append_fmt(char *dst, uint32_t cap, uint32_t *pos, const char *s) {
    while (*s && *pos + 1U < cap) dst[(*pos)++] = *s++;
    dst[*pos] = '\0';
}

static void e2_fill_proc(const char *leaf, e2_handle_t *h) {
    uint8_t *buf = (uint8_t *)k68_malloc(8192U);
    if (!buf) return;
    buf[0] = '\0';
    uint32_t pos = 0U;
    char line[160];

    if (k68_stricmp(leaf, "tasks") == 0) {
        if (g_sysbase) {
            if (g_sysbase->ThisTask && g_sysbase->ThisTask->tc_Node.ln_Name) {
                k68_snprintf(line, sizeof(line), "%-24s pri=%d state=RUN\n",
                             g_sysbase->ThisTask->tc_Node.ln_Name,
                             (int)g_sysbase->ThisTask->tc_Node.ln_Pri);
                e2_list_append_fmt((char *)buf, 8192U, &pos, line);
            }
            struct Node *n;
            for (n = g_sysbase->TaskReady.lh_Head; n && n->ln_Succ; n = n->ln_Succ) {
                k68_snprintf(line, sizeof(line), "%-24s pri=%d state=READY\n",
                             n->ln_Name ? n->ln_Name : "(task)", (int)n->ln_Pri);
                e2_list_append_fmt((char *)buf, 8192U, &pos, line);
            }
            for (n = g_sysbase->TaskWait.lh_Head; n && n->ln_Succ; n = n->ln_Succ) {
                k68_snprintf(line, sizeof(line), "%-24s pri=%d state=WAIT\n",
                             n->ln_Name ? n->ln_Name : "(task)", (int)n->ln_Pri);
                e2_list_append_fmt((char *)buf, 8192U, &pos, line);
            }
        }
    } else if (k68_stricmp(leaf, "devices") == 0) {
        if (g_sysbase) {
            for (struct Node *n = g_sysbase->DeviceList.lh_Head; n && n->ln_Succ; n = n->ln_Succ) {
                struct Library *lb = (struct Library *)n;
                k68_snprintf(line, sizeof(line), "%-24s %u.%u open=%u\n",
                             n->ln_Name ? n->ln_Name : "(dev)",
                             (unsigned)lb->lib_Version, (unsigned)lb->lib_Revision,
                             (unsigned)lb->lib_OpenCnt);
                e2_list_append_fmt((char *)buf, 8192U, &pos, line);
            }
        }
    } else if (k68_stricmp(leaf, "libraries") == 0) {
        if (g_sysbase) {
            for (struct Node *n = g_sysbase->LibList.lh_Head; n && n->ln_Succ; n = n->ln_Succ) {
                struct Library *lb = (struct Library *)n;
                k68_snprintf(line, sizeof(line), "%-28s %u.%u open=%u\n",
                             n->ln_Name ? n->ln_Name : "(lib)",
                             (unsigned)lb->lib_Version, (unsigned)lb->lib_Revision,
                             (unsigned)lb->lib_OpenCnt);
                e2_list_append_fmt((char *)buf, 8192U, &pos, line);
            }
        }
    } else if (k68_stricmp(leaf, "meminfo") == 0) {
        ULONG chip = exec_avail_mem(MEMF_CHIP);
        ULONG fast = exec_avail_mem(MEMF_FAST);
        ULONG pub  = exec_avail_mem(MEMF_PUBLIC);
        ULONG lrg  = exec_avail_mem(MEMF_LARGEST);
        k68_snprintf(line, sizeof(line),
                     "ChipFree:    %lu\nFastFree:    %lu\nPublicFree:  %lu\nLargestFree: %lu\n",
                     (unsigned long)chip, (unsigned long)fast,
                     (unsigned long)pub, (unsigned long)lrg);
        e2_list_append_fmt((char *)buf, 8192U, &pos, line);
    } else if (k68_stricmp(leaf, "cpuinfo") == 0) {
        k68_snprintf(line, sizeof(line),
                     "CPU:       MC68060\nFPU:       68060\nMMU:       68060\nAttnFlags: 0x%04x\nKickstart: %u.%u\n",
                     g_sysbase ? (unsigned)g_sysbase->AttnFlags : 0U,
                     g_sysbase ? (unsigned)g_sysbase->LibNode.lib_Version : 47U,
                     g_sysbase ? (unsigned)g_sysbase->SoftVer : 0U);
        e2_list_append_fmt((char *)buf, 8192U, &pos, line);
    } else if (k68_stricmp(leaf, "uptime") == 0) {
        uint32_t now = k68_rtc_now_sec();
        uint32_t ms = pv_r32(KPV_RTC_BASE + 0x08);
        k68_snprintf(line, sizeof(line), "Epoch:  %lu\nUptime: %lu s\n",
                     (unsigned long)now, (unsigned long)(ms / 1000U));
        e2_list_append_fmt((char *)buf, 8192U, &pos, line);
    } else {
        k68_free(buf);
        return;
    }
    h->buf = buf;
    h->cap = 8192U;
    h->len = pos;
}

static int e2_open_arc(const char *spec, const char *hint, e2_handle_t *h, uint64_t *size_out) {
    char arc_px[192];
    const char *member = "";
    if (e2_split_arc_path(spec, arc_px, sizeof(arc_px), &member) != 0) return -1;
    fs_stat_t st;
    if (vfs_stat(arc_px, &st) != 0 || st.size == 0 || st.size > 524288U) return -1;
    uint8_t *raw = (uint8_t *)k68_malloc((size_t)st.size);
    if (!raw) return -1;
    uint32_t got = 0U;
    if (vfs_read_all(arc_px, raw, (uint32_t)st.size, &got) != 0) {
        k68_free(raw);
        return -1;
    }
    if (!member || !member[0]) {
        /* List archive members as text */
        dt_object_t *dto = dt_open_memory(arc_px, raw, got);
        k68_free(raw);
        if (!dto || !dto->arc_entries) {
            if (dto) DisposeDTObject(dto);
            return -1;
        }
        uint8_t *txt = (uint8_t *)k68_malloc(16384U);
        if (!txt) { DisposeDTObject(dto); return -1; }
        uint32_t pos = 0U; txt[0] = '\0';
        char line[192];
        for (int i = 0; i < dto->arc_count; i++) {
            dt_arc_entry_t *e = &dto->arc_entries[i];
            k68_snprintf(line, sizeof(line), "%8lu  %s%s\n",
                         (unsigned long)e->uncomp_size, e->name, e->is_dir ? "/" : "");
            e2_list_append_fmt((char *)txt, 16384U, &pos, line);
        }
        DisposeDTObject(dto);
        h->buf = txt; h->cap = 16384U; h->len = pos;
        if (size_out) *size_out = pos;
        return 0;
    }
    /* Extract single member */
    UBYTE *mbuf = NULL;
    ULONG mlen = 0U;
    int rc = dt_archive_read_entry_mem(raw, got, hint, member, &mbuf, &mlen);
    k68_free(raw);
    if (rc != 0 || !mbuf) return -1;
    h->buf = mbuf;
    h->cap = mlen;
    h->len = mlen;
    if (size_out) *size_out = mlen;
    return 0;
}

/* ==================== Virtual Directories (PROC:, ARC:/TAR:/ZIP:/LHA:/XAD:) ==================== */

int dos_ext2_is_vdir_path(const char *name) {
    if (!name) return 0;
    if (k68_stricmp(name, "PROC:") == 0 || k68_stricmp(name, "PROC:/") == 0) return 2;
    const char *rest = NULL;
    if (e2_is_arc_pfx(name, &rest, NULL) && rest && rest[0]) {
        char arc_px[192];
        const char *member = "";
        if (e2_split_arc_path(rest, arc_px, sizeof(arc_px), &member) == 0 && (!member || !member[0])) {
            return 3;
        }
    }
    return 0;
}

int dos_ext2_vdir_fill_entries(const char *path, fs_dirent_t *ents, int max_ents) {
    if (!path || !ents || max_ents <= 0) return 0;
    if (k68_stricmp(path, "PROC:") == 0 || k68_stricmp(path, "PROC:/") == 0) {
        static const char *const k_proc[] = {
            "tasks", "devices", "libraries", "meminfo", "cpuinfo", "uptime", NULL
        };
        int n = 0;
        for (int i = 0; k_proc[i] && n < max_ents; i++) {
            fs_dirent_t *e = &ents[n++];
            k68_memset(e, 0, sizeof(*e));
            k68_strncpy(e->name, k_proc[i], sizeof(e->name) - 1);
            e->is_dir = 0;
            e->ino = (uint32_t)(0x50520000U + i);
            e->size = 0;
        }
        return n;
    }
    const char *rest = NULL;
    if (e2_is_arc_pfx(path, &rest, NULL) && rest && rest[0]) {
        char arc_px[192];
        const char *member = "";
        if (e2_split_arc_path(rest, arc_px, sizeof(arc_px), &member) != 0) return 0;
        fs_stat_t st;
        if (vfs_stat(arc_px, &st) != 0 || st.size == 0 || st.size > 524288U) return 0;
        uint8_t *raw = (uint8_t *)k68_malloc((size_t)st.size);
        if (!raw) return 0;
        uint32_t got = 0U;
        if (vfs_read_all(arc_px, raw, (uint32_t)st.size, &got) != 0) { k68_free(raw); return 0; }
        dt_object_t *dto = dt_open_memory(arc_px, raw, got);
        k68_free(raw);
        if (!dto || !dto->arc_entries) { if (dto) DisposeDTObject(dto); return 0; }
        int n = 0;
        for (int i = 0; i < dto->arc_count && n < max_ents; i++) {
            fs_dirent_t *e = &ents[n++];
            k68_memset(e, 0, sizeof(*e));
            k68_strncpy(e->name, dto->arc_entries[i].name, sizeof(e->name) - 1);
            e->is_dir = dto->arc_entries[i].is_dir ? 1 : 0;
            e->size = dto->arc_entries[i].uncomp_size;
            e->ino = (uint32_t)(0x41520000U + i);
        }
        DisposeDTObject(dto);
        return n;
    }
    return 0;
}

/* ==================== Core Open / Read / Write / Seek / Close ==================== */

int dos_ext2_open(const char *name, LONG mode,
                  int *is_con_out, int *is_raw_out,
                  int *is_nil_out, int *is_prt_out,
                  uint64_t *size_out) {
    if (!name || !name[0]) return -1;
    if (size_out) *size_out = 0;

    /* Fast-path aliases */
    if (e2_starts(name, "RCON:") || e2_starts(name, "APPCON:") ||
        e2_starts(name, "SPHINX:") || e2_starts(name, "GMC:")) {
        if (is_con_out) *is_con_out = 1;
        if (is_raw_out) *is_raw_out = 0;
        return -2;
    }
    if (e2_starts(name, "RRAW:")) {
        if (is_con_out) *is_con_out = 1;
        if (is_raw_out) *is_raw_out = 1;
        return -2;
    }
    if (e2_starts(name, "NULL:")) {
        if (is_nil_out) *is_nil_out = 1;
        return -2;
    }
    if (e2_starts(name, "PSPRT:") || e2_starts(name, "PLOT:") || e2_starts(name, "NPAR:")) {
        if (is_prt_out) *is_prt_out = 1;
        return -2;
    }
    /* BLA:/CMD:/EXEC: delegate to APIPE: */
    if (e2_starts(name, "BLA:") || e2_starts(name, "CMD:") || e2_starts(name, "EXEC:")) {
        const char *cmd = e2_starts(name, "EXEC:") ? (name + 5) : (name + 4);
        char mapped[208];
        k68_snprintf(mapped, sizeof(mapped), "APIPE:%s", cmd);
        int aid = dos_ext_open(mapped, mode, is_con_out, is_raw_out, is_nil_out, is_prt_out, size_out);
        if (aid < 0) return aid;
        int id = e2_alloc();
        if (id < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        g_e2[id].kind = E2_DEV_DELEG;
        g_e2[id].deleg_id = aid;
        return id;
    }
    /* RAWDISK:/DSK: delegate to DEV: */
    if (e2_starts(name, "RAWDISK:") || e2_starts(name, "DSK:")) {
        const char *spec = e2_starts(name, "RAWDISK:") ? (name + 8) : (name + 4);
        char mapped[208];
        k68_snprintf(mapped, sizeof(mapped), "DEV:%s", spec);
        int aid = dos_ext_open(mapped, mode, is_con_out, is_raw_out, is_nil_out, is_prt_out, size_out);
        if (aid < 0) return aid;
        int id = e2_alloc();
        if (id < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        g_e2[id].kind = E2_DEV_DELEG;
        g_e2[id].deleg_id = aid;
        return id;
    }

    if (e2_starts(name, "EMPTY:")) {
        int id = e2_alloc();
        if (id < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        g_e2[id].kind = E2_EMPTY;
        dos_set_ioerr(0);
        return id;
    }
    if (e2_starts(name, "STDIO:") || e2_starts(name, "STDIN:") || e2_starts(name, "STDOUT:")) {
        int id = e2_alloc();
        if (id < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        g_e2[id].kind = E2_STDIO;
        dos_set_ioerr(0);
        return id;
    }
    if (e2_starts(name, "AUX2:") || e2_starts(name, "SD-AUX:")) {
        int id = e2_alloc();
        if (id < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        g_e2[id].kind = E2_AUXSER;
        dos_set_ioerr(0);
        return id;
    }
    if (e2_starts(name, "TTY:")) {
        const char *spec = name + 4;
        int id = e2_alloc();
        if (id < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        if (!spec[0]) {
            g_e2[id].kind = E2_AUXSER;
            dos_set_ioerr(0);
            return id;
        }
        /* Fallback to serial AUX if no port/host separator */
        const char *sep = k68_strchr(spec, '/');
        if (!sep) sep = k68_strchr(spec, ':');
        if (!sep) {
            g_e2[id].kind = E2_AUXSER;
            dos_set_ioerr(0);
            return id;
        }
        char host[96]; size_t hi = 0;
        const char *p = spec;
        while (*p && *p != '/' && *p != ':' && hi + 1 < sizeof(host)) host[hi++] = *p++;
        host[hi] = '\0';
        uint32_t port = 0U;
        if (*p == '/' || *p == ':') {
            p++;
            while (*p >= '0' && *p <= '9') port = port * 10U + (uint32_t)(*p++ - '0');
        }
        uint32_t ip_be = 0U;
        int s = -1;
        if (port > 0U && port <= 65535U && net_dns_resolve(host, &ip_be) == 0) {
            s = bsd_socket(K68_AF_INET, K68_SOCK_STREAM, K68_IPPROTO_TCP);
            if (s >= 0) {
                k68_sockaddr_in_t sa;
                k68_memset(&sa, 0, sizeof(sa));
                sa.sin_family = K68_AF_INET;
                sa.sin_port = (uint16_t)(((port & 0xFFU) << 8) | ((port >> 8) & 0xFFU));
                sa.sin_addr = ip_be;
                if (bsd_connect(s, &sa, sizeof(sa)) != 0) { bsd_close_socket(s); s = -1; }
            }
        }
        if (s < 0) { g_e2[id].in_use = 0; dos_set_ioerr(ERR_OBJECT_NOT_FOUND); return -3; }
        g_e2[id].kind = E2_UDP; /* shares bsd_send/bsd_recv path */
        g_e2[id].sock_fd = s;
        dos_set_ioerr(0);
        return id;
    }
    if (e2_starts(name, "PLAY:")) {
        int id = e2_alloc();
        if (id < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        g_e2[id].kind = E2_PLAY;
        g_e2[id].mode = mode;
        dos_set_ioerr(0);
        return id;
    }
    if (e2_starts(name, "DBOX:") || e2_starts(name, "CLOUD:")) {
        const char *sub = e2_starts(name, "DBOX:") ? (name + 5) : (name + 6);
        while (*sub == '/') sub++;
        if (!sub[0]) { dos_set_ioerr(ERR_OBJECT_NOT_FOUND); return -3; }
        (void)vfs_mkdir("/ram/Cloud");
        int id = e2_alloc();
        if (id < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        e2_handle_t *h = &g_e2[id];
        h->kind = E2_CLOUD;
        h->mode = mode;
        k68_snprintf(h->path, sizeof(h->path), "/ram/Cloud/%s", sub);
        if (mode == MODE_OLDFILE) {
            fs_stat_t st;
            if (vfs_stat(h->path, &st) != 0 || (st.mode & FS_MODE_IFDIR)) {
                h->in_use = 0; dos_set_ioerr(ERR_OBJECT_NOT_FOUND); return -3;
            }
            uint32_t sz = (st.size > EXT2_BUF_CAP) ? EXT2_BUF_CAP : (uint32_t)st.size;
            h->buf = (uint8_t *)k68_malloc(sz ? sz : 1U);
            if (!h->buf) { h->in_use = 0; dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
            uint32_t got = 0U;
            (void)vfs_read_all(h->path, h->buf, sz, &got);
            h->len = got; h->cap = sz ? sz : 1U;
            if (size_out) *size_out = got;
        }
        dos_set_ioerr(0);
        return id;
    }
    if (e2_starts(name, "DBG:") || e2_starts(name, "DEBUG:") ||
        e2_starts(name, "SYSLOG:") || e2_starts(name, "LOG:")) {
        int is_dbg = (e2_starts(name, "DBG:") || e2_starts(name, "DEBUG:"));
        int id = e2_alloc();
        if (id < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        e2_handle_t *h = &g_e2[id];
        h->kind = is_dbg ? E2_DBG : E2_SYSLOG;
        h->mode = mode;
        if (mode == MODE_OLDFILE || mode == MODE_READWRITE) {
            if (g_syslog_buf && g_syslog_len > 0U) {
                h->buf = (uint8_t *)k68_malloc(g_syslog_len);
                if (h->buf) {
                    k68_memcpy(h->buf, g_syslog_buf, g_syslog_len);
                    h->len = g_syslog_len;
                    h->cap = g_syslog_len;
                    if (size_out) *size_out = g_syslog_len;
                }
            }
        }
        dos_set_ioerr(0);
        return id;
    }
    if (e2_starts(name, "TEE:")) {
        const char *spec = name + 4;
        if (!spec[0]) { dos_set_ioerr(ERR_OBJECT_NOT_FOUND); return -3; }
        int id = e2_alloc();
        if (id < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        e2_handle_t *h = &g_e2[id];
        h->kind = E2_TEE;
        h->mode = mode;
        const char *p = spec;
        while (*p && h->tee_cnt < EXT2_TEE_MAX) {
            char part[128]; size_t pi = 0;
            while (*p && *p != '+' && pi + 1 < sizeof(part)) part[pi++] = *p++;
            part[pi] = '\0';
            if (*p == '+') p++;
            if (!part[0]) continue;
            dos_resolve_path(part, h->tee_paths[h->tee_cnt], sizeof(h->tee_paths[0]));
            uint32_t wr = 0U;
            (void)vfs_write_all(h->tee_paths[h->tee_cnt], "", 0U);
            (void)wr;
            h->tee_pos[h->tee_cnt] = 0U;
            h->tee_cnt++;
        }
        dos_set_ioerr(0);
        return id;
    }
    if (e2_starts(name, "CRYPT:")) {
        const char *spec = name + 6;
        const char *sl = k68_strchr(spec, '/');
        if (!sl || sl == spec || !sl[1]) { dos_set_ioerr(ERR_OBJECT_NOT_FOUND); return -3; }
        int id = e2_alloc();
        if (id < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        e2_handle_t *h = &g_e2[id];
        h->kind = E2_CRYPT;
        h->mode = mode;
        size_t kl = (size_t)(sl - spec);
        if (kl >= sizeof(h->key)) kl = sizeof(h->key) - 1;
        k68_memcpy(h->key, spec, kl);
        h->key[kl] = '\0';
        dos_resolve_path(sl + 1, h->path, sizeof(h->path));
        if (mode == MODE_OLDFILE || mode == MODE_READWRITE) {
            fs_stat_t st;
            if (vfs_stat(h->path, &st) == 0 && !(st.mode & FS_MODE_IFDIR)) {
                uint32_t sz = (st.size > EXT2_BUF_CAP) ? EXT2_BUF_CAP : (uint32_t)st.size;
                h->buf = (uint8_t *)k68_malloc(sz ? sz : 1U);
                if (h->buf) {
                    uint32_t got = 0U;
                    (void)vfs_read_all(h->path, h->buf, sz, &got);
                    e2_crypt_xor(h->key, h->buf, got, 0U);
                    h->len = got; h->cap = sz ? sz : 1U;
                    if (size_out) *size_out = got;
                }
            } else if (mode == MODE_OLDFILE) {
                h->in_use = 0; dos_set_ioerr(ERR_OBJECT_NOT_FOUND); return -3;
            }
        }
        dos_set_ioerr(0);
        return id;
    }
    if (e2_starts(name, "XFH:") || e2_starts(name, "XPK:") ||
        e2_starts(name, "GZ:")  || e2_starts(name, "GZIP:")) {
        int is_gz = (e2_starts(name, "GZ:") || e2_starts(name, "GZIP:"));
        const char *spec = e2_starts(name, "GZIP:") ? (name + 5) :
                           (e2_starts(name, "GZ:") ? (name + 3) : (name + 4));
        if (!spec[0]) { dos_set_ioerr(ERR_OBJECT_NOT_FOUND); return -3; }
        int id = e2_alloc();
        if (id < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        e2_handle_t *h = &g_e2[id];
        h->kind = E2_XFH;
        h->mode = mode;
        h->sub = is_gz ? 1 : 0;
        dos_resolve_path(spec, h->path, sizeof(h->path));
        if (mode == MODE_OLDFILE) {
            fs_stat_t st;
            if (vfs_stat(h->path, &st) != 0 || (st.mode & FS_MODE_IFDIR)) {
                h->in_use = 0; dos_set_ioerr(ERR_OBJECT_NOT_FOUND); return -3;
            }
            uint32_t sz = (st.size > EXT2_BUF_CAP) ? EXT2_BUF_CAP : (uint32_t)st.size;
            uint8_t *raw = (uint8_t *)k68_malloc(sz ? sz : 1U);
            if (!raw) { h->in_use = 0; dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
            uint32_t got = 0U;
            (void)vfs_read_all(h->path, raw, sz, &got);
            if (got >= 10U && raw[0] == 0x1FU && raw[1] == 0x8BU) {
                UBYTE *dbuf = NULL; ULONG dlen = 0U;
                if (dt_gzip_decompress(raw, got, &dbuf, &dlen, NULL, 0) == 0 && dbuf) {
                    k68_free(raw);
                    h->buf = dbuf; h->len = dlen; h->cap = dlen;
                } else {
                    h->buf = raw; h->len = got; h->cap = sz ? sz : 1U;
                }
            } else if (got >= 12U && raw[0] == 'X' && raw[1] == 'F' && raw[2] == 'H' && raw[3] == '1') {
                uint32_t orig_len = (uint32_t)raw[4] | ((uint32_t)raw[5] << 8) |
                                    ((uint32_t)raw[6] << 16) | ((uint32_t)raw[7] << 24);
                uint32_t want_crc = (uint32_t)raw[8] | ((uint32_t)raw[9] << 8) |
                                    ((uint32_t)raw[10] << 16) | ((uint32_t)raw[11] << 24);
                if (orig_len <= EXT2_BUF_CAP) {
                    uint8_t *dbuf = (uint8_t *)k68_malloc(orig_len ? orig_len : 1U);
                    ULONG dlen = 0U;
                    if (dbuf && dt_inflate_raw(raw + 12, got - 12U, dbuf, orig_len, &dlen) == 0 &&
                        dt_crc32(dbuf, dlen) == want_crc) {
                        k68_free(raw);
                        h->buf = dbuf; h->len = dlen; h->cap = orig_len ? orig_len : 1U;
                    } else {
                        if (dbuf) k68_free(dbuf);
                        h->buf = raw; h->len = got; h->cap = sz ? sz : 1U;
                    }
                } else {
                    h->buf = raw; h->len = got; h->cap = sz ? sz : 1U;
                }
            } else {
                h->buf = raw; h->len = got; h->cap = sz ? sz : 1U;
            }
            if (size_out) *size_out = h->len;
        }
        dos_set_ioerr(0);
        return id;
    }
    {
        const char *rest = NULL;
        const char *hint = NULL;
        if (e2_is_arc_pfx(name, &rest, &hint)) {
            int id = e2_alloc();
            if (id < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
            e2_handle_t *h = &g_e2[id];
            h->kind = E2_ARC;
            h->mode = mode;
            if (e2_open_arc(rest, hint, h, size_out) != 0) {
                h->in_use = 0; dos_set_ioerr(ERR_OBJECT_NOT_FOUND); return -3;
            }
            dos_set_ioerr(0);
            return id;
        }
    }
    if (e2_starts(name, "TAPE:") || e2_starts(name, "BTN:") || e2_starts(name, "MWTAPE:")) {
        if (!g_tape_buf) {
            g_tape_buf = (uint8_t *)k68_malloc(EXT2_TAPE_CAP);
            if (!g_tape_buf) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
            k68_memset(g_tape_buf, 0, EXT2_TAPE_CAP);
        }
        int id = e2_alloc();
        if (id < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        const char *opt = e2_starts(name, "MWTAPE:") ? (name + 7) :
                          (e2_starts(name, "TAPE:") ? (name + 5) : (name + 4));
        g_e2[id].kind = E2_TAPE;
        g_e2[id].mode = mode;
        g_e2[id].norew = (k68_strnicmp(opt, "NOREW", 5) == 0);
        if (mode == MODE_OLDFILE && !g_e2[id].norew) g_tape_pos = 0U;
        if (size_out) *size_out = g_tape_end;
        dos_set_ioerr(0);
        return id;
    }
    if (e2_starts(name, "UDP:")) {
        const char *hp = name + 4;
        char host[96]; size_t hi = 0;
        while (*hp && *hp != '/' && *hp != ':' && hi + 1 < sizeof(host)) host[hi++] = *hp++;
        host[hi] = '\0';
        uint32_t port = 0U;
        if (*hp == '/' || *hp == ':') {
            hp++;
            while (*hp >= '0' && *hp <= '9') port = port * 10U + (uint32_t)(*hp++ - '0');
        }
        if (!host[0] || port == 0U || port > 65535U) { dos_set_ioerr(ERR_OBJECT_NOT_FOUND); return -3; }
        uint32_t ip_be = 0U;
        if (net_dns_resolve(host, &ip_be) != 0) { dos_set_ioerr(ERR_OBJECT_NOT_FOUND); return -3; }
        int s = bsd_socket(K68_AF_INET, K68_SOCK_DGRAM, K68_IPPROTO_UDP);
        if (s < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        k68_sockaddr_in_t sa;
        k68_memset(&sa, 0, sizeof(sa));
        sa.sin_family = K68_AF_INET;
        sa.sin_port = (uint16_t)(((port & 0xFFU) << 8) | ((port >> 8) & 0xFFU));
        sa.sin_addr = ip_be;
        if (bsd_connect(s, &sa, sizeof(sa)) != 0) { bsd_close_socket(s); dos_set_ioerr(ERR_OBJECT_NOT_FOUND); return -3; }
        int id = e2_alloc();
        if (id < 0) { bsd_close_socket(s); dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        g_e2[id].kind = E2_UDP;
        g_e2[id].sock_fd = s;
        dos_set_ioerr(0);
        return id;
    }
    if (e2_starts(name, "WEBDAV:")) {
        const char *hp = name + 7;
        if (hp[0] == '/' && hp[1] == '/') hp += 2;
        char url[224];
        if (e2_starts(hp, "http://") || e2_starts(hp, "https://")) k68_strncpy(url, hp, sizeof(url) - 1);
        else k68_snprintf(url, sizeof(url), "http://%s", hp);
        uint8_t *buf = (uint8_t *)k68_malloc(EXT2_BUF_CAP);
        if (!buf) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        uint32_t got = 0U; int status = 0;
        if (net_http_get(url, (char *)buf, EXT2_BUF_CAP - 1U, &got, &status) != 0 || got == 0U) {
            k68_free(buf); dos_set_ioerr(ERR_OBJECT_NOT_FOUND); return -3;
        }
        int id = e2_alloc();
        if (id < 0) { k68_free(buf); dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        g_e2[id].kind = E2_STATIC_RD;
        g_e2[id].buf = buf; g_e2[id].cap = EXT2_BUF_CAP; g_e2[id].len = got;
        if (size_out) *size_out = got;
        dos_set_ioerr(0);
        return id;
    }
    if (e2_starts(name, "PROC:")) {
        const char *leaf = name + 5;
        while (*leaf == '/') leaf++;
        int id = e2_alloc();
        if (id < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        e2_handle_t *h = &g_e2[id];
        h->kind = E2_PROC;
        h->mode = mode;
        e2_fill_proc(leaf, h);
        if (!h->buf) { h->in_use = 0; dos_set_ioerr(ERR_OBJECT_NOT_FOUND); return -3; }
        if (size_out) *size_out = h->len;
        dos_set_ioerr(0);
        return id;
    }
    if (e2_starts(name, "HASH:")) {
        const char *alg = name + 5;
        int id = e2_alloc();
        if (id < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        e2_handle_t *h = &g_e2[id];
        h->kind = E2_HASH;
        h->mode = mode;
        if (k68_stricmp(alg, "MD5") == 0)         { h->sub = 1; md5_init(&h->md5); }
        else if (k68_stricmp(alg, "CRC32") == 0)  { h->sub = 2; h->crc = 0xFFFFFFFFU; }
        else                                      { h->sub = 0; sha256_init(&h->sha); }
        dos_set_ioerr(0);
        return id;
    }
    if (e2_starts(name, "B64:")) {
        const char *opt = name + 4;
        int id = e2_alloc();
        if (id < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        g_e2[id].kind = E2_B64;
        g_e2[id].mode = mode;
        g_e2[id].sub = (k68_stricmp(opt, "DEC") == 0) ? 1 : 0;
        dos_set_ioerr(0);
        return id;
    }
    if (e2_starts(name, "SORT:")) {
        const char *opt = name + 5;
        int id = e2_alloc();
        if (id < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        g_e2[id].kind = E2_SORT;
        g_e2[id].mode = mode;
        for (const char *p = opt; *p; p++) {
            if (k68_strnicmp(p, "REV", 3) == 0)    g_e2[id].sub |= 1;
            if (k68_strnicmp(p, "UNIQUE", 6) == 0) g_e2[id].sub |= 2;
        }
        dos_set_ioerr(0);
        return id;
    }
    if (e2_starts(name, "TIME:") || e2_starts(name, "DATE:")) {
        int id = e2_alloc();
        if (id < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        uint8_t *buf = (uint8_t *)k68_malloc(64U);
        if (!buf) { g_e2[id].in_use = 0; dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        e2_format_utc(k68_rtc_now_sec(), (char *)buf, 64U);
        uint32_t ln = (uint32_t)k68_strlen((const char *)buf);
        g_e2[id].kind = E2_STATIC_RD;
        g_e2[id].buf = buf; g_e2[id].cap = 64U; g_e2[id].len = ln;
        if (size_out) *size_out = ln;
        dos_set_ioerr(0);
        return id;
    }
    if (e2_starts(name, "MAILTO:")) {
        const char *spec = name + 7;
        int id = e2_alloc();
        if (id < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        e2_handle_t *h = &g_e2[id];
        h->mode = mode;
        k68_strncpy(h->mailto_uri, spec, sizeof(h->mailto_uri) - 1);
        h->mailto_uri[sizeof(h->mailto_uri) - 1] = '\0';
        if (mode == MODE_OLDFILE &&
            (!spec[0] || k68_stricmp(spec, "STATUS") == 0 || k68_stricmp(spec, "QUEUE") == 0)) {
            uint8_t *buf = (uint8_t *)k68_malloc(1024U);
            if (!buf) { h->in_use = 0; dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
            (void)dos_mailto_get_status((char *)buf, 1024U);
            uint32_t ln = (uint32_t)k68_strlen((const char *)buf);
            h->kind = E2_STATIC_RD;
            h->buf = buf; h->cap = 1024U; h->len = ln;
            if (size_out) *size_out = ln;
            dos_set_ioerr(0);
            return id;
        }
        if (mode == MODE_OLDFILE) {
            (void)dos_mailto_dispatch(spec, NULL, 0U);
            uint8_t *buf = (uint8_t *)k68_malloc(256U);
            if (!buf) { h->in_use = 0; dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
            k68_snprintf((char *)buf, 256U, "%s\n", g_mailto_last_status);
            uint32_t ln = (uint32_t)k68_strlen((const char *)buf);
            h->kind = E2_STATIC_RD;
            h->buf = buf; h->cap = 256U; h->len = ln;
            if (size_out) *size_out = ln;
            dos_set_ioerr(0);
            return id;
        }
        h->kind = E2_MAILTO;
        dos_set_ioerr(0);
        return id;
    }
    return -1;
}

static void e2_finalize_read(e2_handle_t *h) {
    if (h->finalized) return;
    h->finalized = 1;
    if (h->kind == E2_HASH) {
        if (h->sub == 0) {
            uint8_t dg[32]; sha256_final(&h->sha, dg);
            to_hex_lower(dg, 32U, h->digest); h->digest_len = 65U;
        } else if (h->sub == 1) {
            uint8_t dg[16]; md5_final(&h->md5, dg);
            to_hex_lower(dg, 16U, h->digest); h->digest_len = 33U;
        } else {
            uint32_t c = h->crc ^ 0xFFFFFFFFU;
            k68_snprintf(h->digest, sizeof(h->digest), "%08lx\n", (unsigned long)c);
            h->digest_len = 9U;
        }
    } else if (h->kind == E2_B64 && h->buf && h->len > 0U) {
        uint32_t ocap = (h->sub == 0) ? (((h->len + 2U) / 3U) * 4U + 4U) : (h->len + 4U);
        uint8_t *out = (uint8_t *)k68_malloc(ocap);
        if (out) {
            uint32_t olen = (h->sub == 0) ? e2_b64_encode(h->buf, h->len, out, ocap)
                                          : e2_b64_decode(h->buf, h->len, out, ocap);
            k68_free(h->buf);
            h->buf = out; h->cap = ocap; h->len = olen;
        }
    } else if (h->kind == E2_SORT) {
        e2_sort_buf(h);
    }
}

LONG dos_ext2_read(int id, void *buf, LONG len, uint64_t *pos, int *eof) {
    extern LONG dos_ext_read(int, void *, LONG, uint64_t *, int *);
    if (id < 0 || id >= EXT2_MAX || !g_e2[id].in_use || !buf || len < 0) {
        dos_set_ioerr(ERR_OBJECT_NOT_FOUND);
        return -1;
    }
    if (len == 0) return 0;
    e2_handle_t *h = &g_e2[id];
    uint8_t *dst = (uint8_t *)buf;

    if (h->kind == E2_DEV_DELEG) {
        return dos_ext_read(h->deleg_id, buf, len, pos, eof);
    }
    if (h->kind == E2_EMPTY || h->kind == E2_TEE || h->kind == E2_PLAY) {
        *eof = 1; return 0;
    }
    if (h->kind == E2_STDIO) {
        LONG got = 0;
        while (got < len) {
            int c = kcon_getc();
            if (c < 0) break;
            dst[got++] = (uint8_t)c;
            if (c == '\n') break;
        }
        dos_set_ioerr(0);
        return got;
    }
    if (h->kind == E2_AUXSER) {
        LONG got = 0;
        while (got < len) {
            int c = kcon_serial_try_getc();
            if (c < 0) break;
            dst[got++] = (uint8_t)c;
        }
        dos_set_ioerr(0);
        return got;
    }
    if (h->kind == E2_UDP) {
        int r = bsd_recv(h->sock_fd, dst, (uint32_t)len, 0);
        if (r <= 0) { *eof = 1; return (r < 0) ? -1 : 0; }
        dos_set_ioerr(0);
        return (LONG)r;
    }
    if (h->kind == E2_TAPE) {
        if (!g_tape_buf || g_tape_pos >= g_tape_end) { *eof = 1; return 0; }
        uint32_t avail = g_tape_end - g_tape_pos;
        uint32_t take = ((uint32_t)len < avail) ? (uint32_t)len : avail;
        k68_memcpy(dst, g_tape_buf + g_tape_pos, take);
        g_tape_pos += take;
        *pos += take;
        if (g_tape_pos >= g_tape_end) *eof = 1;
        dos_set_ioerr(0);
        return (LONG)take;
    }
    if (h->kind == E2_HASH) {
        e2_finalize_read(h);
        if (*pos >= h->digest_len) { *eof = 1; return 0; }
        uint32_t avail = h->digest_len - (uint32_t)*pos;
        uint32_t take = ((uint32_t)len < avail) ? (uint32_t)len : avail;
        k68_memcpy(dst, h->digest + (uint32_t)*pos, take);
        *pos += take;
        if (*pos >= h->digest_len) *eof = 1;
        dos_set_ioerr(0);
        return (LONG)take;
    }
    if (h->kind == E2_B64 || h->kind == E2_SORT) {
        e2_finalize_read(h);
    }
    if (!h->buf || *pos >= h->len) { *eof = 1; return 0; }
    uint32_t avail = h->len - (uint32_t)*pos;
    uint32_t take = ((uint32_t)len < avail) ? (uint32_t)len : avail;
    k68_memcpy(dst, h->buf + (uint32_t)*pos, take);
    *pos += take;
    if (*pos >= h->len) *eof = 1;
    dos_set_ioerr(0);
    return (LONG)take;
}

LONG dos_ext2_write(int id, const void *buf, LONG len, uint64_t *pos) {
    extern LONG dos_ext_write(int, const void *, LONG, uint64_t *);
    if (id < 0 || id >= EXT2_MAX || !g_e2[id].in_use || !buf || len < 0) {
        dos_set_ioerr(ERR_OBJECT_NOT_FOUND);
        return -1;
    }
    if (len == 0) return 0;
    e2_handle_t *h = &g_e2[id];
    const uint8_t *src = (const uint8_t *)buf;

    if (h->kind == E2_DEV_DELEG) {
        return dos_ext_write(h->deleg_id, buf, len, pos);
    }
    if (h->kind == E2_EMPTY) { dos_set_ioerr(0); return len; }
    if (h->kind == E2_ARC || h->kind == E2_PROC || h->kind == E2_STATIC_RD) {
        dos_set_ioerr(ERR_FILE_PROTECTED); return -1;
    }
    if (h->kind == E2_STDIO) {
        for (LONG i = 0; i < len; i++) kcon_putc((char)src[i]);
        dos_set_ioerr(0); return len;
    }
    if (h->kind == E2_AUXSER) {
        for (LONG i = 0; i < len; i++) kcon_serial_putc_raw((char)src[i]);
        dos_set_ioerr(0); return len;
    }
    if (h->kind == E2_UDP) {
        int s = bsd_send(h->sock_fd, src, (uint32_t)len, 0);
        return (s < 0) ? -1 : (LONG)s;
    }
    if (h->kind == E2_DBG) {
        for (LONG i = 0; i < len; i++) kcon_serial_putc_raw((char)src[i]);
        syslog_append_raw(src, (uint32_t)len);
        dos_set_ioerr(0); return len;
    }
    if (h->kind == E2_SYSLOG) {
        char pfx[24];
        uint32_t s = pv_r32(KPV_RTC_BASE + 0x08) / 1000U;
        k68_snprintf(pfx, sizeof(pfx), "[%lus] ", (unsigned long)s);
        syslog_append_raw((const uint8_t *)pfx, (uint32_t)k68_strlen(pfx));
        syslog_append_raw(src, (uint32_t)len);
        dos_set_ioerr(0); return len;
    }
    if (h->kind == E2_TEE) {
        for (LONG i = 0; i < len; i++) kcon_putc((char)src[i]);
        for (int t = 0; t < h->tee_cnt; t++) {
            uint32_t wr = 0U;
            if (vfs_write_at(h->tee_paths[t], h->tee_pos[t], src, (uint32_t)len, &wr) == 0) {
                h->tee_pos[t] += wr;
            }
        }
        dos_set_ioerr(0); return len;
    }
    if (h->kind == E2_TAPE) {
        if (!g_tape_buf) return -1;
        uint32_t take = (uint32_t)len;
        if (g_tape_pos >= EXT2_TAPE_CAP) return 0;
        if (take > EXT2_TAPE_CAP - g_tape_pos) take = EXT2_TAPE_CAP - g_tape_pos;
        k68_memcpy(g_tape_buf + g_tape_pos, src, take);
        g_tape_pos += take;
        if (g_tape_pos > g_tape_end) g_tape_end = g_tape_pos;
        *pos += take;
        dos_set_ioerr(0); return (LONG)take;
    }
    if (h->kind == E2_HASH) {
        if (h->sub == 0)      sha256_update(&h->sha, src, (uint32_t)len);
        else if (h->sub == 1) md5_update(&h->md5, src, (uint32_t)len);
        else {
            uint32_t c = h->crc;
            for (LONG i = 0; i < len; i++) {
                c ^= src[i];
                for (int b = 0; b < 8; b++) c = (c & 1U) ? ((c >> 1) ^ 0xEDB88320U) : (c >> 1);
            }
            h->crc = c;
        }
        h->finalized = 0;
        dos_set_ioerr(0); return len;
    }
    if (h->kind == E2_CRYPT || h->kind == E2_XFH || h->kind == E2_CLOUD) {
        h->dirty = 1;
    }
    e2_buf_append(h, src, (uint32_t)len);
    if (h->kind == E2_B64 || h->kind == E2_SORT) {
        h->finalized = 0;
    } else {
        *pos = h->len;
    }
    dos_set_ioerr(0);
    return len;
}

LONG dos_ext2_seek(int id, LONG offset, LONG mode, uint64_t *pos, uint64_t size) {
    extern LONG dos_ext_seek(int, LONG, LONG, uint64_t *, uint64_t);
    if (id < 0 || id >= EXT2_MAX || !g_e2[id].in_use) {
        dos_set_ioerr(ERR_OBJECT_NOT_FOUND); return -1;
    }
    e2_handle_t *h = &g_e2[id];
    if (h->kind == E2_DEV_DELEG) return dos_ext_seek(h->deleg_id, offset, mode, pos, size);
    if (h->kind == E2_UDP || h->kind == E2_STDIO || h->kind == E2_AUXSER || h->kind == E2_EMPTY) return 0;
    uint64_t lim = (h->kind == E2_TAPE) ? g_tape_end : (h->kind == E2_HASH ? h->digest_len : (h->buf ? h->len : size));
    LONG old = (LONG)*pos;
    int64_t np = (int64_t)*pos;
    if (mode == OFFSET_BEGINNING) np = offset;
    else if (mode == OFFSET_CURRENT) np = (int64_t)*pos + offset;
    else if (mode == OFFSET_END) np = (int64_t)lim + offset;
    if (np < 0) np = 0;
    if ((uint64_t)np > lim) np = (int64_t)lim;
    *pos = (uint64_t)np;
    if (h->kind == E2_TAPE) g_tape_pos = (uint32_t)np;
    dos_set_ioerr(0);
    return old;
}

void dos_ext2_close(int id) {
    extern void dos_ext_close(int);
    if (id < 0 || id >= EXT2_MAX || !g_e2[id].in_use) return;
    e2_handle_t *h = &g_e2[id];
    if (h->kind == E2_DEV_DELEG) {
        dos_ext_close(h->deleg_id);
    } else if (h->kind == E2_UDP && h->sock_fd >= 0) {
        bsd_close_socket(h->sock_fd);
    } else if (h->kind == E2_TAPE && !h->norew && h->mode == MODE_NEWFILE) {
        g_tape_pos = 0U;
    } else if (h->kind == E2_CLOUD && h->dirty) {
        (void)vfs_write_all(h->path, h->buf ? h->buf : (const uint8_t *)"", h->len);
    } else if (h->kind == E2_CRYPT && h->dirty) {
        if (h->buf && h->len > 0U) {
            e2_crypt_xor(h->key, h->buf, h->len, 0U);
            (void)vfs_write_all(h->path, h->buf, h->len);
        } else {
            (void)vfs_write_all(h->path, "", 0U);
        }
    } else if (h->kind == E2_XFH && h->dirty && h->buf) {
        UBYTE *comp = NULL; ULONG clen = 0U;
        if (dt_deflate_raw(h->buf, h->len, &comp, &clen) == 0 && comp) {
            uint32_t crc = dt_crc32(h->buf, h->len);
            if (h->sub == 1) {
                /* RFC 1952 GZIP container */
                uint32_t tot = 10U + clen + 8U;
                uint8_t *gz = (uint8_t *)k68_malloc(tot);
                if (gz) {
                    k68_memset(gz, 0, 10);
                    gz[0] = 0x1FU; gz[1] = 0x8BU; gz[2] = 8U; gz[9] = 0xFFU;
                    k68_memcpy(gz + 10, comp, clen);
                    gz[10U + clen + 0] = (uint8_t)(crc & 0xFFU);
                    gz[10U + clen + 1] = (uint8_t)((crc >> 8) & 0xFFU);
                    gz[10U + clen + 2] = (uint8_t)((crc >> 16) & 0xFFU);
                    gz[10U + clen + 3] = (uint8_t)((crc >> 24) & 0xFFU);
                    gz[10U + clen + 4] = (uint8_t)(h->len & 0xFFU);
                    gz[10U + clen + 5] = (uint8_t)((h->len >> 8) & 0xFFU);
                    gz[10U + clen + 6] = (uint8_t)((h->len >> 16) & 0xFFU);
                    gz[10U + clen + 7] = (uint8_t)((h->len >> 24) & 0xFFU);
                    (void)vfs_write_all(h->path, gz, tot);
                    k68_free(gz);
                }
            } else {
                /* XFH1 container: "XFH1" + LE orig_len + LE crc32 + raw deflate */
                uint32_t tot = 12U + clen;
                uint8_t *xf = (uint8_t *)k68_malloc(tot);
                if (xf) {
                    xf[0] = 'X'; xf[1] = 'F'; xf[2] = 'H'; xf[3] = '1';
                    xf[4] = (uint8_t)(h->len & 0xFFU);
                    xf[5] = (uint8_t)((h->len >> 8) & 0xFFU);
                    xf[6] = (uint8_t)((h->len >> 16) & 0xFFU);
                    xf[7] = (uint8_t)((h->len >> 24) & 0xFFU);
                    xf[8]  = (uint8_t)(crc & 0xFFU);
                    xf[9]  = (uint8_t)((crc >> 8) & 0xFFU);
                    xf[10] = (uint8_t)((crc >> 16) & 0xFFU);
                    xf[11] = (uint8_t)((crc >> 24) & 0xFFU);
                    k68_memcpy(xf + 12, comp, clen);
                    (void)vfs_write_all(h->path, xf, tot);
                    k68_free(xf);
                }
            }
            k68_free(comp);
        } else {
            (void)vfs_write_all(h->path, h->buf, h->len);
        }
    } else if (h->kind == E2_PLAY && h->buf && h->len >= 2U) {
        ULONG ns = h->len >> 1;
        if (ns > 16000U) ns = 16000U;
        narrator_play_pcm16((const int16_t *)h->buf, ns, NARRATOR_SAMPLE_RATE);
    } else if (h->kind == E2_MAILTO) {
        (void)dos_mailto_dispatch(h->mailto_uri, (const char *)h->buf, h->len);
    }
    if (h->buf) k68_free(h->buf);
    k68_memset(h, 0, sizeof(*h));
}
