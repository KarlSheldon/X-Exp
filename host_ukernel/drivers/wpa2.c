#include "wpa2.h"
#ifndef WPA2_HOST_TEST
#include "ukernel.h"
#define WPA2_LOG(...) kprintf(__VA_ARGS__)
#define WPA2_MEMCPY   kmemcpy
#define WPA2_MEMSET   kmemset
#define WPA2_STRLEN   kstrlen
#else
#include <string.h>
#include <stdio.h>
#define WPA2_LOG(...) do { printf(__VA_ARGS__); } while (0)
#define WPA2_MEMCPY   memcpy
#define WPA2_MEMSET   memset
#define WPA2_STRLEN   strlen
#endif

/* Clean-room IEEE 802.11i WPA1 / WPA2 Security Engine.
 * Strictly C11 / MSVC-compatible (zero VLAs, zero GNU attributes). */

static uint32_t w_rotl32(uint32_t x, uint32_t n) {
    return (x << n) | (x >> (32U - n));
}

static uint32_t w_rotr32(uint32_t x, uint32_t n) {
    return (x >> n) | (x << (32U - n));
}

static uint16_t w_rotr16(uint16_t x, uint16_t n) {
    return (uint16_t)((x >> n) | (x << (16U - n)));
}

static uint16_t w_rd16be(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static void w_wr16be(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)(v & 0xFFU);
}

static uint16_t w_rd16le(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static void w_wr16le(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)(v >> 8);
}

static uint32_t w_rd32be(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
}

static void w_wr32be(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)(v & 0xFFU);
}

static uint32_t w_rd32le(const uint8_t *p) {
    return  (uint32_t)p[0]        | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void w_wr32le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU);
    p[3] = (uint8_t)(v >> 24);
}

static uint64_t w_rd64be(const uint8_t *p) {
    return ((uint64_t)w_rd32be(p) << 32) | (uint64_t)w_rd32be(p + 4);
}

static void w_wr64be(uint8_t *p, uint64_t v) {
    w_wr32be(p, (uint32_t)(v >> 32));
    w_wr32be(p + 4, (uint32_t)(v & 0xFFFFFFFFULL));
}

static int w_ct_eq(const uint8_t *a, const uint8_t *b, size_t n) {
    uint8_t diff = 0U;
    for (size_t i = 0; i < n; i++) diff |= (uint8_t)(a[i] ^ b[i]);
    return diff == 0U;
}

/* IEEE 802.3 CRC-32 (used for TKIP WEP-compat 4-byte ICV) */
static uint32_t w_crc32(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFU;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1U);
            crc = (crc >> 1) ^ (0xEDB88320U & mask);
        }
    }
    return ~crc;
}

/* ==================== MD5 (RFC 1321) ==================== */
typedef struct {
    uint32_t h[4];
    uint64_t bits;
    uint8_t  buf[64];
    size_t   pos;
} md5_ctx_t;

static const uint32_t g_md5_k[64] = {
    0xd76aa478U,0xe8c7b756U,0x242070dbU,0xc1bdceeeU,0xf57c0fafU,0x4787c62aU,0xa8304613U,0xfd469501U,
    0x698098d8U,0x8b44f7afU,0xffff5bb1U,0x895cd7beU,0x6b901122U,0xfd987193U,0xa679438eU,0x49b40821U,
    0xf61e2562U,0xc040b340U,0x265e5a51U,0xe9b6c7aaU,0xd62f105dU,0x02441453U,0xd8a1e681U,0xe7d3fbc8U,
    0x21e1cde6U,0xc33707d6U,0xf4d50d87U,0x455a14edU,0xa9e3e905U,0xfcefa3f8U,0x676f02d9U,0x8d2a4c8aU,
    0xfffa3942U,0x8771f681U,0x6d9d6122U,0xfde5380cU,0xa4beea44U,0x4bdecfa9U,0xf6bb4b60U,0xbebfbc70U,
    0x289b7ec6U,0xeaa127faU,0xd4ef3085U,0x04881d05U,0xd9d4d039U,0xe6db99e5U,0x1fa27cf8U,0xc4ac5665U,
    0xf4292244U,0x432aff97U,0xab9423a7U,0xfc93a039U,0x655b59c3U,0x8f0ccc92U,0xffeff47dU,0x85845dd1U,
    0x6fa87e4fU,0xfe2ce6e0U,0xa3014314U,0x4e0811a1U,0xf7537e82U,0xbd3af235U,0x2ad7d2bbU,0xeb86d391U
};

static const uint8_t g_md5_s[64] = {
    7,12,17,22,7,12,17,22,7,12,17,22,7,12,17,22,
    5, 9,14,20,5, 9,14,20,5, 9,14,20,5, 9,14,20,
    4,11,16,23,4,11,16,23,4,11,16,23,4,11,16,23,
    6,10,15,21,6,10,15,21,6,10,15,21,6,10,15,21
};

static void md5_block(md5_ctx_t *m, const uint8_t blk[64]) {
    uint32_t w[16];
    for (int i = 0; i < 16; i++) w[i] = w_rd32le(blk + i * 4);
    uint32_t a = m->h[0], b = m->h[1], c = m->h[2], d = m->h[3];
    for (int i = 0; i < 64; i++) {
        uint32_t f, g;
        if (i < 16)      { f = (b & c) | ((~b) & d);      g = (uint32_t)i; }
        else if (i < 32) { f = (d & b) | ((~d) & c);      g = (uint32_t)((5 * i + 1) & 15); }
        else if (i < 48) { f = b ^ c ^ d;                 g = (uint32_t)((3 * i + 5) & 15); }
        else             { f = c ^ (b | (~d));            g = (uint32_t)((7 * i) & 15); }
        uint32_t tmp = d;
        d = c;
        c = b;
        b = b + w_rotl32(a + f + g_md5_k[i] + w[g], g_md5_s[i]);
        a = tmp;
    }
    m->h[0] += a; m->h[1] += b; m->h[2] += c; m->h[3] += d;
}

static void md5_init(md5_ctx_t *m) {
    m->h[0] = 0x67452301U; m->h[1] = 0xefcdab89U;
    m->h[2] = 0x98badcfeU; m->h[3] = 0x10325476U;
    m->bits = 0; m->pos = 0;
}

static void md5_update(md5_ctx_t *m, const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; i++) {
        m->buf[m->pos++] = data[i];
        m->bits += 8ULL;
        if (m->pos == 64) { md5_block(m, m->buf); m->pos = 0; }
    }
}

static void md5_final(md5_ctx_t *m, uint8_t out[16]) {
    uint64_t total_bits = m->bits;
    m->buf[m->pos++] = 0x80U;
    if (m->pos > 56) {
        while (m->pos < 64) m->buf[m->pos++] = 0;
        md5_block(m, m->buf);
        m->pos = 0;
    }
    while (m->pos < 56) m->buf[m->pos++] = 0;
    w_wr32le(m->buf + 56, (uint32_t)(total_bits & 0xFFFFFFFFU));
    w_wr32le(m->buf + 60, (uint32_t)(total_bits >> 32));
    md5_block(m, m->buf);
    for (int i = 0; i < 4; i++) w_wr32le(out + i * 4, m->h[i]);
}

void wpa_md5(const uint8_t *data, size_t len, uint8_t out[16]) {
    md5_ctx_t m;
    md5_init(&m);
    if (len && data) md5_update(&m, data, len);
    md5_final(&m, out);
}

void wpa_hmac_md5(const uint8_t *key, size_t key_len,
                  const uint8_t *data, size_t data_len,
                  uint8_t out[16]) {
    uint8_t kblk[64], ipad[64], opad[64], inner[16];
    WPA2_MEMSET(kblk, 0, sizeof(kblk));
    if (key_len > 64) wpa_md5(key, key_len, kblk);
    else if (key_len && key) WPA2_MEMCPY(kblk, key, key_len);
    for (int i = 0; i < 64; i++) {
        ipad[i] = (uint8_t)(kblk[i] ^ 0x36U);
        opad[i] = (uint8_t)(kblk[i] ^ 0x5CU);
    }
    md5_ctx_t m;
    md5_init(&m);
    md5_update(&m, ipad, 64);
    if (data_len && data) md5_update(&m, data, data_len);
    md5_final(&m, inner);

    md5_init(&m);
    md5_update(&m, opad, 64);
    md5_update(&m, inner, 16);
    md5_final(&m, out);
}

/* ==================== SHA-1 (FIPS 180-4) ==================== */
typedef struct {
    uint32_t h[5];
    uint64_t bits;
    uint8_t  buf[64];
    size_t   pos;
} sha1_ctx_t;

static void sha1_block(sha1_ctx_t *s, const uint8_t blk[64]) {
    uint32_t w[80];
    for (int i = 0; i < 16; i++) w[i] = w_rd32be(blk + i * 4);
    for (int i = 16; i < 80; i++) w[i] = w_rotl32(w[i-3] ^ w[i-8] ^ w[i-14] ^ w[i-16], 1);

    uint32_t a = s->h[0], b = s->h[1], c = s->h[2], d = s->h[3], e = s->h[4];
    for (int i = 0; i < 80; i++) {
        uint32_t f, k;
        if (i < 20)      { f = (b & c) | ((~b) & d);           k = 0x5A827999U; }
        else if (i < 40) { f = b ^ c ^ d;                      k = 0x6ED9EBA1U; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d);    k = 0x8F1BBCDCU; }
        else             { f = b ^ c ^ d;                      k = 0xCA62C1D6U; }
        uint32_t t = w_rotl32(a, 5) + f + e + k + w[i];
        e = d; d = c; c = w_rotl32(b, 30); b = a; a = t;
    }
    s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d; s->h[4] += e;
}

static void sha1_init(sha1_ctx_t *s) {
    s->h[0] = 0x67452301U; s->h[1] = 0xEFCDAB89U;
    s->h[2] = 0x98BADCFEU; s->h[3] = 0x10325476U;
    s->h[4] = 0xC3D2E1F0U;
    s->bits = 0; s->pos = 0;
}

static void sha1_update(sha1_ctx_t *s, const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; i++) {
        s->buf[s->pos++] = data[i];
        s->bits += 8ULL;
        if (s->pos == 64) { sha1_block(s, s->buf); s->pos = 0; }
    }
}

static void sha1_final(sha1_ctx_t *s, uint8_t out[20]) {
    uint64_t total_bits = s->bits;
    s->buf[s->pos++] = 0x80U;
    if (s->pos > 56) {
        while (s->pos < 64) s->buf[s->pos++] = 0;
        sha1_block(s, s->buf);
        s->pos = 0;
    }
    while (s->pos < 56) s->buf[s->pos++] = 0;
    w_wr32be(s->buf + 56, (uint32_t)(total_bits >> 32));
    w_wr32be(s->buf + 60, (uint32_t)(total_bits & 0xFFFFFFFFU));
    sha1_block(s, s->buf);
    for (int i = 0; i < 5; i++) w_wr32be(out + i * 4, s->h[i]);
}

void wpa2_sha1(const uint8_t *data, size_t len, uint8_t out[20]) {
    sha1_ctx_t s;
    sha1_init(&s);
    if (len && data) sha1_update(&s, data, len);
    sha1_final(&s, out);
}

/* ==================== HMAC-SHA1 (RFC 2104) ==================== */
void wpa2_hmac_sha1(const uint8_t *key, size_t key_len,
                    const uint8_t *data, size_t data_len,
                    uint8_t out[20]) {
    uint8_t kblk[64], ipad[64], opad[64], inner[20];
    WPA2_MEMSET(kblk, 0, sizeof(kblk));
    if (key_len > 64) wpa2_sha1(key, key_len, kblk);
    else if (key_len && key) WPA2_MEMCPY(kblk, key, key_len);
    for (int i = 0; i < 64; i++) {
        ipad[i] = (uint8_t)(kblk[i] ^ 0x36U);
        opad[i] = (uint8_t)(kblk[i] ^ 0x5CU);
    }
    sha1_ctx_t s;
    sha1_init(&s);
    sha1_update(&s, ipad, 64);
    if (data_len && data) sha1_update(&s, data, data_len);
    sha1_final(&s, inner);

    sha1_init(&s);
    sha1_update(&s, opad, 64);
    sha1_update(&s, inner, 20);
    sha1_final(&s, out);
}

