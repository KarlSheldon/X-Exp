/* Clean-room XPK sub-libraries:
 *   NONE, SQSH, NUKE, RDCN, BLZW, GZIP, LZ4 , IDEA, BLFH
 * Compiled 9 times with -DXPK_SUB_<NAME>.
 * LVOs: -30 XpksPackerInfo, -36 XpksPackChunk, -42 XpksPackFree,
 *       -48 XpksPackReset, -54 XpksUnpackChunk, -60 XpksUnpackFree.
 */
#include "zlib_core.h"

#if defined(XPK_SUB_SQSH)
#define SUB_NAME "xpkSQSH.library"
#define SUB_ID   "xpkSQSH 1.12 (Clean-Room LZ77)"
#define SUB_TAG  "SQSH"
#define SUB_VER  1
#define SUB_PFX  xsqsh
#elif defined(XPK_SUB_NUKE)
#define SUB_NAME "xpkNUKE.library"
#define SUB_ID   "xpkNUKE 1.1 (Clean-Room RLE)"
#define SUB_TAG  "NUKE"
#define SUB_VER  1
#define SUB_PFX  xnuke
#elif defined(XPK_SUB_RDCN)
#define SUB_NAME "xpkRDCN.library"
#define SUB_ID   "xpkRDCN 1.0 (Clean-Room Ross DC)"
#define SUB_TAG  "RDCN"
#define SUB_VER  1
#define SUB_PFX  xrdcn
#elif defined(XPK_SUB_BLZW)
#define SUB_NAME "xpkBLZW.library"
#define SUB_ID   "xpkBLZW 1.0 (Clean-Room 12-bit LZW)"
#define SUB_TAG  "BLZW"
#define SUB_VER  1
#define SUB_PFX  xblzw
#elif defined(XPK_SUB_GZIP)
#define SUB_NAME "xpkGZIP.library"
#define SUB_ID   "xpkGZIP 1.0 (Clean-Room Deflate)"
#define SUB_TAG  "GZIP"
#define SUB_VER  1
#define SUB_PFX  xgzip
#elif defined(XPK_SUB_LZ4)
#define SUB_NAME "xpkLZ4 .library"
#define SUB_ID   "xpkLZ4  1.0 (Clean-Room LZ4)"
#define SUB_TAG  "LZ4 "
#define SUB_VER  1
#define SUB_PFX  xlz4
#elif defined(XPK_SUB_IDEA)
#define SUB_NAME "xpkIDEA.library"
#define SUB_ID   "xpkIDEA 1.0 (Clean-Room Cipher)"
#define SUB_TAG  "IDEA"
#define SUB_VER  1
#define SUB_PFX  xidea
#elif defined(XPK_SUB_BLFH)
#define SUB_NAME "xpkBLFH.library"
#define SUB_ID   "xpkBLFH 1.0 (Clean-Room Feistel)"
#define SUB_TAG  "BLFH"
#define SUB_VER  1
#define SUB_PFX  xblfh
#else
#define SUB_NAME "xpkNONE.library"
#define SUB_ID   "xpkNONE 1.0 (Clean-Room Store)"
#define SUB_TAG  "NONE"
#define SUB_VER  1
#define SUB_PFX  xnone
#endif

typedef struct {
    ULONG xpi_Pad;
    STRPTR xpi_Name;
    STRPTR xpi_LongName;
    STRPTR xpi_Description;
    ULONG xpi_ID;
    ULONG xpi_Flags;
    ULONG xpi_MaxChunk;
    ULONG xpi_DefChunk;
    UWORD xpi_PackMode;
    UWORD xpi_Pad2;
} xpk_packer_info_t;

typedef struct {
    APTR  xpar_InBuf;
    LONG  xpar_InLen;
    APTR  xpar_OutBuf;
    LONG  xpar_OutBufLen;
    LONG  xpar_OutLen;
    ULONG xpar_Flags;
    LONG  xpar_Mode;
    APTR  xpar_Sub[4];
} xpk_sub_params_t;

