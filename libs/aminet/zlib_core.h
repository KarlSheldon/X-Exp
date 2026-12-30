/* Clean-room freestanding RFC 1950 (zlib) / RFC 1951 (deflate/inflate) /
 * RFC 1952 (gzip) + Adler-32 / CRC-32 / CRC-16 helper header.
 * Zero libc dependency — shared by z.library, zlib.library, xfdmaster.library,
 * and xadmaster.library (all on-disk Hunk libraries, 0 B ROM cost).
 */
#ifndef AMINET_ZLIB_CORE_H
#define AMINET_ZLIB_CORE_H

#include "aminet_lib_common.h"

#define ZC_OK           0
#define ZC_ERR_STREAM  (-2)
#define ZC_ERR_DATA    (-3)
#define ZC_ERR_MEM     (-4)
#define ZC_ERR_BUF     (-5)

/* --- Checksums --- */
static ULONG zc_adler32(ULONG adler, const UBYTE *buf, ULONG len) {
    ULONG s1 = adler & 0xFFFFUL;
    ULONG s2 = (adler >> 16) & 0xFFFFUL;
    if (!buf) return 1UL;
    while (len > 0) {
        ULONG t = len > 5550U ? 5550U : len;
        len -= t;
        while (t--) {
            s1 += *buf++;
            s2 += s1;
        }
        s1 %= 65521UL;
        s2 %= 65521UL;
    }
    return (s2 << 16) | s1;
}

static ULONG zc_adler32_combine(ULONG a1, ULONG a2, ULONG len2) {
    ULONG rem = len2 % 65521UL;
    ULONG sum1 = a1 & 0xFFFFUL;
    ULONG sum2 = (rem * sum1) % 65521UL;
    sum1 += (a2 & 0xFFFFUL) + 65521UL - 1UL;
    sum2 += ((a1 >> 16) & 0xFFFFUL) + ((a2 >> 16) & 0xFFFFUL) + 65521UL - rem;
    while (sum1 >= 65521UL) sum1 -= 65521UL;
    while (sum2 >= 65521UL) sum2 -= 65521UL;
    return sum1 | (sum2 << 16);
}

static ULONG zc_crc32(ULONG crc, const UBYTE *buf, ULONG len) {
    if (!buf) return 0UL;
    ULONG c = ~crc;
    while (len--) {
        c ^= (ULONG)(*buf++);
        for (int b = 0; b < 8; b++) {
            c = (c & 1UL) ? ((c >> 1) ^ 0xEDB88320UL) : (c >> 1);
        }
    }
    return ~c;
}

static ULONG zc_gf2_matrix_times(const ULONG *mat, ULONG vec) {
    ULONG sum = 0;
    while (vec) {
        if (vec & 1UL) sum ^= *mat;
        vec >>= 1;
        mat++;
    }
    return sum;
}

static void zc_gf2_matrix_square(ULONG *square, const ULONG *mat) {
    for (int n = 0; n < 32; n++) square[n] = zc_gf2_matrix_times(mat, mat[n]);
}

static ULONG zc_crc32_combine_op(ULONG crc1, ULONG crc2, ULONG len2) {
    ULONG odd[32], even[32];
    if (len2 == 0) return crc1;
    odd[0] = 0xEDB88320UL;
    ULONG row = 1UL;
    for (int n = 1; n < 32; n++) { odd[n] = row; row <<= 1; }
    zc_gf2_matrix_square(even, odd);
    zc_gf2_matrix_square(odd, even);
    do {
        zc_gf2_matrix_square(even, odd);
        if (len2 & 1UL) crc1 = zc_gf2_matrix_times(even, crc1);
        len2 >>= 1;
        if (!len2) break;
        zc_gf2_matrix_square(odd, even);
        if (len2 & 1UL) crc1 = zc_gf2_matrix_times(odd, crc1);
        len2 >>= 1;
    } while (len2);
    return crc1 ^ crc2;
}

static ULONG zc_crc32_combine(ULONG c1, ULONG c2, ULONG len2) {
    return zc_crc32_combine_op(c1, c2, len2);
}