/* ==================== PBKDF2-HMAC-SHA1 (IEEE 802.11i) ==================== */
void wpa2_pbkdf2_sha1(const uint8_t *pass, size_t pass_len,
                      const uint8_t *salt, size_t salt_len,
                      uint32_t iterations, uint8_t *out, size_t out_len) {
    uint8_t salt_blk[128];
    if (salt_len > 124) salt_len = 124;
    if (salt_len && salt) WPA2_MEMCPY(salt_blk, salt, salt_len);

    uint32_t blk_idx = 1U;
    size_t pos = 0;
    while (pos < out_len) {
        w_wr32be(salt_blk + salt_len, blk_idx++);
        uint8_t u[20], t[20];
        wpa2_hmac_sha1(pass, pass_len, salt_blk, salt_len + 4, u);
        WPA2_MEMCPY(t, u, 20);
        for (uint32_t i = 1; i < iterations; i++) {
            uint8_t u_next[20];
            wpa2_hmac_sha1(pass, pass_len, u, 20, u_next);
            WPA2_MEMCPY(u, u_next, 20);
            for (int k = 0; k < 20; k++) t[k] ^= u[k];
        }
        size_t take = out_len - pos;
        if (take > 20) take = 20;
        WPA2_MEMCPY(out + pos, t, take);
        pos += take;
    }
}

static int w_hex_nibble(char c) {
    if (c >= '0' && c <= '9') return (int)(c - '0');
    if (c >= 'a' && c <= 'f') return (int)(c - 'a') + 10;
    if (c >= 'A' && c <= 'F') return (int)(c - 'A') + 10;
    return -1;
}

bool wpa2_is_valid_psk(const char *passphrase) {
    if (!passphrase) return false;
    size_t len = WPA2_STRLEN(passphrase);
    if (len == 64U) {
        for (size_t i = 0; i < 64U; i++) {
            if (w_hex_nibble(passphrase[i]) < 0) return false;
        }
        return true;
    }
    if (len < 8U || len > 63U) return false;
    for (size_t i = 0; i < len; i++) {
        uint8_t ch = (uint8_t)passphrase[i];
        if (ch < 32U || ch > 126U) return false;
    }
    return true;
}

void wpa2_derive_pmk(const char *passphrase, const char *ssid, uint8_t pmk[WPA2_PMK_LEN]) {
    size_t plen = passphrase ? WPA2_STRLEN(passphrase) : 0;
    /* IEEE 802.11i allows a 64-hex-character pre-derived 256-bit PMK directly */
    if (plen == 64U) {
        bool all_hex = true;
        for (size_t i = 0; i < 32U; i++) {
            int hi = w_hex_nibble(passphrase[i * 2U]);
            int lo = w_hex_nibble(passphrase[i * 2U + 1U]);
            if (hi < 0 || lo < 0) { all_hex = false; break; }
            pmk[i] = (uint8_t)((hi << 4) | lo);
        }
        if (all_hex) return;
    }
    size_t slen = ssid ? WPA2_STRLEN(ssid) : 0;
    wpa2_pbkdf2_sha1((const uint8_t *)passphrase, plen,
                     (const uint8_t *)ssid, slen, 4096U, pmk, WPA2_PMK_LEN);
}

/* ==================== PRF-512 Pairwise Key Expansion ==================== */
static int w_cmp6(const uint8_t a[6], const uint8_t b[6]) {
    for (int i = 0; i < 6; i++) { if (a[i] != b[i]) return (int)a[i] - (int)b[i]; }
    return 0;
}

static int w_cmp32(const uint8_t a[32], const uint8_t b[32]) {
    for (int i = 0; i < 32; i++) { if (a[i] != b[i]) return (int)a[i] - (int)b[i]; }
    return 0;
}

void wpa2_derive_ptk(const uint8_t pmk[WPA2_PMK_LEN],
                     const uint8_t aa[6], const uint8_t spa[6],
                     const uint8_t anonce[WPA2_NONCE_LEN],
                     const uint8_t snonce[WPA2_NONCE_LEN],
                     uint8_t ptk[WPA2_PTK_LEN]) {
    static const char label[] = "Pairwise key expansion";
    uint8_t msg[23 + 12 + 64 + 1];
    size_t off = 0;
    WPA2_MEMCPY(msg + off, label, 23); off += 23; /* includes trailing '\0' */
    if (w_cmp6(aa, spa) < 0) {
        WPA2_MEMCPY(msg + off, aa, 6); off += 6;
        WPA2_MEMCPY(msg + off, spa, 6); off += 6;
    } else {
        WPA2_MEMCPY(msg + off, spa, 6); off += 6;
        WPA2_MEMCPY(msg + off, aa, 6); off += 6;
    }
    if (w_cmp32(anonce, snonce) < 0) {
        WPA2_MEMCPY(msg + off, anonce, 32); off += 32;
        WPA2_MEMCPY(msg + off, snonce, 32); off += 32;
    } else {
        WPA2_MEMCPY(msg + off, snonce, 32); off += 32;
        WPA2_MEMCPY(msg + off, anonce, 32); off += 32;
    }

    uint8_t out[80];
    for (uint8_t i = 0; i < 4; i++) {
        msg[off] = i;
        wpa2_hmac_sha1(pmk, WPA2_PMK_LEN, msg, off + 1, out + (size_t)i * 20U);
    }
    WPA2_MEMCPY(ptk, out, WPA2_PTK_LEN);
}

/* ==================== AES-128 (FIPS 197) ==================== */
static const uint8_t g_aes_sbox[256] = {
    0x63,0x7c,0x77,0x7b,0xf2,0x6b,0x6f,0xc5,0x30,0x01,0x67,0x2b,0xfe,0xd7,0xab,0x76,
    0xca,0x82,0xc9,0x7d,0xfa,0x59,0x47,0xf0,0xad,0xd4,0xa2,0xaf,0x9c,0xa4,0x72,0xc0,
    0xb7,0xfd,0x93,0x26,0x36,0x3f,0xf7,0xcc,0x34,0xa5,0xe5,0xf1,0x71,0xd8,0x31,0x15,
    0x04,0xc7,0x23,0xc3,0x18,0x96,0x05,0x9a,0x07,0x12,0x80,0xe2,0xeb,0x27,0xb2,0x75,
    0x09,0x83,0x2c,0x1a,0x1b,0x6e,0x5a,0xa0,0x52,0x3b,0xd6,0xb3,0x29,0xe3,0x2f,0x84,
    0x53,0xd1,0x00,0xed,0x20,0xfc,0xb1,0x5b,0x6a,0xcb,0xbe,0x39,0x4a,0x4c,0x58,0xcf,
    0xd0,0xef,0xaa,0xfb,0x43,0x4d,0x33,0x85,0x45,0xf9,0x02,0x7f,0x50,0x3c,0x9f,0xa8,
    0x51,0xa3,0x40,0x8f,0x92,0x9d,0x38,0xf5,0xbc,0xb6,0xda,0x21,0x10,0xff,0xf3,0xd2,
    0xcd,0x0c,0x13,0xec,0x5f,0x97,0x44,0x17,0xc4,0xa7,0x7e,0x3d,0x64,0x5d,0x19,0x73,
    0x60,0x81,0x4f,0xdc,0x22,0x2a,0x90,0x88,0x46,0xee,0xb8,0x14,0xde,0x5e,0x0b,0xdb,
    0xe0,0x32,0x3a,0x0a,0x49,0x06,0x24,0x5c,0xc2,0xd3,0xac,0x62,0x91,0x95,0xe4,0x79,
    0xe7,0xc8,0x37,0x6d,0x8d,0xd5,0x4e,0xa9,0x6c,0x56,0xf4,0xea,0x65,0x7a,0xae,0x08,
    0xba,0x78,0x25,0x2e,0x1c,0xa6,0xb4,0xc6,0xe8,0xdd,0x74,0x1f,0x4b,0xbd,0x8b,0x8a,
    0x70,0x3e,0xb5,0x66,0x48,0x03,0xf6,0x0e,0x61,0x35,0x57,0xb9,0x86,0xc1,0x1d,0x9e,
    0xe1,0xf8,0x98,0x11,0x69,0xd9,0x8e,0x94,0x9b,0x1e,0x87,0xe9,0xce,0x55,0x28,0xdf,
    0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16
};

static const uint8_t g_aes_inv_sbox[256] = {
    0x52,0x09,0x6a,0xd5,0x30,0x36,0xa5,0x38,0xbf,0x40,0xa3,0x9e,0x81,0xf3,0xd7,0xfb,
    0x7c,0xe3,0x39,0x82,0x9b,0x2f,0xff,0x87,0x34,0x8e,0x43,0x44,0xc4,0xde,0xe9,0xcb,
    0x54,0x7b,0x94,0x32,0xa6,0xc2,0x23,0x3d,0xee,0x4c,0x95,0x0b,0x42,0xfa,0xc3,0x4e,
    0x08,0x2e,0xa1,0x66,0x28,0xd9,0x24,0xb2,0x76,0x5b,0xa2,0x49,0x6d,0x8b,0xd1,0x25,
    0x72,0xf8,0xf6,0x64,0x86,0x68,0x98,0x16,0xd4,0xa4,0x5c,0xcc,0x5d,0x65,0xb6,0x92,
    0x6c,0x70,0x48,0x50,0xfd,0xed,0xb9,0xda,0x5e,0x15,0x46,0x57,0xa7,0x8d,0x9d,0x84,
    0x90,0xd8,0xab,0x00,0x8c,0xbc,0xd3,0x0a,0xf7,0xe4,0x58,0x05,0xb8,0xb3,0x45,0x06,
    0xd0,0x2c,0x1e,0x8f,0xca,0x3f,0x0f,0x02,0xc1,0xaf,0xbd,0x03,0x01,0x13,0x8a,0x6b,
    0x3a,0x91,0x11,0x41,0x4f,0x67,0xdc,0xea,0x97,0xf2,0xcf,0xce,0xf0,0xb4,0xe6,0x73,
    0x96,0xac,0x74,0x22,0xe7,0xad,0x35,0x85,0xe2,0xf9,0x37,0xe8,0x1c,0x75,0xdf,0x6e,
    0x47,0xf1,0x1a,0x71,0x1d,0x29,0xc5,0x89,0x6f,0xb7,0x62,0x0e,0xaa,0x18,0xbe,0x1b,
    0xfc,0x56,0x3e,0x4b,0xc6,0xd2,0x79,0x20,0x9a,0xdb,0xc0,0xfe,0x78,0xcd,0x5a,0xf4,
    0x1f,0xdd,0xa8,0x33,0x88,0x07,0xc7,0x31,0xb1,0x12,0x10,0x59,0x27,0x80,0xec,0x5f,
    0x60,0x51,0x7f,0xa9,0x19,0xb5,0x4a,0x0d,0x2d,0xe5,0x7a,0x9f,0x93,0xc9,0x9c,0xef,
    0xa0,0xe0,0x3b,0x4d,0xae,0x2a,0xf5,0xb0,0xc8,0xeb,0xbb,0x3c,0x83,0x53,0x99,0x61,
    0x17,0x2b,0x04,0x7e,0xba,0x77,0xd6,0x26,0xe1,0x69,0x14,0x63,0x55,0x21,0x0c,0x7d
};

static const uint8_t g_aes_rcon[10] = { 0x01,0x02,0x04,0x08,0x10,0x20,0x40,0x80,0x1B,0x36 };

static uint8_t aes_xtime(uint8_t x) {
    return (uint8_t)((x << 1) ^ ((x & 0x80U) ? 0x1BU : 0x00U));
}

static uint8_t aes_mul(uint8_t a, uint8_t b) {
    uint8_t r = 0;
    for (int i = 0; i < 8; i++) {
        if (b & 1U) r ^= a;
        a = aes_xtime(a);
        b >>= 1;
    }
    return r;
}

