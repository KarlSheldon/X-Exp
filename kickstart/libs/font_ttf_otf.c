#include "font_internal.h"

/* Clean-room TrueType (.ttf / .ttc / sfnt 0x00010000), OpenType CFF (.otf / OTTO,
 * including CID-keyed FDArray/FDSelect + BCD FontMatrix + Type 2 stack ops),
 * WOFF 1.0 (.woff / zlib deflate), and OpenType GPOS PairPos / kern v0+v1 engine.
 * Pure integer / fixed-point math + shared 4x4 supersampled AA rasterizer. */

typedef struct sfnt_tbl {
    ULONG off, len;
} sfnt_tbl_t;

static BOOL sfnt_find_table_at(const UBYTE *data, ULONG len, ULONG dir_off, const char *tag4, sfnt_tbl_t *out) {
    if (!data || dir_off + 12U > len) return FALSE;
    UWORD ntables = wb_be16(data + dir_off + 4);
    for (UWORD i = 0; i < ntables; i++) {
        ULONG rec = dir_off + 12U + (ULONG)i * 16U;
        if (rec + 16U > len) break;
        if (wb_memcmp(data + rec, tag4, 4) == 0) {
            ULONG off = wb_be32(data + rec + 8);
            ULONG tlen = wb_be32(data + rec + 12);
            if (off <= len && tlen <= len - off) {
                out->off = off; out->len = tlen;
                return TRUE;
            }
        }
    }
    return FALSE;
}

/* ==================== MacRoman 0x80..0xFF -> Unicode helper ==================== */
static ULONG macroman_to_cp(UBYTE c) {
    static const UWORD tbl[128] = {
        0x00C4,0x00C5,0x00C7,0x00C9,0x00D1,0x00D6,0x00DC,0x00E1,
        0x00E0,0x00E2,0x00E4,0x00E3,0x00E5,0x00E7,0x00E9,0x00E8,
        0x00EA,0x00EB,0x00ED,0x00EC,0x00EE,0x00EF,0x00F1,0x00F3,
        0x00F2,0x00F4,0x00F6,0x00F5,0x00FA,0x00F9,0x00FB,0x00FC,
        0x2020,0x00B0,0x00A2,0x00A3,0x00A7,0x2022,0x00B6,0x00DF,
        0x00AE,0x00A9,0x2122,0x00B4,0x00A8,0x2260,0x00C6,0x00D8,
        0x221E,0x00B1,0x2264,0x2265,0x00A5,0x00B5,0x2202,0x2211,
        0x220F,0x03C0,0x222B,0x00AA,0x00BA,0x03A9,0x00E6,0x00F8,
        0x00BF,0x00A1,0x00AC,0x221A,0x0192,0x2248,0x2206,0x00AB,
        0x00BB,0x2026,0x00A0,0x00C0,0x00C3,0x00D5,0x0152,0x0153,
        0x2013,0x2014,0x201C,0x201D,0x2018,0x2019,0x00F7,0x25CA,
        0x00FF,0x0178,0x2044,0x20AC,0x2039,0x203A,0xFB01,0xFB02,
        0x2021,0x00B7,0x201A,0x201E,0x2030,0x00C2,0x00CA,0x00C1,
        0x00CB,0x00C8,0x00CD,0x00CE,0x00CF,0x00CC,0x00D3,0x00D4,
        0xF8FF,0x00D2,0x00DA,0x00DB,0x00D9,0x0131,0x02C6,0x02DC,
        0x00AF,0x02D8,0x02D9,0x02DA,0x00B8,0x02DD,0x02DB,0x02C7
    };
    return (c < 128) ? (ULONG)c : (ULONG)tbl[c - 128];
}

static UWORD sfnt_cmap_lookup(const UBYTE *cmap, ULONG clen, ULONG cp) {
    if (!cmap || clen < 4) return 0;
    UWORD nsub = wb_be16(cmap + 2);
    ULONG sub_fmt12 = 0, sub_fmt13 = 0, sub_fmt10 = 0, sub_fmt4 = 0, sub_fmt6 = 0, sub_fmt0 = 0;
    for (UWORD i = 0; i < nsub; i++) {
        ULONG r = 4U + (ULONG)i * 8U;
        if (r + 8U > clen) break;
        UWORD pid = wb_be16(cmap + r);
        UWORD eid = wb_be16(cmap + r + 2);
        ULONG soff = wb_be32(cmap + r + 4);
        if (soff + 4 > clen) continue;
        UWORD fmt = wb_be16(cmap + soff);
        if (fmt == 12 && (pid == 3 || pid == 0)) sub_fmt12 = soff;
        else if (fmt == 13 && (pid == 3 || pid == 0)) sub_fmt13 = soff;
        else if (fmt == 10 && (pid == 3 || pid == 0)) sub_fmt10 = soff;
        else if (fmt == 4 && pid == 3 && (eid == 1 || eid == 10)) sub_fmt4 = soff;
        else if (fmt == 4 && pid == 0 && !sub_fmt4) sub_fmt4 = soff;
        else if (fmt == 6 && !sub_fmt6) sub_fmt6 = soff;
        else if (fmt == 0 && pid == 1 && eid == 0) sub_fmt0 = soff;
        else if (fmt == 0 && !sub_fmt0) sub_fmt0 = soff;
    }
    if (sub_fmt12 && sub_fmt12 + 16 <= clen) {
        ULONG ng = wb_be32(cmap + sub_fmt12 + 12);
        int lo = 0, hi = (int)ng - 1;
        while (lo <= hi) {
            int mid = (lo + hi) >> 1;
            ULONG g = sub_fmt12 + 16U + (ULONG)mid * 12U;
            if (g + 12 > clen) break;
            ULONG sc = wb_be32(cmap + g), ec = wb_be32(cmap + g + 4), sg = wb_be32(cmap + g + 8);
            if (cp < sc) hi = mid - 1;
            else if (cp > ec) lo = mid + 1;
            else return (UWORD)(sg + (cp - sc));
        }
    }
    if (sub_fmt13 && sub_fmt13 + 16 <= clen) {
        ULONG ng = wb_be32(cmap + sub_fmt13 + 12);
        int lo = 0, hi = (int)ng - 1;
        while (lo <= hi) {
            int mid = (lo + hi) >> 1;
            ULONG g = sub_fmt13 + 16U + (ULONG)mid * 12U;
            if (g + 12 > clen) break;
            ULONG sc = wb_be32(cmap + g), ec = wb_be32(cmap + g + 4), gid = wb_be32(cmap + g + 8);
            if (cp < sc) hi = mid - 1;
            else if (cp > ec) lo = mid + 1;
            else return (UWORD)gid;
        }
    }
    if (sub_fmt10 && sub_fmt10 + 20 <= clen) {
        ULONG sc = wb_be32(cmap + sub_fmt10 + 12);
        ULONG nc = wb_be32(cmap + sub_fmt10 + 16);
        if (cp >= sc && (cp - sc) < nc) {
            ULONG pos = sub_fmt10 + 20U + (cp - sc) * 2U;
            if (pos + 2 <= clen) return wb_be16(cmap + pos);
        }
    }
    if (sub_fmt4 && sub_fmt4 + 14 <= clen && cp <= 0xFFFFU) {
        const UBYTE *t = cmap + sub_fmt4;
        ULONG tlen = wb_be16(t + 2);
        if (sub_fmt4 + tlen > clen) tlen = clen - sub_fmt4;
        UWORD segCount = wb_be16(t + 6) >> 1;
        ULONG endCodes = 14;
        ULONG startCodes = endCodes + segCount * 2U + 2U;
        ULONG idDeltas = startCodes + segCount * 2U;
        ULONG idRangeOffs = idDeltas + segCount * 2U;
        if (idRangeOffs + segCount * 2U <= tlen) {
            int lo = 0, hi = (int)segCount - 1;
            while (lo <= hi) {
                int i = (lo + hi) >> 1;
                UWORD ec = wb_be16(t + endCodes + (ULONG)i * 2U);
                if (cp > ec) { lo = i + 1; continue; }
                UWORD sc = wb_be16(t + startCodes + (ULONG)i * 2U);
                if (cp < sc) { hi = i - 1; continue; }
                WORD delta = wb_bes16(t + idDeltas + (ULONG)i * 2U);
                UWORD ro = wb_be16(t + idRangeOffs + (ULONG)i * 2U);
                if (ro == 0) return (UWORD)(cp + (ULONG)delta);
                ULONG gpos = idRangeOffs + (ULONG)i * 2U + ro + (cp - sc) * 2U;
                if (gpos + 2 <= tlen) {
                    UWORD gid = wb_be16(t + gpos);
                    if (gid != 0) return (UWORD)(gid + (ULONG)delta);
                }
                return 0;
            }
        }
    }
    if (sub_fmt6 && sub_fmt6 + 10 <= clen && cp <= 0xFFFFU) {
        UWORD first = wb_be16(cmap + sub_fmt6 + 6);
        UWORD cnt   = wb_be16(cmap + sub_fmt6 + 8);
        if (cp >= first && (cp - first) < cnt) {
            ULONG pos = sub_fmt6 + 10U + (cp - first) * 2U;
            if (pos + 2 <= clen) return wb_be16(cmap + pos);
        }
    }
    if (sub_fmt0 && sub_fmt0 + 262 <= clen) {
        if (cp < 256) return cmap[sub_fmt0 + 6 + cp];
        for (int c = 128; c < 256; c++) {
            if (macroman_to_cp((UBYTE)c) == cp) return cmap[sub_fmt0 + 6 + c];
        }
    }
    return 0;
}

