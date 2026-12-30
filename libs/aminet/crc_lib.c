/* Clean-room crc.library v2.0 (CRC16-CCITT, CRC16-IBM, CRC32, Adler32, FNV1a, MD5, SHA-1, SHA-256).
 * On-disk 68k Hunk shared library — 0 B ROM cost.
 * LVOs: -30..-78 (9 functions).
 */
#include "zlib_core.h"

static inline ULONG rotl32(ULONG x, int n) { return (x << n) | (x >> (32 - n)); }
static inline ULONG rotr32(ULONG x, int n) { return (x >> n) | (x << (32 - n)); }

struct Library *crc_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 2;
    lib->lib_Revision = 0;
    return lib;
}

UWORD c_CRC_CRC16_CCITT(const UBYTE *buf, ULONG len, ULONG init) {
    UWORD crc = (UWORD)init;
    if (!buf) return crc;
    for (ULONG i = 0; i < len; i++) {
        crc ^= (UWORD)((UWORD)buf[i] << 8);
        for (int b = 0; b < 8; b++) crc = (crc & 0x8000U) ? (UWORD)((crc << 1) ^ 0x1021U) : (UWORD)(crc << 1);
    }
    return crc;
}
UWORD c_CRC_CRC16_IBM(const UBYTE *buf, ULONG len, ULONG init) {
    return zc_crc16(0xA001U, (UWORD)init, buf, len);
}
ULONG c_CRC_CRC32(const UBYTE *buf, ULONG len, ULONG init) {
    return zc_crc32(init, buf, len);
}
ULONG c_CRC_Adler32(const UBYTE *buf, ULONG len, ULONG init) {
    return zc_adler32(init, buf, len);
}
ULONG c_CRC_FNV1a32(const UBYTE *buf, ULONG len) {
    ULONG h = 2166136261UL;
    if (!buf) return h;
    for (ULONG i = 0; i < len; i++) { h ^= (ULONG)buf[i]; h *= 16777619UL; }
    return h;
}

/* RFC 1321 MD5 */
static void md5_block(ULONG st[4], const UBYTE blk[64]) {
    static const UBYTE r[64] = {
        7,12,17,22,7,12,17,22,7,12,17,22,7,12,17,22,
        5,9,14,20,5,9,14,20,5,9,14,20,5,9,14,20,
        4,11,16,23,4,11,16,23,4,11,16,23,4,11,16,23,
        6,10,15,21,6,10,15,21,6,10,15,21,6,10,15,21
    };
    static const ULONG k[64] = {
        0xd76aa478U,0xe8c7b756U,0x242070dbU,0xc1bdceeeU,0xf57c0fafU,0x4787c62aU,0xa8304613U,0xfd469501U,
        0x698098d8U,0x8b44f7afU,0xffff5bb1U,0x895cd7beU,0x6b901122U,0xfd987193U,0xa679438eU,0x49b40821U,
        0xf61e2562U,0xc040b340U,0x265e5a51U,0xe9b6c7aaU,0xd62f105dU,0x02441453U,0xd8a1e681U,0xe7d3fbc8U,
        0x21e1cde6U,0xc33707d6U,0xf4d50d87U,0x455a14edU,0xa9e3e905U,0xfcefa3f8U,0x676f02d9U,0x8d2a4c8aU,
        0xfffa3942U,0x8771f681U,0x6d9d6122U,0xfde5380cU,0xa4beea44U,0x4bdecfa9U,0xf6bb4b60U,0xbebfbc70U,
        0x289b7ec6U,0xeaa127faU,0xd4ef3085U,0x04881d05U,0xd9d4d039U,0xe6db99e5U,0x1fa27cf8U,0xc4ac5665U,
        0xf4292244U,0x432aff97U,0xab9423a7U,0xfc93a039U,0x655b59c3U,0x8f0ccc92U,0xffeff47dU,0x85845dd1U,
        0x6fa87e4fU,0xfe2ce6e0U,0xa3014314U,0x4e0811a1U,0xf7537e82U,0xbd3af235U,0x2ad7d2bbU,0xeb86d391U
    };
    ULONG w[16];
    for (int i = 0; i < 16; i++) {
        w[i] = (ULONG)blk[i*4] | ((ULONG)blk[i*4+1]<<8) | ((ULONG)blk[i*4+2]<<16) | ((ULONG)blk[i*4+3]<<24);
    }
    ULONG a = st[0], b = st[1], c = st[2], d = st[3];
    for (int i = 0; i < 64; i++) {
        ULONG f, g;
        if (i < 16)      { f = (b & c) | (~b & d); g = (ULONG)i; }
        else if (i < 32) { f = (d & b) | (~d & c); g = (ULONG)(5 * i + 1) & 15U; }
        else if (i < 48) { f = b ^ c ^ d;          g = (ULONG)(3 * i + 5) & 15U; }
        else             { f = c ^ (b | ~d);       g = (ULONG)(7 * i) & 15U; }
        ULONG tmp = d; d = c; c = b;
        b = b + rotl32(a + f + k[i] + w[g], r[i]);
        a = tmp;
    }
    st[0] += a; st[1] += b; st[2] += c; st[3] += d;
}