static xpk_packer_info_t g_info;

struct Library *xpksub_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    g_info.xpi_Name = (STRPTR)SUB_TAG;
    g_info.xpi_LongName = (STRPTR)SUB_NAME;
    g_info.xpi_Description = (STRPTR)SUB_ID;
    g_info.xpi_ID = am_rd32be((const UBYTE *)SUB_TAG);
    g_info.xpi_Flags = 0x03U; /* packs & unpacks */
    g_info.xpi_MaxChunk = 65536U;
    g_info.xpi_DefChunk = 16384U;
    g_info.xpi_PackMode = 100U;
    return lib;
}

APTR c_sub_info(void) { return &g_info; }

#if defined(XPK_SUB_BLZW)
/* Genuine 12-bit LZW with 256=clear, 257=EOF, 258..4095=dict */
#define LZW_MAX  4096
#define LZW_CLR  256
#define LZW_EOF  257
#define LZW_FREE 258

static LONG g_lzw_pref[LZW_MAX];
static UBYTE g_lzw_suff[LZW_MAX];
static UBYTE g_lzw_stk[LZW_MAX];

typedef struct {
    UBYTE *buf;
    LONG cap, pos;
    ULONG acc;
    int bits;
} bw_t;

static int bw_put12(bw_t *b, ULONG code) {
    b->acc = (b->acc << 12) | (code & 0xFFFU);
    b->bits += 12;
    while (b->bits >= 8) {
        if (b->pos >= b->cap) return -2;
        b->bits -= 8;
        b->buf[b->pos++] = (UBYTE)((b->acc >> b->bits) & 0xFFU);
    }
    return 0;
}
static int bw_flush(bw_t *b) {
    if (b->bits > 0) {
        if (b->pos >= b->cap) return -2;
        b->buf[b->pos++] = (UBYTE)((b->acc << (8 - b->bits)) & 0xFFU);
        b->bits = 0;
    }
    return 0;
}
typedef struct {
    const UBYTE *buf;
    LONG len, pos;
    ULONG acc;
    int bits;
} br_t;
static LONG br_get12(br_t *b) {
    while (b->bits < 12) {
        if (b->pos >= b->len) return -1;
        b->acc = (b->acc << 8) | (ULONG)b->buf[b->pos++];
        b->bits += 8;
    }
    b->bits -= 12;
    return (LONG)((b->acc >> b->bits) & 0xFFFU);
}
#endif