static int32_t sfnt_hmtx_adv(const UBYTE *hmtx, ULONG hlen, UWORD num_hmetrics, UWORD gid) {
    if (!hmtx || num_hmetrics == 0) return 500;
    if (gid >= num_hmetrics) gid = num_hmetrics - 1;
    ULONG off = (ULONG)gid * 4U;
    if (off + 2 > hlen) return 500;
    return wb_be16(hmtx + off);
}

/* ==================== CFF Structures ==================== */
typedef struct cff_index {
    const UBYTE *base;
    ULONG len;
    ULONG count;
    UBYTE off_size;
    ULONG data_off;
} cff_index_t;

typedef struct cff_fd {
    cff_index_t lsubrs;
    int32_t def_w, nom_w;
} cff_fd_t;

#define CFF_MAX_FDS 16

typedef struct otf_data {
    UBYTE *raw;
    ULONG  len;
    BOOL   is_cff;
    UWORD  upem;
    WORD   ascender, descender;
    UWORD  num_glyphs;
    UWORD  num_hmetrics;
    UWORD  loca_fmt;
    BOOL   is_fixed;
    BOOL   os2_bold;
    BOOL   os2_italic;
    sfnt_tbl_t cmap, hmtx, loca, glyf, kern, gpos, cff, os2, post, name_tbl;
    /* CFF tables (only when is_cff) */
    cff_index_t cff_charstrings;
    cff_index_t cff_gsubrs;
    cff_index_t cff_lsubrs;
    int32_t cff_def_width, cff_nom_width;
    BOOL    cff_is_cid;
    ULONG   cff_fdselect_off;
    cff_fd_t cff_fds[CFF_MAX_FDS];
    int     cff_fd_count;
    glyph_cache_t cache;
} otf_data_t;

static void otf_close(APTR ed) {
    otf_data_t *d = (otf_data_t *)ed;
    if (!d) return;
    gc_clear(&d->cache);
    if (d->raw) wb_free(d->raw);
    wb_free(d);
}

/* ==================== Engine 3: TrueType (.ttf / .ttc) ==================== */
static BOOL ttf_glyph_span(const otf_data_t *d, UWORD gid, ULONG *out_off, ULONG *out_len) {
    if (gid >= d->num_glyphs || !d->loca.len || !d->glyf.len) return FALSE;
    ULONG o0, o1;
    if (d->loca_fmt == 0) {
        if ((ULONG)(gid + 1) * 2U + 2U > d->loca.len) return FALSE;
        o0 = (ULONG)wb_be16(d->raw + d->loca.off + (ULONG)gid * 2U) * 2U;
        o1 = (ULONG)wb_be16(d->raw + d->loca.off + (ULONG)(gid + 1) * 2U) * 2U;
    } else {
        if ((ULONG)(gid + 1) * 4U + 4U > d->loca.len) return FALSE;
        o0 = wb_be32(d->raw + d->loca.off + (ULONG)gid * 4U);
        o1 = wb_be32(d->raw + d->loca.off + (ULONG)(gid + 1) * 4U);
    }
    if (o1 <= o0 || o1 > d->glyf.len) return FALSE;
    *out_off = d->glyf.off + o0;
    *out_len = o1 - o0;
    return TRUE;
}

typedef struct xform2d {
    int32_t a, b, c, d; /* 16.16 fixed point */
    int32_t tx, ty;     /* font units */
} xform2d_t;

static void ttf_emit_glyph(const otf_data_t *d, UWORD gid, int px, int32_t shear,
                           const xform2d_t *xf, aa_canvas_t *cv, int depth, UWORD *metric_gid) {
    if (depth > 5) return;
    ULONG goff = 0, glen = 0;
    if (!ttf_glyph_span(d, gid, &goff, &glen) || glen < 10) return;
    const UBYTE *g = d->raw + goff;
    WORD ncont = wb_bes16(g);
    if (ncont == 0) return;

    if (ncont < 0) {
        ULONG p = 10;
        for (int guard = 0; guard < 32 && p + 4 <= glen; guard++) {
            UWORD flags = wb_be16(g + p); p += 2;
            UWORD cgid  = wb_be16(g + p); p += 2;
            int32_t arg1 = 0, arg2 = 0;
            if (flags & 0x0001) {
                if (p + 4 > glen) break;
                arg1 = wb_bes16(g + p); arg2 = wb_bes16(g + p + 2); p += 4;
            } else {
                if (p + 2 > glen) break;
                arg1 = (int8_t)g[p]; arg2 = (int8_t)g[p + 1]; p += 2;
            }
            int32_t a = 65536, b = 0, c = 0, dd = 65536;
            if (flags & 0x0008) {
                if (p + 2 > glen) break;
                a = dd = ((int32_t)wb_bes16(g + p)) << 2; p += 2;
            } else if (flags & 0x0040) {
                if (p + 4 > glen) break;
                a  = ((int32_t)wb_bes16(g + p)) << 2;
                dd = ((int32_t)wb_bes16(g + p + 2)) << 2; p += 4;
            } else if (flags & 0x0080) {
                if (p + 8 > glen) break;
                a  = ((int32_t)wb_bes16(g + p)) << 2;
                b  = ((int32_t)wb_bes16(g + p + 2)) << 2;
                c  = ((int32_t)wb_bes16(g + p + 4)) << 2;
                dd = ((int32_t)wb_bes16(g + p + 6)) << 2; p += 8;
            }
            if ((flags & 0x0200) && metric_gid) *metric_gid = cgid; /* USE_MY_METRICS */
            xform2d_t sub;
            sub.a  = (int32_t)(((int64_t)xf->a * a + (int64_t)xf->c * b) >> 16);
            sub.b  = (int32_t)(((int64_t)xf->b * a + (int64_t)xf->d * b) >> 16);
            sub.c  = (int32_t)(((int64_t)xf->a * c + (int64_t)xf->c * dd) >> 16);
            sub.d  = (int32_t)(((int64_t)xf->b * c + (int64_t)xf->d * dd) >> 16);
            if (flags & 0x0002) {
                sub.tx = xf->tx + (int32_t)(((int64_t)xf->a * arg1 + (int64_t)xf->c * arg2) >> 16);
                sub.ty = xf->ty + (int32_t)(((int64_t)xf->b * arg1 + (int64_t)xf->d * arg2) >> 16);
            } else {
                sub.tx = xf->tx; sub.ty = xf->ty;
            }
            ttf_emit_glyph(d, cgid, px, shear, &sub, cv, depth + 1, metric_gid);
            if (!(flags & 0x0020)) break;
        }
        return;
    }

    ULONG end_pos = 10;
    if (end_pos + (ULONG)ncont * 2U + 2U > glen) return;
    UWORD npts = (UWORD)(wb_be16(g + end_pos + (ULONG)(ncont - 1) * 2U) + 1U);
    if (npts == 0 || npts > 4096) return;
    ULONG p = end_pos + (ULONG)ncont * 2U;
    UWORD instr_len = wb_be16(g + p); p += 2 + instr_len;
    if (p >= glen) return;

    UBYTE *flags = (UBYTE *)wb_malloc(npts);
    int32_t *xs = (int32_t *)wb_malloc((size_t)npts * sizeof(int32_t));
    int32_t *ys = (int32_t *)wb_malloc((size_t)npts * sizeof(int32_t));
    if (!flags || !xs || !ys) { wb_free(flags); wb_free(xs); wb_free(ys); return; }

    for (UWORD i = 0; i < npts && p < glen; ) {
        UBYTE fl = g[p++];
        flags[i++] = fl;
        if (fl & 0x08) {
            if (p >= glen) break;
            UBYTE rep = g[p++];
            while (rep-- > 0 && i < npts) flags[i++] = fl;
        }
    }
    int32_t cx = 0;
    for (UWORD i = 0; i < npts; i++) {
        UBYTE fl = flags[i];
        int32_t dx = 0;
        if (fl & 0x02) { if (p < glen) dx = (fl & 0x10) ? g[p++] : -((int32_t)g[p++]); }
        else if (!(fl & 0x10) && p + 2 <= glen) { dx = wb_bes16(g + p); p += 2; }
        cx += dx; xs[i] = cx;
    }
    int32_t cy = 0;
    for (UWORD i = 0; i < npts; i++) {
        UBYTE fl = flags[i];
        int32_t dy = 0;
        if (fl & 0x04) { if (p < glen) dy = (fl & 0x20) ? g[p++] : -((int32_t)g[p++]); }
        else if (!(fl & 0x20) && p + 2 <= glen) { dy = wb_bes16(g + p); p += 2; }
        cy += dy; ys[i] = cy;
    }

    for (UWORD i = 0; i < npts; i++) {
        int32_t tx = xf->tx + (int32_t)(((int64_t)xf->a * xs[i] + (int64_t)xf->c * ys[i]) >> 16);
        int32_t ty = xf->ty + (int32_t)(((int64_t)xf->b * xs[i] + (int64_t)xf->d * ys[i]) >> 16);
        xs[i] = (int32_t)(((int64_t)(tx * 256) * px) / d->upem) + (int32_t)(((int64_t)ty * shear * px) / d->upem);
        ys[i] = -(int32_t)(((int64_t)(ty * 256) * px) / d->upem);
    }

    UWORD start = 0;
    for (WORD c = 0; c < ncont; c++) {
        UWORD last = wb_be16(g + end_pos + (ULONG)c * 2U);
        if (last >= npts || last < start) { start = (UWORD)(last + 1); continue; }
        int cnt = (int)(last - start + 1);
        int32_t sx0, sy0;
        BOOL f0 = (flags[start] & 1) != 0;
        BOOL flast = (flags[last] & 1) != 0;
        int idx_begin = 0;
        if (f0) { sx0 = xs[start]; sy0 = ys[start]; idx_begin = 1; }
        else if (flast) { sx0 = xs[last]; sy0 = ys[last]; idx_begin = 0; }
        else { sx0 = (xs[last] + xs[start]) >> 1; sy0 = (ys[last] + ys[start]) >> 1; idx_begin = 0; }
        aa_moveto(cv, sx0, sy0);
        BOOL have_off = FALSE;
        int32_t ox = 0, oy = 0;
        for (int k = idx_begin; k < cnt; k++) {
            int i = start + k;
            BOOL on = (flags[i] & 1) != 0;
            if (on) {
                if (have_off) { aa_quadto(cv, ox, oy, xs[i], ys[i], 0); have_off = FALSE; }
                else aa_lineto(cv, xs[i], ys[i]);
            } else {
                if (have_off) {
                    int32_t mx = (ox + xs[i]) >> 1, my = (oy + ys[i]) >> 1;
                    aa_quadto(cv, ox, oy, mx, my, 0);
                }
                ox = xs[i]; oy = ys[i]; have_off = TRUE;
            }
        }
        if (have_off) aa_quadto(cv, ox, oy, sx0, sy0, 0);
        else aa_close(cv);
        aa_close(cv);
        start = (UWORD)(last + 1);
    }
    wb_free(flags); wb_free(xs); wb_free(ys);
}