static void aes128_expand(const uint8_t key[16], uint8_t rk[176]) {
    WPA2_MEMCPY(rk, key, 16);
    for (int i = 16; i < 176; i += 4) {
        uint8_t t[4] = { rk[i-4], rk[i-3], rk[i-2], rk[i-1] };
        if ((i % 16) == 0) {
            uint8_t tmp = t[0];
            t[0] = (uint8_t)(g_aes_sbox[t[1]] ^ g_aes_rcon[(i / 16) - 1]);
            t[1] = g_aes_sbox[t[2]];
            t[2] = g_aes_sbox[t[3]];
            t[3] = g_aes_sbox[tmp];
        }
        for (int j = 0; j < 4; j++) rk[i + j] = (uint8_t)(rk[i - 16 + j] ^ t[j]);
    }
}

void wpa2_aes128_encrypt_block(const uint8_t key[16], const uint8_t in[16], uint8_t out[16]) {
    uint8_t rk[176], s[16];
    aes128_expand(key, rk);
    for (int i = 0; i < 16; i++) s[i] = (uint8_t)(in[i] ^ rk[i]);
    for (int rnd = 1; rnd <= 10; rnd++) {
        for (int i = 0; i < 16; i++) s[i] = g_aes_sbox[s[i]];
        uint8_t t;
        t = s[1]; s[1] = s[5]; s[5] = s[9]; s[9] = s[13]; s[13] = t;
        t = s[2]; s[2] = s[10]; s[10] = t; t = s[6]; s[6] = s[14]; s[14] = t;
        t = s[15]; s[15] = s[11]; s[11] = s[7]; s[7] = s[3]; s[3] = t;
        if (rnd < 10) {
            for (int c = 0; c < 4; c++) {
                uint8_t *p = s + c * 4;
                uint8_t a = p[0], b = p[1], cc = p[2], d = p[3];
                uint8_t x = (uint8_t)(a ^ b ^ cc ^ d);
                p[0] ^= (uint8_t)(x ^ aes_xtime((uint8_t)(a ^ b)));
                p[1] ^= (uint8_t)(x ^ aes_xtime((uint8_t)(b ^ cc)));
                p[2] ^= (uint8_t)(x ^ aes_xtime((uint8_t)(cc ^ d)));
                p[3] ^= (uint8_t)(x ^ aes_xtime((uint8_t)(d ^ a)));
            }
        }
        for (int i = 0; i < 16; i++) s[i] ^= rk[rnd * 16 + i];
    }
    WPA2_MEMCPY(out, s, 16);
}

void wpa2_aes128_decrypt_block(const uint8_t key[16], const uint8_t in[16], uint8_t out[16]) {
    uint8_t rk[176], s[16];
    aes128_expand(key, rk);
    for (int i = 0; i < 16; i++) s[i] = (uint8_t)(in[i] ^ rk[160 + i]);
    for (int rnd = 9; rnd >= 0; rnd--) {
        /* InvShiftRows */
        uint8_t t;
        t = s[13]; s[13] = s[9]; s[9] = s[5]; s[5] = s[1]; s[1] = t;
        t = s[2]; s[2] = s[10]; s[10] = t; t = s[6]; s[6] = s[14]; s[14] = t;
        t = s[3]; s[3] = s[7]; s[7] = s[11]; s[11] = s[15]; s[15] = t;
        /* InvSubBytes */
        for (int i = 0; i < 16; i++) s[i] = g_aes_inv_sbox[s[i]];
        /* AddRoundKey */
        for (int i = 0; i < 16; i++) s[i] ^= rk[rnd * 16 + i];
        /* InvMixColumns */
        if (rnd > 0) {
            for (int c = 0; c < 4; c++) {
                uint8_t *p = s + c * 4;
                uint8_t a = p[0], b = p[1], cc = p[2], d = p[3];
                p[0] = (uint8_t)(aes_mul(a, 0x0E) ^ aes_mul(b, 0x0B) ^ aes_mul(cc, 0x0D) ^ aes_mul(d, 0x09));
                p[1] = (uint8_t)(aes_mul(a, 0x09) ^ aes_mul(b, 0x0E) ^ aes_mul(cc, 0x0B) ^ aes_mul(d, 0x0D));
                p[2] = (uint8_t)(aes_mul(a, 0x0D) ^ aes_mul(b, 0x09) ^ aes_mul(cc, 0x0E) ^ aes_mul(d, 0x0B));
                p[3] = (uint8_t)(aes_mul(a, 0x0B) ^ aes_mul(b, 0x0D) ^ aes_mul(cc, 0x09) ^ aes_mul(d, 0x0E));
            }
        }
    }
    WPA2_MEMCPY(out, s, 16);
}

/* ==================== RFC 3394 AES Key Wrap / Unwrap ==================== */
int wpa2_aes_key_wrap(const uint8_t kek[16], const uint8_t *plain, size_t plain_len,
                      uint8_t *out_wrapped) {
    if (!kek || !plain || !out_wrapped || plain_len < 16 || (plain_len & 7U) != 0) return -1;
    size_t n = plain_len / 8U;
    uint8_t a[8];
    WPA2_MEMSET(a, 0xA6, 8);
    WPA2_MEMCPY(out_wrapped + 8, plain, plain_len);
    for (int j = 0; j <= 5; j++) {
        for (size_t i = 1; i <= n; i++) {
            uint8_t in[16], b[16];
            WPA2_MEMCPY(in, a, 8);
            WPA2_MEMCPY(in + 8, out_wrapped + i * 8U, 8);
            wpa2_aes128_encrypt_block(kek, in, b);
            uint64_t t = (uint64_t)n * (uint64_t)j + (uint64_t)i;
            uint64_t av = w_rd64be(b) ^ t;
            w_wr64be(a, av);
            WPA2_MEMCPY(out_wrapped + i * 8U, b + 8, 8);
        }
    }
    WPA2_MEMCPY(out_wrapped, a, 8);
    return 0;
}

int wpa2_aes_key_unwrap(const uint8_t kek[16], const uint8_t *wrapped, size_t wrapped_len,
                        uint8_t *out_plain) {
    if (!kek || !wrapped || !out_plain || wrapped_len < 24 || (wrapped_len & 7U) != 0) return -1;
    size_t n = (wrapped_len / 8U) - 1U;
    uint8_t a[8];
    WPA2_MEMCPY(a, wrapped, 8);
    WPA2_MEMCPY(out_plain, wrapped + 8, n * 8U);
    for (int j = 5; j >= 0; j--) {
        for (size_t i = n; i >= 1; i--) {
            uint8_t in[16], b[16];
            uint64_t t = (uint64_t)n * (uint64_t)j + (uint64_t)i;
            uint64_t av = w_rd64be(a) ^ t;
            w_wr64be(in, av);
            WPA2_MEMCPY(in + 8, out_plain + (i - 1U) * 8U, 8);
            wpa2_aes128_decrypt_block(kek, in, b);
            WPA2_MEMCPY(a, b, 8);
            WPA2_MEMCPY(out_plain + (i - 1U) * 8U, b + 8, 8);
        }
    }
    static const uint8_t exp_iv[8] = { 0xA6,0xA6,0xA6,0xA6,0xA6,0xA6,0xA6,0xA6 };
    if (!w_ct_eq(a, exp_iv, 8)) {
        WPA2_MEMSET(out_plain, 0, n * 8U);
        return -2;
    }
    return 0;
}

/* ==================== RC4 / ARCFOUR (RFC 6229) ==================== */
void wpa_rc4_crypt(const uint8_t *key, size_t key_len, size_t drop_bytes,
                   const uint8_t *in, size_t len, uint8_t *out) {
    if (!key || key_len == 0) return;
    uint8_t s[256];
    for (int i = 0; i < 256; i++) s[i] = (uint8_t)i;
    uint8_t j = 0;
    for (int i = 0; i < 256; i++) {
        j = (uint8_t)(j + s[i] + key[(size_t)i % key_len]);
        uint8_t tmp = s[i]; s[i] = s[j]; s[j] = tmp;
    }
    uint8_t i = 0; j = 0;
    for (size_t d = 0; d < drop_bytes; d++) {
        i = (uint8_t)(i + 1U);
        j = (uint8_t)(j + s[i]);
        uint8_t tmp = s[i]; s[i] = s[j]; s[j] = tmp;
    }
    for (size_t k = 0; k < len; k++) {
        i = (uint8_t)(i + 1U);
        j = (uint8_t)(j + s[i]);
        uint8_t tmp = s[i]; s[i] = s[j]; s[j] = tmp;
        uint8_t ks = s[(uint8_t)(s[i] + s[j])];
        out[k] = (uint8_t)((in ? in[k] : 0U) ^ ks);
    }
}

/* ==================== Michael 64-bit MIC (IEEE 802.11i 8.3.2.3) ==================== */
static void michael_block(uint32_t *l, uint32_t *r) {
    *r ^= w_rotl32(*l, 17);
    *l += *r;
    *r ^= ((*l & 0xFF00FF00U) >> 8) | ((*l & 0x00FF00FFU) << 8);
    *l += *r;
    *r ^= w_rotl32(*l, 3);
    *l += *r;
    *r ^= w_rotr32(*l, 2);
    *l += *r;
}

typedef struct {
    uint32_t l, r;
    uint8_t  buf[4];
    size_t   pos;
} michael_ctx_t;

static void michael_append(michael_ctx_t *mc, const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; i++) {
        mc->buf[mc->pos++] = data[i];
        if (mc->pos == 4) {
            mc->l ^= w_rd32le(mc->buf);
            michael_block(&mc->l, &mc->r);
            mc->pos = 0;
        }
    }
}

void wpa_michael_mic(const uint8_t key[8],
                     const uint8_t da[6], const uint8_t sa[6], uint8_t priority,
                     const uint8_t *data, size_t len,
                     uint8_t out_mic[WPA_TKIP_MIC_LEN]) {
    michael_ctx_t mc;
    mc.l = w_rd32le(key);
    mc.r = w_rd32le(key + 4);
    mc.pos = 0;

    uint8_t hdr[16];
    WPA2_MEMCPY(hdr, da, 6);
    WPA2_MEMCPY(hdr + 6, sa, 6);
    hdr[12] = priority;
    hdr[13] = 0; hdr[14] = 0; hdr[15] = 0;
    michael_append(&mc, hdr, 16);
    if (len && data) michael_append(&mc, data, len);

    /* IEEE 802.11i padding: 0x5A followed by 4..7 zero bytes to align to 4 */
    static const uint8_t pad[8] = { 0x5A,0,0,0,0,0,0,0 };
    size_t pad_len = 5U + ((4U - ((mc.pos + 5U) & 3U)) & 3U);
    michael_append(&mc, pad, pad_len);

    w_wr32le(out_mic, mc.l);
    w_wr32le(out_mic + 4, mc.r);
}

/* ==================== TKIP Key Mixing (IEEE 802.11i 8.3.2.2) ==================== */
/* IEEE 802.11i TKIP S-box derived directly from AES S-box:
 *   Sbox[x] = (xtime(aes_sbox[x]) << 8) | (aes_sbox[x] ^ xtime(aes_sbox[x])) */
static uint16_t tkip_s1(uint8_t x) {
    uint8_t s = g_aes_sbox[x];
    uint8_t s2 = aes_xtime(s);
    return (uint16_t)(((uint16_t)s2 << 8) | (uint16_t)(s ^ s2));
}

static uint16_t tkip_s16(uint16_t x) {
    /* IEEE 802.11i S(x) = Sbox_lo_hi(lo) ^ swap(Sbox_lo_hi(hi)) */
    uint16_t lo = tkip_s1((uint8_t)(x & 0xFFU));
    uint16_t hi = tkip_s1((uint8_t)(x >> 8));
    return (uint16_t)(lo ^ (uint16_t)((hi << 8) | (hi >> 8)));
}

