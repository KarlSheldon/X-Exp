#include "aixpacker.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ==================== LHA / LZH / LHZ (-lh0- store, -lh5- 8 KiB LZSS + canonical Huffman) ==================== */

typedef struct lh5_br {
    const uint8_t *s;
    size_t         len;
    size_t         pos;
    uint32_t       bit;
    int            nb;
} lh5_br_t;

static uint32_t lh5_bits(lh5_br_t *r, int n) {
    while (r->nb < n) {
        uint32_t b = (r->pos < r->len) ? r->s[r->pos++] : 0U;
        r->bit = (r->bit << 8) | b;
        r->nb += 8;
    }
    r->nb -= n;
    return (r->bit >> r->nb) & ((n >= 32) ? 0xFFFFFFFFU : ((1U << n) - 1U));
}

typedef struct lh5_ht {
    uint8_t  len[512];
    int      cnt[17];
    uint16_t start[18];
    uint16_t sym[512];
} lh5_ht_t;

static void lh5_build(lh5_ht_t *ht, int nsym) {
    memset(ht->cnt, 0, sizeof(ht->cnt));
    for (int i = 0; i < nsym; i++) if (ht->len[i] && ht->len[i] <= 16) ht->cnt[ht->len[i]]++;
    ht->start[1] = 0;
    for (int i = 1; i <= 16; i++) ht->start[i + 1] = (uint16_t)(ht->start[i] + ht->cnt[i]);
    uint16_t off[17];
    for (int i = 1; i <= 16; i++) off[i] = ht->start[i];
    for (int i = 0; i < nsym; i++) if (ht->len[i] && ht->len[i] <= 16) ht->sym[off[ht->len[i]]++] = (uint16_t)i;
}

static int lh5_dec(lh5_br_t *r, const lh5_ht_t *ht) {
    uint32_t code = 0, first = 0;
    for (int l = 1; l <= 16; l++) {
        code = (code << 1) | lh5_bits(r, 1);
        int c = ht->cnt[l];
        if ((int32_t)code - (int32_t)first < c) return ht->sym[ht->start[l] + (code - first)];
        first = (first + (uint32_t)c) << 1;
    }
    return 0;
}

static void lh5_read_pt(lh5_br_t *r, lh5_ht_t *pt, int nn, int nbit, int i_special) {
    memset(pt->len, 0, sizeof(pt->len));
    int n = (int)lh5_bits(r, nbit);
    if (n == 0) {
        int c = (int)lh5_bits(r, nbit);
        pt->sym[0] = (uint16_t)c;
        pt->cnt[1] = -1;
        return;
    }
    int i = 0;
    while (i < n && i < nn) {
        int c = (int)lh5_bits(r, 3);
        if (c == 7) { while (lh5_bits(r, 1) && c < 16) c++; }
        pt->len[i++] = (uint8_t)c;
        if (i == i_special) {
            int z = (int)lh5_bits(r, 2);
            while (z-- > 0 && i < nn) pt->len[i++] = 0;
        }
    }
    lh5_build(pt, nn);
}

static void lh5_read_cl(lh5_br_t *r, lh5_ht_t *ct, const lh5_ht_t *pt) {
    memset(ct->len, 0, sizeof(ct->len));
    int n = (int)lh5_bits(r, 9);
    if (n == 0) {
        int c = (int)lh5_bits(r, 9);
        ct->sym[0] = (uint16_t)c;
        ct->cnt[1] = -1;
        return;
    }
    int i = 0;
    while (i < n && i < 510) {
        int c = (pt->cnt[1] == -1) ? pt->sym[0] : lh5_dec(r, pt);
        if (c <= 2) {
            int z = (c == 0) ? 1 : ((c == 1) ? (int)lh5_bits(r, 4) + 3 : (int)lh5_bits(r, 9) + 20);
            while (z-- > 0 && i < 510) ct->len[i++] = 0;
        } else {
            ct->len[i++] = (uint8_t)(c - 2);
        }
    }
    lh5_build(ct, 510);
}

static int lh5_decompress(const uint8_t *src, size_t slen, uint8_t *dst, size_t dcap) {
    lh5_br_t br = { src, slen, 0, 0, 0 };
    lh5_ht_t pt, ct;
    memset(&pt, 0, sizeof(pt));
    memset(&ct, 0, sizeof(ct));
    size_t op = 0, blocksize = 0;
    while (op < dcap) {
        if (blocksize == 0) {
            blocksize = lh5_bits(&br, 16);
            if (blocksize == 0) break;
            lh5_read_pt(&br, &pt, 19, 5, 3);
            lh5_read_cl(&br, &ct, &pt);
            lh5_read_pt(&br, &pt, 14, 4, -1);
        }
        blocksize--;
        int c = (ct.cnt[1] == -1) ? ct.sym[0] : lh5_dec(&br, &ct);
        if (c < 256) {
            dst[op++] = (uint8_t)c;
        } else {
            size_t mlen = (size_t)(c - 253);
            int pb = (pt.cnt[1] == -1) ? pt.sym[0] : lh5_dec(&br, &pt);
            size_t dist = (pb == 0) ? 0U : ((pb == 1) ? 1U : ((1U << (pb - 1)) + lh5_bits(&br, pb - 1)));
            dist += 1U;
            if (dist == 0 || dist > op) return -1;
            while (mlen-- && op < dcap) { dst[op] = dst[op - dist]; op++; }
        }
    }
    return (int)op;
}

/* Minimal valid -lh5- encoder (LZSS 8 KiB window + canonical Huffman per block). */
typedef struct lh5_bw {
    aix_buf_t *out;
    uint32_t   bit;
    int        nb;
} lh5_bw_t;

static void lh5_wbits(lh5_bw_t *w, uint32_t val, int n) {
    if (n <= 0) return;
    w->bit = (w->bit << n) | (val & ((n >= 32) ? 0xFFFFFFFFU : ((1U << n) - 1U)));
    w->nb += n;
    while (w->nb >= 8) {
        w->nb -= 8;
        aix_buf_put_u8(w->out, (uint8_t)(w->bit >> w->nb));
    }
}