void c_CRC_MD5(const UBYTE *buf, ULONG len, UBYTE out[16]) {
    if (!out) return;
    ULONG st[4] = { 0x67452301U, 0xefcdab89U, 0x98badcfeU, 0x10325476U };
    UBYTE blk[64];
    ULONG pos = 0;
    while (pos + 64 <= len) { md5_block(st, buf + pos); pos += 64; }
    ULONG rem = len - pos;
    memset(blk, 0, 64);
    if (rem && buf) memcpy(blk, buf + pos, rem);
    blk[rem] = 0x80;
    if (rem >= 56) { md5_block(st, blk); memset(blk, 0, 64); }
    ULONG bits = len << 3;
    ULONG hi = len >> 29;
    blk[56]=(UBYTE)bits; blk[57]=(UBYTE)(bits>>8); blk[58]=(UBYTE)(bits>>16); blk[59]=(UBYTE)(bits>>24);
    blk[60]=(UBYTE)hi;   blk[61]=(UBYTE)(hi>>8);   blk[62]=(UBYTE)(hi>>16);   blk[63]=(UBYTE)(hi>>24);
    md5_block(st, blk);
    for (int i = 0; i < 4; i++) {
        out[i*4+0]=(UBYTE)st[i]; out[i*4+1]=(UBYTE)(st[i]>>8);
        out[i*4+2]=(UBYTE)(st[i]>>16); out[i*4+3]=(UBYTE)(st[i]>>24);
    }
}

/* FIPS 180-4 SHA-1 */
static void sha1_block(ULONG st[5], const UBYTE blk[64]) {
    ULONG w[80];
    for (int i = 0; i < 16; i++) w[i] = am_rd32be(blk + i * 4);
    for (int i = 16; i < 80; i++) w[i] = rotl32(w[i-3] ^ w[i-8] ^ w[i-14] ^ w[i-16], 1);
    ULONG a = st[0], b = st[1], c = st[2], d = st[3], e = st[4];
    for (int i = 0; i < 80; i++) {
        ULONG f, k;
        if (i < 20)      { f = (b & c) | (~b & d); k = 0x5A827999U; }
        else if (i < 40) { f = b ^ c ^ d;          k = 0x6ED9EBA1U; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDCU; }
        else             { f = b ^ c ^ d;          k = 0xCA62C1D6U; }
        ULONG tmp = rotl32(a, 5) + f + e + k + w[i];
        e = d; d = c; c = rotl32(b, 30); b = a; a = tmp;
    }
    st[0] += a; st[1] += b; st[2] += c; st[3] += d; st[4] += e;
}

void c_CRC_SHA1(const UBYTE *buf, ULONG len, UBYTE out[20]) {
    if (!out) return;
    ULONG st[5] = { 0x67452301U, 0xEFCDAB89U, 0x98BADCFEU, 0x10325476U, 0xC3D2E1F0U };
    UBYTE blk[64];
    ULONG pos = 0;
    while (pos + 64 <= len) { sha1_block(st, buf + pos); pos += 64; }
    ULONG rem = len - pos;
    memset(blk, 0, 64);
    if (rem && buf) memcpy(blk, buf + pos, rem);
    blk[rem] = 0x80;
    if (rem >= 56) { sha1_block(st, blk); memset(blk, 0, 64); }
    am_wr32be(blk + 56, len >> 29);
    am_wr32be(blk + 60, len << 3);
    sha1_block(st, blk);
    for (int i = 0; i < 5; i++) am_wr32be(out + i * 4, st[i]);
}