void wpa_tkip_mix_p1(const uint8_t tk[16], const uint8_t ta[6], uint32_t iv32, uint16_t p1k[5]) {
    p1k[0] = (uint16_t)(iv32 & 0xFFFFU);
    p1k[1] = (uint16_t)(iv32 >> 16);
    p1k[2] = w_rd16le(ta + 0);
    p1k[3] = w_rd16le(ta + 2);
    p1k[4] = w_rd16le(ta + 4);
    for (int i = 0; i < 8; i++) {
        int j = 2 * (i & 1);
        p1k[0] = (uint16_t)(p1k[0] + tkip_s16((uint16_t)(p1k[4] ^ w_rd16le(tk + 0 + j))));
        p1k[1] = (uint16_t)(p1k[1] + tkip_s16((uint16_t)(p1k[0] ^ w_rd16le(tk + 4 + j))));
        p1k[2] = (uint16_t)(p1k[2] + tkip_s16((uint16_t)(p1k[1] ^ w_rd16le(tk + 8 + j))));
        p1k[3] = (uint16_t)(p1k[3] + tkip_s16((uint16_t)(p1k[2] ^ w_rd16le(tk + 12 + j))));
        p1k[4] = (uint16_t)(p1k[4] + tkip_s16((uint16_t)(p1k[3] ^ w_rd16le(tk + 0 + j))) + (uint16_t)i);
    }
}

void wpa_tkip_mix_p2(const uint8_t tk[16], const uint16_t p1k[5], uint16_t iv16, uint8_t rc4key[16]) {
    uint16_t ppk[6];
    ppk[0] = p1k[0];
    ppk[1] = p1k[1];
    ppk[2] = p1k[2];
    ppk[3] = p1k[3];
    ppk[4] = p1k[4];
    ppk[5] = (uint16_t)(p1k[4] + iv16);

    ppk[0] = (uint16_t)(ppk[0] + tkip_s16((uint16_t)(ppk[5] ^ w_rd16le(tk + 0))));
    ppk[1] = (uint16_t)(ppk[1] + tkip_s16((uint16_t)(ppk[0] ^ w_rd16le(tk + 2))));
    ppk[2] = (uint16_t)(ppk[2] + tkip_s16((uint16_t)(ppk[1] ^ w_rd16le(tk + 4))));
    ppk[3] = (uint16_t)(ppk[3] + tkip_s16((uint16_t)(ppk[2] ^ w_rd16le(tk + 6))));
    ppk[4] = (uint16_t)(ppk[4] + tkip_s16((uint16_t)(ppk[3] ^ w_rd16le(tk + 8))));
    ppk[5] = (uint16_t)(ppk[5] + tkip_s16((uint16_t)(ppk[4] ^ w_rd16le(tk + 10))));

    ppk[0] = (uint16_t)(ppk[0] + w_rotr16((uint16_t)(ppk[5] ^ w_rd16le(tk + 12)), 1));
    ppk[1] = (uint16_t)(ppk[1] + w_rotr16((uint16_t)(ppk[0] ^ w_rd16le(tk + 14)), 1));
    ppk[2] = (uint16_t)(ppk[2] + w_rotr16(ppk[1], 1));
    ppk[3] = (uint16_t)(ppk[3] + w_rotr16(ppk[2], 1));
    ppk[4] = (uint16_t)(ppk[4] + w_rotr16(ppk[3], 1));
    ppk[5] = (uint16_t)(ppk[5] + w_rotr16(ppk[4], 1));

    rc4key[0] = (uint8_t)(iv16 >> 8);
    rc4key[1] = (uint8_t)(((iv16 >> 8) | 0x20U) & 0x7FU);
    rc4key[2] = (uint8_t)(iv16 & 0xFFU);
    rc4key[3] = (uint8_t)(((ppk[5] ^ w_rd16le(tk)) >> 1) & 0xFFU);
    for (int i = 0; i < 6; i++) w_wr16le(rc4key + 4 + i * 2, ppk[i]);
}

int wpa_tkip_encrypt(const uint8_t tk32[WPA_TKIP_TK_LEN],
                     const uint8_t ta[6], const uint8_t da[6], const uint8_t sa[6],
                     uint8_t priority, uint64_t tsc48,
                     const uint8_t *pt, size_t pt_len,
                     uint8_t out_iv8[8], uint8_t *out_ct, size_t *out_ct_len) {
    if (!tk32 || !ta || !da || !sa || !out_iv8 || !out_ct || !out_ct_len) return -1;
    if (pt_len && !pt) return -1;

    uint16_t iv16 = (uint16_t)(tsc48 & 0xFFFFU);
    uint32_t iv32 = (uint32_t)((tsc48 >> 16) & 0xFFFFFFFFU);

    /* TKIP IV + ExtIV header (8 bytes) */
    out_iv8[0] = (uint8_t)(iv16 >> 8);
    out_iv8[1] = (uint8_t)(((iv16 >> 8) | 0x20U) & 0x7FU);
    out_iv8[2] = (uint8_t)(iv16 & 0xFFU);
    out_iv8[3] = 0x20U; /* ExtIV bit = 1, KeyID = 0 */
    w_wr32le(out_iv8 + 4, iv32);

    /* Assemble plaintext || Michael MIC (8B) || CRC-32 ICV (4B) */
    if (pt_len) WPA2_MEMCPY(out_ct, pt, pt_len);
    wpa_michael_mic(tk32 + 16, da, sa, priority, pt, pt_len, out_ct + pt_len);
    uint32_t icv = w_crc32(out_ct, pt_len + WPA_TKIP_MIC_LEN);
    w_wr32le(out_ct + pt_len + WPA_TKIP_MIC_LEN, icv);

    /* Derive per-packet 128-bit RC4 key & encrypt */
    uint16_t p1k[5];
    uint8_t rc4key[16];
    wpa_tkip_mix_p1(tk32, ta, iv32, p1k);
    wpa_tkip_mix_p2(tk32, p1k, iv16, rc4key);
    size_t total = pt_len + WPA_TKIP_MIC_LEN + 4U;
    wpa_rc4_crypt(rc4key, 16, 0, out_ct, total, out_ct);
    *out_ct_len = total;
    return 0;
}

int wpa_tkip_decrypt(const uint8_t tk32[WPA_TKIP_TK_LEN],
                     const uint8_t ta[6], const uint8_t da[6], const uint8_t sa[6],
                     uint8_t priority, const uint8_t iv8[8],
                     const uint8_t *ct, size_t ct_len,
                     uint8_t *out_pt, size_t *out_pt_len,
                     uint64_t *out_tsc48) {
    if (!tk32 || !ta || !da || !sa || !iv8 || !ct || !out_pt || !out_pt_len) return -1;
    if (ct_len < WPA_TKIP_MIC_LEN + 4U || (iv8[3] & 0x20U) == 0) return -1;

    uint16_t iv16 = (uint16_t)(((uint16_t)iv8[0] << 8) | (uint16_t)iv8[2]);
    uint32_t iv32 = w_rd32le(iv8 + 4);
    uint64_t tsc = ((uint64_t)iv32 << 16) | (uint64_t)iv16;

    uint16_t p1k[5];
    uint8_t rc4key[16];
    wpa_tkip_mix_p1(tk32, ta, iv32, p1k);
    wpa_tkip_mix_p2(tk32, p1k, iv16, rc4key);

    /* Decrypt into out_pt (must hold ct_len bytes temporarily; caller provides or use stack tail) */
    uint8_t tail[12];
    size_t pt_len = ct_len - WPA_TKIP_MIC_LEN - 4U;
    if (pt_len) {
        /* Decrypt payload + tail in one RC4 pass */
        uint8_t s[256];
        for (int i = 0; i < 256; i++) s[i] = (uint8_t)i;
        uint8_t j = 0;
        for (int i = 0; i < 256; i++) {
            j = (uint8_t)(j + s[i] + rc4key[i & 15]);
            uint8_t tmp = s[i]; s[i] = s[j]; s[j] = tmp;
        }
        uint8_t ii = 0; j = 0;
        for (size_t k = 0; k < ct_len; k++) {
            ii = (uint8_t)(ii + 1U);
            j = (uint8_t)(j + s[ii]);
            uint8_t tmp = s[ii]; s[ii] = s[j]; s[j] = tmp;
            uint8_t b = (uint8_t)(ct[k] ^ s[(uint8_t)(s[ii] + s[j])]);
            if (k < pt_len) out_pt[k] = b;
            else tail[k - pt_len] = b;
        }
    } else {
        wpa_rc4_crypt(rc4key, 16, 0, ct, 12, tail);
    }

    /* Verify ICV (CRC-32 over plaintext || Michael MIC) */
    uint32_t crc = 0xFFFFFFFFU;
    for (size_t i = 0; i < pt_len; i++) {
        crc ^= out_pt[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1U);
            crc = (crc >> 1) ^ (0xEDB88320U & mask);
        }
    }
    for (size_t i = 0; i < WPA_TKIP_MIC_LEN; i++) {
        crc ^= tail[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1U);
            crc = (crc >> 1) ^ (0xEDB88320U & mask);
        }
    }
    crc = ~crc;
    if (crc != w_rd32le(tail + WPA_TKIP_MIC_LEN)) {
        if (pt_len) WPA2_MEMSET(out_pt, 0, pt_len);
        return -2; /* ICV mismatch */
    }

    /* Verify Michael MIC with RX MIC key (tk32 + 24) */
    uint8_t expected_mic[WPA_TKIP_MIC_LEN];
    wpa_michael_mic(tk32 + 24, da, sa, priority, out_pt, pt_len, expected_mic);
    if (!w_ct_eq(expected_mic, tail, WPA_TKIP_MIC_LEN)) {
        if (pt_len) WPA2_MEMSET(out_pt, 0, pt_len);
        return -3; /* Michael MIC failure -> triggers TKIP countermeasures */
    }

    *out_pt_len = pt_len;
    if (out_tsc48) *out_tsc48 = tsc;
    return 0;
}

/* ==================== AES-128-CCMP (RFC 3610, L=2, M=8) ==================== */
static void ccmp_cbc_mac(const uint8_t tk[16], const uint8_t nonce[13],
                         const uint8_t *aad, size_t aad_len,
                         const uint8_t *pt, size_t pt_len, uint8_t mac[8]) {
    uint8_t b[16], x[16];
    WPA2_MEMSET(x, 0, 16);
    b[0] = (uint8_t)((aad_len ? 0x40U : 0x00U) | (3U << 3) | 1U);
    WPA2_MEMCPY(b + 1, nonce, 13);
    b[14] = (uint8_t)((pt_len >> 8) & 0xFFU);
    b[15] = (uint8_t)(pt_len & 0xFFU);
    wpa2_aes128_encrypt_block(tk, b, x);

    if (aad_len > 0 && aad) {
        size_t pos = 0;
        WPA2_MEMSET(b, 0, 16);
        b[0] = (uint8_t)((aad_len >> 8) & 0xFFU);
        b[1] = (uint8_t)(aad_len & 0xFFU);
        size_t take = (aad_len < 14) ? aad_len : 14;
        WPA2_MEMCPY(b + 2, aad, take);
        pos += take;
        for (int i = 0; i < 16; i++) x[i] ^= b[i];
        wpa2_aes128_encrypt_block(tk, x, x);
        while (pos < aad_len) {
            WPA2_MEMSET(b, 0, 16);
            take = aad_len - pos;
            if (take > 16) take = 16;
            WPA2_MEMCPY(b, aad + pos, take);
            pos += take;
            for (int i = 0; i < 16; i++) x[i] ^= b[i];
            wpa2_aes128_encrypt_block(tk, x, x);
        }
    }

    size_t pos = 0;
    while (pos < pt_len) {
        WPA2_MEMSET(b, 0, 16);
        size_t take = pt_len - pos;
        if (take > 16) take = 16;
        WPA2_MEMCPY(b, pt + pos, take);
        pos += take;
        for (int i = 0; i < 16; i++) x[i] ^= b[i];
        wpa2_aes128_encrypt_block(tk, x, x);
    }
    WPA2_MEMCPY(mac, x, 8);
}