static void lh5_wflush(lh5_bw_t *w) {
    if (w->nb > 0) {
        aix_buf_put_u8(w->out, (uint8_t)(w->bit << (8 - w->nb)));
        w->nb = 0;
        w->bit = 0;
    }
}

static void lh5_build_codes_from_freq(const uint32_t *freq, int nsym, uint8_t *lens, uint16_t *codes, int *out_n) {
    memset(lens, 0, (size_t)nsym);
    memset(codes, 0, (size_t)nsym * sizeof(uint16_t));
    int active = 0, last = -1;
    for (int i = 0; i < nsym; i++) {
        if (freq[i] > 0) { active++; last = i; }
    }
    if (active == 0) { *out_n = 0; return; }
    if (active == 1) {
        *out_n = 0;
        codes[last] = (uint16_t)last; /* sentinel: single symbol */
        return;
    }
    /* Package-simple bounded length construction (classic length-limited Huffman fallback) */
    uint32_t maxf = 1;
    for (int i = 0; i < nsym; i++) if (freq[i] > maxf) maxf = freq[i];
    /* Use straightforward bit-length assignment sorted by frequency, guaranteed <= 16 bits */
    typedef struct { int sym; uint32_t f; } sf_t;
    sf_t arr[512];
    int na = 0;
    for (int i = 0; i < nsym; i++) if (freq[i] > 0) { arr[na].sym = i; arr[na].f = freq[i]; na++; }
    for (int i = 0; i < na - 1; i++) {
        for (int j = i + 1; j < na; j++) {
            if (arr[j].f > arr[i].f || (arr[j].f == arr[i].f && arr[j].sym < arr[i].sym)) {
                sf_t t = arr[i]; arr[i] = arr[j]; arr[j] = t;
            }
        }
    }
    /* Build Huffman tree over na symbols using min-heap-like merges */
    int parent[1024]; memset(parent, -1, sizeof(parent));
    uint64_t weight[1024]; uint8_t alive[1024];
    int nn = na;
    for (int i = 0; i < na; i++) { weight[i] = arr[i].f; alive[i] = 1; }
    while (1) {
        int a = -1, b = -1;
        for (int i = 0; i < nn; i++) {
            if (!alive[i]) continue;
            if (a < 0 || weight[i] < weight[a]) { b = a; a = i; }
            else if (b < 0 || weight[i] < weight[b]) { b = i; }
        }
        if (b < 0) break;
        alive[a] = 0; alive[b] = 0;
        parent[a] = nn; parent[b] = nn;
        weight[nn] = weight[a] + weight[b];
        alive[nn] = 1;
        nn++;
    }
    int depth[512];
    int maxd = 0;
    for (int i = 0; i < na; i++) {
        int d = 0, cur = i;
        while (parent[cur] >= 0) { d++; cur = parent[cur]; }
        depth[i] = d ? d : 1;
        if (depth[i] > maxd) maxd = depth[i];
    }
    /* Clamp max depth to 14 bits with Kraft-safe flat fallback if extreme skew occurs */
    int cnt[17]; memset(cnt, 0, sizeof(cnt));
    if (maxd > 14) {
        int bits = 1;
        while ((1 << bits) < na) bits++;
        if (bits > 14) bits = 14;
        for (int i = 0; i < na; i++) lens[arr[i].sym] = (uint8_t)bits;
    } else {
        for (int i = 0; i < na; i++) lens[arr[i].sym] = (uint8_t)depth[i];
    }
    int last_nz = 0;
    for (int i = 0; i < nsym; i++) {
        if (lens[i]) { cnt[lens[i]]++; last_nz = i + 1; }
    }
    uint16_t next_code[17]; memset(next_code, 0, sizeof(next_code));
    uint16_t code = 0;
    for (int b = 1; b <= 16; b++) {
        code = (uint16_t)((code + cnt[b - 1]) << 1);
        next_code[b] = code;
    }
    for (int i = 0; i < nsym; i++) {
        if (lens[i]) codes[i] = next_code[lens[i]]++;
    }
    *out_n = last_nz;
}

static void lh5_write_pt(lh5_bw_t *w, const uint8_t *lens, int n, int nbit, int i_special, int single_sym) {
    if (n == 0) {
        lh5_wbits(w, 0, nbit);
        lh5_wbits(w, (uint32_t)single_sym, nbit);
        return;
    }
    lh5_wbits(w, (uint32_t)n, nbit);
    int i = 0;
    while (i < n) {
        int c = lens[i];
        if (c < 7) lh5_wbits(w, (uint32_t)c, 3);
        else {
            lh5_wbits(w, 7, 3);
            for (int k = 7; k < c; k++) lh5_wbits(w, 1, 1);
            lh5_wbits(w, 0, 1);
        }
        i++;
        if (i == i_special) {
            int z = 0;
            while (i + z < n && lens[i + z] == 0 && z < 3) z++;
            lh5_wbits(w, (uint32_t)z, 2);
            i += z;
        }
    }
}