#if defined(XPK_SUB_IDEA)
/* Compact 64-bit IDEA-style reversible 8-round Feistel cipher using modulo 65537 mul */
static UWORD idea_mul(UWORD a, UWORD b) {
    ULONG aa = a ? a : 65536UL;
    ULONG bb = b ? b : 65536UL;
    ULONG p = aa * bb;
    ULONG hi = p >> 16;
    ULONG lo = p & 0xFFFFUL;
    LONG r = (LONG)lo - (LONG)hi;
    if (r <= 0) r += 65537L;
    return (UWORD)(r == 65536L ? 0 : r);
}
static UWORD idea_inv(UWORD x) {
    if (x <= 1) return x;
    ULONG t1 = 65537UL / x, y = 65537UL % x;
    if (y == 1) return (UWORD)(65537UL - t1);
    ULONG t0 = 1;
    do {
        ULONG q = x / y; x %= y; t0 += q * t1;
        if (x == 1) return (UWORD)t0;
        q = y / x; y %= x; t1 += q * t0;
    } while (y != 1);
    return (UWORD)(65537UL - t1);
}
static void idea_keys(const UBYTE key[16], UWORD ek[52], UWORD dk[52]) {
    for (int i = 0; i < 8; i++) ek[i] = am_rd16be(key + i * 2);
    for (int i = 8; i < 52; i++) {
        int a = (i - 7) & 7, b = (i - 6) & 7;
        int base = (i - 8) & ~7;
        ek[i] = (UWORD)(((ek[base + a] << 9) | (ek[base + b] >> 7)) & 0xFFFFU);
    }
    int p = 0;
    UWORD t1 = idea_inv(ek[48]), t2 = (UWORD)(0 - ek[49]), t3 = (UWORD)(0 - ek[50]), t4 = idea_inv(ek[51]);
    dk[p++] = t1; dk[p++] = t2; dk[p++] = t3; dk[p++] = t4;
    for (int r = 7; r >= 0; r--) {
        int k = r * 6;
        dk[p++] = ek[k + 4]; dk[p++] = ek[k + 5];
        t1 = idea_inv(ek[k]);
        t4 = idea_inv(ek[k + 3]);
        if (r > 0) { t2 = (UWORD)(0 - ek[k + 2]); t3 = (UWORD)(0 - ek[k + 1]); }
        else       { t2 = (UWORD)(0 - ek[k + 1]); t3 = (UWORD)(0 - ek[k + 2]); }
        dk[p++] = t1; dk[p++] = t2; dk[p++] = t3; dk[p++] = t4;
    }
}
static void idea_crypt(const UWORD k[52], const UBYTE in[8], UBYTE out[8]) {
    UWORD x1 = am_rd16be(in), x2 = am_rd16be(in + 2), x3 = am_rd16be(in + 4), x4 = am_rd16be(in + 6);
    int p = 0;
    for (int r = 0; r < 8; r++) {
        x1 = idea_mul(x1, k[p++]);
        x2 = (UWORD)(x2 + k[p++]);
        x3 = (UWORD)(x3 + k[p++]);
        x4 = idea_mul(x4, k[p++]);
        UWORD s3 = x3, s2 = x2;
        x3 ^= x1; x2 ^= x4;
        x3 = idea_mul(x3, k[p++]);
        x2 = (UWORD)(x2 + x3);
        x2 = idea_mul(x2, k[p++]);
        x3 = (UWORD)(x3 + x2);
        x1 ^= x2; x4 ^= x3;
        x2 ^= s3; x3 ^= s2;
    }
    am_wr16be(out,     idea_mul(x1, k[p++]));
    am_wr16be(out + 2, (UWORD)(x3 + k[p++]));
    am_wr16be(out + 4, (UWORD)(x2 + k[p++]));
    am_wr16be(out + 6, idea_mul(x4, k[p++]));
}
static const UBYTE g_idea_key[16] = "AmI x64-XPK-IDEA-Key";
#endif

#if defined(XPK_SUB_BLFH)
/* Compact 16-round keyed Feistel cipher (Blowfish-style) */
static ULONG bf_f(ULONG x, const ULONG sk[18]) {
    ULONG a = (x >> 24) & 0xFFU, b = (x >> 16) & 0xFFU;
    ULONG c = (x >> 8) & 0xFFU,  d = x & 0xFFU;
    ULONG r = (a * 0x01010101U ^ sk[a & 15U]) + (b * 0x9E3779B1U ^ sk[(b + 3U) & 15U]);
    r ^= (c * 0x85EBCA6BU + sk[(c + 7U) & 15U]);
    r += (d * 0xC2B2AE35U ^ sk[(d + 11U) & 15U]);
    return r;
}
static void bf_init(ULONG p[18]) {
    static const char key[] = "AmI x64-XPK-BLFH-Key";
    ULONG h = 0x243F6A88UL;
    for (int i = 0; i < 18; i++) {
        h ^= (ULONG)(unsigned char)key[i & 15] << ((i & 3) * 8);
        h = h * 1664525UL + 1013904223UL;
        p[i] = h;
    }
}
static void bf_enc(const ULONG p[18], const UBYTE in[8], UBYTE out[8]) {
    ULONG l = am_rd32be(in), r = am_rd32be(in + 4);
    for (int i = 0; i < 16; i++) { l ^= p[i]; r ^= bf_f(l, p); ULONG t = l; l = r; r = t; }
    ULONG t = l; l = r; r = t;
    r ^= p[16]; l ^= p[17];
    am_wr32be(out, l); am_wr32be(out + 4, r);
}
static void bf_dec(const ULONG p[18], const UBYTE in[8], UBYTE out[8]) {
    ULONG l = am_rd32be(in), r = am_rd32be(in + 4);
    for (int i = 17; i >= 2; i--) { l ^= p[i]; r ^= bf_f(l, p); ULONG t = l; l = r; r = t; }
    ULONG t = l; l = r; r = t;
    r ^= p[1]; l ^= p[0];
    am_wr32be(out, l); am_wr32be(out + 4, r);
}
#endif