static void ccmp_ctr_crypt(const uint8_t tk[16], const uint8_t nonce[13],
                           const uint8_t *in, size_t len, uint8_t *out, uint8_t s0[16]) {
    uint8_t ctr[16], stream[16];
    ctr[0] = 0x01U; /* L - 1 = 1 */
    WPA2_MEMCPY(ctr + 1, nonce, 13);
    ctr[14] = 0; ctr[15] = 0;
    wpa2_aes128_encrypt_block(tk, ctr, s0);

    size_t pos = 0;
    uint16_t blk = 1U;
    while (pos < len) {
        ctr[14] = (uint8_t)(blk >> 8);
        ctr[15] = (uint8_t)(blk & 0xFFU);
        blk++;
        wpa2_aes128_encrypt_block(tk, ctr, stream);
        size_t take = len - pos;
        if (take > 16) take = 16;
        for (size_t i = 0; i < take; i++) out[pos + i] = (uint8_t)(in[pos + i] ^ stream[i]);
        pos += take;
    }
}

int wpa2_ccmp_encrypt(const uint8_t tk[16], const uint8_t nonce[13],
                      const uint8_t *aad, size_t aad_len,
                      const uint8_t *pt, size_t pt_len,
                      uint8_t *ct, uint8_t mic[8]) {
    if (!tk || !nonce || !mic || (pt_len && (!pt || !ct))) return -1;
    uint8_t raw_mac[8], s0[16];
    ccmp_cbc_mac(tk, nonce, aad, aad_len, pt, pt_len, raw_mac);
    ccmp_ctr_crypt(tk, nonce, pt, pt_len, ct, s0);
    for (int i = 0; i < 8; i++) mic[i] = (uint8_t)(raw_mac[i] ^ s0[i]);
    return 0;
}

int wpa2_ccmp_decrypt(const uint8_t tk[16], const uint8_t nonce[13],
                      const uint8_t *aad, size_t aad_len,
                      const uint8_t *ct, size_t ct_len,
                      const uint8_t mic[8], uint8_t *pt) {
    if (!tk || !nonce || !mic || (ct_len && (!ct || !pt))) return -1;
    uint8_t s0[16], raw_mac[8], calc_mic[8];
    ccmp_ctr_crypt(tk, nonce, ct, ct_len, pt, s0);
    ccmp_cbc_mac(tk, nonce, aad, aad_len, pt, ct_len, raw_mac);
    for (int i = 0; i < 8; i++) calc_mic[i] = (uint8_t)(raw_mac[i] ^ s0[i]);
    if (!w_ct_eq(calc_mic, mic, 8)) {
        if (ct_len) WPA2_MEMSET(pt, 0, ct_len);
        return -2;
    }
    return 0;
}

/* ==================== RSN (WPA2) & WPA1 Information Elements ==================== */
static const uint8_t g_rsn_oui[3]  = { 0x00, 0x0F, 0xAC };
static const uint8_t g_wpa1_oui[3] = { 0x00, 0x50, 0xF2 };

size_t wpa_build_rsn_ie(uint8_t *out, size_t cap, wpa_cipher_t pairwise, wpa_cipher_t group) {
    if (!out || cap < 22) return 0;
    out[0] = 0x30U; /* Element ID: RSN */
    out[1] = 20U;   /* Length */
    out[2] = 0x01U; out[3] = 0x00U; /* Version 1 */
    WPA2_MEMCPY(out + 4, g_rsn_oui, 3); out[7] = (uint8_t)group;
    out[8] = 0x01U; out[9] = 0x00U; /* Pairwise count = 1 */
    WPA2_MEMCPY(out + 10, g_rsn_oui, 3); out[13] = (uint8_t)pairwise;
    out[14] = 0x01U; out[15] = 0x00U; /* AKM count = 1 */
    WPA2_MEMCPY(out + 16, g_rsn_oui, 3); out[19] = (uint8_t)WPA_AKM_PSK;
    out[20] = 0x00U; out[21] = 0x00U; /* RSN Capabilities */
    return 22U;
}

int wpa_parse_rsn_ie(const uint8_t *ie, size_t ie_len, wpa_ie_info_t *out) {
    if (!ie || !out || ie_len < 20 || ie[0] != 0x30U) return -1;
    size_t elen = ie[1];
    if (elen + 2U > ie_len || elen < 18) return -1;
    WPA2_MEMSET(out, 0, sizeof(*out));
    out->proto = WPA_PROTO_WPA2;
    out->version = w_rd16le(ie + 2);
    if (out->version != 1U) return -1;
    if (!w_ct_eq(ie + 4, g_rsn_oui, 3)) return -1;
    out->group = (wpa_cipher_t)ie[7];
    uint16_t pc = w_rd16le(ie + 8);
    size_t off = 10;
    if (pc == 0 || off + (size_t)pc * 4U + 2U > elen + 2U) return -1;
    wpa_cipher_t best_pw = WPA_CIPHER_NONE;
    for (uint16_t i = 0; i < pc; i++) {
        if (w_ct_eq(ie + off, g_rsn_oui, 3)) {
            wpa_cipher_t c = (wpa_cipher_t)ie[off + 3];
            if (c == WPA_CIPHER_CCMP) best_pw = WPA_CIPHER_CCMP;
            else if (c == WPA_CIPHER_TKIP && best_pw == WPA_CIPHER_NONE) best_pw = WPA_CIPHER_TKIP;
        }
        off += 4;
    }
    out->pairwise = best_pw;
    uint16_t ac = w_rd16le(ie + off); off += 2;
    if (ac == 0 || off + (size_t)ac * 4U > elen + 2U) return -1;
    for (uint16_t i = 0; i < ac; i++) {
        if (w_ct_eq(ie + off, g_rsn_oui, 3)) {
            if (ie[off + 3] == WPA_AKM_PSK) out->akm = WPA_AKM_PSK;
            else if (ie[off + 3] == WPA_AKM_SAE_SUITE && out->akm == WPA_AKM_NONE) out->akm = (wpa_akm_t)WPA_AKM_SAE_SUITE;
        }
        off += 4;
    }
    if (off + 2U <= elen + 2U) out->caps = w_rd16le(ie + off);
    return (out->pairwise != WPA_CIPHER_NONE && out->akm == WPA_AKM_PSK) ? 0 : -2;
}

size_t wpa_build_wpa1_ie(uint8_t *out, size_t cap, wpa_cipher_t pairwise, wpa_cipher_t group) {
    if (!out || cap < 24) return 0;
    out[0] = 0xDDU; /* Vendor Specific IE */
    out[1] = 22U;
    WPA2_MEMCPY(out + 2, g_wpa1_oui, 3); out[5] = 0x01U; /* WPA1 OUI Type 1 */
    out[6] = 0x01U; out[7] = 0x00U; /* Version 1 */
    WPA2_MEMCPY(out + 8, g_wpa1_oui, 3); out[11] = (uint8_t)group;
    out[12] = 0x01U; out[13] = 0x00U;
    WPA2_MEMCPY(out + 14, g_wpa1_oui, 3); out[17] = (uint8_t)pairwise;
    out[18] = 0x01U; out[19] = 0x00U;
    WPA2_MEMCPY(out + 20, g_wpa1_oui, 3); out[23] = (uint8_t)WPA_AKM_PSK;
    return 24U;
}

int wpa_parse_wpa1_ie(const uint8_t *ie, size_t ie_len, wpa_ie_info_t *out) {
    if (!ie || !out || ie_len < 24 || ie[0] != 0xDDU) return -1;
    size_t elen = ie[1];
    if (elen + 2U > ie_len || elen < 22) return -1;
    if (!w_ct_eq(ie + 2, g_wpa1_oui, 3) || ie[5] != 0x01U) return -1;
    WPA2_MEMSET(out, 0, sizeof(*out));
    out->proto = WPA_PROTO_WPA1;
    out->version = w_rd16le(ie + 6);
    if (out->version != 1U) return -1;
    if (!w_ct_eq(ie + 8, g_wpa1_oui, 3)) return -1;
    out->group = (wpa_cipher_t)ie[11];
    uint16_t pc = w_rd16le(ie + 12);
    size_t off = 14;
    if (pc == 0 || off + (size_t)pc * 4U + 2U > elen + 2U) return -1;
    wpa_cipher_t best_pw = WPA_CIPHER_NONE;
    for (uint16_t i = 0; i < pc; i++) {
        if (w_ct_eq(ie + off, g_wpa1_oui, 3)) {
            wpa_cipher_t c = (wpa_cipher_t)ie[off + 3];
            if (c == WPA_CIPHER_CCMP) best_pw = WPA_CIPHER_CCMP;
            else if (c == WPA_CIPHER_TKIP && best_pw == WPA_CIPHER_NONE) best_pw = WPA_CIPHER_TKIP;
        }
        off += 4;
    }
    out->pairwise = best_pw;
    uint16_t ac = w_rd16le(ie + off); off += 2;
    if (ac == 0 || off + (size_t)ac * 4U > elen + 2U) return -1;
    for (uint16_t i = 0; i < ac; i++) {
        if (w_ct_eq(ie + off, g_wpa1_oui, 3) && ie[off + 3] == WPA_AKM_PSK) out->akm = WPA_AKM_PSK;
        off += 4;
    }
    return (out->pairwise != WPA_CIPHER_NONE && out->akm == WPA_AKM_PSK) ? 0 : -2;
}

int wpa_parse_beacon_ies(uint16_t cap_info, const uint8_t *ies, size_t ies_len,
                         wpa_beacon_info_t *out) {
    if (!out || (ies_len > 0 && !ies)) return -1;
    WPA2_MEMSET(out, 0, sizeof(*out));
    out->has_privacy = (cap_info & 0x0010U) != 0U;
    out->hidden = true;

    size_t off = 0;
    while (off + 2U <= ies_len) {
        uint8_t id = ies[off];
        uint8_t elen = ies[off + 1U];
        if (off + 2U + elen > ies_len) break;
        const uint8_t *payload = ies + off + 2U;

        if (id == 0x00U) { /* SSID */
            if (elen == 0) {
                out->hidden = true;
                out->ssid[0] = '\0';
            } else {
                size_t cp = (elen > 32U) ? 32U : (size_t)elen;
                bool all_zero = true;
                for (size_t i = 0; i < cp; i++) {
                    if (payload[i] != 0) all_zero = false;
                    out->ssid[i] = (char)payload[i];
                }
                out->ssid[cp] = '\0';
                out->hidden = all_zero;
            }
        } else if (id == 0x03U && elen >= 1U) { /* DS Parameter Set (channel) */
            out->channel = payload[0];
        } else if (id == 0x3DU && elen >= 1U && out->channel == 0) { /* HT Operation primary ch */
            out->channel = payload[0];
        } else if (id == 0x30U) { /* RSN (WPA2 / WPA3) */
            wpa_ie_info_t rsn;
            int rrc = wpa_parse_rsn_ie(ies + off, (size_t)elen + 2U, &rsn);
            if (rrc == 0) {
                out->has_wpa2 = true;
                out->rsn_ie = rsn;
            } else if (rrc == -2 && (uint32_t)rsn.akm == WPA_AKM_SAE_SUITE) {
                out->has_wpa3_sae = true;
                out->rsn_ie = rsn;
            }
        } else if (id == 0xDDU && elen >= 4U &&
                   w_ct_eq(payload, g_wpa1_oui, 3) && payload[3] == 0x01U) { /* WPA1 Vendor IE */
            wpa_ie_info_t w1;
            if (wpa_parse_wpa1_ie(ies + off, (size_t)elen + 2U, &w1) == 0) {
                out->has_wpa1 = true;
                out->wpa1_ie = w1;
            }
        }
        /* Check if RSN IE also contains AKM SAE alongside PSK (WPA2/WPA3 transition mode) */
        if (id == 0x30U && elen >= 18U) {
            uint16_t pc = w_rd16le(payload + 6U);
            size_t aoff = 8U + (size_t)pc * 4U;
            if (aoff + 2U <= elen) {
                uint16_t ac = w_rd16le(payload + aoff);
                aoff += 2U;
                for (uint16_t i = 0; i < ac && aoff + 4U <= elen; i++, aoff += 4U) {
                    if (w_ct_eq(payload + aoff, g_rsn_oui, 3) &&
                        payload[aoff + 3U] == WPA_AKM_SAE_SUITE) {
                        out->has_wpa3_sae = true;
                    }
                }
            }
        }
        off += 2U + elen;
    }

    /* Auto-negotiate strongest mutually supported protocol & cipher */
    if (out->has_wpa2) {
        out->best_proto    = WPA_PROTO_WPA2;
        out->best_pairwise = out->rsn_ie.pairwise;
        out->best_group    = out->rsn_ie.group;
    } else if (out->has_wpa1) {
        out->best_proto    = WPA_PROTO_WPA1;
        out->best_pairwise = out->wpa1_ie.pairwise;
        out->best_group    = out->wpa1_ie.group;
    } else if (out->has_privacy) {
        out->has_wep       = !out->has_wpa3_sae;
        out->best_proto    = WPA_PROTO_OPEN;
        out->best_pairwise = WPA_CIPHER_NONE;
        out->best_group    = WPA_CIPHER_NONE;
    } else {
        out->best_proto    = WPA_PROTO_OPEN;
        out->best_pairwise = WPA_CIPHER_NONE;
        out->best_group    = WPA_CIPHER_NONE;
    }
    return 0;
}