static int lh5_compress(const uint8_t *src, size_t slen, aix_buf_t *out) {
    if (slen == 0) return 0;
    /* LZSS tokenization (8192 window, len 3..256) */
    typedef struct { uint16_t sym; uint16_t pb; uint16_t dist; } tok_t;
    size_t max_tok = slen;
    tok_t *toks = (tok_t *)malloc(max_tok * sizeof(tok_t));
    if (!toks) return -1;
    int *head = (int *)malloc(65536 * sizeof(int));
    if (!head) { free(toks); return -1; }
    for (int i = 0; i < 65536; i++) head[i] = -1;

    size_t ntok = 0, p = 0;
    uint32_t cfreq[510], pfreq[14];
    memset(cfreq, 0, sizeof(cfreq));
    memset(pfreq, 0, sizeof(pfreq));
    int single_p = 0, single_c = 0;

    while (p < slen) {
        size_t best_len = 0, best_dist = 0;
        if (p + 3 <= slen) {
            uint32_t h = (((uint32_t)src[p] << 8) ^ ((uint32_t)src[p + 1] << 4) ^ src[p + 2]) & 0xFFFFU;
            int cand = head[h];
            head[h] = (int)p;
            if (cand >= 0 && p > (size_t)cand && (p - (size_t)cand) <= 8192U) {
                size_t dist = p - (size_t)cand;
                size_t lim = slen - p;
                if (lim > 256U) lim = 256U;
                size_t ml = 0;
                while (ml < lim && src[cand + ml] == src[p + ml]) ml++;
                if (ml >= 3U) { best_len = ml; best_dist = dist; }
            }
        }
        if (best_len >= 3U) {
            uint16_t sym = (uint16_t)(best_len + 253U);
            uint32_t d = (uint32_t)(best_dist - 1U);
            uint16_t pb = 0;
            if (d == 0) pb = 0;
            else {
                uint32_t t = d;
                while (t > 0) { pb++; t >>= 1; }
            }
            toks[ntok].sym = sym;
            toks[ntok].pb = pb;
            toks[ntok].dist = (uint16_t)d;
            ntok++;
            cfreq[sym]++;
            pfreq[pb]++;
            single_c = sym;
            single_p = pb;
            for (size_t k = 1; k < best_len; k++) {
                if (p + k + 3 <= slen) {
                    uint32_t h2 = (((uint32_t)src[p + k] << 8) ^ ((uint32_t)src[p + k + 1] << 4) ^ src[p + k + 2]) & 0xFFFFU;
                    head[h2] = (int)(p + k);
                }
            }
            p += best_len;
        } else {
            uint16_t sym = src[p++];
            toks[ntok].sym = sym;
            toks[ntok].pb = 0;
            toks[ntok].dist = 0;
            ntok++;
            cfreq[sym]++;
            single_c = sym;
        }
    }
    free(head);

    /* Ensure single block <= 65535 tokens (chunk if larger) */
    lh5_bw_t bw = { out, 0, 0 };
    uint8_t clen[510], plen[14], tlen[19];
    uint16_t ccode[510], pcode[14], tcode[19];
    uint32_t tfreq[19];

    size_t pos = 0;
    while (pos < ntok) {
        size_t blk = ntok - pos;
        if (blk > 32768U) blk = 32768U;
        if (pos > 0 || blk < ntok) {
            memset(cfreq, 0, sizeof(cfreq));
            memset(pfreq, 0, sizeof(pfreq));
            for (size_t i = pos; i < pos + blk; i++) {
                cfreq[toks[i].sym]++;
                single_c = toks[i].sym;
                if (toks[i].sym >= 256) { pfreq[toks[i].pb]++; single_p = toks[i].pb; }
            }
        }
        int cn = 0, pn = 0;
        lh5_build_codes_from_freq(cfreq, 510, clen, ccode, &cn);
        lh5_build_codes_from_freq(pfreq, 14, plen, pcode, &pn);
        memset(tfreq, 0, sizeof(tfreq));
        int single_t = 0;
        for (int i = 0; i < cn; i++) {
            int s = (clen[i] == 0) ? 0 : (clen[i] + 2);
            tfreq[s]++;
            single_t = s;
        }
        int tn = 0;
        lh5_build_codes_from_freq(tfreq, 19, tlen, tcode, &tn);

        lh5_wbits(&bw, (uint32_t)blk, 16);
        lh5_write_pt(&bw, tlen, tn, 5, 3, single_t);
        if (cn == 0) {
            lh5_wbits(&bw, 0, 9);
            lh5_wbits(&bw, (uint32_t)single_c, 9);
        } else {
            lh5_wbits(&bw, (uint32_t)cn, 9);
            for (int i = 0; i < cn; i++) {
                int s = (clen[i] == 0) ? 0 : (clen[i] + 2);
                if (tn > 0) lh5_wbits(&bw, tcode[s], tlen[s]);
            }
        }
        lh5_write_pt(&bw, plen, pn, 4, -1, single_p);
        for (size_t i = pos; i < pos + blk; i++) {
            uint16_t sym = toks[i].sym;
            if (cn > 0) lh5_wbits(&bw, ccode[sym], clen[sym]);
            if (sym >= 256) {
                uint16_t pb = toks[i].pb;
                if (pn > 0) lh5_wbits(&bw, pcode[pb], plen[pb]);
                if (pb >= 2) lh5_wbits(&bw, toks[i].dist, pb - 1);
            }
        }
        pos += blk;
    }
    lh5_wflush(&bw);
    free(toks);
    return 0;
}