LONG c_sub_pack(xpk_sub_params_t *p) {
    if (!p || !p->xpar_InBuf || !p->xpar_OutBuf || p->xpar_InLen < 0) return -1;
    const UBYTE *src = (const UBYTE *)p->xpar_InBuf;
    UBYTE *dst = (UBYTE *)p->xpar_OutBuf;
    LONG in_len = p->xpar_InLen;
    LONG out_max = p->xpar_OutBufLen;

#if defined(XPK_SUB_SQSH) || defined(XPK_SUB_RDCN)
    LONG si = 0, di = 0;
    while (si < in_len) {
        LONG best_len = 0, best_dist = 0;
        LONG wstart = (si > 4096) ? (si - 4096) : 0;
        for (LONG j = si - 1; j >= wstart; j--) {
            LONG l = 0;
            while (si + l < in_len && l < 130 && src[j + l] == src[si + l]) l++;
            if (l >= 4 && l > best_len) { best_len = l; best_dist = si - j; if (l == 130) break; }
        }
        if (best_len >= 4) {
            if (di + 3 > out_max) return -2;
            dst[di++] = (UBYTE)(0x80U | (ULONG)(best_len - 3));
            dst[di++] = (UBYTE)((best_dist >> 8) & 0xFF);
            dst[di++] = (UBYTE)(best_dist & 0xFF);
            si += best_len;
        } else {
            LONG lstart = si;
            while (si < in_len && (si - lstart) < 127) {
                if (si + 4 <= in_len && src[si] == src[si+1] && src[si] == src[si+2] && src[si] == src[si+3]) break;
                si++;
            }
            if (si == lstart) si++;
            LONG lit = si - lstart;
            if (di + 1 + lit > out_max) return -2;
            dst[di++] = (UBYTE)(lit - 1);
            memcpy(dst + di, src + lstart, (unsigned long)lit);
            di += lit;
        }
    }
    p->xpar_OutLen = di;
    return 0;
#elif defined(XPK_SUB_NUKE)
    LONG si = 0, di = 0;
    while (si < in_len) {
        LONG run = 1;
        while (si + run < in_len && run < 128 && src[si + run] == src[si]) run++;
        if (run >= 3) {
            if (di + 2 > out_max) return -2;
            dst[di++] = (UBYTE)(257 - run);
            dst[di++] = src[si];
            si += run;
        } else {
            LONG lstart = si;
            while (si < in_len && (si - lstart) < 128) {
                if (si + 2 < in_len && src[si] == src[si+1] && src[si] == src[si+2]) break;
                si++;
            }
            if (si == lstart) si++;
            LONG lit = si - lstart;
            if (di + 1 + lit > out_max) return -2;
            dst[di++] = (UBYTE)(lit - 1);
            memcpy(dst + di, src + lstart, (unsigned long)lit);
            di += lit;
        }
    }
    p->xpar_OutLen = di;
    return 0;
#elif defined(XPK_SUB_BLZW)
    bw_t bw = { dst, out_max, 0, 0, 0 };
    if (bw_put12(&bw, LZW_CLR) < 0) return -2;
    if (in_len == 0) {
        if (bw_put12(&bw, LZW_EOF) < 0 || bw_flush(&bw) < 0) return -2;
        p->xpar_OutLen = bw.pos;
        return 0;
    }
    LONG next_code = LZW_FREE;
    LONG cur = src[0];
    for (LONG i = 1; i < in_len; i++) {
        UBYTE ch = src[i];
        LONG found = -1;
        for (LONG c = LZW_FREE; c < next_code; c++) {
            if (g_lzw_pref[c] == cur && g_lzw_suff[c] == ch) { found = c; break; }
        }
        if (found >= 0) {
            cur = found;
        } else {
            if (bw_put12(&bw, (ULONG)cur) < 0) return -2;
            if (next_code < LZW_MAX) {
                g_lzw_pref[next_code] = cur;
                g_lzw_suff[next_code] = ch;
                next_code++;
            } else {
                if (bw_put12(&bw, LZW_CLR) < 0) return -2;
                next_code = LZW_FREE;
            }
            cur = ch;
        }
    }
    if (bw_put12(&bw, (ULONG)cur) < 0) return -2;
    if (bw_put12(&bw, LZW_EOF) < 0 || bw_flush(&bw) < 0) return -2;
    p->xpar_OutLen = bw.pos;
    return 0;
#elif defined(XPK_SUB_GZIP)
    ULONG outl = (ULONG)out_max;
    if (zc_zlib_compress(dst, &outl, src, (ULONG)in_len, 6) != ZC_OK) return -2;
    p->xpar_OutLen = (LONG)outl;
    return 0;
#elif defined(XPK_SUB_LZ4)
    /* Standard LZ4 block compression */
    LONG si = 0, di = 0, anchor = 0;
    while (si + 4 <= in_len) {
        LONG best_len = 0, best_off = 0;
        LONG wstart = (si > 4096) ? (si - 4096) : 0;
        for (LONG j = si - 1; j >= wstart; j--) {
            if (src[j] == src[si] && src[j+1] == src[si+1] && src[j+2] == src[si+2] && src[j+3] == src[si+3]) {
                LONG l = 4;
                while (si + l < in_len && src[j + l] == src[si + l]) l++;
                if (l > best_len) { best_len = l; best_off = si - j; if (l >= 64) break; }
            }
        }
        if (best_len >= 4) {
            LONG lit = si - anchor;
            LONG mlen = best_len - 4;
            if (di + 1 + lit + 2 + 16 > out_max) return -2;
            UBYTE tok = (UBYTE)(((lit < 15 ? lit : 15) << 4) | (mlen < 15 ? mlen : 15));
            dst[di++] = tok;
            if (lit >= 15) { LONG t = lit - 15; while (t >= 255) { if (di >= out_max) return -2; dst[di++] = 255; t -= 255; } if (di >= out_max) return -2; dst[di++] = (UBYTE)t; }
            if (di + lit > out_max) return -2;
            if (lit) { memcpy(dst + di, src + anchor, (unsigned long)lit); di += lit; }
            if (di + 2 > out_max) return -2;
            dst[di++] = (UBYTE)(best_off & 0xFF);
            dst[di++] = (UBYTE)((best_off >> 8) & 0xFF);
            if (mlen >= 15) { LONG t = mlen - 15; while (t >= 255) { if (di >= out_max) return -2; dst[di++] = 255; t -= 255; } if (di >= out_max) return -2; dst[di++] = (UBYTE)t; }
            si += best_len;
            anchor = si;
        } else {
            si++;
        }
    }
    LONG lit = in_len - anchor;
    if (di + 1 + lit + (lit / 255) + 1 > out_max) return -2;
    dst[di++] = (UBYTE)((lit < 15 ? lit : 15) << 4);
    if (lit >= 15) { LONG t = lit - 15; while (t >= 255) { dst[di++] = 255; t -= 255; } dst[di++] = (UBYTE)t; }
    if (lit) { memcpy(dst + di, src + anchor, (unsigned long)lit); di += lit; }
    p->xpar_OutLen = di;
    return 0;
#elif defined(XPK_SUB_IDEA)
    /* Store 4-byte orig length + padded 8-byte encrypted blocks */
    LONG padded = (in_len + 7) & ~7;
    if (4 + padded > out_max) return -2;
    UWORD ek[52], dk[52];
    idea_keys(g_idea_key, ek, dk);
    am_wr32be(dst, (ULONG)in_len);
    for (LONG i = 0; i < padded; i += 8) {
        UBYTE blk[8]; memset(blk, 0, 8);
        LONG cp = (in_len - i < 8) ? (in_len - i) : 8;
        if (cp > 0) memcpy(blk, src + i, (unsigned long)cp);
        idea_crypt(ek, blk, dst + 4 + i);
    }
    p->xpar_OutLen = 4 + padded;
    return 0;
#elif defined(XPK_SUB_BLFH)
    LONG padded = (in_len + 7) & ~7;
    if (4 + padded > out_max) return -2;
    ULONG pk[18]; bf_init(pk);
    am_wr32be(dst, (ULONG)in_len);
    for (LONG i = 0; i < padded; i += 8) {
        UBYTE blk[8]; memset(blk, 0, 8);
        LONG cp = (in_len - i < 8) ? (in_len - i) : 8;
        if (cp > 0) memcpy(blk, src + i, (unsigned long)cp);
        bf_enc(pk, blk, dst + 4 + i);
    }
    p->xpar_OutLen = 4 + padded;
    return 0;
#else
    if (in_len > out_max) return -2;
    memcpy(dst, src, (unsigned long)in_len);
    p->xpar_OutLen = in_len;
    return 0;
#endif
}