static UWORD zc_crc16(UWORD poly, UWORD init, const UBYTE *buf, ULONG len) {
    UWORD c = init;
    if (!buf) return c;
    while (len--) {
        c ^= (UWORD)(*buf++);
        for (int b = 0; b < 8; b++) {
            c = (c & 1U) ? (UWORD)((c >> 1) ^ poly) : (UWORD)(c >> 1);
        }
    }
    return c;
}

/* --- RFC 1951 Inflate --- */
typedef struct {
    const UBYTE *src;
    ULONG slen;
    ULONG pos;
    ULONG bitbuf;
    int   bitcnt;
} zc_br_t;

static inline ULONG zc_br_bits(zc_br_t *br, int n, int *ok) {
    while (br->bitcnt < n) {
        if (br->pos >= br->slen) { *ok = 0; return 0; }
        br->bitbuf |= ((ULONG)br->src[br->pos++]) << br->bitcnt;
        br->bitcnt += 8;
    }
    ULONG v = br->bitbuf & ((1UL << n) - 1UL);
    br->bitbuf >>= n;
    br->bitcnt -= n;
    return v;
}

static inline void zc_br_align(zc_br_t *br) {
    int drop = br->bitcnt & 7;
    br->bitbuf >>= drop;
    br->bitcnt -= drop;
}

#define ZC_MAXBITS 15
typedef struct {
    UWORD count[ZC_MAXBITS + 1];
    UWORD symbol[288];
} zc_huff_t;

static int zc_huff_build(zc_huff_t *h, const UBYTE *lens, int nsyms) {
    UWORD offs[ZC_MAXBITS + 1];
    for (int i = 0; i <= ZC_MAXBITS; i++) h->count[i] = 0;
    for (int i = 0; i < nsyms; i++) {
        if (lens[i] > ZC_MAXBITS) return -1;
        h->count[lens[i]]++;
    }
    if (h->count[0] == (UWORD)nsyms) return 0;
    int left = 1;
    for (int len = 1; len <= ZC_MAXBITS; len++) {
        left <<= 1;
        left -= (int)h->count[len];
        if (left < 0) return -1;
    }
    offs[1] = 0;
    for (int len = 1; len < ZC_MAXBITS; len++) offs[len + 1] = (UWORD)(offs[len] + h->count[len]);
    for (int sym = 0; sym < nsyms; sym++) {
        if (lens[sym]) h->symbol[offs[lens[sym]]++] = (UWORD)sym;
    }
    return 0;
}

static int zc_huff_decode(zc_br_t *br, const zc_huff_t *h, int *ok) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= ZC_MAXBITS; len++) {
        code |= (int)zc_br_bits(br, 1, ok);
        if (!*ok) return -1;
        int cnt = (int)h->count[len];
        if (code - cnt < first) return (int)h->symbol[index + (code - first)];
        index += cnt;
        first += cnt;
        first <<= 1;
        code <<= 1;
    }
    *ok = 0;
    return -1;
}

static int zc_inflate_codes(zc_br_t *br, const zc_huff_t *lit, const zc_huff_t *dist,
                            UBYTE *dst, ULONG dcap, ULONG *dpos) {
    static const UWORD lbase[29] = {
        3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,
        35,43,51,59,67,83,99,115,131,163,195,227,258
    };
    static const UBYTE lext[29] = {
        0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,
        3,3,3,3,4,4,4,4,5,5,5,5,0
    };
    static const UWORD dbase[30] = {
        1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,
        257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577
    };
    static const UBYTE dext[30] = {
        0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,
        7,7,8,8,9,9,10,10,11,11,12,12,13,13
    };
    int ok = 1;
    for (;;) {
        int sym = zc_huff_decode(br, lit, &ok);
        if (!ok || sym < 0) return ZC_ERR_DATA;
        if (sym < 256) {
            if (*dpos >= dcap) return ZC_ERR_BUF;
            dst[(*dpos)++] = (UBYTE)sym;
        } else if (sym == 256) {
            return ZC_OK;
        } else {
            sym -= 257;
            if (sym >= 29) return ZC_ERR_DATA;
            ULONG len = (ULONG)lbase[sym] + zc_br_bits(br, lext[sym], &ok);
            if (!ok) return ZC_ERR_DATA;
            int dsym = zc_huff_decode(br, dist, &ok);
            if (!ok || dsym < 0 || dsym >= 30) return ZC_ERR_DATA;
            ULONG d = (ULONG)dbase[dsym] + zc_br_bits(br, dext[dsym], &ok);
            if (!ok || d == 0 || d > *dpos) return ZC_ERR_DATA;
            if (*dpos + len > dcap) return ZC_ERR_BUF;
            while (len--) {
                dst[*dpos] = dst[*dpos - d];
                (*dpos)++;
            }
        }
    }
}