/* ==================== OpenType GPOS PairPos & kern v0/v1 Kerning ==================== */
static int gpos_coverage_idx(const UBYTE *b, ULONG len, ULONG cov_off, UWORD gid) {
    if (cov_off + 4 > len) return -1;
    UWORD fmt = wb_be16(b + cov_off);
    if (fmt == 1) {
        UWORD cnt = wb_be16(b + cov_off + 2);
        int lo = 0, hi = (int)cnt - 1;
        while (lo <= hi) {
            int mid = (lo + hi) >> 1;
            ULONG p = cov_off + 4U + (ULONG)mid * 2U;
            if (p + 2 > len) break;
            UWORD g = wb_be16(b + p);
            if (g == gid) return mid;
            if (g < gid) lo = mid + 1; else hi = mid - 1;
        }
    } else if (fmt == 2) {
        UWORD cnt = wb_be16(b + cov_off + 2);
        int lo = 0, hi = (int)cnt - 1;
        while (lo <= hi) {
            int mid = (lo + hi) >> 1;
            ULONG p = cov_off + 4U + (ULONG)mid * 6U;
            if (p + 6 > len) break;
            UWORD sg = wb_be16(b + p), eg = wb_be16(b + p + 2), idx0 = wb_be16(b + p + 4);
            if (gid < sg) hi = mid - 1;
            else if (gid > eg) lo = mid + 1;
            else return (int)(idx0 + (gid - sg));
        }
    }
    return -1;
}

static UWORD gpos_classdef_get(const UBYTE *b, ULONG len, ULONG cd_off, UWORD gid) {
    if (cd_off + 4 > len) return 0;
    UWORD fmt = wb_be16(b + cd_off);
    if (fmt == 1 && cd_off + 6 <= len) {
        UWORD sg = wb_be16(b + cd_off + 2), cnt = wb_be16(b + cd_off + 4);
        if (gid >= sg && (gid - sg) < cnt) {
            ULONG p = cd_off + 6U + (ULONG)(gid - sg) * 2U;
            if (p + 2 <= len) return wb_be16(b + p);
        }
    } else if (fmt == 2) {
        UWORD cnt = wb_be16(b + cd_off + 2);
        int lo = 0, hi = (int)cnt - 1;
        while (lo <= hi) {
            int mid = (lo + hi) >> 1;
            ULONG p = cd_off + 4U + (ULONG)mid * 6U;
            if (p + 6 > len) break;
            UWORD sg = wb_be16(b + p), eg = wb_be16(b + p + 2), cls = wb_be16(b + p + 4);
            if (gid < sg) hi = mid - 1;
            else if (gid > eg) lo = mid + 1;
            else return cls;
        }
    }
    return 0;
}

static int gpos_valrec_bytes(UWORD vfmt) {
    int n = 0;
    for (int b = 0; b < 8; b++) if (vfmt & (1U << b)) n += 2;
    return n;
}

static WORD gpos_valrec_xadv(const UBYTE *b, ULONG len, ULONG off, UWORD vfmt) {
    if (!(vfmt & 0x0004U)) return 0;
    ULONG p = off;
    if (vfmt & 0x0001U) p += 2;
    if (vfmt & 0x0002U) p += 2;
    if (p + 2 > len) return 0;
    return wb_bes16(b + p);
}

static WORD gpos_check_pairpos(const UBYTE *b, ULONG len, ULONG st_off, UWORD lg, UWORD rg) {
    if (st_off + 10 > len) return 0;
    UWORD fmt = wb_be16(b + st_off);
    UWORD cov_off = wb_be16(b + st_off + 2);
    UWORD vf1 = wb_be16(b + st_off + 4);
    UWORD vf2 = wb_be16(b + st_off + 6);
    int cidx = gpos_coverage_idx(b, len, st_off + cov_off, lg);
    if (cidx < 0) return 0;
    int s1 = gpos_valrec_bytes(vf1);
    int s2 = gpos_valrec_bytes(vf2);
    if (fmt == 1) {
        UWORD pscnt = wb_be16(b + st_off + 8);
        if ((UWORD)cidx >= pscnt || st_off + 10U + (ULONG)cidx * 2U + 2U > len) return 0;
        ULONG ps_off = st_off + wb_be16(b + st_off + 10U + (ULONG)cidx * 2U);
        if (ps_off + 2 > len) return 0;
        UWORD pcnt = wb_be16(b + ps_off);
        ULONG rec_sz = (ULONG)(2 + s1 + s2);
        int lo = 0, hi = (int)pcnt - 1;
        while (lo <= hi) {
            int mid = (lo + hi) >> 1;
            ULONG ep = ps_off + 2U + (ULONG)mid * rec_sz;
            if (ep + rec_sz > len) break;
            UWORD sg = wb_be16(b + ep);
            if (sg == rg) return gpos_valrec_xadv(b, len, ep + 2U, vf1);
            if (sg < rg) lo = mid + 1; else hi = mid - 1;
        }
    } else if (fmt == 2 && st_off + 16 <= len) {
        ULONG cd1 = st_off + wb_be16(b + st_off + 8);
        ULONG cd2 = st_off + wb_be16(b + st_off + 10);
        UWORD c1cnt = wb_be16(b + st_off + 12);
        UWORD c2cnt = wb_be16(b + st_off + 14);
        UWORD c1 = gpos_classdef_get(b, len, cd1, lg);
        UWORD c2 = gpos_classdef_get(b, len, cd2, rg);
        if (c1 < c1cnt && c2 < c2cnt) {
            ULONG rec_sz = (ULONG)(s1 + s2);
            ULONG ep = st_off + 16U + ((ULONG)c1 * (ULONG)c2cnt + (ULONG)c2) * rec_sz;
            if (ep + rec_sz <= len) return gpos_valrec_xadv(b, len, ep, vf1);
        }
    }
    return 0;
}

static WORD gpos_kern_pair(const otf_data_t *d, UWORD lg, UWORD rg) {
    if (!d->gpos.len || d->gpos.len < 10) return 0;
    const UBYTE *b = d->raw + d->gpos.off;
    ULONG len = d->gpos.len;
    ULONG ll_off = wb_be16(b + 8);
    if (ll_off + 2 > len) return 0;
    UWORD lcnt = wb_be16(b + ll_off);
    for (UWORD i = 0; i < lcnt && ll_off + 2U + (ULONG)(i + 1) * 2U <= len; i++) {
        ULONG lk = ll_off + wb_be16(b + ll_off + 2U + (ULONG)i * 2U);
        if (lk + 6 > len) continue;
        UWORD ltype = wb_be16(b + lk);
        UWORD scnt  = wb_be16(b + lk + 4);
        for (UWORD j = 0; j < scnt && lk + 6U + (ULONG)(j + 1) * 2U <= len; j++) {
            ULONG st = lk + wb_be16(b + lk + 6U + (ULONG)j * 2U);
            if (ltype == 2) {
                WORD kv = gpos_check_pairpos(b, len, st, lg, rg);
                if (kv != 0) return kv;
            } else if (ltype == 9 && st + 8 <= len) {
                UWORD ext_type = wb_be16(b + st + 2);
                if (ext_type == 2) {
                    ULONG ext_off = wb_be32(b + st + 4);
                    WORD kv = gpos_check_pairpos(b, len, st + ext_off, lg, rg);
                    if (kv != 0) return kv;
                }
            }
        }
    }
    return 0;
}