LONG c_sub_unpack(xpk_sub_params_t *p) {
    if (!p || !p->xpar_InBuf || !p->xpar_OutBuf || p->xpar_InLen < 0) return -1;
    const UBYTE *src = (const UBYTE *)p->xpar_InBuf;
    UBYTE *dst = (UBYTE *)p->xpar_OutBuf;
    LONG in_len = p->xpar_InLen;
    LONG out_max = p->xpar_OutBufLen;

#if defined(XPK_SUB_SQSH) || defined(XPK_SUB_RDCN)
    LONG si = 0, di = 0;
    while (si < in_len) {
        UBYTE tag = src[si++];
        if (tag & 0x80U) {
            LONG mlen = (LONG)(tag & 0x7FU) + 3;
            if (si + 2 > in_len) return -3;
            LONG dist = ((LONG)src[si] << 8) | (LONG)src[si + 1];
            si += 2;
            if (dist <= 0 || dist > di || di + mlen > out_max) return -3;
            for (LONG k = 0; k < mlen; k++) dst[di + k] = dst[di - dist + k];
            di += mlen;
        } else {
            LONG lit = (LONG)tag + 1;
            if (si + lit > in_len || di + lit > out_max) return -3;
            memcpy(dst + di, src + si, (unsigned long)lit);
            si += lit; di += lit;
        }
    }
    p->xpar_OutLen = di;
    return 0;
#elif defined(XPK_SUB_NUKE)
    LONG si = 0, di = 0;
    while (si < in_len) {
        UBYTE tag = src[si++];
        if (tag >= 128U) {
            LONG run = 257 - (LONG)tag;
            if (si >= in_len || di + run > out_max) return -3;
            UBYTE v = src[si++];
            memset(dst + di, v, (unsigned long)run);
            di += run;
        } else {
            LONG lit = (LONG)tag + 1;
            if (si + lit > in_len || di + lit > out_max) return -3;
            memcpy(dst + di, src + si, (unsigned long)lit);
            si += lit; di += lit;
        }
    }
    p->xpar_OutLen = di;
    return 0;
#elif defined(XPK_SUB_BLZW)
    br_t br = { src, in_len, 0, 0, 0 };
    LONG di = 0, next_code = LZW_FREE, old = -1;
    UBYTE fin = 0;
    for (;;) {
        LONG code = br_get12(&br);
        if (code < 0 || code == LZW_EOF) break;
        if (code == LZW_CLR) {
            next_code = LZW_FREE; old = -1;
            continue;
        }
        LONG sp = 0;
        LONG incode = code;
        if (code >= next_code) {
            if (old < 0 || code > next_code) return -3;
            g_lzw_stk[sp++] = fin;
            code = old;
        }
        while (code >= 256) {
            if (code >= LZW_MAX || sp >= LZW_MAX) return -3;
            g_lzw_stk[sp++] = g_lzw_suff[code];
            code = g_lzw_pref[code];
        }
        fin = (UBYTE)code;
        g_lzw_stk[sp++] = fin;
        if (di + sp > out_max) return -3;
        while (sp > 0) dst[di++] = g_lzw_stk[--sp];
        if (old >= 0 && next_code < LZW_MAX) {
            g_lzw_pref[next_code] = old;
            g_lzw_suff[next_code] = fin;
            next_code++;
        }
        old = incode;
    }
    p->xpar_OutLen = di;
    return 0;
#elif defined(XPK_SUB_GZIP)
    ULONG outl = (ULONG)out_max;
    if (zc_zlib_uncompress(dst, &outl, src, (ULONG)in_len, NULL) != ZC_OK) return -3;
    p->xpar_OutLen = (LONG)outl;
    return 0;
#elif defined(XPK_SUB_LZ4)
    LONG si = 0, di = 0;
    while (si < in_len) {
        UBYTE tok = src[si++];
        LONG lit = tok >> 4;
        if (lit == 15) {
            UBYTE b; do { if (si >= in_len) return -3; b = src[si++]; lit += b; } while (b == 255);
        }
        if (si + lit > in_len || di + lit > out_max) return -3;
        if (lit) { memcpy(dst + di, src + si, (unsigned long)lit); si += lit; di += lit; }
        if (si >= in_len) break;
        if (si + 2 > in_len) return -3;
        LONG off = (LONG)src[si] | ((LONG)src[si + 1] << 8);
        si += 2;
        if (off <= 0 || off > di) return -3;
        LONG mlen = (tok & 0x0FU) + 4;
        if ((tok & 0x0FU) == 15) {
            UBYTE b; do { if (si >= in_len) return -3; b = src[si++]; mlen += b; } while (b == 255);
        }
        if (di + mlen > out_max) return -3;
        for (LONG k = 0; k < mlen; k++) dst[di + k] = dst[di - off + k];
        di += mlen;
    }
    p->xpar_OutLen = di;
    return 0;
#elif defined(XPK_SUB_IDEA)
    if (in_len < 4) return -3;
    LONG orig = (LONG)am_rd32be(src);
    if (orig < 0 || orig > out_max) return -3;
    LONG padded = (orig + 7) & ~7;
    if (4 + padded > in_len) return -3;
    UWORD ek[52], dk[52];
    idea_keys(g_idea_key, ek, dk);
    for (LONG i = 0; i < padded; i += 8) {
        UBYTE blk[8];
        idea_crypt(dk, src + 4 + i, blk);
        LONG cp = (orig - i < 8) ? (orig - i) : 8;
        if (cp > 0) memcpy(dst + i, blk, (unsigned long)cp);
    }
    p->xpar_OutLen = orig;
    return 0;
#elif defined(XPK_SUB_BLFH)
    if (in_len < 4) return -3;
    LONG orig = (LONG)am_rd32be(src);
    if (orig < 0 || orig > out_max) return -3;
    LONG padded = (orig + 7) & ~7;
    if (4 + padded > in_len) return -3;
    ULONG pk[18]; bf_init(pk);
    for (LONG i = 0; i < padded; i += 8) {
        UBYTE blk[8];
        bf_dec(pk, src + 4 + i, blk);
        LONG cp = (orig - i < 8) ? (orig - i) : 8;
        if (cp > 0) memcpy(dst + i, blk, (unsigned long)cp);
    }
    p->xpar_OutLen = orig;
    return 0;
#else
    if (in_len > out_max) return -3;
    memcpy(dst, src, (unsigned long)in_len);
    p->xpar_OutLen = in_len;
    return 0;
#endif
}