static int zc_inflate_raw(const UBYTE *src, ULONG slen, UBYTE *dst, ULONG dcap,
                          ULONG *out_len, ULONG *in_used) {
    zc_br_t br;
    br.src = src; br.slen = slen; br.pos = 0; br.bitbuf = 0; br.bitcnt = 0;
    ULONG dpos = 0;
    int bfinal = 0;
    static const UBYTE cl_order[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
    zc_huff_t lit, dist;
    do {
        int ok = 1;
        bfinal = (int)zc_br_bits(&br, 1, &ok);
        int btype = (int)zc_br_bits(&br, 2, &ok);
        if (!ok) return ZC_ERR_DATA;
        if (btype == 0) {
            zc_br_align(&br);
            ULONG l = zc_br_bits(&br, 16, &ok);
            ULONG nl = zc_br_bits(&br, 16, &ok);
            if (!ok || ((l ^ 0xFFFFUL) & 0xFFFFUL) != nl) return ZC_ERR_DATA;
            if (dpos + l > dcap) return ZC_ERR_BUF;
            while (l--) {
                UBYTE b = (UBYTE)zc_br_bits(&br, 8, &ok);
                if (!ok) return ZC_ERR_DATA;
                dst[dpos++] = b;
            }
        } else if (btype == 1) {
            UBYTE ll[288], dl[32];
            for (int i = 0; i <= 143; i++) ll[i] = 8;
            for (int i = 144; i <= 255; i++) ll[i] = 9;
            for (int i = 256; i <= 279; i++) ll[i] = 7;
            for (int i = 280; i <= 287; i++) ll[i] = 8;
            for (int i = 0; i < 32; i++) dl[i] = 5;
            if (zc_huff_build(&lit, ll, 288) != 0 || zc_huff_build(&dist, dl, 32) != 0)
                return ZC_ERR_DATA;
            int rc = zc_inflate_codes(&br, &lit, &dist, dst, dcap, &dpos);
            if (rc != ZC_OK) return rc;
        } else if (btype == 2) {
            int nlen  = (int)zc_br_bits(&br, 5, &ok) + 257;
            int ndist = (int)zc_br_bits(&br, 5, &ok) + 1;
            int ncode = (int)zc_br_bits(&br, 4, &ok) + 4;
            if (!ok || nlen > 286 || ndist > 30) return ZC_ERR_DATA;
            UBYTE cl_lens[19];
            for (int i = 0; i < 19; i++) cl_lens[i] = 0;
            for (int i = 0; i < ncode; i++) cl_lens[cl_order[i]] = (UBYTE)zc_br_bits(&br, 3, &ok);
            if (!ok || zc_huff_build(&lit, cl_lens, 19) != 0) return ZC_ERR_DATA;
            UBYTE lens[320];
            int idx = 0, total = nlen + ndist;
            while (idx < total) {
                int sym = zc_huff_decode(&br, &lit, &ok);
                if (!ok || sym < 0) return ZC_ERR_DATA;
                if (sym < 16) {
                    lens[idx++] = (UBYTE)sym;
                } else {
                    int rep_val = 0, rep_cnt = 0;
                    if (sym == 16) {
                        if (idx == 0) return ZC_ERR_DATA;
                        rep_val = lens[idx - 1];
                        rep_cnt = 3 + (int)zc_br_bits(&br, 2, &ok);
                    } else if (sym == 17) {
                        rep_cnt = 3 + (int)zc_br_bits(&br, 3, &ok);
                    } else {
                        rep_cnt = 11 + (int)zc_br_bits(&br, 7, &ok);
                    }
                    if (!ok || idx + rep_cnt > total) return ZC_ERR_DATA;
                    while (rep_cnt--) lens[idx++] = (UBYTE)rep_val;
                }
            }
            if (zc_huff_build(&lit, lens, nlen) != 0 || zc_huff_build(&dist, lens + nlen, ndist) != 0)
                return ZC_ERR_DATA;
            int rc = zc_inflate_codes(&br, &lit, &dist, dst, dcap, &dpos);
            if (rc != ZC_OK) return rc;
        } else {
            return ZC_ERR_DATA;
        }
    } while (!bfinal);
    if (out_len) *out_len = dpos;
    if (in_used) {
        ULONG bytes_back = (ULONG)(br.bitcnt / 8);
        *in_used = br.pos - bytes_back;
    }
    return ZC_OK;
}

/* --- RFC 1951 Deflate (stored for level 0; fixed Huffman LZ77 for 1..9) --- */
typedef struct {
    UBYTE *dst;
    ULONG  dcap;
    ULONG  pos;
    ULONG  bitbuf;
    int    bitcnt;
    int    overflow;
} zc_bw_t;

static inline void zc_bw_put(zc_bw_t *bw, ULONG val, int nbits) {
    bw->bitbuf |= val << bw->bitcnt;
    bw->bitcnt += nbits;
    while (bw->bitcnt >= 8) {
        if (bw->pos >= bw->dcap) { bw->overflow = 1; return; }
        bw->dst[bw->pos++] = (UBYTE)(bw->bitbuf & 0xFFUL);
        bw->bitbuf >>= 8;
        bw->bitcnt -= 8;
    }
}

static inline void zc_bw_put_rev(zc_bw_t *bw, ULONG code, int nbits) {
    ULONG rev = 0;
    for (int i = 0; i < nbits; i++) {
        rev = (rev << 1) | (code & 1UL);
        code >>= 1;
    }
    zc_bw_put(bw, rev, nbits);
}

static inline void zc_bw_flush(zc_bw_t *bw) {
    if (bw->bitcnt > 0) {
        if (bw->pos >= bw->dcap) { bw->overflow = 1; return; }
        bw->dst[bw->pos++] = (UBYTE)(bw->bitbuf & 0xFFUL);
        bw->bitbuf = 0;
        bw->bitcnt = 0;
    }
}

static inline void zc_emit_fixed_lit(zc_bw_t *bw, int sym) {
    if (sym <= 143) zc_bw_put_rev(bw, (ULONG)(0x30 + sym), 8);
    else if (sym <= 255) zc_bw_put_rev(bw, (ULONG)(0x190 + (sym - 144)), 9);
    else if (sym <= 279) zc_bw_put_rev(bw, (ULONG)(sym - 256), 7);
    else zc_bw_put_rev(bw, (ULONG)(0xC0 + (sym - 280)), 8);
}

static inline void zc_emit_fixed_match(zc_bw_t *bw, ULONG len, ULONG dist) {
    static const UWORD lbase[29] = {
        3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,
        35,43,51,59,67,83,99,115,131,163,195,227,258
    };
    static const UBYTE lext[29] = {
        0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,
        3,3,3,3,4,4,4,4,5,5,5,5,0
    };
    static const UWORD dbase[30] = {
        1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,
        257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577
    };
    static const UBYTE dext[30] = {
        0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,
        7,7,8,8,9,9,10,10,11,11,12,12,13,13
    };
    int lc = 28;
    for (int i = 0; i < 28; i++) {
        if (len < (ULONG)lbase[i + 1]) { lc = i; break; }
    }
    zc_emit_fixed_lit(bw, 257 + lc);
    if (lext[lc]) zc_bw_put(bw, len - lbase[lc], lext[lc]);
    int dc = 29;
    for (int i = 0; i < 29; i++) {
        if (dist < (ULONG)dbase[i + 1]) { dc = i; break; }
    }
    zc_bw_put_rev(bw, (ULONG)dc, 5);
    if (dext[dc]) zc_bw_put(bw, dist - dbase[dc], dext[dc]);
}

static int zc_deflate_raw(const UBYTE *src, ULONG slen, UBYTE *dst, ULONG dcap,
                          ULONG *out_len, int level) {
    if (!dst) return ZC_ERR_BUF;
    if (level == 0) {
        ULONG ip = 0, op = 0;
        do {
            ULONG chunk = slen - ip;
            if (chunk > 65535UL) chunk = 65535UL;
            int last = (ip + chunk >= slen) ? 1 : 0;
            if (op + 5 + chunk > dcap) return ZC_ERR_BUF;
            dst[op++] = (UBYTE)last;
            dst[op++] = (UBYTE)(chunk & 0xFFU);
            dst[op++] = (UBYTE)((chunk >> 8) & 0xFFU);
            UWORD nc = (UWORD)(~chunk & 0xFFFFU);
            dst[op++] = (UBYTE)(nc & 0xFFU);
            dst[op++] = (UBYTE)((nc >> 8) & 0xFFU);
            if (chunk) memcpy(dst + op, src + ip, chunk);
            ip += chunk;
            op += chunk;
        } while (ip < slen);
        if (out_len) *out_len = op;
        return ZC_OK;
    }
    zc_bw_t bw;
    bw.dst = dst; bw.dcap = dcap; bw.pos = 0; bw.bitbuf = 0; bw.bitcnt = 0; bw.overflow = 0;
    zc_bw_put(&bw, 1, 1); /* BFINAL=1 */
    zc_bw_put(&bw, 1, 2); /* BTYPE=1 (fixed Huffman) */

    ULONG head[1024];
    for (int i = 0; i < 1024; i++) head[i] = 0xFFFFFFFFUL;

    ULONG ip = 0;
    while (ip < slen && !bw.overflow) {
        ULONG best_len = 0, best_dist = 0;
        if (ip + 3 <= slen) {
            ULONG h = (((ULONG)src[ip] << 5) ^ ((ULONG)src[ip + 1] << 2) ^ (ULONG)src[ip + 2]) & 1023UL;
            ULONG cand = head[h];
            head[h] = ip;
            if (cand != 0xFFFFFFFFUL && ip > cand && (ip - cand) <= 32768UL) {
                ULONG maxl = slen - ip;
                if (maxl > 258UL) maxl = 258UL;
                ULONG ml = 0;
                while (ml < maxl && src[cand + ml] == src[ip + ml]) ml++;
                if (ml >= 3UL) { best_len = ml; best_dist = ip - cand; }
            }
        }
        if (best_len >= 3UL) {
            zc_emit_fixed_match(&bw, best_len, best_dist);
            for (ULONG k = 1; k < best_len && ip + k + 3 <= slen; k++) {
                ULONG h = (((ULONG)src[ip + k] << 5) ^ ((ULONG)src[ip + k + 1] << 2) ^ (ULONG)src[ip + k + 2]) & 1023UL;
                head[h] = ip + k;
            }
            ip += best_len;
        } else {
            zc_emit_fixed_lit(&bw, src[ip++]);
        }
    }
    zc_emit_fixed_lit(&bw, 256); /* EOB */
    zc_bw_flush(&bw);
    if (bw.overflow) return ZC_ERR_BUF;
    if (out_len) *out_len = bw.pos;
    return ZC_OK;
}

static int zc_zlib_compress(UBYTE *dst, ULONG *dlen, const UBYTE *src, ULONG slen, int level) {
    if (!dst || !dlen || *dlen < 6) return ZC_ERR_BUF;
    dst[0] = 0x78U;
    dst[1] = (level == 0) ? 0x01U : 0x9CU;
    ULONG body_len = 0;
    int rc = zc_deflate_raw(src, slen, dst + 2, *dlen - 6, &body_len, level);
    if (rc != ZC_OK) return rc;
    ULONG ad = zc_adler32(1UL, src, slen);
    am_wr32be(dst + 2 + body_len, ad);
    *dlen = 2 + body_len + 4;
    return ZC_OK;
}

static int zc_zlib_uncompress(UBYTE *dst, ULONG *dlen, const UBYTE *src, ULONG slen, ULONG *in_used) {
    if (!dst || !dlen || !src || slen < 6) return ZC_ERR_DATA;
    UBYTE cmf = src[0], flg = src[1];
    if ((cmf & 0x0FU) != 8U || ((((ULONG)cmf << 8) | flg) % 31UL) != 0) return ZC_ERR_DATA;
    ULONG off = 2;
    if (flg & 0x20U) {
        if (slen < 10) return ZC_ERR_DATA;
        off += 4;
    }
    ULONG used = 0, out = 0;
    int rc = zc_inflate_raw(src + off, slen - off, dst, *dlen, &out, &used);
    if (rc != ZC_OK) return rc;
    if (in_used) *in_used = off + used + ((off + used + 4 <= slen) ? 4 : 0);
    *dlen = out;
    return ZC_OK;
}

static int zc_gzip_compress(UBYTE *dst, ULONG *dlen, const UBYTE *src, ULONG slen, int level) {
    if (!dst || !dlen || *dlen < 18) return ZC_ERR_BUF;
    dst[0] = 0x1FU; dst[1] = 0x8BU; dst[2] = 0x08U; dst[3] = 0x00U;
    dst[4] = dst[5] = dst[6] = dst[7] = 0x00U;
    dst[8] = 0x00U; dst[9] = 0x01U; /* OS = Amiga */
    ULONG body_len = 0;
    int rc = zc_deflate_raw(src, slen, dst + 10, *dlen - 18, &body_len, level);
    if (rc != ZC_OK) return rc;
    ULONG crc = zc_crc32(0UL, src, slen);
    UBYTE *tr = dst + 10 + body_len;
    tr[0] = (UBYTE)(crc & 0xFFU); tr[1] = (UBYTE)((crc >> 8) & 0xFFU);
    tr[2] = (UBYTE)((crc >> 16) & 0xFFU); tr[3] = (UBYTE)((crc >> 24) & 0xFFU);
    tr[4] = (UBYTE)(slen & 0xFFU); tr[5] = (UBYTE)((slen >> 8) & 0xFFU);
    tr[6] = (UBYTE)((slen >> 16) & 0xFFU); tr[7] = (UBYTE)((slen >> 24) & 0xFFU);
    *dlen = 10 + body_len + 8;
    return ZC_OK;
}

static int zc_gzip_parse_header(const UBYTE *src, ULONG slen, ULONG *hdr_len,
                                char *fname_out, ULONG fname_cap) {
    if (fname_out && fname_cap) fname_out[0] = '\0';
    if (!src || slen < 10 || src[0] != 0x1FU || src[1] != 0x8BU || src[2] != 0x08U) return ZC_ERR_DATA;
    UBYTE flg = src[3];
    ULONG off = 10;
    if (flg & 0x04U) { /* FEXTRA */
        if (off + 2 > slen) return ZC_ERR_DATA;
        ULONG xlen = (ULONG)src[off] | ((ULONG)src[off + 1] << 8);
        off += 2 + xlen;
    }
    if (flg & 0x08U) { /* FNAME */
        ULONG fi = 0;
        while (off < slen && src[off]) {
            if (fname_out && fi + 1 < fname_cap) fname_out[fi++] = (char)src[off];
            off++;
        }
        if (fname_out && fname_cap) fname_out[fi] = '\0';
        if (off >= slen) return ZC_ERR_DATA;
        off++;
    }
    if (flg & 0x10U) { /* FCOMMENT */
        while (off < slen && src[off]) off++;
        if (off >= slen) return ZC_ERR_DATA;
        off++;
    }
    if (flg & 0x02U) off += 2; /* FHCRC */
    if (off >= slen) return ZC_ERR_DATA;
    if (hdr_len) *hdr_len = off;
    return ZC_OK;
}

static int zc_gzip_uncompress(UBYTE *dst, ULONG *dlen, const UBYTE *src, ULONG slen) {
    ULONG hdr = 0;
    int rc = zc_gzip_parse_header(src, slen, &hdr, NULL, 0);
    if (rc != ZC_OK) return rc;
    ULONG out = 0, used = 0;
    rc = zc_inflate_raw(src + hdr, slen - hdr, dst, *dlen, &out, &used);
    if (rc != ZC_OK) return rc;
    *dlen = out;
    return ZC_OK;
}

#endif /* AMINET_ZLIB_CORE_H */