/* FIPS 180-4 SHA-256 */
static void sha256_block(ULONG st[8], const UBYTE blk[64]) {
    static const ULONG k[64] = {
        0x428a2f98U,0x71374491U,0xb5c0fbcfU,0xe9b5dba5U,0x3956c25bU,0x59f111f1U,0x923f82a4U,0xab1c5ed5U,
        0xd807aa98U,0x12835b01U,0x243185beU,0x550c7dc3U,0x72be5d74U,0x80deb1feU,0x9bdc06a7U,0xc19bf174U,
        0xe49b69c1U,0xefbe4786U,0x0fc19dc6U,0x240ca1ccU,0x2de92c6fU,0x4a7484aaU,0x5cb0a9dcU,0x76f988daU,
        0x983e5152U,0xa831c66dU,0xb00327c8U,0xbf597fc7U,0xc6e00bf3U,0xd5a79147U,0x06ca6351U,0x14292967U,
        0x27b70a85U,0x2e1b2138U,0x4d2c6dfcU,0x53380d13U,0x650a7354U,0x766a0abbU,0x81c2c92eU,0x92722c85U,
        0xa2bfe8a1U,0xa81a664bU,0xc24b8b70U,0xc76c51a3U,0xd192e819U,0xd6990624U,0xf40e3585U,0x106aa070U,
        0x19a4c116U,0x1e376c08U,0x2748774cU,0x34b0bcb5U,0x391c0cb3U,0x4ed8aa4aU,0x5b9cca4fU,0x682e6ff3U,
        0x748f82eeU,0x78a5636fU,0x84c87814U,0x8cc70208U,0x90befffaU,0xa4506cebU,0xbef9a3f7U,0xc67178f2U
    };
    ULONG w[64];
    for (int i = 0; i < 16; i++) w[i] = am_rd32be(blk + i * 4);
    for (int i = 16; i < 64; i++) {
        ULONG s0 = rotr32(w[i-15], 7) ^ rotr32(w[i-15], 18) ^ (w[i-15] >> 3);
        ULONG s1 = rotr32(w[i-2], 17) ^ rotr32(w[i-2], 19) ^ (w[i-2] >> 10);
        w[i] = w[i-16] + s0 + w[i-7] + s1;
    }
    ULONG a=st[0], b=st[1], c=st[2], d=st[3], e=st[4], f=st[5], g=st[6], h=st[7];
    for (int i = 0; i < 64; i++) {
        ULONG S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        ULONG ch = (e & f) ^ (~e & g);
        ULONG t1 = h + S1 + ch + k[i] + w[i];
        ULONG S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        ULONG maj = (a & b) ^ (a & c) ^ (b & c);
        ULONG t2 = S0 + maj;
        h=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
    }
    st[0]+=a; st[1]+=b; st[2]+=c; st[3]+=d; st[4]+=e; st[5]+=f; st[6]+=g; st[7]+=h;
}

void c_CRC_SHA256(const UBYTE *buf, ULONG len, UBYTE out[32]) {
    if (!out) return;
    ULONG st[8] = {
        0x6a09e667U,0xbb67ae85U,0x3c6ef372U,0xa54ff53aU,
        0x510e527fU,0x9b05688cU,0x1f83d9abU,0x5be0cd19U
    };
    UBYTE blk[64];
    ULONG pos = 0;
    while (pos + 64 <= len) { sha256_block(st, buf + pos); pos += 64; }
    ULONG rem = len - pos;
    memset(blk, 0, 64);
    if (rem && buf) memcpy(blk, buf + pos, rem);
    blk[rem] = 0x80;
    if (rem >= 56) { sha256_block(st, blk); memset(blk, 0, 64); }
    am_wr32be(blk + 56, len >> 29);
    am_wr32be(blk + 60, len << 3);
    sha256_block(st, blk);
    for (int i = 0; i < 8; i++) am_wr32be(out + i * 4, st[i]);
}

ULONG c_CRC_GetVersion(void) { return (2U << 16) | 0U; }

AMINET_LIB_BASE_STUBS(crc, crc_init)
LVO_FN3(_crc_ccitt,  c_CRC_CRC16_CCITT, "%a0", "%d0", "%d1")
LVO_FN3(_crc_ibm,    c_CRC_CRC16_IBM,   "%a0", "%d0", "%d1")
LVO_FN3(_crc_32,     c_CRC_CRC32,       "%a0", "%d0", "%d1")
LVO_FN3(_crc_adler,  c_CRC_Adler32,     "%a0", "%d0", "%d1")
LVO_FN2(_crc_fnv,    c_CRC_FNV1a32,     "%a0", "%d0")
LVO_FN3(_crc_md5,    c_CRC_MD5,         "%a0", "%d0", "%a1")
LVO_FN3(_crc_sha1,   c_CRC_SHA1,        "%a0", "%d0", "%a1")
LVO_FN3(_crc_sha256, c_CRC_SHA256,      "%a0", "%d0", "%a1")
LVO_FN0(_crc_ver,    c_CRC_GetVersion)

static const ULONG g_crc_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_crc_open_entry, (ULONG)_crc_close_entry, (ULONG)_crc_expunge_entry, (ULONG)_crc_extfunc_entry,
    (ULONG)_crc_ccitt,  /* -30 */ (ULONG)_crc_ibm,    /* -36 */
    (ULONG)_crc_32,     /* -42 */ (ULONG)_crc_adler,  /* -48 */
    (ULONG)_crc_fnv,    /* -54 */ (ULONG)_crc_md5,    /* -60 */
    (ULONG)_crc_sha1,   /* -66 */ (ULONG)_crc_sha256, /* -72 */
    (ULONG)_crc_ver,    /* -78 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(crc, "crc.library", "crc 2.0 (Clean-Room)", 2)