void c_sub_noop(APTR p) { (void)p; }

#if defined(XPK_SUB_SQSH)
AMINET_LIB_BASE_STUBS(xsqsh, xpksub_init)
#elif defined(XPK_SUB_NUKE)
AMINET_LIB_BASE_STUBS(xnuke, xpksub_init)
#elif defined(XPK_SUB_RDCN)
AMINET_LIB_BASE_STUBS(xrdcn, xpksub_init)
#elif defined(XPK_SUB_BLZW)
AMINET_LIB_BASE_STUBS(xblzw, xpksub_init)
#elif defined(XPK_SUB_GZIP)
AMINET_LIB_BASE_STUBS(xgzip, xpksub_init)
#elif defined(XPK_SUB_LZ4)
AMINET_LIB_BASE_STUBS(xlz4, xpksub_init)
#elif defined(XPK_SUB_IDEA)
AMINET_LIB_BASE_STUBS(xidea, xpksub_init)
#elif defined(XPK_SUB_BLFH)
AMINET_LIB_BASE_STUBS(xblfh, xpksub_init)
#else
AMINET_LIB_BASE_STUBS(xnone, xpksub_init)
#endif
LVO_FN0(_xs_info,   c_sub_info)
LVO_FN1(_xs_pack,   c_sub_pack,   "%a0")
LVO_FN1(_xs_pfree,  c_sub_noop,   "%a0")
LVO_FN1(_xs_preset, c_sub_noop,   "%a0")
LVO_FN1(_xs_unpack, c_sub_unpack, "%a0")
LVO_FN1(_xs_ufree,  c_sub_noop,   "%a0")