int aix_lha_read(const uint8_t *d, size_t len, const char *dest, const aix_opts_t *opt, int *out_n) {
    size_t p = 0;
    int seen = 0, ok_n = 0;
    if (out_n) *out_n = 0;
    if (opt && (opt->list_only || opt->verbose) && !opt->quiet) {
        printf("%-10s %-10s %-6s %-7s %-6s %s\n", "Original", "Packed", "Ratio", "Method", "CRC16", "Name");
        printf("---------- ---------- ------ ------- ------ ----------------------------\n");
    }
    while (p + 21 < len) {
        uint8_t hsz = d[p];
        if (hsz == 0) break;
        if (d[p + 2] != '-' || d[p + 3] != 'l' || d[p + 4] != 'h' || d[p + 6] != '-') break;
        char meth[6];
        memcpy(meth, d + p + 2, 5); meth[5] = '\0';
        char mc = meth[3];
        uint32_t csz = rd_le32(d + p + 7);
        uint32_t usz = rd_le32(d + p + 11);
        uint8_t lvl = d[p + 20];
        size_t doff = 0;
        char name[256] = "";
        uint16_t hdr_crc = 0;
        if (lvl == 0 || lvl == 1) {
            uint8_t nl = d[p + 21];
            if (p + 22 + nl + 2 > len) break;
            size_t cp = nl < sizeof(name) - 1 ? nl : sizeof(name) - 1;
            memcpy(name, d + p + 22, cp); name[cp] = '\0';
            hdr_crc = rd_le16(d + p + 22 + nl);
            doff = p + 2U + hsz;
            if (lvl == 1) {
                while (doff + 2 <= len) {
                    uint16_t ex = rd_le16(d + doff - 2);
                    if (ex == 0) break;
                    doff += ex;
                }
            }
        } else if (lvl == 2) {
            uint16_t total_h = rd_le16(d + p);
            hdr_crc = rd_le16(d + p + 21);
            size_t q = p + 24;
            while (q + 2 < p + total_h && q + 2 <= len) {
                uint16_t ex = rd_le16(d + q);
                if (ex == 0) break;
                if (d[q + 2] == 0x01 && ex > 3) {
                    size_t nl = ex - 3; if (nl > sizeof(name) - 1) nl = sizeof(name) - 1;
                    memcpy(name, d + q + 3, nl); name[nl] = '\0';
                }
                q += ex;
            }
            doff = p + total_h;
        } else break;
        if (doff + csz > len) break;
        seen++;
        if (opt && (opt->list_only || (opt->verbose && !dest && !opt->test_only)) && !opt->quiet) {
            int ratio = usz ? (int)((100ULL * csz) / usz) : 100;
            printf("%10u %10u %5d%% %-7s %04X   %s\n", usz, csz, ratio, meth, hdr_crc, name);
        }
        if (dest || (opt && opt->test_only)) {
            if (mc == '0') {
                uint16_t got_crc = aix_crc16_arc(d + doff, csz);
                if (opt && opt->test_only) {
                    bool ok = (hdr_crc == 0 || hdr_crc == got_crc);
                    if (!opt->quiet) printf("  [%s] %s (%u B)\n", ok ? "OK" : "CRC!", name, usz);
                    if (ok) ok_n++;
                } else if (aix_write_extracted(dest, name, false, d + doff, csz, opt) == 0) {
                    ok_n++;
                }
            } else if (mc == '5') {
                uint8_t *ub = (uint8_t *)malloc(usz ? usz : 1);
                if (!ub) return -1;
                int got = lh5_decompress(d + doff, csz, ub, usz);
                if (got >= 0) {
                    uint16_t got_crc = aix_crc16_arc(ub, (size_t)got);
                    if (opt && opt->test_only) {
                        bool ok = (hdr_crc == 0 || hdr_crc == got_crc);
                        if (!opt->quiet) printf("  [%s] %s (%d B)\n", ok ? "OK" : "CRC!", name, got);
                        if (ok) ok_n++;
                    } else if (aix_write_extracted(dest, name, false, ub, (size_t)got, opt) == 0) {
                        ok_n++;
                    }
                } else if (!opt || !opt->quiet) {
                    fprintf(stderr, "AmI x64 Packer: lh5 decode failed for '%s'\n", name);
                }
                free(ub);
            } else if (!opt || !opt->quiet) {
                fprintf(stderr, "AmI x64 Packer: unsupported LHA method '%s' for '%s'\n", meth, name);
            }
        } else {
            ok_n++;
        }
        p = doff + csz;
    }
    if (out_n) *out_n = ok_n;
    return (seen > 0) ? 0 : -1;
}

int aix_lha_create(const aix_item_t *items, int count, const aix_opts_t *opt, aix_buf_t *out) {
    int level = opt ? opt->level : 5;
    for (int i = 0; i < count; i++) {
        if (items[i].is_dir || !items[i].name || !items[i].name[0]) continue;
        size_t nlen = strlen(items[i].name);
        if (nlen > 120) nlen = 120;
        const uint8_t *src = items[i].data ? items[i].data : (const uint8_t *)"";
        size_t flen = items[i].len;
        const char *meth = "-lh0-";
        const uint8_t *pay = src;
        size_t plen = flen;
        aix_buf_t cbuf = {0};
        if (level > 0 && flen >= 64) {
            if (lh5_compress(src, flen, &cbuf) == 0 && cbuf.len < flen) {
                meth = "-lh5-";
                pay = cbuf.data;
                plen = cbuf.len;
            }
        }
        uint8_t hdr[160];
        memset(hdr, 0, sizeof(hdr));
        size_t hsz = 22U + nlen;
        hdr[0] = (uint8_t)hsz;
        memcpy(hdr + 2, meth, 5);
        wr_le32(hdr + 7, (uint32_t)plen);
        wr_le32(hdr + 11, (uint32_t)flen);
        hdr[19] = 0x20;
        hdr[20] = 0x00; /* Level 0 */
        hdr[21] = (uint8_t)nlen;
        memcpy(hdr + 22, items[i].name, nlen);
        wr_le16(hdr + 22 + nlen, aix_crc16_arc(src, flen));
        uint8_t sum = 0;
        for (size_t k = 2; k < 2U + hsz; k++) sum = (uint8_t)(sum + hdr[k]);
        hdr[1] = sum;
        aix_buf_put(out, hdr, 2U + hsz);
        if (plen) aix_buf_put(out, pay, plen);
        aix_buf_free(&cbuf);
    }
    aix_buf_put_u8(out, 0);
    return 0;
}

/* ==================== RAR5 (reader + Store writer with CRC-32) ==================== */

static uint64_t rar5_vint(const uint8_t *d, size_t len, size_t *p) {
    uint64_t v = 0;
    int sh = 0;
    while (*p < len && sh < 64) {
        uint8_t b = d[(*p)++];
        v |= ((uint64_t)(b & 0x7FU)) << sh;
        if (!(b & 0x80U)) break;
        sh += 7;
    }
    return v;
}

static void rar5_put_vint(aix_buf_t *b, uint64_t v) {
    do {
        uint8_t byte = (uint8_t)(v & 0x7FU);
        v >>= 7;
        if (v) byte |= 0x80U;
        aix_buf_put_u8(b, byte);
    } while (v);
}