static WORD otf_kern_pair(struct TextFont *tf, ULONG lcp, ULONG rcp) {
    otf_data_t *d = (otf_data_t *)tf->tf_EngineData;
    if (!d || !d->cmap.len || !d->upem) return 0;
    UWORD lg = sfnt_cmap_lookup(d->raw + d->cmap.off, d->cmap.len, lcp);
    UWORD rg = sfnt_cmap_lookup(d->raw + d->cmap.off, d->cmap.len, rcp);
    if (!lg || !rg) return 0;

    if (d->kern.len >= 14) {
        const UBYTE *k = d->raw + d->kern.off;
        UWORD ver = wb_be16(k);
        ULONG nsub = 0, p = 4;
        if (ver == 0) {
            nsub = wb_be16(k + 2);
            p = 4;
        } else if (wb_be32(k) == 0x00010000U && d->kern.len >= 8) { /* Apple kern v1 */
            nsub = wb_be32(k + 4);
            p = 8;
        }
        for (ULONG s = 0; s < nsub && p + 6 <= d->kern.len; s++) {
            ULONG slen = 0; UWORD fmt = 0; BOOL horiz = FALSE; ULONG hdr_len = 6;
            if (ver == 0) {
                slen = wb_be16(k + p + 2);
                UWORD cov = wb_be16(k + p + 4);
                fmt = (UWORD)(cov >> 8);
                horiz = (cov & 1) != 0;
                hdr_len = 6;
            } else if (p + 8 <= d->kern.len) {
                slen = wb_be32(k + p);
                UWORD cov = wb_be16(k + p + 4);
                fmt = (UWORD)(cov & 0xFFU);
                horiz = ((cov & 0x8000U) == 0);
                hdr_len = 8;
            }
            if (fmt == 0 && horiz && p + hdr_len + 8 <= d->kern.len) {
                UWORD np = wb_be16(k + p + hdr_len);
                ULONG key = ((ULONG)lg << 16) | rg;
                int lo = 0, hi = (int)np - 1;
                while (lo <= hi) {
                    int mid = (lo + hi) >> 1;
                    ULONG epos = p + hdr_len + 8U + (ULONG)mid * 6U;
                    if (epos + 6 > d->kern.len) break;
                    ULONG ek = wb_be32(k + epos);
                    if (ek == key) {
                        int32_t kv = wb_bes16(k + epos + 4);
                        return (WORD)((kv * (int32_t)tf->tf_YSize) / (int32_t)d->upem);
                    }
                    if (ek < key) lo = mid + 1; else hi = mid - 1;
                }
            }
            if (slen == 0) break;
            p += slen;
        }
    }
    if (d->gpos.len >= 10) {
        WORD kv = gpos_kern_pair(d, lg, rg);
        if (kv != 0) return (WORD)(((int32_t)kv * (int32_t)tf->tf_YSize) / (int32_t)d->upem);
    }
    return 0;
}

/* ==================== Engine 4: OpenType CFF (.otf / OTTO + CID) ==================== */
static ULONG cff_read_off(const UBYTE *p, UBYTE off_sz) {
    ULONG v = 0;
    for (UBYTE i = 0; i < off_sz; i++) v = (v << 8) | p[i];
    return v;
}

static BOOL cff_parse_index(const UBYTE *base, ULONG len, ULONG off, cff_index_t *out, ULONG *next_off) {
    wb_memset(out, 0, sizeof(*out));
    if (off + 2 > len) return FALSE;
    UWORD cnt = wb_be16(base + off);
    if (cnt == 0) {
        if (next_off) *next_off = off + 2;
        return TRUE;
    }
    if (off + 3 > len) return FALSE;
    UBYTE osz = base[off + 2];
    if (osz < 1 || osz > 4) return FALSE;
    ULONG arr_off = off + 3;
    ULONG data_off = arr_off + (ULONG)(cnt + 1) * osz;
    if (data_off > len) return FALSE;
    ULONG last = cff_read_off(base + arr_off + (ULONG)cnt * osz, osz);
    if (last < 1 || data_off + last - 1 > len) return FALSE;
    out->base = base; out->len = len;
    out->count = cnt; out->off_size = osz;
    out->data_off = data_off;
    if (next_off) *next_off = data_off + last - 1;
    return TRUE;
}

static BOOL cff_index_item(const cff_index_t *ix, ULONG idx, const UBYTE **out_p, ULONG *out_len) {
    if (!ix || idx >= ix->count || !ix->base) return FALSE;
    ULONG arr_off = ix->data_off - (ix->count + 1U) * ix->off_size;
    ULONG o0 = cff_read_off(ix->base + arr_off + idx * ix->off_size, ix->off_size);
    ULONG o1 = cff_read_off(ix->base + arr_off + (idx + 1) * ix->off_size, ix->off_size);
    if (o0 < 1 || o1 < o0) return FALSE;
    ULONG s = ix->data_off + o0 - 1;
    ULONG e = ix->data_off + o1 - 1;
    if (e > ix->len) return FALSE;
    *out_p = ix->base + s;
    *out_len = e - s;
    return TRUE;
}

static int32_t cff_subr_bias(ULONG count) {
    if (count < 1240) return 107;
    if (count < 33900) return 1131;
    return 32768;
}

/* Parse CFF BCD real into 16.16 fixed-point (supports FontMatrix scale like 0.001) */
static int32_t cff_parse_bcd(const UBYTE *d, ULONG len, ULONG *io_p) {
    int neg = 0, in_frac = 0, in_exp = 0, exp_neg = 0, exp_val = 0;
    int64_t mant = 0;
    int frac_digits = 0;
    ULONG p = *io_p;
    while (p < len) {
        UBYTE byte = d[p++];
        for (int half = 0; half < 2; half++) {
            int nib = half ? (byte & 0x0F) : (byte >> 4);
            if (nib == 0x0F) { *io_p = p; goto done; }
            if (nib <= 9) {
                if (in_exp) { exp_val = exp_val * 10 + nib; }
                else if (mant < 100000000LL) {
                    mant = mant * 10 + nib;
                    if (in_frac) frac_digits++;
                }
            } else if (nib == 0x0A) { in_frac = 1; }
            else if (nib == 0x0B) { in_exp = 1; exp_neg = 0; }
            else if (nib == 0x0C) { in_exp = 1; exp_neg = 1; }
            else if (nib == 0x0E) { neg = 1; }
        }
    }
    *io_p = p;
done: {
    int p10 = (exp_neg ? -exp_val : exp_val) - frac_digits;
    int64_t val = mant * 65536LL;
    while (p10 > 0 && val < 0x7FFFFFFF0000LL) { val *= 10; p10--; }
    while (p10 < 0 && val != 0) { val /= 10; p10++; }
    if (neg) val = -val;
    return (int32_t)val;
}
}

static void cff_parse_dict(const UBYTE *d, ULONG len, void (*on_op)(void *ctx, int op, const int32_t *args, int nargs), void *ctx) {
    int32_t stk[48];
    int sp = 0;
    ULONG p = 0;
    while (p < len) {
        UBYTE b = d[p++];
        if (b <= 21) {
            int op = b;
            if (b == 12 && p < len) op = 1200 + d[p++];
            on_op(ctx, op, stk, sp);
            sp = 0;
        } else if (b == 28 && p + 2 <= len) {
            if (sp < 48) stk[sp++] = (int32_t)(int16_t)wb_be16(d + p);
            p += 2;
        } else if (b == 29 && p + 4 <= len) {
            if (sp < 48) stk[sp++] = (int32_t)wb_be32(d + p);
            p += 4;
        } else if (b == 30) {
            int32_t fx = cff_parse_bcd(d, len, &p);
            if (sp < 48) stk[sp++] = fx;
        } else if (b >= 32 && b <= 246) {
            if (sp < 48) stk[sp++] = (int32_t)b - 139;
        } else if (b >= 247 && b <= 250 && p < len) {
            if (sp < 48) stk[sp++] = ((int32_t)b - 247) * 256 + d[p++] + 108;
        } else if (b >= 251 && b <= 254 && p < len) {
            if (sp < 48) stk[sp++] = -((int32_t)b - 251) * 256 - d[p++] - 108;
        }
    }
}

typedef struct top_dict_out {
    ULONG charstrings_off, priv_sz, priv_off;
    ULONG fdarray_off, fdselect_off;
    BOOL  is_cid;
    int32_t fm_sx; /* 16.16 fixed FontMatrix a (0 if default) */
} top_dict_out_t;

static void top_dict_cb(void *ctx, int op, const int32_t *args, int nargs) {
    top_dict_out_t *o = (top_dict_out_t *)ctx;
    if (op == 17 && nargs >= 1) o->charstrings_off = (ULONG)args[0];
    else if (op == 18 && nargs >= 2) { o->priv_sz = (ULONG)args[0]; o->priv_off = (ULONG)args[1]; }
    else if (op == 1207 && nargs >= 1 && args[0] > 0) o->fm_sx = args[0];
    else if (op == 1230) o->is_cid = TRUE; /* ROS */
    else if (op == 1236 && nargs >= 1) o->fdarray_off = (ULONG)args[0];
    else if (op == 1237 && nargs >= 1) o->fdselect_off = (ULONG)args[0];
}
typedef struct priv_dict_out { ULONG subrs_off; int32_t def_w, nom_w; } priv_dict_out_t;
static void priv_dict_cb(void *ctx, int op, const int32_t *args, int nargs) {
    priv_dict_out_t *o = (priv_dict_out_t *)ctx;
    if (op == 19 && nargs >= 1) o->subrs_off = (ULONG)args[0];
    else if (op == 20 && nargs >= 1) o->def_w = args[0];
    else if (op == 21 && nargs >= 1) o->nom_w = args[0];
}