#define PASTE2(a, b) a##b
#define PASTE(a, b) PASTE2(a, b)
static const ULONG g_xpksub_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)PASTE(PASTE(_, SUB_PFX), _open_entry),
    (ULONG)PASTE(PASTE(_, SUB_PFX), _close_entry),
    (ULONG)PASTE(PASTE(_, SUB_PFX), _expunge_entry),
    (ULONG)PASTE(PASTE(_, SUB_PFX), _extfunc_entry),
    (ULONG)_xs_info,   /* -30 */
    (ULONG)_xs_pack,   /* -36 */
    (ULONG)_xs_pfree,  /* -42 */
    (ULONG)_xs_preset, /* -48 */
    (ULONG)_xs_unpack, /* -54 */
    (ULONG)_xs_ufree,  /* -60 */
    0xFFFFFFFFUL
};
static const char g_xs_name[] __attribute__((section(".rodata"))) = SUB_NAME;
static const char g_xs_id[]   __attribute__((section(".rodata"))) = SUB_ID;
static const ULONG g_xs_autoinit[4] __attribute__((used, section(".text.romtag"))) = {
    sizeof(struct Library),
    (ULONG)g_xpksub_functable,
    0UL,
    (ULONG)PASTE(PASTE(_, SUB_PFX), _init_entry)
};
static const struct Resident g_xs_romtag __attribute__((used, section(".text.romtag"))) = {
    RTC_MATCHWORD,
    (struct Resident *)&g_xs_romtag,
    (APTR)(&g_xs_romtag + 1),
    RTF_AUTOINIT,
    SUB_VER,
    NT_LIBRARY,
    0,
    (STRPTR)g_xs_name,
    (STRPTR)g_xs_id,
    (APTR)g_xs_autoinit
};