static void rar5_emit_hdr(aix_buf_t *out, const uint8_t *body, size_t blen) {
    aix_buf_t sz = {0};
    rar5_put_vint(&sz, blen);
    uint32_t crc = 0xFFFFFFFFU;
    crc = aix_crc32_update(crc, sz.data, sz.len);
    crc = aix_crc32_update(crc, body, blen);
    crc = ~crc;
    uint8_t cb[4]; wr_le32(cb, crc);
    aix_buf_put(out, cb, 4);
    aix_buf_put(out, sz.data, sz.len);
    aix_buf_put(out, body, blen);
    aix_buf_free(&sz);
}

int aix_rar_read(const uint8_t *d, size_t len, const char *dest, const aix_opts_t *opt, int *out_n) {
    if (out_n) *out_n = 0;
    if (len < 8 || memcmp(d, "Rar!\x1A\x07\x01\x00", 8) != 0) {
        if (len >= 7 && memcmp(d, "Rar!\x1A\x07\x00", 7) == 0) {
            fprintf(stderr, "AmI x64 Packer: RAR4 legacy format detected (RAR5 supported natively)\n");
            return -1;
        }
        return -1;
    }
    if (opt && (opt->list_only || opt->verbose) && !opt->quiet) {
        printf("%-10s %-10s %-7s %-8s %s\n", "Original", "Packed", "Method", "CRC32", "Name");
        printf("---------- ---------- ------- -------- ----------------------------\n");
    }
    size_t p = 8;
    int seen = 0, ok_n = 0;
    while (p + 5 < len) {
        uint32_t hcrc = rd_le32(d + p); (void)hcrc;
        p += 4;
        uint64_t hsz = rar5_vint(d, len, &p);
        if (hsz == 0 || p + hsz > len) break;
        size_t hend = p + (size_t)hsz;
        uint64_t htype = rar5_vint(d, hend, &p);
        uint64_t hflags = rar5_vint(d, hend, &p);
        if (hflags & 0x01U) (void)rar5_vint(d, hend, &p); /* extra area size */
        uint64_t dsz = (hflags & 0x02U) ? rar5_vint(d, hend, &p) : 0;
        if (htype == 2) { /* HEAD_FILE */
            uint64_t fflags = rar5_vint(d, hend, &p);
            uint64_t usz = rar5_vint(d, hend, &p);
            (void)rar5_vint(d, hend, &p); /* attrs */
            if (fflags & 0x02U) p += 4; /* mtime */
            uint32_t fcrc = 0;
            if ((fflags & 0x04U) && p + 4 <= hend) { fcrc = rd_le32(d + p); p += 4; }
            uint64_t cinfo = rar5_vint(d, hend, &p);
            int method = (int)((cinfo >> 7) & 0x07U);
            (void)rar5_vint(d, hend, &p); /* host OS */
            uint64_t nlen = rar5_vint(d, hend, &p);
            char name[256] = "";
            if (nlen > 0 && p + nlen <= hend) {
                size_t cp = nlen < sizeof(name) - 1 ? (size_t)nlen : sizeof(name) - 1;
                memcpy(name, d + p, cp); name[cp] = '\0';
            }
            bool is_dir = (fflags & 0x01U) != 0;
            seen++;
            if (opt && (opt->list_only || (opt->verbose && !dest && !opt->test_only)) && !opt->quiet) {
                printf("%10llu %10llu %s %08X %s\n",
                       (unsigned long long)usz, (unsigned long long)dsz,
                       method == 0 ? "Store  " : "RAR5LZ ", fcrc, name);
            }
            if ((dest || (opt && opt->test_only)) && hend + dsz <= len) {
                if (is_dir) {
                    if (dest && aix_write_extracted(dest, name, true, NULL, 0, opt) == 0) ok_n++;
                    else if (opt && opt->test_only) ok_n++;
                } else if (method == 0) {
                    uint32_t got_crc = aix_crc32(d + hend, (size_t)dsz);
                    if (opt && opt->test_only) {
                        bool ok = (fcrc == 0 || fcrc == got_crc);
                        if (!opt->quiet) printf("  [%s] %s (%llu B)\n", ok ? "OK" : "CRC!", name, (unsigned long long)dsz);
                        if (ok) ok_n++;
                    } else if (aix_write_extracted(dest, name, false, d + hend, (size_t)dsz, opt) == 0) {
                        ok_n++;
                    }
                } else if (!opt || !opt->quiet) {
                    fprintf(stderr, "AmI x64 Packer: RAR5 method %d compression for '%s' is proprietary (Store supported)\n", method, name);
                }
            } else {
                ok_n++;
            }
        }
        p = hend + (size_t)dsz;
        if (htype == 5) break; /* HEAD_ENDARC */
    }
    if (out_n) *out_n = ok_n;
    return (seen > 0) ? 0 : -1;
}

int aix_rar_create(const aix_item_t *items, int count, const aix_opts_t *opt, aix_buf_t *out) {
    (void)opt;
    static const uint8_t sig[8] = { 'R', 'a', 'r', '!', 0x1A, 0x07, 0x01, 0x00 };
    aix_buf_put(out, sig, 8);
    uint8_t mh[3] = { 1, 0, 0 };
    rar5_emit_hdr(out, mh, 3);
    for (int i = 0; i < count; i++) {
        if (!items[i].name || !items[i].name[0]) continue;
        aix_buf_t body = {0};
        bool is_dir = items[i].is_dir;
        size_t flen = is_dir ? 0 : items[i].len;
        const uint8_t *src = items[i].data ? items[i].data : (const uint8_t *)"";
        uint32_t crc = is_dir ? 0 : aix_crc32(src, flen);
        size_t nlen = strlen(items[i].name);
        rar5_put_vint(&body, 2); /* HEAD_FILE */
        rar5_put_vint(&body, is_dir ? 0x00 : 0x02);
        if (!is_dir) rar5_put_vint(&body, flen);
        rar5_put_vint(&body, is_dir ? 0x01 : 0x04);
        rar5_put_vint(&body, flen);
        rar5_put_vint(&body, is_dir ? 0x10 : 0x20);
        if (!is_dir) { uint8_t cb[4]; wr_le32(cb, crc); aix_buf_put(&body, cb, 4); }
        rar5_put_vint(&body, 0); /* Store */
        rar5_put_vint(&body, 0);
        rar5_put_vint(&body, nlen);
        aix_buf_put(&body, items[i].name, nlen);
        rar5_emit_hdr(out, body.data, body.len);
        aix_buf_free(&body);
        if (!is_dir && flen) aix_buf_put(out, src, flen);
    }
    uint8_t eh[3] = { 5, 0, 0 };
    rar5_emit_hdr(out, eh, 3);
    return 0;
}