static int cff_fdselect_lookup(const otf_data_t *d, UWORD gid) {
    if (!d->cff_is_cid || !d->cff_fdselect_off || d->cff_fd_count == 0) return 0;
    const UBYTE *cb = d->raw + d->cff.off;
    ULONG cl = d->cff.len;
    ULONG p = d->cff_fdselect_off;
    if (p >= cl) return 0;
    UBYTE fmt = cb[p++];
    if (fmt == 0 && p + gid < cl) return cb[p + gid];
    if (fmt == 3 && p + 2 <= cl) {
        UWORD nrange = wb_be16(cb + p); p += 2;
        for (UWORD i = 0; i < nrange && p + 5 <= cl; i++) {
            UWORD first = wb_be16(cb + p);
            UBYTE fd = cb[p + 2];
            UWORD next = wb_be16(cb + p + 3);
            if (gid >= first && gid < next) return fd;
            p += 3;
        }
    }
    return 0;
}

static int32_t isqrt32(int64_t x) {
    if (x <= 0) return 0;
    int64_t r = 0, bit = 1LL << 46;
    while (bit > x) bit >>= 2;
    while (bit != 0) {
        if (x >= r + bit) { x -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
        bit >>= 2;
    }
    return (int32_t)r;
}

typedef struct t2_state {
    const otf_data_t *d;
    const cff_index_t *lsubrs;
    int px;
    int32_t shear;
    int32_t xmul; /* 4=normal, 5=extended */
    int32_t stk[48]; /* 16.16 font units */
    int32_t trans[32];
    int sp;
    int32_t x, y;
    int nstems;
    BOOL have_width;
    aa_canvas_t *cv;
} t2_state_t;

static inline int32_t t2_fx(const t2_state_t *st, int32_t x16, int32_t y16) {
    int64_t upem = (int64_t)st->d->upem;
    int64_t sx = (((int64_t)x16 * st->xmul) / 4LL * st->px) / (upem * 256LL);
    int64_t sh = ((int64_t)y16 * st->shear * st->px) / (upem * 65536LL);
    return (int32_t)(sx + sh);
}
static inline int32_t t2_fy(const t2_state_t *st, int32_t y16) {
    int64_t upem = (int64_t)st->d->upem;
    return -(int32_t)(((int64_t)y16 * st->px) / (upem * 256LL));
}
static void t2_rmove(t2_state_t *st, int32_t dx, int32_t dy) {
    st->x += dx; st->y += dy;
    aa_moveto(st->cv, t2_fx(st, st->x, st->y), t2_fy(st, st->y));
}
static void t2_rline(t2_state_t *st, int32_t dx, int32_t dy) {
    st->x += dx; st->y += dy;
    aa_lineto(st->cv, t2_fx(st, st->x, st->y), t2_fy(st, st->y));
}
static void t2_rrcurve(t2_state_t *st, int32_t dx1, int32_t dy1, int32_t dx2, int32_t dy2, int32_t dx3, int32_t dy3) {
    int32_t x1 = st->x + dx1, y1 = st->y + dy1;
    int32_t x2 = x1 + dx2,    y2 = y1 + dy2;
    int32_t x3 = x2 + dx3,    y3 = y2 + dy3;
    aa_cubicto(st->cv, t2_fx(st, x1, y1), t2_fy(st, y1),
                       t2_fx(st, x2, y2), t2_fy(st, y2),
                       t2_fx(st, x3, y3), t2_fy(st, y3), 0);
    st->x = x3; st->y = y3;
}

static void t2_exec(t2_state_t *st, const UBYTE *cs, ULONG len, int depth) {
    if (depth > 10 || !cs) return;
    ULONG p = 0;
    while (p < len) {
        UBYTE b = cs[p++];
        if (b >= 32 && b <= 246) {
            if (st->sp < 48) st->stk[st->sp++] = ((int32_t)b - 139) << 16;
        } else if (b >= 247 && b <= 250 && p < len) {
            if (st->sp < 48) st->stk[st->sp++] = (((int32_t)b - 247) * 256 + cs[p++] + 108) << 16;
        } else if (b >= 251 && b <= 254 && p < len) {
            if (st->sp < 48) st->stk[st->sp++] = (-((int32_t)b - 251) * 256 - cs[p++] - 108) << 16;
        } else if (b == 28 && p + 2 <= len) {
            if (st->sp < 48) st->stk[st->sp++] = ((int32_t)(int16_t)wb_be16(cs + p)) << 16;
            p += 2;
        } else if (b == 255 && p + 4 <= len) {
            if (st->sp < 48) st->stk[st->sp++] = (int32_t)wb_be32(cs + p);
            p += 4;
        } else if (b == 12 && p < len) {
            UBYTE op2 = cs[p++];
            if (op2 == 34 && st->sp >= 7) { /* hflex */
                t2_rrcurve(st, st->stk[0], 0, st->stk[1], st->stk[2], st->stk[3], 0);
                t2_rrcurve(st, st->stk[4], 0, st->stk[5], -st->stk[2], st->stk[6], 0);
                st->sp = 0;
            } else if (op2 == 35 && st->sp >= 13) { /* flex */
                t2_rrcurve(st, st->stk[0], st->stk[1], st->stk[2], st->stk[3], st->stk[4], st->stk[5]);
                t2_rrcurve(st, st->stk[6], st->stk[7], st->stk[8], st->stk[9], st->stk[10], st->stk[11]);
                st->sp = 0;
            } else if (op2 == 36 && st->sp >= 9) { /* hflex1 */
                int32_t sdy = st->stk[1] + st->stk[3] + st->stk[7];
                t2_rrcurve(st, st->stk[0], st->stk[1], st->stk[2], st->stk[3], st->stk[4], 0);
                t2_rrcurve(st, st->stk[5], 0, st->stk[6], st->stk[7], st->stk[8], -sdy);
                st->sp = 0;
            } else if (op2 == 37 && st->sp >= 11) { /* flex1 */
                int32_t dx = st->stk[0] + st->stk[2] + st->stk[4] + st->stk[6] + st->stk[8];
                int32_t dy = st->stk[1] + st->stk[3] + st->stk[5] + st->stk[7] + st->stk[9];
                int32_t adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
                t2_rrcurve(st, st->stk[0], st->stk[1], st->stk[2], st->stk[3], st->stk[4], st->stk[5]);
                if (adx > ady) t2_rrcurve(st, st->stk[6], st->stk[7], st->stk[8], st->stk[9], st->stk[10], -dy);
                else           t2_rrcurve(st, st->stk[6], st->stk[7], st->stk[8], st->stk[9], -dx, st->stk[10]);
                st->sp = 0;
            } else if (op2 == 3 && st->sp >= 2) { /* and */
                st->stk[st->sp - 2] = (st->stk[st->sp - 2] && st->stk[st->sp - 1]) ? 65536 : 0; st->sp--;
            } else if (op2 == 4 && st->sp >= 2) { /* or */
                st->stk[st->sp - 2] = (st->stk[st->sp - 2] || st->stk[st->sp - 1]) ? 65536 : 0; st->sp--;
            } else if (op2 == 5 && st->sp >= 1) { /* not */
                st->stk[st->sp - 1] = st->stk[st->sp - 1] ? 0 : 65536;
            } else if (op2 == 9 && st->sp >= 1) { /* abs */
                if (st->stk[st->sp - 1] < 0) st->stk[st->sp - 1] = -st->stk[st->sp - 1];
            } else if (op2 == 10 && st->sp >= 2) { /* add */
                st->stk[st->sp - 2] += st->stk[st->sp - 1]; st->sp--;
            } else if (op2 == 11 && st->sp >= 2) { /* sub */
                st->stk[st->sp - 2] -= st->stk[st->sp - 1]; st->sp--;
            } else if (op2 == 12 && st->sp >= 2) { /* div */
                int32_t den = st->stk[st->sp - 1];
                st->stk[st->sp - 2] = den ? (int32_t)(((int64_t)st->stk[st->sp - 2] << 16) / den) : 0;
                st->sp--;
            } else if (op2 == 14 && st->sp >= 1) { /* neg */
                st->stk[st->sp - 1] = -st->stk[st->sp - 1];
            } else if (op2 == 15 && st->sp >= 2) { /* eq */
                st->stk[st->sp - 2] = (st->stk[st->sp - 2] == st->stk[st->sp - 1]) ? 65536 : 0; st->sp--;
            } else if (op2 == 18 && st->sp >= 1) { /* drop */
                st->sp--;
            } else if (op2 == 20 && st->sp >= 2) { /* put */
                int idx = st->stk[--st->sp] >> 16;
                int32_t val = st->stk[--st->sp];
                if (idx >= 0 && idx < 32) st->trans[idx] = val;
            } else if (op2 == 21 && st->sp >= 1) { /* get */
                int idx = st->stk[st->sp - 1] >> 16;
                st->stk[st->sp - 1] = (idx >= 0 && idx < 32) ? st->trans[idx] : 0;
            } else if (op2 == 22 && st->sp >= 4) { /* ifelse */
                int32_t v2 = st->stk[--st->sp], v1 = st->stk[--st->sp];
                int32_t s2 = st->stk[--st->sp], s1 = st->stk[--st->sp];
                st->stk[st->sp++] = (v1 <= v2) ? s1 : s2;
            } else if (op2 == 24 && st->sp >= 2) { /* mul */
                st->stk[st->sp - 2] = (int32_t)(((int64_t)st->stk[st->sp - 2] * (int64_t)st->stk[st->sp - 1]) >> 16);
                st->sp--;
            } else if (op2 == 26 && st->sp >= 1) { /* sqrt */
                int64_t v = ((int64_t)st->stk[st->sp - 1]) << 16;
                st->stk[st->sp - 1] = isqrt32(v);
            } else if (op2 == 27 && st->sp >= 1 && st->sp < 48) { /* dup */
                st->stk[st->sp] = st->stk[st->sp - 1]; st->sp++;
            } else if (op2 == 28 && st->sp >= 2) { /* exch */
                int32_t t = st->stk[st->sp - 1]; st->stk[st->sp - 1] = st->stk[st->sp - 2]; st->stk[st->sp - 2] = t;
            } else if (op2 == 29 && st->sp >= 1) { /* index */
                int idx = st->stk[st->sp - 1] >> 16;
                if (idx < 0) idx = 0;
                int pos = st->sp - 2 - idx;
                st->stk[st->sp - 1] = (pos >= 0 && pos < st->sp) ? st->stk[pos] : 0;
            } else if (op2 == 30 && st->sp >= 2) { /* roll */
                int j = st->stk[--st->sp] >> 16;
                int n = st->stk[--st->sp] >> 16;
                if (n > 1 && n <= st->sp) {
                    j %= n; if (j < 0) j += n;
                    int32_t tmp[48];
                    int base = st->sp - n;
                    for (int i = 0; i < n; i++) tmp[(i + j) % n] = st->stk[base + i];
                    for (int i = 0; i < n; i++) st->stk[base + i] = tmp[i];
                }
            } else {
                st->sp = 0;
            }
        } else {
            switch (b) {
                case 1: case 3: case 18: case 23:
                    if (!st->have_width && (st->sp & 1)) st->have_width = TRUE;
                    st->nstems += st->sp >> 1;
                    st->sp = 0;
                    break;
                case 19: case 20:
                    if (st->sp > 0) {
                        if (!st->have_width && (st->sp & 1)) st->have_width = TRUE;
                        st->nstems += st->sp >> 1;
                        st->sp = 0;
                    }
                    p += (ULONG)((st->nstems + 7) >> 3);
                    break;
                case 21: {
                    int i = (!st->have_width && st->sp > 2) ? 1 : 0;
                    st->have_width = TRUE;
                    if (i + 1 < st->sp) t2_rmove(st, st->stk[i], st->stk[i + 1]);
                    st->sp = 0;
                    break;
                }
                case 22: {
                    int i = (!st->have_width && st->sp > 1) ? 1 : 0;
                    st->have_width = TRUE;
                    if (i < st->sp) t2_rmove(st, st->stk[i], 0);
                    st->sp = 0;
                    break;
                }
                case 4: {
                    int i = (!st->have_width && st->sp > 1) ? 1 : 0;
                    st->have_width = TRUE;
                    if (i < st->sp) t2_rmove(st, 0, st->stk[i]);
                    st->sp = 0;
                    break;
                }
                case 5:
                    for (int i = 0; i + 1 < st->sp; i += 2) t2_rline(st, st->stk[i], st->stk[i + 1]);
                    st->sp = 0;
                    break;
                case 6:
                    for (int i = 0; i < st->sp; i++) {
                        if ((i & 1) == 0) t2_rline(st, st->stk[i], 0);
                        else              t2_rline(st, 0, st->stk[i]);
                    }
                    st->sp = 0;
                    break;
                case 7:
                    for (int i = 0; i < st->sp; i++) {
                        if ((i & 1) == 0) t2_rline(st, 0, st->stk[i]);
                        else              t2_rline(st, st->stk[i], 0);
                    }
                    st->sp = 0;
                    break;
                case 8:
                    for (int i = 0; i + 5 < st->sp; i += 6)
                        t2_rrcurve(st, st->stk[i], st->stk[i+1], st->stk[i+2], st->stk[i+3], st->stk[i+4], st->stk[i+5]);
                    st->sp = 0;
                    break;
                case 24: {
                    int i = 0;
                    while (i + 7 < st->sp) {
                        t2_rrcurve(st, st->stk[i], st->stk[i+1], st->stk[i+2], st->stk[i+3], st->stk[i+4], st->stk[i+5]);
                        i += 6;
                    }
                    if (i + 1 < st->sp) t2_rline(st, st->stk[i], st->stk[i+1]);
                    st->sp = 0;
                    break;
                }
                case 25: {
                    int i = 0;
                    while (i + 7 < st->sp) {
                        t2_rline(st, st->stk[i], st->stk[i+1]);
                        i += 2;
                    }
                    if (i + 5 < st->sp)
                        t2_rrcurve(st, st->stk[i], st->stk[i+1], st->stk[i+2], st->stk[i+3], st->stk[i+4], st->stk[i+5]);
                    st->sp = 0;
                    break;
                }
                case 26: {
                    int i = 0; int32_t dx1 = 0;
                    if (st->sp & 1) dx1 = st->stk[i++];
                    while (i + 3 < st->sp) {
                        t2_rrcurve(st, dx1, st->stk[i], st->stk[i+1], st->stk[i+2], 0, st->stk[i+3]);
                        dx1 = 0; i += 4;
                    }
                    st->sp = 0;
                    break;
                }
                case 27: {
                    int i = 0; int32_t dy1 = 0;
                    if (st->sp & 1) dy1 = st->stk[i++];
                    while (i + 3 < st->sp) {
                        t2_rrcurve(st, st->stk[i], dy1, st->stk[i+1], st->stk[i+2], st->stk[i+3], 0);
                        dy1 = 0; i += 4;
                    }
                    st->sp = 0;
                    break;
                }
                case 30: {
                    int i = 0, phase = 0;
                    while (i + 3 < st->sp) {
                        BOOL last_extra = (i + 5 == st->sp);
                        if (phase == 0) t2_rrcurve(st, 0, st->stk[i], st->stk[i+1], st->stk[i+2], st->stk[i+3], last_extra ? st->stk[i+4] : 0);
                        else            t2_rrcurve(st, st->stk[i], 0, st->stk[i+1], st->stk[i+2], last_extra ? st->stk[i+4] : 0, st->stk[i+3]);
                        i += last_extra ? 5 : 4; phase ^= 1;
                    }
                    st->sp = 0;
                    break;
                }
                case 31: {
                    int i = 0, phase = 1;
                    while (i + 3 < st->sp) {
                        BOOL last_extra = (i + 5 == st->sp);
                        if (phase == 1) t2_rrcurve(st, st->stk[i], 0, st->stk[i+1], st->stk[i+2], last_extra ? st->stk[i+4] : 0, st->stk[i+3]);
                        else            t2_rrcurve(st, 0, st->stk[i], st->stk[i+1], st->stk[i+2], st->stk[i+3], last_extra ? st->stk[i+4] : 0);
                        i += last_extra ? 5 : 4; phase ^= 1;
                    }
                    st->sp = 0;
                    break;
                }
                case 10: {
                    if (st->sp >= 1 && st->lsubrs) {
                        int32_t sidx = (st->stk[--st->sp] >> 16) + cff_subr_bias(st->lsubrs->count);
                        const UBYTE *sp_p = NULL; ULONG sl = 0;
                        if (sidx >= 0 && cff_index_item(st->lsubrs, (ULONG)sidx, &sp_p, &sl))
                            t2_exec(st, sp_p, sl, depth + 1);
                    }
                    break;
                }
                case 29: {
                    if (st->sp >= 1) {
                        int32_t sidx = (st->stk[--st->sp] >> 16) + cff_subr_bias(st->d->cff_gsubrs.count);
                        const UBYTE *sp_p = NULL; ULONG sl = 0;
                        if (sidx >= 0 && cff_index_item(&st->d->cff_gsubrs, (ULONG)sidx, &sp_p, &sl))
                            t2_exec(st, sp_p, sl, depth + 1);
                    }
                    break;
                }
                case 11: return;
                case 14: { /* endchar (with optional 4-arg seac accented composite) */
                    aa_close(st->cv);
                    int base_i = (st->sp == 5) ? 1 : 0;
                    if (st->sp >= 4 && depth == 0) {
                        int32_t adx = st->stk[base_i];
                        int32_t ady = st->stk[base_i + 1];
                        ULONG bchar = (ULONG)(st->stk[base_i + 2] >> 16) & 0xFFU;
                        ULONG achar = (ULONG)(st->stk[base_i + 3] >> 16) & 0xFFU;
                        UWORD bg = sfnt_cmap_lookup(st->d->raw + st->d->cmap.off, st->d->cmap.len, bchar);
                        UWORD ag = sfnt_cmap_lookup(st->d->raw + st->d->cmap.off, st->d->cmap.len, achar);
                        const UBYTE *bcs = NULL, *acs = NULL; ULONG bcl = 0, acl = 0;
                        if (bg && cff_index_item(&st->d->cff_charstrings, bg, &bcs, &bcl)) {
                            t2_state_t sub; wb_memset(&sub, 0, sizeof(sub));
                            sub.d = st->d; sub.lsubrs = st->lsubrs; sub.px = st->px;
                            sub.shear = st->shear; sub.xmul = st->xmul; sub.cv = st->cv;
                            t2_exec(&sub, bcs, bcl, depth + 1);
                            aa_close(st->cv);
                        }
                        if (ag && cff_index_item(&st->d->cff_charstrings, ag, &acs, &acl)) {
                            t2_state_t sub; wb_memset(&sub, 0, sizeof(sub));
                            sub.d = st->d; sub.lsubrs = st->lsubrs; sub.px = st->px;
                            sub.shear = st->shear; sub.xmul = st->xmul; sub.cv = st->cv;
                            sub.x = adx; sub.y = ady;
                            t2_exec(&sub, acs, acl, depth + 1);
                            aa_close(st->cv);
                        }
                    }
                    return;
                }
                default: st->sp = 0; break;
            }
        }
    }
}

static const wb_glyph_t *otf_render_glyph(struct TextFont *tf, ULONG cp, UBYTE style) {
    otf_data_t *d = (otf_data_t *)tf->tf_EngineData;
    if (!d) return NULL;
    const wb_glyph_t *hit = gc_find(&d->cache, cp, tf->tf_YSize, style);
    if (hit) return hit;

    wb_glyph_t *g = gc_alloc(&d->cache, cp, tf->tf_YSize, style);
    UWORD gid = sfnt_cmap_lookup(d->raw + d->cmap.off, d->cmap.len, cp);
    UWORD mgid = gid;
    int32_t shear = (style & FSF_ITALIC) ? 56 : 0;
    int32_t xmul = (style & FSF_EXTENDED) ? 5 : 4;

    aa_canvas_t cv; aa_init(&cv);
    if (d->is_cff) {
        const UBYTE *cs = NULL; ULONG csl = 0;
        if (cff_index_item(&d->cff_charstrings, gid, &cs, &csl)) {
            t2_state_t st; wb_memset(&st, 0, sizeof(st));
            st.d = d; st.px = tf->tf_YSize; st.shear = shear; st.xmul = xmul; st.cv = &cv;
            int fd = cff_fdselect_lookup(d, gid);
            st.lsubrs = (d->cff_is_cid && fd >= 0 && fd < d->cff_fd_count) ? &d->cff_fds[fd].lsubrs : &d->cff_lsubrs;
            t2_exec(&st, cs, csl, 0);
            aa_close(&cv);
        }
    } else {
        xform2d_t xf = { (65536 * xmul) / 4, 0, 0, 65536, 0, 0 };
        ttf_emit_glyph(d, gid, tf->tf_YSize, shear, &xf, &cv, 0, &mgid);
    }
    int32_t adv_fu = sfnt_hmtx_adv(d->raw + d->hmtx.off, d->hmtx.len, d->num_hmetrics, mgid);
    int32_t adv_px = (adv_fu * (int32_t)tf->tf_YSize * xmul + (int32_t)d->upem * 2) / ((int32_t)d->upem * 4);
    if (adv_px < 1 && cp == ' ') adv_px = tf->tf_YSize / 3;
    aa_rasterize_ex(&cv, adv_px, tf->tf_YSize, style, g);
    aa_free(&cv);
    return g;
}

/* ==================== SFNT Metadata (name / OS/2 / post) ==================== */
static void sfnt_read_name_str(const UBYTE *nt, ULONG nlen, UWORD target_id, char *out, size_t cap) {
    if (!nt || nlen < 6 || !out || cap < 2) return;
    UWORD cnt = wb_be16(nt + 2);
    ULONG str_off = wb_be16(nt + 4);
    if (str_off >= nlen) return;
    ULONG best_off = 0, best_len = 0; BOOL best_utf16 = FALSE;
    for (UWORD i = 0; i < cnt && 6U + (ULONG)(i + 1) * 12U <= nlen; i++) {
        const UBYTE *r = nt + 6U + (ULONG)i * 12U;
        UWORD pid = wb_be16(r), eid = wb_be16(r + 2), nid = wb_be16(r + 6);
        UWORD sl = wb_be16(r + 8), so = wb_be16(r + 10);
        if (nid != target_id || str_off + so + sl > nlen || sl == 0) continue;
        if (pid == 3 && (eid == 1 || eid == 10)) { best_off = str_off + so; best_len = sl; best_utf16 = TRUE; break; }
        if (pid == 1 && eid == 0 && !best_len) { best_off = str_off + so; best_len = sl; best_utf16 = FALSE; }
    }
    if (!best_len) return;
    size_t o = 0;
    if (best_utf16) {
        for (ULONG p = 0; p + 1 < best_len && o + 1 < cap; p += 2) {
            UWORD u = wb_be16(nt + best_off + p);
            out[o++] = (u >= 32 && u < 127) ? (char)u : '?';
        }
    } else {
        for (ULONG p = 0; p < best_len && o + 1 < cap; p++) {
            UBYTE c = nt[best_off + p];
            out[o++] = (c >= 32 && c < 127) ? (char)c : '?';
        }
    }
    out[o] = 0;
}

/* ==================== WOFF 1.0 -> SFNT Unpacker ==================== */
static UBYTE *woff_to_sfnt(const UBYTE *wbuf, ULONG wlen, ULONG *out_len) {
    if (!wbuf || wlen < 44 || wb_memcmp(wbuf, "wOFF", 4) != 0) return NULL;
    ULONG flavor = wb_be32(wbuf + 4);
    UWORD ntables = wb_be16(wbuf + 12);
    ULONG total_sfnt = wb_be32(wbuf + 16);
    if (ntables == 0 || ntables > 128 || total_sfnt < 12U + (ULONG)ntables * 16U || total_sfnt > 8U * 1024U * 1024U)
        return NULL;
    if (44U + (ULONG)ntables * 20U > wlen) return NULL;

    UBYTE *sfnt = (UBYTE *)wb_zalloc(total_sfnt);
    if (!sfnt) return NULL;
    wb_wbe32(sfnt + 0, flavor);
    wb_wbe16(sfnt + 4, ntables);
    UWORD sr = 1, es = 0;
    while ((sr << 1) <= ntables) { sr <<= 1; es++; }
    sr <<= 4;
    wb_wbe16(sfnt + 6, sr);
    wb_wbe16(sfnt + 8, es);
    wb_wbe16(sfnt + 10, (UWORD)(ntables * 16U - sr));

    ULONG dst_pos = 12U + (ULONG)ntables * 16U;
    for (UWORD i = 0; i < ntables; i++) {
        const UBYTE *we = wbuf + 44U + (ULONG)i * 20U;
        ULONG tag = wb_be32(we + 0);
        ULONG off = wb_be32(we + 4);
        ULONG comp_len = wb_be32(we + 8);
        ULONG orig_len = wb_be32(we + 12);
        ULONG orig_csum = wb_be32(we + 16);
        if (off > wlen || comp_len > wlen - off || dst_pos > total_sfnt || orig_len > total_sfnt - dst_pos) {
            wb_free(sfnt); return NULL;
        }
        if (comp_len < orig_len) {
            ULONG got = 0;
            if (wb_inflate_zlib(wbuf + off, comp_len, sfnt + dst_pos, orig_len, &got) != 0) {
                wb_free(sfnt); return NULL;
            }
        } else {
            wb_memcpy(sfnt + dst_pos, wbuf + off, orig_len);
        }
        UBYTE *se = sfnt + 12U + (ULONG)i * 16U;
        wb_wbe32(se + 0, tag);
        wb_wbe32(se + 4, orig_csum);
        wb_wbe32(se + 8, dst_pos);
        wb_wbe32(se + 12, orig_len);
        dst_pos = (dst_pos + orig_len + 3U) & ~3U;
    }
    *out_len = total_sfnt;
    return sfnt;
}

/* ==================== Common SFNT / TTC / WOFF Opener ==================== */
struct TextFont *font_open_sfnt_buf(UBYTE *buf, ULONG len, const char *name, UWORD px_size, UBYTE style, ULONG face_idx) {
    if (!buf || len < 32) { if (buf) wb_free(buf); return NULL; }

    /* Unpack WOFF 1.0 if needed */
    if (wb_memcmp(buf, "wOFF", 4) == 0) {
        ULONG slen = 0;
        UBYTE *sfnt = woff_to_sfnt(buf, len, &slen);
        wb_free(buf);
        if (!sfnt) return NULL;
        buf = sfnt; len = slen;
    }

    /* Handle TrueType Collection ("ttcf") */
    ULONG dir_off = 0;
    if (wb_memcmp(buf, "ttcf", 4) == 0) {
        ULONG nfonts = wb_be32(buf + 8);
        if (nfonts == 0 || face_idx >= nfonts || 12U + (face_idx + 1U) * 4U > len) {
            wb_free(buf); return NULL;
        }
        dir_off = wb_be32(buf + 12U + face_idx * 4U);
        if (dir_off + 12U > len) { wb_free(buf); return NULL; }
    }

    ULONG magic = wb_be32(buf + dir_off);
    BOOL is_cff = (magic == 0x4F54544FU); /* "OTTO" */
    BOOL is_ttf = (magic == 0x00010000U || magic == 0x74727565U);
    if (!is_cff && !is_ttf) { wb_free(buf); return NULL; }

    sfnt_tbl_t head, hhea, maxp;
    if (!sfnt_find_table_at(buf, len, dir_off, "head", &head) || head.len < 52 ||
        !sfnt_find_table_at(buf, len, dir_off, "hhea", &hhea) || hhea.len < 36 ||
        !sfnt_find_table_at(buf, len, dir_off, "maxp", &maxp) || maxp.len < 6) {
        wb_free(buf);
        return NULL;
    }

    otf_data_t *d = (otf_data_t *)wb_zalloc(sizeof(otf_data_t));
    struct TextFont *tf = (struct TextFont *)wb_zalloc(sizeof(struct TextFont));
    if (!d || !tf) { wb_free(d); wb_free(tf); wb_free(buf); return NULL; }

    d->raw = buf; d->len = len; d->is_cff = is_cff;
    d->upem = wb_be16(buf + head.off + 18); if (!d->upem) d->upem = 1000;
    d->loca_fmt = wb_be16(buf + head.off + 50);
    d->ascender = wb_bes16(buf + hhea.off + 4);
    d->descender = wb_bes16(buf + hhea.off + 6);
    d->num_hmetrics = wb_be16(buf + hhea.off + 34);
    d->num_glyphs = wb_be16(buf + maxp.off + 4);
    d->cache.gen = g_font_cache_gen;
    sfnt_find_table_at(buf, len, dir_off, "cmap", &d->cmap);
    sfnt_find_table_at(buf, len, dir_off, "hmtx", &d->hmtx);
    sfnt_find_table_at(buf, len, dir_off, "kern", &d->kern);
    sfnt_find_table_at(buf, len, dir_off, "GPOS", &d->gpos);
    sfnt_find_table_at(buf, len, dir_off, "OS/2", &d->os2);
    sfnt_find_table_at(buf, len, dir_off, "post", &d->post);
    sfnt_find_table_at(buf, len, dir_off, "name", &d->name_tbl);

    if (d->post.len >= 16 && wb_be32(buf + d->post.off + 12) != 0) d->is_fixed = TRUE;
    if (d->os2.len >= 72) {
        UWORD wt = wb_be16(buf + d->os2.off + 4);
        UWORD fs = wb_be16(buf + d->os2.off + 62);
        WORD typo_asc = wb_bes16(buf + d->os2.off + 68);
        WORD typo_dsc = wb_bes16(buf + d->os2.off + 70);
        if (wt >= 700 || (fs & 0x0020U)) d->os2_bold = TRUE;
        if (fs & 0x0001U) d->os2_italic = TRUE;
        if (d->ascender == 0 && typo_asc > 0) d->ascender = typo_asc;
        if (d->descender == 0 && typo_dsc < 0) d->descender = typo_dsc;
    }

    if (is_cff) {
        if (!sfnt_find_table_at(buf, len, dir_off, "CFF ", &d->cff)) { otf_close(d); wb_free(tf); return NULL; }
        const UBYTE *cb = buf + d->cff.off;
        ULONG cl = d->cff.len;
        if (cl < 4) { otf_close(d); wb_free(tf); return NULL; }
        ULONG pos = cb[2];
        cff_index_t name_ix, top_ix, str_ix;
        if (!cff_parse_index(cb, cl, pos, &name_ix, &pos) ||
            !cff_parse_index(cb, cl, pos, &top_ix, &pos) ||
            !cff_parse_index(cb, cl, pos, &str_ix, &pos) ||
            !cff_parse_index(cb, cl, pos, &d->cff_gsubrs, &pos)) {
            otf_close(d); wb_free(tf); return NULL;
        }
        const UBYTE *td = NULL; ULONG tdl = 0;
        if (!cff_index_item(&top_ix, 0, &td, &tdl)) { otf_close(d); wb_free(tf); return NULL; }
        top_dict_out_t tdo; wb_memset(&tdo, 0, sizeof(tdo));
        cff_parse_dict(td, tdl, top_dict_cb, &tdo);
        if (tdo.fm_sx > 0 && d->upem == 1000) {
            /* Adjust upem if non-1000 FontMatrix scale */
            int32_t inv = (int32_t)(65536LL / tdo.fm_sx);
            if (inv >= 100 && inv <= 8192) d->upem = (UWORD)inv;
        }
        if (!tdo.charstrings_off || !cff_parse_index(cb, cl, tdo.charstrings_off, &d->cff_charstrings, NULL)) {
            otf_close(d); wb_free(tf); return NULL;
        }
        if (tdo.is_cid && tdo.fdarray_off && tdo.fdselect_off) {
            cff_index_t fda;
            if (cff_parse_index(cb, cl, tdo.fdarray_off, &fda, NULL)) {
                d->cff_is_cid = TRUE;
                d->cff_fdselect_off = tdo.fdselect_off;
                d->cff_fd_count = (int)(fda.count < CFF_MAX_FDS ? fda.count : CFF_MAX_FDS);
                for (int fi = 0; fi < d->cff_fd_count; fi++) {
                    const UBYTE *fdp = NULL; ULONG fdl = 0;
                    if (!cff_index_item(&fda, (ULONG)fi, &fdp, &fdl)) continue;
                    top_dict_out_t fdo; wb_memset(&fdo, 0, sizeof(fdo));
                    cff_parse_dict(fdp, fdl, top_dict_cb, &fdo);
                    if (fdo.priv_off && fdo.priv_sz && fdo.priv_off + fdo.priv_sz <= cl) {
                        priv_dict_out_t pdo; wb_memset(&pdo, 0, sizeof(pdo));
                        cff_parse_dict(cb + fdo.priv_off, fdo.priv_sz, priv_dict_cb, &pdo);
                        d->cff_fds[fi].def_w = pdo.def_w;
                        d->cff_fds[fi].nom_w = pdo.nom_w;
                        if (pdo.subrs_off)
                            cff_parse_index(cb, cl, fdo.priv_off + pdo.subrs_off, &d->cff_fds[fi].lsubrs, NULL);
                    }
                }
            }
        } else if (tdo.priv_off && tdo.priv_sz && tdo.priv_off + tdo.priv_sz <= cl) {
            priv_dict_out_t pdo; wb_memset(&pdo, 0, sizeof(pdo));
            cff_parse_dict(cb + tdo.priv_off, tdo.priv_sz, priv_dict_cb, &pdo);
            d->cff_def_width = pdo.def_w; d->cff_nom_width = pdo.nom_w;
            if (pdo.subrs_off) cff_parse_index(cb, cl, tdo.priv_off + pdo.subrs_off, &d->cff_lsubrs, NULL);
        }
    } else {
        if (!sfnt_find_table_at(buf, len, dir_off, "loca", &d->loca) ||
            !sfnt_find_table_at(buf, len, dir_off, "glyf", &d->glyf)) {
            otf_close(d); wb_free(tf); return NULL;
        }
    }

    if (px_size < 6) px_size = 12;
    tf->tf_YSize = px_size;
    UWORD g0 = d->cmap.len ? sfnt_cmap_lookup(buf + d->cmap.off, d->cmap.len, '0') : 0;
    if (!g0 && d->cmap.len) g0 = sfnt_cmap_lookup(buf + d->cmap.off, d->cmap.len, 'M');
    int32_t xadv = g0 ? sfnt_hmtx_adv(buf + d->hmtx.off, d->hmtx.len, d->num_hmetrics, g0) : (int32_t)(d->upem * 3 / 5);
    tf->tf_XSize = (UWORD)((xadv * px_size + d->upem / 2) / d->upem);
    if (!tf->tf_XSize) tf->tf_XSize = (UWORD)(px_size * 3 / 5);
    int32_t bl = ((int32_t)d->ascender * px_size + d->upem / 2) / d->upem;
    tf->tf_Baseline = (UWORD)(bl > 0 ? bl : (px_size * 3 / 4));
    tf->tf_LoChar = 32; tf->tf_HiChar = 255;
    tf->tf_Style = (UBYTE)(style | (d->os2_bold ? FSF_BOLD : 0) | (d->os2_italic ? FSF_ITALIC : 0));
    tf->tf_Flags = (UBYTE)(FPF_DISKFONT | (d->is_fixed ? 0 : FPF_PROPORTIONAL));
    tf->tf_FontKind = is_cff ? FONTKIND_OPENTYPE : FONTKIND_TRUETYPE;
    tf->tf_NumGlyphs = d->num_glyphs;
    tf->tf_Upem = d->upem;

    const char *base = name ? name : (is_cff ? "opentype.otf" : "truetype.ttf");
    for (const char *p = base; *p; p++) if (*p == '/' || *p == ':' || *p == '\\') base = p + 1;
    wb_strncpy(tf->tf_FontName, base, sizeof(tf->tf_FontName) - 1);
    tf->tf_Message.mn_Node.ln_Name = tf->tf_FontName;
    if (d->name_tbl.len >= 6) {
        sfnt_read_name_str(buf + d->name_tbl.off, d->name_tbl.len, 1, tf->tf_FamilyName, sizeof(tf->tf_FamilyName));
        sfnt_read_name_str(buf + d->name_tbl.off, d->name_tbl.len, 2, tf->tf_StyleName, sizeof(tf->tf_StyleName));
    }
    if (!tf->tf_FamilyName[0]) wb_strncpy(tf->tf_FamilyName, tf->tf_FontName, sizeof(tf->tf_FamilyName) - 1);
    if (!tf->tf_StyleName[0]) wb_strcpy(tf->tf_StyleName, "Regular");

    tf->tf_EngineData = d;
    tf->tf_EngineClose = otf_close;
    tf->tf_RenderGlyph = otf_render_glyph;
    tf->tf_KernPair = otf_kern_pair;
    wb_font_reg_native(tf);
    return tf;
}

static struct TextFont *sfnt_open_path(const char *path, UWORD px_size, UBYTE style) {
    if (!path || !path[0]) return NULL;
    char clean[256];
    wb_strncpy(clean, path, sizeof(clean) - 1); clean[sizeof(clean) - 1] = 0;
    ULONG face_idx = 0;
    char *hash = wb_strchr(clean, '#');
    if (hash) {
        *hash++ = 0;
        int v = wb_atoi(hash);
        if (v > 0) face_idx = (ULONG)v;
    }
    UBYTE *buf = NULL; ULONG len = 0;
    if (wb_file_read_all(clean, &buf, &len) != 0 || len < 32) {
        if (buf) wb_free(buf);
        return NULL;
    }
    return font_open_sfnt_buf(buf, len, clean, px_size, style, face_idx);
}

struct TextFont *font_open_truetype(const char *ttf_path, UWORD px_size, UBYTE style) {
    return sfnt_open_path(ttf_path, px_size, style);
}
struct TextFont *font_open_opentype(const char *otf_path, UWORD px_size, UBYTE style) {
    return sfnt_open_path(otf_path, px_size, style);
}