int wpa_extract_gtk_kde(const uint8_t *key_data, size_t key_data_len,
                        uint8_t *out_gtk, uint8_t *out_gtk_len, uint8_t *out_gtk_id) {
    if (!key_data || !out_gtk || !out_gtk_len || !out_gtk_id) return -1;
    size_t off = 0;
    while (off + 2U <= key_data_len) {
        uint8_t id = key_data[off];
        uint8_t len = key_data[off + 1];
        if (id == 0xDDU && len == 0) break; /* RFC/802.11i zero padding marker */
        if (off + 2U + len > key_data_len) break;
        if (id == 0xDDU && len >= 6U && w_ct_eq(key_data + off + 2, g_rsn_oui, 3) && key_data[off + 5] == 0x01U) {
            size_t gtk_bytes = (size_t)len - 6U;
            if (gtk_bytes == 16U || gtk_bytes == 32U) {
                *out_gtk_id = (uint8_t)(key_data[off + 6] & 0x03U);
                *out_gtk_len = (uint8_t)gtk_bytes;
                WPA2_MEMCPY(out_gtk, key_data + off + 8, gtk_bytes);
                return 0;
            }
        }
        off += 2U + len;
    }
    return -1;
}

/* ==================== EAPOL-Key Supplicant (WPA1 + WPA2) ==================== */
void wpa_ctx_init_ex(wpa2_ctx_t *ctx, wpa_proto_t proto,
                     wpa_cipher_t pairwise, wpa_cipher_t group,
                     const uint8_t aa[6], const uint8_t spa[6],
                     const uint8_t pmk[WPA2_PMK_LEN], const uint8_t snonce[WPA2_NONCE_LEN]) {
    WPA2_MEMSET(ctx, 0, sizeof(*ctx));
    ctx->proto = proto;
    ctx->pairwise_cipher = pairwise;
    ctx->group_cipher = group;
    WPA2_MEMCPY(ctx->aa, aa, 6);
    WPA2_MEMCPY(ctx->spa, spa, 6);
    WPA2_MEMCPY(ctx->pmk, pmk, WPA2_PMK_LEN);
    WPA2_MEMCPY(ctx->snonce, snonce, WPA2_NONCE_LEN);
    if (proto == WPA_PROTO_WPA1) {
        ctx->assoc_ie_len = (uint8_t)wpa_build_wpa1_ie(ctx->assoc_ie, sizeof(ctx->assoc_ie), pairwise, group);
        ctx->state = WPA2_STATE_WAIT_MSG1;
    } else if (proto == WPA_PROTO_WPA2) {
        ctx->assoc_ie_len = (uint8_t)wpa_build_rsn_ie(ctx->assoc_ie, sizeof(ctx->assoc_ie), pairwise, group);
        ctx->state = WPA2_STATE_WAIT_MSG1;
    } else {
        ctx->assoc_ie_len = 0;
        ctx->state = WPA2_STATE_ESTABLISHED;
    }
}

void wpa2_ctx_init(wpa2_ctx_t *ctx, const uint8_t aa[6], const uint8_t spa[6],
                   const uint8_t pmk[WPA2_PMK_LEN], const uint8_t snonce[WPA2_NONCE_LEN]) {
    wpa_ctx_init_ex(ctx, WPA_PROTO_WPA2, WPA_CIPHER_CCMP, WPA_CIPHER_CCMP, aa, spa, pmk, snonce);
}

void wpa_eapol_mic_for_proto(wpa_proto_t proto, const uint8_t kck[WPA2_KCK_LEN],
                             const uint8_t *eapol, size_t len, uint8_t out_mic[WPA2_MIC_LEN]) {
    if (proto == WPA_PROTO_WPA1) {
        wpa_hmac_md5(kck, WPA2_KCK_LEN, eapol, len, out_mic); /* WPA1 uses HMAC-MD5-128 */
    } else {
        uint8_t hmac[20];
        wpa2_hmac_sha1(kck, WPA2_KCK_LEN, eapol, len, hmac);
        WPA2_MEMCPY(out_mic, hmac, WPA2_MIC_LEN); /* WPA2 RSN uses HMAC-SHA1-128 */
    }
}

void wpa2_eapol_mic(const uint8_t kck[WPA2_KCK_LEN], const uint8_t *eapol, size_t len, uint8_t out_mic[WPA2_MIC_LEN]) {
    wpa_eapol_mic_for_proto(WPA_PROTO_WPA2, kck, eapol, len, out_mic);
}

size_t wpa_eapol_encode(const wpa_eapol_key_hdr_t *hdr, const uint8_t *key_data,
                        uint8_t *out_frame, size_t out_cap) {
    if (!hdr || !out_frame) return 0;
    size_t total = WPA_EAPOL_HDR_LEN + hdr->key_data_len;
    if (total > out_cap) return 0;
    out_frame[0] = hdr->eapol_ver ? hdr->eapol_ver : 1U;
    out_frame[1] = 3U; /* EAPOL-Key */
    w_wr16be(out_frame + 2, (uint16_t)(95U + hdr->key_data_len));
    out_frame[4] = hdr->desc_type;
    w_wr16be(out_frame + 5, hdr->key_info);
    w_wr16be(out_frame + 7, hdr->key_len);
    w_wr64be(out_frame + 9, hdr->replay_counter);
    WPA2_MEMCPY(out_frame + 17, hdr->nonce, WPA2_NONCE_LEN);
    WPA2_MEMCPY(out_frame + 49, hdr->key_iv, 16);
    WPA2_MEMCPY(out_frame + 65, hdr->key_rsc, 8);
    WPA2_MEMCPY(out_frame + 73, hdr->key_id, 8);
    WPA2_MEMCPY(out_frame + 81, hdr->key_mic, WPA2_MIC_LEN);
    w_wr16be(out_frame + 97, hdr->key_data_len);
    if (hdr->key_data_len && key_data) {
        WPA2_MEMCPY(out_frame + WPA_EAPOL_HDR_LEN, key_data, hdr->key_data_len);
    }
    return total;
}

int wpa_eapol_decode(const uint8_t *frame, size_t frame_len,
                     wpa_eapol_key_hdr_t *out_hdr, const uint8_t **out_key_data) {
    if (!frame || !out_hdr || frame_len < WPA_EAPOL_HDR_LEN) return -1;
    if (frame[1] != 3U) return -1; /* Not EAPOL-Key */
    uint16_t body_len = w_rd16be(frame + 2);
    if (body_len < 95U || (size_t)body_len + 4U > frame_len) return -1;
    uint16_t kd_len = w_rd16be(frame + 97);
    if (95U + (size_t)kd_len > body_len) return -1;

    out_hdr->eapol_ver      = frame[0];
    out_hdr->desc_type      = frame[4];
    out_hdr->key_info       = w_rd16be(frame + 5);
    out_hdr->key_len        = w_rd16be(frame + 7);
    out_hdr->replay_counter = w_rd64be(frame + 9);
    WPA2_MEMCPY(out_hdr->nonce, frame + 17, WPA2_NONCE_LEN);
    WPA2_MEMCPY(out_hdr->key_iv, frame + 49, 16);
    WPA2_MEMCPY(out_hdr->key_rsc, frame + 65, 8);
    WPA2_MEMCPY(out_hdr->key_id, frame + 73, 8);
    WPA2_MEMCPY(out_hdr->key_mic, frame + 81, WPA2_MIC_LEN);
    out_hdr->key_data_len   = kd_len;
    if (out_key_data) *out_key_data = frame + WPA_EAPOL_HDR_LEN;
    return 0;
}

int wpa2_handle_msg1(wpa2_ctx_t *ctx, const uint8_t anonce[WPA2_NONCE_LEN], uint64_t replay,
                     uint8_t out_mic[WPA2_MIC_LEN], const uint8_t *eapol_msg2_zeroed, size_t msg2_len) {
    if (!ctx || ctx->state != WPA2_STATE_WAIT_MSG1) return -1;
    WPA2_MEMCPY(ctx->anonce, anonce, WPA2_NONCE_LEN);
    ctx->replay_counter = replay;
    wpa2_derive_ptk(ctx->pmk, ctx->aa, ctx->spa, ctx->anonce, ctx->snonce, ctx->ptk);
    wpa_eapol_mic_for_proto(ctx->proto, ctx->ptk, eapol_msg2_zeroed, msg2_len, out_mic);
    ctx->state = WPA2_STATE_WAIT_MSG3;
    return 0;
}

int wpa2_handle_msg3(wpa2_ctx_t *ctx, uint64_t replay,
                     const uint8_t *eapol_msg3, size_t msg3_len,
                     const uint8_t msg3_mic[WPA2_MIC_LEN],
                     const uint8_t *eapol_msg4_zeroed, size_t msg4_len,
                     uint8_t out_msg4_mic[WPA2_MIC_LEN]) {
    if (!ctx || ctx->state != WPA2_STATE_WAIT_MSG3 || replay <= ctx->replay_counter) return -1;
    uint8_t expected[WPA2_MIC_LEN];
    wpa_eapol_mic_for_proto(ctx->proto, ctx->ptk, eapol_msg3, msg3_len, expected);
    if (!w_ct_eq(expected, msg3_mic, WPA2_MIC_LEN)) {
        ctx->state = WPA2_STATE_FAILED;
        return -2;
    }
    ctx->replay_counter = replay;
    wpa_eapol_mic_for_proto(ctx->proto, ctx->ptk, eapol_msg4_zeroed, msg4_len, out_msg4_mic);
    ctx->state = WPA2_STATE_ESTABLISHED;
    return 0;
}

static int wpa_verify_rx_mic(wpa_proto_t proto, const uint8_t kck[WPA2_KCK_LEN],
                             const uint8_t *rx_frame, size_t total_len,
                             const uint8_t rx_mic[WPA2_MIC_LEN]) {
    if (total_len < WPA_EAPOL_HDR_LEN || total_len > 512U) return -1;
    uint8_t copy[512];
    WPA2_MEMCPY(copy, rx_frame, total_len);
    WPA2_MEMSET(copy + 81, 0, WPA2_MIC_LEN);
    uint8_t expected[WPA2_MIC_LEN];
    wpa_eapol_mic_for_proto(proto, kck, copy, total_len, expected);
    return w_ct_eq(expected, rx_mic, WPA2_MIC_LEN) ? 0 : -2;
}