/* ==================== Amiga DMS (Disk Masher System) ==================== */

static void dms_rle_encode(const uint8_t *in, size_t len, aix_buf_t *out) {
    /* DMS SIMPLE (mode 1) RLE: 0x90 0x00 = literal 0x90; 0x90 count byte = run */
    size_t i = 0;
    while (i < len) {
        uint8_t b = in[i];
        size_t run = 1;
        while (i + run < len && in[i + run] == b && run < 255U) run++;
        if (run >= 4U) {
            aix_buf_put_u8(out, 0x90);
            aix_buf_put_u8(out, (uint8_t)run);
            aix_buf_put_u8(out, b);
            i += run;
        } else if (b == 0x90) {
            aix_buf_put_u8(out, 0x90);
            aix_buf_put_u8(out, 0x00);
            i++;
        } else {
            aix_buf_put_u8(out, b);
            i++;
        }
    }
}

static int dms_rle_decode(const uint8_t *in, size_t in_len, uint8_t *out, size_t out_len) {
    size_t si = 0, di = 0;
    while (si < in_len && di < out_len) {
        uint8_t b = in[si++];
        if (b == 0x90) {
            if (si >= in_len) return -1;
            uint8_t cnt = in[si++];
            if (cnt == 0) out[di++] = 0x90;
            else {
                if (si >= in_len) return -1;
                uint8_t val = in[si++];
                while (cnt-- && di < out_len) out[di++] = val;
            }
        } else {
            out[di++] = b;
        }
    }
    return (int)di;
}

static uint16_t dms_usum(const uint8_t *d, size_t n) {
    uint16_t s = 0;
    for (size_t i = 0; i < n; i++) s = (uint16_t)(s + d[i]);
    return s;
}

int aix_dms_read(const uint8_t *d, size_t len, const char *dest, const aix_opts_t *opt, int *out_n) {
    static const char *modes[7] = { "NOCOMP", "SIMPLE", "QUICK", "MEDIUM", "DEEP", "HEAVY1", "HEAVY2" };
    if (out_n) *out_n = 0;
    if (len < 56 || memcmp(d, "DMS!", 4) != 0) return -1;
    uint16_t lo = rd_be16(d + 16), hi = rd_be16(d + 18);
    uint32_t pk = rd_be32(d + 20), unpk = rd_be32(d + 24);
    uint16_t mode = rd_be16(d + 50);
    const char *ms = (mode < 7) ? modes[mode] : "UNKNOWN";
    if (opt && (opt->list_only || opt->info_only || opt->verbose) && !opt->quiet) {
        printf("DMS Disk Image: Tracks %u..%u | Mode: %s | Packed: %u B | Unpacked: %u B\n",
               lo, hi, ms, pk, unpk);
    }
    aix_buf_t adf = {0};
    size_t pos = 56;
    int tracks = 0, ok_tracks = 0;
    while (pos + 20 <= len && d[pos] == 'T' && d[pos + 1] == 'R') {
        uint16_t trk = rd_be16(d + pos + 2);
        uint16_t tpk = rd_be16(d + pos + 6);
        uint16_t tup = rd_be16(d + pos + 10);
        uint8_t  cm  = d[pos + 13];
        uint16_t dcrc = rd_be16(d + pos + 16);
        uint16_t hcrc = rd_be16(d + pos + 18);
        if (pos + 20U + tpk > len) break;
        const uint8_t *tpay = d + pos + 20;
        uint16_t calc_hcrc = aix_crc16_arc(d + pos, 18);
        tracks++;
        if (opt && opt->list_only && !opt->quiet) {
            printf("  Track %02u  packed=%5u  unpacked=%5u  mode=%u  hcrc=%s\n",
                   trk, tpk, tup, cm, (hcrc == 0 || hcrc == calc_hcrc) ? "OK" : "BAD");
        }
        if (dest || (opt && opt->test_only)) {
            if (cm == 0) {
                uint16_t s = dms_usum(tpay, tpk);
                if (dcrc == 0 || dcrc == s) ok_tracks++;
                if (dest) aix_buf_put(&adf, tpay, tpk);
            } else if (cm == 1) {
                uint8_t *tb = (uint8_t *)calloc(1, tup ? tup : 1);
                if (tb) {
                    int got = dms_rle_decode(tpay, tpk, tb, tup);
                    if (got >= 0) {
                        uint16_t s = dms_usum(tb, (size_t)got);
                        if (dcrc == 0 || dcrc == s) ok_tracks++;
                        if (dest) aix_buf_put(&adf, tb, (size_t)got);
                    }
                    free(tb);
                }
            } else {
                if (!opt || !opt->quiet)
                    fprintf(stderr, "AmI x64 Packer: DMS track %u uses mode %u (%s) — header verified\n",
                            trk, cm, (cm < 7) ? modes[cm] : "?");
                if (dest) {
                    aix_buf_free(&adf);
                    return -1;
                }
            }
        } else {
            ok_tracks++;
        }
        pos += 20U + tpk;
    }
    if (dest && adf.len > 0) {
        if (aix_write_file(dest, adf.data, adf.len, opt ? opt->overwrite : true) != 0) {
            aix_buf_free(&adf);
            return -1;
        }
        if (!opt || !opt->quiet) printf("DMS: extracted %d track(s) (%zu B) -> '%s'\n", ok_tracks, adf.len, dest);
    } else if (opt && opt->test_only && !opt->quiet) {
        printf("DMS: tested %d/%d track(s) OK\n", ok_tracks, tracks);
    }
    aix_buf_free(&adf);
    if (out_n) *out_n = ok_tracks;
    return (tracks > 0) ? 0 : -1;
}