static int wpa_unpack_gtk_from_keydata(wpa2_ctx_t *ctx, const wpa_eapol_key_hdr_t *hdr,
                                       const uint8_t *kd, bool allow_raw_wpa1) {
    if (hdr->key_data_len == 0) return -1;
    if (hdr->key_data_len > 256U) return -1;
    uint8_t dec[256];
    size_t dec_len = 0;

    if (hdr->key_info & WPA_KEY_INFO_ENC_DATA) {
        if (ctx->proto == WPA_PROTO_WPA1) {
            /* WPA1 RC4 decryption: key = key_iv(16) || KEK(16), drop 256 bytes */
            uint8_t rc4k[32];
            WPA2_MEMCPY(rc4k, hdr->key_iv, 16);
            WPA2_MEMCPY(rc4k + 16, ctx->ptk + 16, 16);
            wpa_rc4_crypt(rc4k, 32, 256, kd, hdr->key_data_len, dec);
            dec_len = hdr->key_data_len;
        } else {
            /* WPA2 AES Key Unwrap (RFC 3394) using KEK */
            if (hdr->key_data_len < 24U || (hdr->key_data_len & 7U) != 0) return -1;
            if (wpa2_aes_key_unwrap(ctx->ptk + 16, kd, hdr->key_data_len, dec) != 0) return -2;
            dec_len = hdr->key_data_len - 8U;
        }
    } else {
        WPA2_MEMCPY(dec, kd, hdr->key_data_len);
        dec_len = hdr->key_data_len;
    }

    uint8_t gtk[WPA_GTK_MAX_LEN];
    uint8_t gtk_len = 0, gtk_id = 0;
    if (wpa_extract_gtk_kde(dec, dec_len, gtk, &gtk_len, &gtk_id) == 0) {
        WPA2_MEMCPY(ctx->gtk, gtk, gtk_len);
        ctx->gtk_len = gtk_len;
        ctx->gtk_id = gtk_id;
        ctx->gtk_installed = true;
        return 0;
    }
    if (allow_raw_wpa1 && (dec_len == 16U || dec_len == 32U)) {
        WPA2_MEMCPY(ctx->gtk, dec, dec_len);
        ctx->gtk_len = (uint8_t)dec_len;
        ctx->gtk_id = (uint8_t)((hdr->key_info & WPA_KEY_INFO_IDX_MASK) >> WPA_KEY_INFO_IDX_SHIFT);
        ctx->gtk_installed = true;
        return 0;
    }
    return -1;
}

int wpa_supplicant_rx_eapol(wpa2_ctx_t *ctx,
                            const uint8_t *rx_frame, size_t rx_len,
                            uint8_t *out_reply, size_t out_cap, size_t *out_reply_len) {
    if (!ctx || !rx_frame || !out_reply || !out_reply_len) return -1;
    if (ctx->countermeasure) return -4;

    wpa_eapol_key_hdr_t hdr;
    const uint8_t *kd = NULL;
    if (wpa_eapol_decode(rx_frame, rx_len, &hdr, &kd) != 0) return -1;

    uint16_t ver = (uint16_t)(hdr.key_info & WPA_KEY_INFO_VER_MASK);
    wpa_proto_t frame_proto = (hdr.desc_type == WPA_KEY_DESC_WPA1 || ver == WPA_KEY_INFO_VER_WPA1)
                              ? WPA_PROTO_WPA1 : WPA_PROTO_WPA2;
    if (frame_proto != ctx->proto) return -1;
    if ((hdr.key_info & WPA_KEY_INFO_ACK) == 0) return -1; /* Supplicant expects ACK=1 */

    size_t frame_wire_len = WPA_EAPOL_HDR_LEN + hdr.key_data_len;
    bool is_pair = (hdr.key_info & WPA_KEY_INFO_TYPE_PAIR) != 0;
    bool has_mic = (hdr.key_info & WPA_KEY_INFO_MIC) != 0;
    uint16_t expected_ver = (ctx->proto == WPA_PROTO_WPA1) ? WPA_KEY_INFO_VER_WPA1 : WPA_KEY_INFO_VER_WPA2;

    if (is_pair && !has_mic) {
        /* 4-Way Handshake Message 1 (allow AP retry with >= replay during WAIT_MSG3) */
        if (ctx->state == WPA2_STATE_WAIT_MSG3 && hdr.replay_counter < ctx->replay_counter) return -3;
        if (ctx->state == WPA2_STATE_ESTABLISHED && hdr.replay_counter <= ctx->replay_counter) return -3;
        WPA2_MEMCPY(ctx->anonce, hdr.nonce, WPA2_NONCE_LEN);
        ctx->replay_counter = hdr.replay_counter;
        wpa2_derive_ptk(ctx->pmk, ctx->aa, ctx->spa, ctx->anonce, ctx->snonce, ctx->ptk);

        wpa_eapol_key_hdr_t m2;
        WPA2_MEMSET(&m2, 0, sizeof(m2));
        m2.eapol_ver = hdr.eapol_ver;
        m2.desc_type = hdr.desc_type;
        m2.key_info  = (uint16_t)(expected_ver | WPA_KEY_INFO_TYPE_PAIR | WPA_KEY_INFO_MIC);
        m2.replay_counter = hdr.replay_counter;
        WPA2_MEMCPY(m2.nonce, ctx->snonce, WPA2_NONCE_LEN);
        m2.key_data_len = ctx->assoc_ie_len;

        size_t len = wpa_eapol_encode(&m2, ctx->assoc_ie, out_reply, out_cap);
        if (!len) return -1;
        wpa_eapol_mic_for_proto(ctx->proto, ctx->ptk, out_reply, len, out_reply + 81);
        ctx->state = WPA2_STATE_WAIT_MSG3;
        *out_reply_len = len;
        return 0;
    }

    if (is_pair && has_mic) {
        /* 4-Way Handshake Message 3 */
        if (ctx->state != WPA2_STATE_WAIT_MSG3) return -1;
        if (hdr.replay_counter <= ctx->replay_counter) return -3;
        if (wpa_verify_rx_mic(ctx->proto, ctx->ptk, rx_frame, frame_wire_len, hdr.key_mic) != 0) {
            ctx->state = WPA2_STATE_FAILED;
            return -2;
        }
        /* Unwrap GTK when present (WPA2 always carries GTK KDE; WPA1 may send it in Msg3 or Group Msg1) */
        if (hdr.key_data_len > 0 && (hdr.key_info & WPA_KEY_INFO_ENC_DATA)) {
            if (wpa_unpack_gtk_from_keydata(ctx, &hdr, kd, ctx->proto == WPA_PROTO_WPA1) != 0 &&
                ctx->proto == WPA_PROTO_WPA2) {
                /* Only fail hard if no valid GTK KDE was found in encrypted WPA2 Msg3 */
                return -2;
            }
        }
        ctx->replay_counter = hdr.replay_counter;

        wpa_eapol_key_hdr_t m4;
        WPA2_MEMSET(&m4, 0, sizeof(m4));
        m4.eapol_ver = hdr.eapol_ver;
        m4.desc_type = hdr.desc_type;
        m4.key_info  = (uint16_t)(expected_ver | WPA_KEY_INFO_TYPE_PAIR | WPA_KEY_INFO_MIC | WPA_KEY_INFO_SECURE);
        m4.replay_counter = hdr.replay_counter;
        size_t len = wpa_eapol_encode(&m4, NULL, out_reply, out_cap);
        if (!len) return -1;
        wpa_eapol_mic_for_proto(ctx->proto, ctx->ptk, out_reply, len, out_reply + 81);
        ctx->state = WPA2_STATE_ESTABLISHED;
        *out_reply_len = len;
        return 0;
    }

    if (!is_pair && has_mic) {
        /* Group Key Handshake Message 1 (GTK installation / rekey) */
        if (ctx->state != WPA2_STATE_ESTABLISHED) return -1;
        if (hdr.replay_counter <= ctx->replay_counter) return -3;
        if (wpa_verify_rx_mic(ctx->proto, ctx->ptk, rx_frame, frame_wire_len, hdr.key_mic) != 0) {
            return -2;
        }
        if (wpa_unpack_gtk_from_keydata(ctx, &hdr, kd, ctx->proto == WPA_PROTO_WPA1) != 0) {
            return -2;
        }
        ctx->g_pn_rx = 0;
        ctx->replay_counter = hdr.replay_counter;

        wpa_eapol_key_hdr_t gm2;
        WPA2_MEMSET(&gm2, 0, sizeof(gm2));
        gm2.eapol_ver = hdr.eapol_ver;
        gm2.desc_type = hdr.desc_type;
        gm2.key_info  = (uint16_t)(expected_ver | WPA_KEY_INFO_MIC | WPA_KEY_INFO_SECURE |
                                   (hdr.key_info & WPA_KEY_INFO_IDX_MASK));
        gm2.replay_counter = hdr.replay_counter;
        size_t len = wpa_eapol_encode(&gm2, NULL, out_reply, out_cap);
        if (!len) return -1;
        wpa_eapol_mic_for_proto(ctx->proto, ctx->ptk, out_reply, len, out_reply + 81);
        *out_reply_len = len;
        return 0;
    }

    return -1;
}

/* ==================== Data Plane Wrappers (CCMP / TKIP) ==================== */
static void ccmp_build_nonce(uint8_t priority, const uint8_t ta[6], uint64_t pn48, uint8_t nonce[13]) {
    nonce[0] = (uint8_t)(priority & 0x0FU);
    WPA2_MEMCPY(nonce + 1, ta, 6);
    nonce[7]  = (uint8_t)((pn48 >> 40) & 0xFFU);
    nonce[8]  = (uint8_t)((pn48 >> 32) & 0xFFU);
    nonce[9]  = (uint8_t)((pn48 >> 24) & 0xFFU);
    nonce[10] = (uint8_t)((pn48 >> 16) & 0xFFU);
    nonce[11] = (uint8_t)((pn48 >> 8)  & 0xFFU);
    nonce[12] = (uint8_t)(pn48 & 0xFFU);
}

int wpa_ctx_encrypt_data(wpa2_ctx_t *ctx, uint8_t priority,
                         const uint8_t *pt, size_t pt_len,
                         uint8_t out_hdr8[8], uint8_t *out_ct, size_t *out_ct_len) {
    if (!ctx || ctx->state != WPA2_STATE_ESTABLISHED || ctx->countermeasure) return -1;
    if (!out_hdr8 || !out_ct || !out_ct_len) return -1;
    uint64_t pn = ++ctx->pn_tx;

    if (ctx->pairwise_cipher == WPA_CIPHER_TKIP) {
        return wpa_tkip_encrypt(ctx->ptk + 32, ctx->spa, ctx->aa, ctx->spa,
                                priority, pn, pt, pt_len, out_hdr8, out_ct, out_ct_len);
    }
    /* CCMP 8-byte header: PN0, PN1, 0, ExtIV(0x20), PN2, PN3, PN4, PN5 */
    out_hdr8[0] = (uint8_t)(pn & 0xFFU);
    out_hdr8[1] = (uint8_t)((pn >> 8) & 0xFFU);
    out_hdr8[2] = 0;
    out_hdr8[3] = 0x20U;
    out_hdr8[4] = (uint8_t)((pn >> 16) & 0xFFU);
    out_hdr8[5] = (uint8_t)((pn >> 24) & 0xFFU);
    out_hdr8[6] = (uint8_t)((pn >> 32) & 0xFFU);
    out_hdr8[7] = (uint8_t)((pn >> 40) & 0xFFU);
    uint8_t nonce[13], aad[22];
    ccmp_build_nonce(priority, ctx->spa, pn, nonce);
    WPA2_MEMSET(aad, 0, sizeof(aad));
    WPA2_MEMCPY(aad, ctx->aa, 6);
    WPA2_MEMCPY(aad + 6, ctx->spa, 6);
    if (wpa2_ccmp_encrypt(ctx->ptk + 32, nonce, aad, sizeof(aad),
                          pt, pt_len, out_ct, out_ct + pt_len) != 0) return -1;
    *out_ct_len = pt_len + WPA2_CCMP_MIC;
    return 0;
}

int wpa_ctx_decrypt_data(wpa2_ctx_t *ctx, bool is_group, uint8_t priority,
                         const uint8_t hdr8[8],
                         const uint8_t *ct, size_t ct_len,
                         uint8_t *out_pt, size_t *out_pt_len) {
    if (!ctx || ctx->state != WPA2_STATE_ESTABLISHED || ctx->countermeasure) return -1;
    if (!hdr8 || !ct || !out_pt || !out_pt_len) return -1;

    wpa_cipher_t cipher = is_group ? ctx->group_cipher : ctx->pairwise_cipher;
    const uint8_t *key = is_group ? ctx->gtk : (ctx->ptk + 32);
    if (is_group && !ctx->gtk_installed) return -1;

    if (cipher == WPA_CIPHER_TKIP) {
        uint64_t tsc = 0;
        int rc = wpa_tkip_decrypt(key, ctx->aa, ctx->spa, ctx->aa, priority,
                                  hdr8, ct, ct_len, out_pt, out_pt_len, &tsc);
        if (rc == -3) {
            ctx->mic_failures++;
            if (ctx->mic_failures >= 2U) ctx->countermeasure = true;
            return rc;
        }
        if (rc != 0) return rc;
        uint64_t *last_pn = is_group ? &ctx->g_pn_rx : &ctx->pn_rx;
        if (tsc <= *last_pn) {
            if (*out_pt_len) WPA2_MEMSET(out_pt, 0, *out_pt_len);
            return -5; /* replay */
        }
        *last_pn = tsc;
        return 0;
    }

    if (ct_len < WPA2_CCMP_MIC || (hdr8[3] & 0x20U) == 0) return -1;
    uint64_t pn =  (uint64_t)hdr8[0]        | ((uint64_t)hdr8[1] << 8)  |
                  ((uint64_t)hdr8[4] << 16) | ((uint64_t)hdr8[5] << 24) |
                  ((uint64_t)hdr8[6] << 32) | ((uint64_t)hdr8[7] << 40);
    uint64_t *last_pn = is_group ? &ctx->g_pn_rx : &ctx->pn_rx;
    if (pn <= *last_pn) return -5; /* replay */

    size_t pt_len = ct_len - WPA2_CCMP_MIC;
    uint8_t nonce[13], aad[22];
    ccmp_build_nonce(priority, ctx->aa, pn, nonce);
    WPA2_MEMSET(aad, 0, sizeof(aad));
    WPA2_MEMCPY(aad, ctx->spa, 6);
    WPA2_MEMCPY(aad + 6, ctx->aa, 6);
    if (wpa2_ccmp_decrypt(key, nonce, aad, sizeof(aad),
                          ct, pt_len, ct + pt_len, out_pt) != 0) return -2;
    *last_pn = pn;
    *out_pt_len = pt_len;
    return 0;
}

/* ==================== Self-Test (RFC / FIPS / IEEE 802.11i Vectors) ==================== */
bool wpa2_selftest(void) {
    /* 1. MD5("abc") - RFC 1321 */
    static const uint8_t md5_abc[16] = {
        0x90,0x01,0x50,0x98,0x3c,0xd2,0x4f,0xb0,0xd6,0x96,0x3f,0x7d,0x28,0xe1,0x7f,0x72
    };
    uint8_t d16[16], d20[20];
    wpa_md5((const uint8_t *)"abc", 3, d16);
    if (!w_ct_eq(d16, md5_abc, 16)) return false;

    /* 2. HMAC-MD5("Jefe", "what do ya want for nothing?") - RFC 2202 */
    static const uint8_t hmac_md5_exp[16] = {
        0x75,0x0c,0x78,0x3e,0x6a,0xb0,0xb5,0x03,0xea,0xa8,0x6e,0x31,0x0a,0x5d,0xb7,0x38
    };
    wpa_hmac_md5((const uint8_t *)"Jefe", 4,
                 (const uint8_t *)"what do ya want for nothing?", 28, d16);
    if (!w_ct_eq(d16, hmac_md5_exp, 16)) return false;

    /* 3. RC4(0102030405) first 16 bytes - RFC 6229 */
    static const uint8_t rc4_k[5] = { 1,2,3,4,5 };
    static const uint8_t rc4_exp[16] = {
        0xb2,0x39,0x63,0x05,0xf0,0x3d,0xc0,0x27,0xcc,0xc3,0x52,0x4a,0x0a,0x11,0x18,0xa8
    };
    wpa_rc4_crypt(rc4_k, 5, 0, NULL, 16, d16);
    if (!w_ct_eq(d16, rc4_exp, 16)) return false;

    /* 4. SHA-1("abc") - FIPS 180-4 */
    static const uint8_t sha1_abc[20] = {
        0xa9,0x99,0x3e,0x36,0x47,0x06,0x81,0x6a,0xba,0x3e,
        0x25,0x71,0x78,0x50,0xc2,0x6c,0x9c,0xd0,0xd8,0x9d
    };
    wpa2_sha1((const uint8_t *)"abc", 3, d20);
    if (!w_ct_eq(d20, sha1_abc, 20)) return false;

    /* 5. AES-128 encrypt/decrypt - FIPS 197 Appendix B */
    static const uint8_t aes_k[16]  = { 0x2b,0x7e,0x15,0x16,0x28,0xae,0xd2,0xa6,0xab,0xf7,0x15,0x88,0x09,0xcf,0x4f,0x3c };
    static const uint8_t aes_pt[16] = { 0x32,0x43,0xf6,0xa8,0x88,0x5a,0x30,0x8d,0x31,0x31,0x98,0xa2,0xe0,0x37,0x07,0x34 };
    static const uint8_t aes_ct[16] = { 0x39,0x25,0x84,0x1d,0x02,0xdc,0x09,0xfb,0xdc,0x11,0x85,0x97,0x19,0x6a,0x0b,0x32 };
    uint8_t out16[16];
    wpa2_aes128_encrypt_block(aes_k, aes_pt, out16);
    if (!w_ct_eq(out16, aes_ct, 16)) return false;
    wpa2_aes128_decrypt_block(aes_k, aes_ct, out16);
    if (!w_ct_eq(out16, aes_pt, 16)) return false;

    /* 6. RFC 3394 Section 4.1 AES-128 Key Wrap / Unwrap */
    static const uint8_t kw_kek[16] = { 0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0a,0x0b,0x0c,0x0d,0x0e,0x0f };
    static const uint8_t kw_pt[16]  = { 0x00,0x11,0x22,0x33,0x44,0x55,0x66,0x77,0x88,0x99,0xaa,0xbb,0xcc,0xdd,0xee,0xff };
    static const uint8_t kw_exp[24] = {
        0x1f,0xa6,0x8b,0x0a,0x81,0x12,0xb4,0x47,0xae,0xf3,0x4b,0xd8,
        0xfb,0x5a,0x7b,0x82,0x9d,0x3e,0x86,0x23,0x71,0xd2,0xcf,0xe5
    };
    uint8_t kw_out[24];
    if (wpa2_aes_key_wrap(kw_kek, kw_pt, 16, kw_out) != 0) return false;
    if (!w_ct_eq(kw_out, kw_exp, 24)) return false;
    if (wpa2_aes_key_unwrap(kw_kek, kw_exp, 24, out16) != 0) return false;
    if (!w_ct_eq(out16, kw_pt, 16)) return false;

    /* 7. PBKDF2-HMAC-SHA1 RFC 6070 ("password", "salt", 1) */
    static const uint8_t pb_exp[20] = {
        0x0c,0x60,0xc8,0x0f,0x96,0x1f,0x0e,0x71,0xf3,0xa9,
        0xb5,0x24,0xaf,0x60,0x12,0x06,0x2f,0xe0,0x37,0xa6
    };
    wpa2_pbkdf2_sha1((const uint8_t *)"password", 8, (const uint8_t *)"salt", 4, 1U, d20, 20);
    if (!w_ct_eq(d20, pb_exp, 20)) return false;

    /* 8. AES-128-CCMP encrypt/decrypt + tamper reject */
    static const uint8_t nonce[13] = { 0,1,2,3,4,5,6,7,8,9,10,11,12 };
    static const uint8_t aad[22]   = "AmI x64-80211i-Header";
    static const uint8_t msg[]     = "Hello WPA2-CCMP secure frame!";
    uint8_t ct[80], pt[80], mic[8];
    if (wpa2_ccmp_encrypt(aes_k, nonce, aad, 22, msg, sizeof(msg), ct, mic) != 0) return false;
    if (wpa2_ccmp_decrypt(aes_k, nonce, aad, 22, ct, sizeof(msg), mic, pt) != 0) return false;
    if (!w_ct_eq(pt, msg, sizeof(msg))) return false;
    ct[0] ^= 0x01U;
    if (wpa2_ccmp_decrypt(aes_k, nonce, aad, 22, ct, sizeof(msg), mic, pt) != -2) return false;

    /* 9. WPA1 TKIP (Michael + CRC32 + Phase1/2 + RC4) round-trip + tamper reject */
    uint8_t tk32_tx[32], tk32_rx[32], iv8[8];
    for (int i = 0; i < 32; i++) tk32_tx[i] = (uint8_t)(0x50 + i);
    /* Mirror TX MIC key (offset 16) into RX MIC key (offset 24) for loopback verification */
    WPA2_MEMCPY(tk32_rx, tk32_tx, 16);
    WPA2_MEMCPY(tk32_rx + 16, tk32_tx + 24, 8);
    WPA2_MEMCPY(tk32_rx + 24, tk32_tx + 16, 8);
    uint8_t aa[6] = { 0xAA,0xBB,0xCC,0x01,0x02,0x03 }, spa[6] = { 0x11,0x22,0x33,0x04,0x05,0x06 };
    size_t ct_len = 0, pt_len = 0;
    uint64_t tsc_out = 0;
    if (wpa_tkip_encrypt(tk32_tx, spa, aa, spa, 0, 0x000000010002ULL, msg, sizeof(msg), iv8, ct, &ct_len) != 0)
        return false;
    if (wpa_tkip_decrypt(tk32_rx, spa, aa, spa, 0, iv8, ct, ct_len, pt, &pt_len, &tsc_out) != 0)
        return false;
    if (pt_len != sizeof(msg) || tsc_out != 0x000000010002ULL || !w_ct_eq(pt, msg, sizeof(msg)))
        return false;
    ct[0] ^= 0x01U;
    if (wpa_tkip_decrypt(tk32_rx, spa, aa, spa, 0, iv8, ct, ct_len, pt, &pt_len, &tsc_out) >= 0)
        return false;

    /* 10. RSN / WPA1 IE build + parse */
    uint8_t ie[32];
    wpa_ie_info_t info;
    size_t ie_len = wpa_build_rsn_ie(ie, sizeof(ie), WPA_CIPHER_CCMP, WPA_CIPHER_CCMP);
    if (ie_len != 22 || wpa_parse_rsn_ie(ie, ie_len, &info) != 0 || info.pairwise != WPA_CIPHER_CCMP)
        return false;
    ie_len = wpa_build_wpa1_ie(ie, sizeof(ie), WPA_CIPHER_TKIP, WPA_CIPHER_TKIP);
    if (ie_len != 24 || wpa_parse_wpa1_ie(ie, ie_len, &info) != 0 || info.pairwise != WPA_CIPHER_TKIP)
        return false;

    /* 11. Legacy EAPOL-Key 4-Way Handshake state machine */
    uint8_t pmk[32], an[32], sn[32], m2mic[16], m3mic[16], m4mic[16], eap[32];
    WPA2_MEMSET(pmk, 0x42, 32); WPA2_MEMSET(an, 0x12, 32); WPA2_MEMSET(sn, 0x34, 32);
    WPA2_MEMSET(eap, 0x00, sizeof(eap));
    wpa2_ctx_t ctx;
    wpa2_ctx_init(&ctx, aa, spa, pmk, sn);
    if (wpa2_handle_msg1(&ctx, an, 1ULL, m2mic, eap, sizeof(eap)) != 0) return false;
    wpa2_eapol_mic(ctx.ptk, eap, sizeof(eap), m3mic);
    if (wpa2_handle_msg3(&ctx, 2ULL, eap, sizeof(eap), m3mic, eap, sizeof(eap), m4mic) != 0) return false;
    if (ctx.state != WPA2_STATE_ESTABLISHED) return false;
    return true;
}

void wpa2_driver_init(void) {
    bool ok = wpa2_selftest();
    WPA2_LOG("[WPA2] IEEE 802.11i WPA1/WPA2 engine %s (MD5/HMAC-MD5/RC4/Michael/TKIP + SHA1/PBKDF2/PRF512/AES-128-CCMP/AES-KW/4-Way+GTK).\n",
             ok ? "OK" : "FAIL");
}