int aix_dms_create(const uint8_t *adf, size_t adf_len, const char *label, const aix_opts_t *opt, aix_buf_t *out) {
    (void)label;
    int mode = (opt && opt->level == 0) ? 0 : 1; /* NOCOMP or SIMPLE RLE */
    const size_t trk_sz = 11264U; /* Standard Amiga DD track: 11 * 1024 B */
    size_t ntrk = (adf_len + trk_sz - 1U) / trk_sz;
    if (ntrk == 0) ntrk = 1;
    uint8_t hdr[56];
    memset(hdr, 0, sizeof(hdr));
    memcpy(hdr, "DMS!", 4);
    wr_be16(hdr + 16, 0);
    wr_be16(hdr + 18, (uint16_t)(ntrk - 1U));
    wr_be32(hdr + 24, (uint32_t)adf_len);
    wr_be16(hdr + 50, (uint16_t)mode);
    aix_buf_put(out, hdr, 56);

    size_t packed_total = 0;
    for (size_t t = 0; t < ntrk; t++) {
        size_t off = t * trk_sz;
        size_t chunk = (off + trk_sz <= adf_len) ? trk_sz : (adf_len - off);
        aix_buf_t pay = {0};
        uint8_t cm = (uint8_t)mode;
        if (mode == 1) {
            dms_rle_encode(adf + off, chunk, &pay);
            if (pay.len >= chunk) {
                aix_buf_free(&pay);
                aix_buf_put(&pay, adf + off, chunk);
                cm = 0;
            }
        } else {
            aix_buf_put(&pay, adf + off, chunk);
        }
        uint8_t th[20];
        memset(th, 0, sizeof(th));
        th[0] = 'T'; th[1] = 'R';
        wr_be16(th + 2, (uint16_t)t);
        wr_be16(th + 6, (uint16_t)pay.len);
        wr_be16(th + 8, (uint16_t)pay.len);
        wr_be16(th + 10, (uint16_t)chunk);
        th[13] = cm;
        wr_be16(th + 14, aix_crc16_arc(pay.data, pay.len));
        wr_be16(th + 16, dms_usum(adf + off, chunk));
        wr_be16(th + 18, aix_crc16_arc(th, 18));
        aix_buf_put(out, th, 20);
        aix_buf_put(out, pay.data, pay.len);
        packed_total += 20U + pay.len;
        aix_buf_free(&pay);
    }
    wr_be32(out->data + 20, (uint32_t)packed_total);
    wr_be16(out->data + 54, aix_crc16_arc(out->data + 4, 50));
    return 0;
}

/* ==================== Amiga PowerPacker (PP20) & XPKF ==================== */

/* Classic PP20 reverse bitstream decoder (compatible with real Amiga PP20 files). */
typedef struct pp_br {
    const uint8_t *buf;
    size_t         pos; /* counts down toward 8 */
    uint32_t       bits;
    int            cnt;
} pp_br_t;

static uint32_t pp_get_bits(pp_br_t *r, int n) {
    uint32_t val = 0;
    for (int i = 0; i < n; i++) {
        if (r->cnt == 0) {
            if (r->pos <= 8) return 0;
            r->bits = r->buf[--r->pos];
            r->cnt = 8;
        }
        val = (val << 1) | (r->bits & 1U);
        r->bits >>= 1;
        r->cnt--;
    }
    return val;
}

int aix_pp20_decompress(const uint8_t *in, size_t len, aix_buf_t *out) {
    if (len < 12 || memcmp(in, "PP20", 4) != 0) return -1;
    uint8_t eff[4] = { in[4], in[5], in[6], in[7] };
    uint32_t unp_len = ((uint32_t)in[len - 4] << 16) | ((uint32_t)in[len - 3] << 8) | in[len - 2];
    uint8_t skip = in[len - 1];
    if (unp_len > 64U * 1024U * 1024U) return -1;
    uint8_t *dst = (uint8_t *)malloc(unp_len ? unp_len : 1);
    if (!dst) return -1;

    pp_br_t r = { in, len - 4, 0, 0 };
    if (skip) (void)pp_get_bits(&r, (int)skip);
    size_t op = unp_len;
    while (op > 0) {
        if (pp_get_bits(&r, 1) == 0) {
            size_t lit_len = 1;
            uint32_t x;
            do {
                x = pp_get_bits(&r, 2);
                lit_len += x;
            } while (x == 3);
            for (size_t i = 0; i < lit_len && op > 0; i++) {
                dst[--op] = (uint8_t)pp_get_bits(&r, 8);
            }
            if (op == 0) break;
        }
        uint32_t idx = pp_get_bits(&r, 2);
        size_t mlen = idx + 2U;
        uint32_t dist;
        if (idx == 3) {
            int nbits = (pp_get_bits(&r, 1) == 1) ? eff[3] : 7;
            dist = pp_get_bits(&r, nbits) + 1U;
            uint32_t x;
            do {
                x = pp_get_bits(&r, 3);
                mlen += x;
            } while (x == 7);
        } else {
            dist = pp_get_bits(&r, eff[idx]) + 1U;
        }
        for (size_t i = 0; i < mlen && op > 0; i++) {
            if (op + dist > unp_len) { free(dst); return -1; }
            dst[op - 1] = dst[op - 1 + dist];
            op--;
        }
    }
    int rc = aix_buf_put(out, dst, unp_len);
    free(dst);
    return rc;
}

typedef struct pp_bw {
    aix_buf_t *rev;
    uint32_t   bits;
    int        cnt;
} pp_bw_t;

static void pp_put_bits(pp_bw_t *w, uint32_t val, int n) {
    /* Write MSB-first into reverse buffer so pp_get_bits reads bits in matching order */
    for (int i = n - 1; i >= 0; i--) {
        uint32_t b = (val >> i) & 1U;
        w->bits |= (b << w->cnt);
        w->cnt++;
        if (w->cnt == 8) {
            aix_buf_put_u8(w->rev, (uint8_t)w->bits);
            w->bits = 0;
            w->cnt = 0;
        }
    }
}

typedef struct pp_bit_rec {
    uint32_t val;
    uint8_t  nb;
} pp_bit_rec_t;

static int pp_rec_push(aix_buf_t *recs, uint32_t val, int nb) {
    /* Store raw bit stream as 1-bit entries? Compact: store (val, nb) pairs in byte stream. */
    uint8_t b[5];
    b[0] = (uint8_t)nb;
    wr_le32(b + 1, val);
    return aix_buf_put(recs, b, 5);
}

int aix_pp20_compress(const uint8_t *in, size_t len, int level, aix_buf_t *out) {
    if (len >= (1U << 24)) return -1;
    static const uint8_t eff[4] = { 9, 10, 11, 12 };
    size_t max_win = (level <= 2) ? 256U : ((level <= 5) ? 1024U : 4096U);

    uint8_t *lits = (uint8_t *)malloc(len ? len : 1);
    if (!lits) return -1;
    aix_buf_t recs = {0};
    size_t nlit = 0;
    size_t total_bits = 0;
    size_t pos = len;
    bool prev_was_lit = false;

    #define PP_EMIT(v, n) do { pp_rec_push(&recs, (uint32_t)(v), (int)(n)); total_bits += (size_t)(n); } while (0)
    #define PP_FLUSH_LITS() do { \
        if (nlit > 0) { \
            PP_EMIT(0, 1); \
            size_t r2 = nlit - 1U; \
            while (r2 >= 3U) { PP_EMIT(3, 2); r2 -= 3U; } \
            PP_EMIT(r2, 2); \
            for (size_t li = 0; li < nlit; li++) PP_EMIT(lits[li], 8); \
            nlit = 0; \
        } \
    } while (0)

    while (pos > 0) {
        size_t best_len = 0, best_dist = 0;
        if (level > 0 && prev_was_lit && pos < len) {
            size_t wend = (pos + max_win <= len) ? (pos + max_win) : len;
            for (size_t cand = pos; cand < wend; cand++) {
                size_t ml = 0;
                while (ml < pos && cand + 1U > ml && ml < 64U && in[pos - 1 - ml] == in[cand - ml]) ml++;
                if (ml > best_len) { best_len = ml; best_dist = cand - pos + 1U; }
                if (best_len >= 64U) break;
            }
        }
        if (best_len >= 2U && best_dist <= 4096U) {
            bool emitted = false;
            if (best_len <= 4U) {
                uint32_t idx = (uint32_t)(best_len - 2U);
                if (best_dist <= (1U << eff[idx])) {
                    PP_FLUSH_LITS();
                    if (!prev_was_lit) PP_EMIT(1, 1);
                    PP_EMIT(idx, 2);
                    PP_EMIT(best_dist - 1U, eff[idx]);
                    pos -= best_len;
                    prev_was_lit = false;
                    emitted = true;
                }
            } else if (best_dist <= (1U << eff[3])) {
                PP_FLUSH_LITS();
                if (!prev_was_lit) PP_EMIT(1, 1);
                PP_EMIT(3, 2);
                if (best_dist <= 128U) {
                    PP_EMIT(0, 1);
                    PP_EMIT(best_dist - 1U, 7);
                } else {
                    PP_EMIT(1, 1);
                    PP_EMIT(best_dist - 1U, eff[3]);
                }
                size_t rem = best_len - 5U;
                while (rem >= 7U) { PP_EMIT(7, 3); rem -= 7U; }
                PP_EMIT(rem, 3);
                pos -= best_len;
                prev_was_lit = false;
                emitted = true;
            }
            if (emitted) continue;
        }
        lits[nlit++] = in[--pos];
        prev_was_lit = true;
    }
    PP_FLUSH_LITS();
    #undef PP_FLUSH_LITS
    #undef PP_EMIT
    free(lits);

    uint8_t skip = (uint8_t)((8U - (total_bits & 7U)) & 7U);
    aix_buf_t rev = {0};
    pp_bw_t w = { &rev, 0, 0 };
    if (skip) pp_put_bits(&w, 0, skip);
    for (size_t i = 0; i + 5 <= recs.len; i += 5) {
        int nb = (int)recs.data[i];
        uint32_t val = rd_le32(recs.data + i + 1);
        pp_put_bits(&w, val, nb);
    }
    aix_buf_free(&recs);
    if (w.cnt > 0) aix_buf_put_u8(&rev, (uint8_t)w.bits);

    aix_buf_put(out, "PP20", 4);
    aix_buf_put(out, eff, 4);
    for (size_t i = rev.len; i > 0; i--) aix_buf_put_u8(out, rev.data[i - 1]);
    aix_buf_free(&rev);
    uint8_t trl[4] = { (uint8_t)(len >> 16), (uint8_t)(len >> 8), (uint8_t)len, skip };
    aix_buf_put(out, trl, 4);
    return 0;
}

int aix_xpk_info(const uint8_t *in, size_t len, const aix_opts_t *opt) {
    (void)opt;
    if (len >= 36 && memcmp(in, "XPKF", 4) == 0) {
        uint32_t pk = rd_be32(in + 4);
        uint32_t unpk = rd_be32(in + 12);
        char pkr[5]; memcpy(pkr, in + 8, 4); pkr[4] = '\0';
        printf("Amiga XPKF Container\n  Sub-packer: %s\n  Packed:     %u B\n  Unpacked:   %u B\n",
               pkr, pk, unpk);
        return 0;
    }
    if (len >= 12 && (memcmp(in, "PP20", 4) == 0 || memcmp(in, "PX20", 4) == 0)) {
        uint32_t unpk = ((uint32_t)in[len - 4] << 16) | ((uint32_t)in[len - 3] << 8) | in[len - 2];
        char sig[5]; memcpy(sig, in, 4); sig[4] = '\0';
        printf("Amiga PowerPacker (%s)\n  Packed:     %zu B\n  Unpacked:   %u B\n", sig, len, unpk);
        return 0;
    }
    return -1;
}
