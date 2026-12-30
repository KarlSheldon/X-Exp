/* Clean-room ISO 32000-1 PDF 1.4 parser, Flate/RLE/Hex/ASCII85 decoder,
 * outline/link navigator, full-text search engine, TrueType + area-filtered
 * anti-aliased proportional typography renderer, and ARGB32 page compositor.
 * Shared by AmigaPDF 2.0 and AmI x64 Help 1.0 (strict C11, zero -lm, links -lz).
 */
#define _POSIX_C_SOURCE 200809L
#include "pdf_core.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <zlib.h>

#include "bp_font_cp437.h"

/* ---------------- Math / Safety Helpers (Zero -lm) ---------------- */

static float pc_fabsf(float v) {
    return (v < 0.0f) ? -v : v;
}

static int pc_isfinitef(float v) {
    return (v == v) && (v > -1.0e20f) && (v < 1.0e20f);
}

static float pc_clampf(float v, float lo, float hi) {
    if (!pc_isfinitef(v)) return 0.0f;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static float pc_sqrtf(float x) {
    if (!(x > 0.0f) || !pc_isfinitef(x)) return 0.0f;
    float g = (x >= 1.0f) ? x * 0.5f : 1.0f;
    for (int i = 0; i < 14; i++) {
        float ng = 0.5f * (g + x / g);
        if (pc_fabsf(ng - g) <= 1.0e-5f * g) break;
        g = ng;
    }
    return g;
}

static int pc_round_clamp_i(float v, int lo, int hi) {
    if (!pc_isfinitef(v)) return 0;
    if (v < (float)lo) return lo;
    if (v > (float)hi) return hi;
    return (v >= 0.0f) ? (int)(v + 0.5f) : (int)(v - 0.5f);
}

static int pc_parse_float(const char *p, const char *end, const char **out_end, float *out_val) {
    if (!p || p >= end) return 0;
    const char *s = p;
    int neg = 0;
    if (*s == '-') { neg = 1; s++; }
    else if (*s == '+') { s++; }
    double acc = 0.0;
    int digits = 0;
    while (s < end && (unsigned char)(*s - '0') < 10U) {
        if (digits < 18) acc = acc * 10.0 + (double)(*s - '0');
        else acc *= 10.0;
        digits++;
        s++;
    }
    if (s < end && *s == '.') {
        s++;
        double frac = 0.1;
        int fdig = 0;
        while (s < end && (unsigned char)(*s - '0') < 10U) {
            if (fdig < 12) {
                acc += (double)(*s - '0') * frac;
                frac *= 0.1;
                fdig++;
            }
            digits++;
            s++;
        }
    }
    if (digits == 0) return 0;
    if (s < end && (*s == 'e' || *s == 'E')) {
        const char *ep = s + 1;
        int eneg = 0;
        if (ep < end && (*ep == '-' || *ep == '+')) { eneg = (*ep == '-'); ep++; }
        int expv = 0, edig = 0;
        while (ep < end && (unsigned char)(*ep - '0') < 10U) {
            if (expv < 40) expv = expv * 10 + (int)(*ep - '0');
            edig++;
            ep++;
        }
        if (edig > 0) {
            s = ep;
            double mul = 1.0, base = eneg ? 0.1 : 10.0;
            while (expv > 0) {
                if (expv & 1) mul *= base;
                base *= base;
                expv >>= 1;
            }
            acc *= mul;
        }
    }
    if (neg) acc = -acc;
    float fv = (float)acc;
    if (!pc_isfinitef(fv)) return 0;
    if (out_end) *out_end = s;
    if (out_val) *out_val = fv;
    return 1;
}

static void pc_copy_str(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t n = strlen(src);
    if (n >= cap) n = cap - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static char *pc_strdup(const char *s, size_t n) {
    char *p = (char *)malloc(n + 1);
    if (!p) return NULL;
    if (n > 0) memcpy(p, s, n);
    p[n] = '\0';
    return p;
}

static int ci_find_substr_from(const char *hay, int hlen, int start, const char *needle) {
    if (!hay || !needle || !needle[0]) return -1;
    int nlen = (int)strlen(needle);
    if (nlen <= 0 || start < 0 || start + nlen > hlen) return -1;
    for (int i = start; i <= hlen - nlen; i++) {
        int j = 0;
        while (j < nlen &&
               tolower((unsigned char)hay[i + j]) == tolower((unsigned char)needle[j])) {
            j++;
        }
        if (j == nlen) return i;
    }
    return -1;
}

static int ci_find_substr(const char *hay, int hlen, const char *needle) {
    return ci_find_substr_from(hay, hlen, 0, needle);
}

static unsigned char *read_file_all(const char *path, size_t *out_len) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    long sz = ftell(fp);
    if (sz <= 0) { fclose(fp); return NULL; }
    if (sz > 16L * 1024L * 1024L) sz = 16L * 1024L * 1024L;
    if (fseek(fp, 0, SEEK_SET) != 0) { fclose(fp); return NULL; }
    unsigned char *buf = (unsigned char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(fp); return NULL; }
    size_t n = fread(buf, 1, (size_t)sz, fp);
    buf[n] = 0;
    fclose(fp);
    if (out_len) *out_len = n;
    return buf;
}

static int is_pdf_ws(unsigned char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\0';
}

static int is_pdf_delim(unsigned char c) {
    return is_pdf_ws(c) ||
           c == '(' || c == ')' || c == '<' || c == '>' ||
           c == '[' || c == ']' || c == '/' || c == '%';
}

static uint32_t rgb_floats_to_argb(float r, float g, float b) {
    int ri = pc_round_clamp_i(r * 255.0f, 0, 255);
    int gi = pc_round_clamp_i(g * 255.0f, 0, 255);
    int bi = pc_round_clamp_i(b * 255.0f, 0, 255);
    return 0xFF000000U | ((uint32_t)ri << 16) | ((uint32_t)gi << 8) | (uint32_t)bi;
}

static unsigned char winansi_to_ascii(unsigned char b) {
    if (b >= 32 && b < 127) return b;
    switch (b) {
        case 0x80: return 'E';
        case 0x85: return '.';
        case 0x88: return '^';
        case 0x91: case 0x92: return '\'';
        case 0x93: case 0x94: return '"';
        case 0x95: return '*';
        case 0x96: case 0x97: return '-';
        case 0x98: return '~';
        case 0xA0: return ' ';
        case 0xB7: return '*';
        case 0xD7: return 'x';
        default:   return ' ';
    }
}

/* ---------------- ISO 32000-1 Base-14 AFM Width Tables (1/1000 em) ---------------- */
/* ASCII 32 (space) .. 126 (~) */

static const uint16_t k_w_helv[95] = {
    278,278,355,556,556,889,667,191,333,333,389,584,278,333,278,278,
    556,556,556,556,556,556,556,556,556,556,278,278,584,584,584,556,
    1015,667,667,722,722,667,611,778,722,278,500,667,556,833,722,778,
    667,778,722,667,611,722,667,944,667,667,611,278,278,278,469,556,
    333,556,556,500,556,556,278,556,556,222,222,500,222,833,556,556,
    556,556,333,500,278,556,500,722,500,500,500,334,260,334,584
};

static const uint16_t k_w_helv_b[95] = {
    278,333,474,556,556,889,722,238,333,333,389,584,278,333,278,278,
    556,556,556,556,556,556,556,556,556,556,333,333,584,584,584,611,
    975,722,722,722,722,667,611,778,722,278,556,722,611,833,722,778,
    667,778,722,667,611,722,667,944,667,667,611,333,278,333,584,556,
    333,556,611,556,611,556,333,611,611,278,278,556,278,889,611,611,
    611,611,389,556,333,611,556,778,556,556,500,389,280,389,584
};

static const uint16_t k_w_times[95] = {
    250,333,408,500,500,833,778,180,333,333,500,564,250,333,250,278,
    500,500,500,500,500,500,500,500,500,500,278,278,564,564,564,444,
    921,722,667,667,722,611,556,722,722,333,389,722,611,889,722,722,
    556,722,667,556,611,722,722,944,722,722,611,333,278,333,469,500,
    333,444,500,444,500,444,333,500,500,278,278,500,278,778,500,500,
    500,500,333,389,278,500,500,722,500,500,444,480,200,480,541
};

static const uint16_t k_w_times_b[95] = {
    250,333,555,500,500,1000,833,278,333,333,500,570,250,333,250,278,
    500,500,500,500,500,500,500,500,500,500,333,333,570,570,570,500,
    930,722,667,722,722,667,611,778,778,389,500,778,667,944,722,778,
    611,778,722,556,667,722,722,1000,722,722,667,333,278,333,581,500,
    333,500,556,444,556,444,333,500,556,278,333,556,278,833,556,500,
    556,556,444,389,333,556,500,722,500,500,444,394,220,394,520
};

static uint16_t base14_char_width_em1000(unsigned char ch, int is_bold, int is_mono, int is_serif) {
    if (is_mono) return 600;
    if (ch < 32 || ch > 126) ch = ' ';
    int idx = (int)ch - 32;
    if (is_serif) return is_bold ? k_w_times_b[idx] : k_w_times[idx];
    return is_bold ? k_w_helv_b[idx] : k_w_helv[idx];
}

float pdf_measure_text_pt(const char *s, int len, float font_size,
                          int is_bold, int is_italic, int is_mono, int is_serif) {
    (void)is_italic;
    if (!s || len <= 0 || !(font_size > 0.0f)) return 0.0f;
    uint32_t sum = 0;
    for (int i = 0; i < len; i++) {
        sum += (uint32_t)base14_char_width_em1000((unsigned char)s[i], is_bold, is_mono, is_serif);
    }
    return ((float)sum * 0.001f) * font_size;
}

/* ---------------- Clean-Room TrueType (.ttf) Rasterizer & Cache ---------------- */

static uint16_t ttf_u16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}
static int16_t ttf_s16(const uint8_t *p) {
    return (int16_t)ttf_u16(p);
}
static uint32_t ttf_u32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
}

typedef struct ttf_face {
    int            tried;
    int            ok;
    unsigned char *raw;
    size_t         len;
    uint16_t       upem;
    uint16_t       num_glyphs;
    uint16_t       num_hmetrics;
    int16_t        loca_fmt;
    int16_t        ascent;
    int16_t        descent;
    uint32_t       loca_off, loca_len;
    uint32_t       glyf_off, glyf_len;
    uint32_t       hmtx_off, hmtx_len;
    uint32_t       cmap_off, cmap_len;
    int            cmap_fmt; /* 4 or 0 */
} ttf_face_t;

#define PDF_NUM_FACES 7
#define PDF_GCACHE_SLOTS 512
#define PDF_GCACHE_ARENA (512U * 1024U)

typedef struct pdf_gc_entry {
    uint32_t key;       /* (face << 24) | (px_q << 12) | (ch) */
    uint8_t  valid;
    uint8_t  w, h;
    int8_t   bx;        /* left bearing from pen */
    int8_t   by;        /* top offset UP from baseline */
    float    adv_px;    /* advance in pixels */
    uint32_t arena_off;
} pdf_gc_entry_t;

static ttf_face_t     g_faces[PDF_NUM_FACES];
static pdf_gc_entry_t g_gcache[PDF_GCACHE_SLOTS];
static uint8_t       *g_garena = NULL;
static uint32_t       g_garena_used = 0;

static void gc_reset(void) {
    memset(g_gcache, 0, sizeof(g_gcache));
    g_garena_used = 0;
}

static int ttf_find_table(const unsigned char *d, size_t len, const char tag[4],
                          uint32_t *out_off, uint32_t *out_len) {
    if (len < 12) return 0;
    uint16_t ntab = ttf_u16(d + 4);
    if (12U + (size_t)ntab * 16U > len) return 0;
    for (uint16_t i = 0; i < ntab; i++) {
        const uint8_t *e = d + 12U + (size_t)i * 16U;
        if (memcmp(e, tag, 4) == 0) {
            uint32_t off = ttf_u32(e + 8);
            uint32_t tln = ttf_u32(e + 12);
            if ((uint64_t)off + (uint64_t)tln <= (uint64_t)len) {
                *out_off = off;
                *out_len = tln;
                return 1;
            }
        }
    }
    return 0;
}

static int select_face_id(int is_bold, int is_italic, int is_mono, int is_serif) {
    if (is_mono) return is_bold ? 6 : 5;
    if (is_serif) return is_bold ? 4 : 3;
    if (is_bold) return 1;
    if (is_italic) return 2;
    return 0;
}

static ttf_face_t *ttf_get_face(int fid) {
    if (fid < 0 || fid >= PDF_NUM_FACES) fid = 0;
    ttf_face_t *f = &g_faces[fid];
    if (f->tried) return f->ok ? f : NULL;
    f->tried = 1;

    static const char *const dirs[3] = {
        "/sys/Fonts/_TrueType",
        "/usr/share/fonts/truetype/liberation",
        "/usr/share/fonts/truetype/dejavu"
    };
    static const char *const names[PDF_NUM_FACES][3] = {
        { "LiberationSans-Regular.ttf",    "DejaVuSans.ttf",              NULL },
        { "LiberationSans-Bold.ttf",       "DejaVuSans-Bold.ttf",         NULL },
        { "LiberationSans-Italic.ttf",     "LiberationSans-Oblique.ttf",  "DejaVuSans-Oblique.ttf" },
        { "LiberationSerif-Regular.ttf",   "DejaVuSerif.ttf",             NULL },
        { "LiberationSerif-Bold.ttf",      "DejaVuSerif-Bold.ttf",        NULL },
        { "DejaVuSansMono.ttf",            "LiberationMono-Regular.ttf",  NULL },
        { "DejaVuSansMono-Bold.ttf",       "LiberationMono-Bold.ttf",     NULL },
    };

    unsigned char *buf = NULL;
    size_t blen = 0;
    char path[256];
    for (int ni = 0; ni < 3 && names[fid][ni] && !buf; ni++) {
        for (int di = 0; di < 3 && !buf; di++) {
            snprintf(path, sizeof(path), "%s/%s", dirs[di], names[fid][ni]);
            buf = read_file_all(path, &blen);
        }
    }
    if (!buf || blen < 32) { free(buf); return NULL; }
    uint32_t sfnt = ttf_u32(buf);
    if (sfnt != 0x00010000U && sfnt != 0x74727565U) { free(buf); return NULL; }

    uint32_t head_o, head_l, maxp_o, maxp_l, hhea_o, hhea_l, cmap_o, cmap_l;
    if (!ttf_find_table(buf, blen, "head", &head_o, &head_l) || head_l < 54 ||
        !ttf_find_table(buf, blen, "maxp", &maxp_o, &maxp_l) || maxp_l < 6 ||
        !ttf_find_table(buf, blen, "hhea", &hhea_o, &hhea_l) || hhea_l < 36 ||
        !ttf_find_table(buf, blen, "hmtx", &f->hmtx_off, &f->hmtx_len) ||
        !ttf_find_table(buf, blen, "loca", &f->loca_off, &f->loca_len) ||
        !ttf_find_table(buf, blen, "glyf", &f->glyf_off, &f->glyf_len) ||
        !ttf_find_table(buf, blen, "cmap", &cmap_o, &cmap_l) || cmap_l < 4) {
        free(buf);
        return NULL;
    }

    f->upem = ttf_u16(buf + head_o + 18);
    f->loca_fmt = ttf_s16(buf + head_o + 50);
    f->num_glyphs = ttf_u16(buf + maxp_o + 4);
    f->ascent = ttf_s16(buf + hhea_o + 4);
    f->descent = ttf_s16(buf + hhea_o + 6);
    f->num_hmetrics = ttf_u16(buf + hhea_o + 34);
    if (f->upem < 16 || f->num_glyphs == 0 || f->num_hmetrics == 0) {
        free(buf);
        return NULL;
    }

    /* Select Unicode cmap format 4 (preferred) or format 0 */
    uint16_t nsub = ttf_u16(buf + cmap_o + 2);
    uint32_t best_sub = 0;
    int best_fmt = -1;
    int best_pri = -1;
    for (uint16_t i = 0; i < nsub; i++) {
        uint32_t rec = cmap_o + 4U + (uint32_t)i * 8U;
        if ((uint64_t)rec + 8U > (uint64_t)cmap_o + cmap_l) break;
        uint16_t pid = ttf_u16(buf + rec);
        uint16_t eid = ttf_u16(buf + rec + 2);
        uint32_t soff = cmap_o + ttf_u32(buf + rec + 4);
        if ((uint64_t)soff + 4U > (uint64_t)cmap_o + cmap_l) continue;
        uint16_t fmt = ttf_u16(buf + soff);
        int pri = -1;
        if (fmt == 4 && (pid == 0 || (pid == 3 && eid == 1))) pri = 3;
        else if (fmt == 4) pri = 2;
        else if (fmt == 0) pri = 1;
        if (pri > best_pri) {
            best_pri = pri;
            best_sub = soff;
            best_fmt = (int)fmt;
        }
    }
    if (best_fmt < 0) { free(buf); return NULL; }
    f->cmap_off = best_sub;
    f->cmap_len = (cmap_o + cmap_l) - best_sub;
    f->cmap_fmt = best_fmt;
    f->raw = buf;
    f->len = blen;
    f->ok = 1;
    return f;
}

static uint16_t ttf_map_char(const ttf_face_t *f, uint32_t cp) {
    const uint8_t *t = f->raw + f->cmap_off;
    uint32_t tlen = f->cmap_len;
    if (f->cmap_fmt == 0) {
        if (cp < 256 && 6U + cp < tlen) return (uint16_t)t[6U + cp];
        return 0;
    }
    if (f->cmap_fmt == 4 && tlen >= 16) {
        uint16_t seg_x2 = ttf_u16(t + 6);
        uint16_t nseg = seg_x2 >> 1;
        uint32_t end_off = 14U;
        uint32_t start_off = end_off + seg_x2 + 2U;
        uint32_t delta_off = start_off + seg_x2;
        uint32_t range_off = delta_off + seg_x2;
        if (range_off + seg_x2 > tlen) return 0;
        for (uint16_t i = 0; i < nseg; i++) {
            uint16_t ec = ttf_u16(t + end_off + i * 2U);
            if (cp > ec) continue;
            uint16_t sc = ttf_u16(t + start_off + i * 2U);
            if (cp < sc) return 0;
            int16_t idelta = ttf_s16(t + delta_off + i * 2U);
            uint16_t irange = ttf_u16(t + range_off + i * 2U);
            if (irange == 0) {
                return (uint16_t)((int32_t)cp + idelta);
            }
            uint32_t goff = range_off + i * 2U + irange + (cp - sc) * 2U;
            if (goff + 2U > tlen) return 0;
            uint16_t gid = ttf_u16(t + goff);
            if (gid == 0) return 0;
            return (uint16_t)((int32_t)gid + idelta);
        }
    }
    return 0;
}

static uint16_t ttf_glyph_adv_fu(const ttf_face_t *f, uint16_t gid) {
    uint16_t idx = (gid < f->num_hmetrics) ? gid : (uint16_t)(f->num_hmetrics - 1U);
    uint32_t off = f->hmtx_off + (uint32_t)idx * 4U;
    if (off + 2U > f->hmtx_off + f->hmtx_len) return (uint16_t)(f->upem / 2U);
    return ttf_u16(f->raw + off);
}

static int ttf_glyph_span(const ttf_face_t *f, uint16_t gid, uint32_t *out_off, uint32_t *out_len) {
    if (gid >= f->num_glyphs) return 0;
    uint32_t o0, o1;
    if (f->loca_fmt == 0) {
        if ((uint32_t)(gid + 1U) * 2U + 2U > f->loca_len) return 0;
        o0 = (uint32_t)ttf_u16(f->raw + f->loca_off + (uint32_t)gid * 2U) * 2U;
        o1 = (uint32_t)ttf_u16(f->raw + f->loca_off + (uint32_t)(gid + 1U) * 2U) * 2U;
    } else {
        if ((uint32_t)(gid + 1U) * 4U + 4U > f->loca_len) return 0;
        o0 = ttf_u32(f->raw + f->loca_off + (uint32_t)gid * 4U);
        o1 = ttf_u32(f->raw + f->loca_off + (uint32_t)(gid + 1U) * 4U);
    }
    if (o1 <= o0 || o1 > f->glyf_len) return 0;
    *out_off = f->glyf_off + o0;
    *out_len = o1 - o0;
    return 1;
}

/* Minimal 4x4 supersampled non-zero winding edge collector */
typedef struct ttf_edge {
    float x0, y0, x1, y1; /* pixel space, y UP from baseline */
    int   dir;
} ttf_edge_t;

typedef struct ttf_builder {
    ttf_edge_t *edges;
    int         cnt;
    int         cap;
    float       cx, cy, sx, sy;
    float       minx, maxx, miny, maxy;
    int         has_pt;
} ttf_builder_t;

static void tb_add_seg(ttf_builder_t *b, float x0, float y0, float x1, float y1) {
    if (pc_fabsf(y1 - y0) < 1.0e-4f) return;
    if (b->cnt >= b->cap) {
        int ncap = b->cap ? b->cap * 2 : 128;
        ttf_edge_t *ne = (ttf_edge_t *)realloc(b->edges, (size_t)ncap * sizeof(ttf_edge_t));
        if (!ne) return;
        b->edges = ne;
        b->cap = ncap;
    }
    ttf_edge_t *e = &b->edges[b->cnt++];
    if (y0 < y1) { e->x0 = x0; e->y0 = y0; e->x1 = x1; e->y1 = y1; e->dir = 1; }
    else         { e->x0 = x1; e->y0 = y1; e->x1 = x0; e->y1 = y0; e->dir = -1; }
    if (!b->has_pt) {
        b->minx = (x0 < x1) ? x0 : x1;
        b->maxx = (x0 > x1) ? x0 : x1;
        b->miny = e->y0;
        b->maxy = e->y1;
        b->has_pt = 1;
    } else {
        if (x0 < b->minx) b->minx = x0;
        if (x1 < b->minx) b->minx = x1;
        if (x0 > b->maxx) b->maxx = x0;
        if (x1 > b->maxx) b->maxx = x1;
        if (e->y0 < b->miny) b->miny = e->y0;
        if (e->y1 > b->maxy) b->maxy = e->y1;
    }
}

static void tb_quad(ttf_builder_t *b, float x0, float y0, float cx, float cy, float x1, float y1, int depth) {
    float mx = 0.5f * (x0 + x1), my = 0.5f * (y0 + y1);
    float d = pc_fabsf(cx - mx) + pc_fabsf(cy - my);
    if (depth >= 5 || d < 0.18f) {
        tb_add_seg(b, x0, y0, x1, y1);
        return;
    }
    float x01 = 0.5f * (x0 + cx), y01 = 0.5f * (y0 + cy);
    float x12 = 0.5f * (cx + x1), y12 = 0.5f * (cy + y1);
    float xm  = 0.5f * (x01 + x12), ym = 0.5f * (y01 + y12);
    tb_quad(b, x0, y0, x01, y01, xm, ym, depth + 1);
    tb_quad(b, xm, ym, x12, y12, x1, y1, depth + 1);
}

typedef struct ttf_xf {
    float a, b, c, d, tx, ty;
} ttf_xf_t;

static void ttf_emit_outline(const ttf_face_t *f, uint16_t gid, float px, const ttf_xf_t *xf,
                             ttf_builder_t *b, int depth, uint16_t *metric_gid) {
    if (depth > 5) return;
    uint32_t goff = 0, glen = 0;
    if (!ttf_glyph_span(f, gid, &goff, &glen) || glen < 10) return;
    const uint8_t *g = f->raw + goff;
    int16_t ncont = ttf_s16(g);
    if (ncont == 0) return;

    if (ncont < 0) {
        uint32_t p = 10;
        for (int guard = 0; guard < 24 && p + 4 <= glen; guard++) {
            uint16_t fl = ttf_u16(g + p); p += 2;
            uint16_t cgid = ttf_u16(g + p); p += 2;
            float a1 = 0.0f, a2 = 0.0f;
            if (fl & 0x0001) {
                if (p + 4 > glen) break;
                a1 = (float)ttf_s16(g + p);
                a2 = (float)ttf_s16(g + p + 2);
                p += 4;
            } else {
                if (p + 2 > glen) break;
                a1 = (float)(int8_t)g[p];
                a2 = (float)(int8_t)g[p + 1];
                p += 2;
            }
            float m_a = 1.0f, m_b = 0.0f, m_c = 0.0f, m_d = 1.0f;
            if (fl & 0x0008) {
                if (p + 2 > glen) break;
                m_a = m_d = (float)ttf_s16(g + p) / 16384.0f; p += 2;
            } else if (fl & 0x0040) {
                if (p + 4 > glen) break;
                m_a = (float)ttf_s16(g + p) / 16384.0f;
                m_d = (float)ttf_s16(g + p + 2) / 16384.0f; p += 4;
            } else if (fl & 0x0080) {
                if (p + 8 > glen) break;
                m_a = (float)ttf_s16(g + p) / 16384.0f;
                m_b = (float)ttf_s16(g + p + 2) / 16384.0f;
                m_c = (float)ttf_s16(g + p + 4) / 16384.0f;
                m_d = (float)ttf_s16(g + p + 6) / 16384.0f; p += 8;
            }
            if ((fl & 0x0200) && metric_gid) *metric_gid = cgid;
            ttf_xf_t sub;
            sub.a = xf->a * m_a + xf->c * m_b;
            sub.b = xf->b * m_a + xf->d * m_b;
            sub.c = xf->a * m_c + xf->c * m_d;
            sub.d = xf->b * m_c + xf->d * m_d;
            if (fl & 0x0002) {
                sub.tx = xf->tx + xf->a * a1 + xf->c * a2;
                sub.ty = xf->ty + xf->b * a1 + xf->d * a2;
            } else {
                sub.tx = xf->tx;
                sub.ty = xf->ty;
            }
            ttf_emit_outline(f, cgid, px, &sub, b, depth + 1, metric_gid);
            if (!(fl & 0x0020)) break;
        }
        return;
    }

    uint32_t end_pos = 10;
    if (end_pos + (uint32_t)ncont * 2U + 2U > glen) return;
    uint16_t npts = (uint16_t)(ttf_u16(g + end_pos + (uint32_t)(ncont - 1) * 2U) + 1U);
    if (npts == 0 || npts > 2048) return;
    uint32_t p = end_pos + (uint32_t)ncont * 2U;
    uint16_t ilen = ttf_u16(g + p);
    p += 2U + ilen;
    if (p >= glen) return;

    uint8_t *flags = (uint8_t *)malloc(npts);
    float *xs = (float *)malloc((size_t)npts * sizeof(float));
    float *ys = (float *)malloc((size_t)npts * sizeof(float));
    if (!flags || !xs || !ys) { free(flags); free(xs); free(ys); return; }

    for (uint16_t i = 0; i < npts && p < glen; ) {
        uint8_t fl = g[p++];
        flags[i++] = fl;
        if (fl & 0x08) {
            if (p >= glen) break;
            uint8_t rep = g[p++];
            while (rep-- > 0 && i < npts) flags[i++] = fl;
        }
    }
    int32_t cx = 0;
    for (uint16_t i = 0; i < npts; i++) {
        uint8_t fl = flags[i];
        int32_t dx = 0;
        if (fl & 0x02) { if (p < glen) dx = (fl & 0x10) ? (int32_t)g[p++] : -(int32_t)g[p++]; }
        else if (!(fl & 0x10) && p + 2 <= glen) { dx = ttf_s16(g + p); p += 2; }
        cx += dx;
        xs[i] = (float)cx;
    }
    int32_t cy = 0;
    for (uint16_t i = 0; i < npts; i++) {
        uint8_t fl = flags[i];
        int32_t dy = 0;
        if (fl & 0x04) { if (p < glen) dy = (fl & 0x20) ? (int32_t)g[p++] : -(int32_t)g[p++]; }
        else if (!(fl & 0x20) && p + 2 <= glen) { dy = ttf_s16(g + p); p += 2; }
        cy += dy;
        ys[i] = (float)cy;
    }

    float sc = px / (float)f->upem;
    for (uint16_t i = 0; i < npts; i++) {
        float tx = xf->tx + xf->a * xs[i] + xf->c * ys[i];
        float ty = xf->ty + xf->b * xs[i] + xf->d * ys[i];
        xs[i] = tx * sc;
        ys[i] = ty * sc;
    }

    uint16_t start = 0;
    for (int c = 0; c < ncont; c++) {
        uint16_t last = ttf_u16(g + end_pos + (uint32_t)c * 2U);
        if (last >= npts || last < start) { start = (uint16_t)(last + 1U); continue; }
        int cnt = (int)(last - start + 1);
        float sx0, sy0;
        int f0 = (flags[start] & 1) != 0;
        int flast = (flags[last] & 1) != 0;
        int begin = 0;
        if (f0) { sx0 = xs[start]; sy0 = ys[start]; begin = 1; }
        else if (flast) { sx0 = xs[last]; sy0 = ys[last]; begin = 0; }
        else { sx0 = 0.5f * (xs[last] + xs[start]); sy0 = 0.5f * (ys[last] + ys[start]); begin = 0; }

        float curx = sx0, cury = sy0;
        int have_off = 0;
        float ox = 0.0f, oy = 0.0f;
        for (int k = begin; k < cnt; k++) {
            int i = (int)start + k;
            int on = (flags[i] & 1) != 0;
            if (on) {
                if (have_off) {
                    tb_quad(b, curx, cury, ox, oy, xs[i], ys[i], 0);
                    have_off = 0;
                } else {
                    tb_add_seg(b, curx, cury, xs[i], ys[i]);
                }
                curx = xs[i]; cury = ys[i];
            } else {
                if (have_off) {
                    float mx = 0.5f * (ox + xs[i]), my = 0.5f * (oy + ys[i]);
                    tb_quad(b, curx, cury, ox, oy, mx, my, 0);
                    curx = mx; cury = my;
                }
                ox = xs[i]; oy = ys[i];
                have_off = 1;
            }
        }
        if (have_off) tb_quad(b, curx, cury, ox, oy, sx0, sy0, 0);
        else tb_add_seg(b, curx, cury, sx0, sy0);
        start = (uint16_t)(last + 1U);
    }
    free(flags); free(xs); free(ys);
}

static const pdf_gc_entry_t *ttf_get_glyph(int fid, unsigned char ch, float px_size) {
    ttf_face_t *f = ttf_get_face(fid);
    if (!f) return NULL;
    if (ch < 32 || ch > 126) ch = ' ';
    if (px_size < 4.0f) px_size = 4.0f;
    if (px_size > 96.0f) px_size = 96.0f;
    int px_q = pc_round_clamp_i(px_size * 4.0f, 16, 384); /* 0.25 px quantization */
    float qpx = (float)px_q * 0.25f;

    uint32_t key = ((uint32_t)fid << 24) | ((uint32_t)px_q << 12) | (uint32_t)ch;
    uint32_t slot = (key * 2654435761U) & (PDF_GCACHE_SLOTS - 1U);
    for (uint32_t probe = 0; probe < 8; probe++) {
        uint32_t idx = (slot + probe) & (PDF_GCACHE_SLOTS - 1U);
        if (g_gcache[idx].valid && g_gcache[idx].key == key) return &g_gcache[idx];
        if (!g_gcache[idx].valid) { slot = idx; break; }
    }

    if (!g_garena) {
        g_garena = (uint8_t *)malloc(PDF_GCACHE_ARENA);
        if (!g_garena) return NULL;
        gc_reset();
    }

    uint16_t gid = ttf_map_char(f, (uint32_t)ch);
    uint16_t mgid = gid;
    ttf_builder_t b;
    memset(&b, 0, sizeof(b));
    ttf_xf_t id = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
    ttf_emit_outline(f, gid, qpx, &id, &b, 0, &mgid);

    float adv_px = ((float)ttf_glyph_adv_fu(f, mgid) * qpx) / (float)f->upem;
    int x0 = 0, x1 = 0, y0 = 0, y1 = 0, gw = 0, gh = 0;
    if (b.has_pt) {
        x0 = (int)(b.minx < 0.0f ? (b.minx - 0.999f) : b.minx);
        x1 = (int)(b.maxx + 0.999f);
        y0 = (int)(b.miny < 0.0f ? (b.miny - 0.999f) : b.miny);
        y1 = (int)(b.maxy + 0.999f);
        gw = x1 - x0;
        gh = y1 - y0;
        if (gw < 0) gw = 0;
        if (gh < 0) gh = 0;
        if (gw > 96) gw = 96;
        if (gh > 120) gh = 120;
    }
    uint32_t need = (uint32_t)gw * (uint32_t)gh;
    if (need > PDF_GCACHE_ARENA / 4U) {
        free(b.edges);
        return NULL;
    }
    if (g_garena_used + need > PDF_GCACHE_ARENA || g_gcache[slot].valid) {
        gc_reset();
        slot = (key * 2654435761U) & (PDF_GCACHE_SLOTS - 1U);
    }

    uint8_t *dst = g_garena + g_garena_used;
    if (need > 0) memset(dst, 0, need);

    /* 4x4 supersampled non-zero winding rasterization (y goes UP from baseline) */
    if (gw > 0 && gh > 0 && b.cnt > 0) {
        float xhits[64];
        int   xdir[64];
        for (int py = 0; py < gh; py++) {
            /* Top row py=0 corresponds to highest y (y1 - 1) */
            float row_bot = (float)(y1 - 1 - py);
            uint8_t *cov = dst + py * gw;
            for (int sy = 0; sy < 4; sy++) {
                float scan_y = row_bot + ((float)sy + 0.5f) * 0.25f;
                int nh = 0;
                for (int i = 0; i < b.cnt && nh < 64; i++) {
                    const ttf_edge_t *e = &b.edges[i];
                    if (scan_y >= e->y0 && scan_y < e->y1) {
                        float t = (scan_y - e->y0) / (e->y1 - e->y0);
                        xhits[nh] = e->x0 + t * (e->x1 - e->x0);
                        xdir[nh] = e->dir;
                        nh++;
                    }
                }
                /* Insertion sort by x */
                for (int i = 1; i < nh; i++) {
                    float kx = xhits[i];
                    int kd = xdir[i];
                    int j = i - 1;
                    while (j >= 0 && xhits[j] > kx) {
                        xhits[j + 1] = xhits[j];
                        xdir[j + 1] = xdir[j];
                        j--;
                    }
                    xhits[j + 1] = kx;
                    xdir[j + 1] = kd;
                }
                int wind = 0;
                for (int i = 0; i + 1 < nh; i++) {
                    wind += xdir[i];
                    if (wind != 0) {
                        float xa = xhits[i] - (float)x0;
                        float xb = xhits[i + 1] - (float)x0;
                        if (xb <= 0.0f || xa >= (float)gw) continue;
                        if (xa < 0.0f) xa = 0.0f;
                        if (xb > (float)gw) xb = (float)gw;
                        int ix0 = (int)xa;
                        int ix1 = (int)(xb + 0.9999f);
                        if (ix1 > gw) ix1 = gw;
                        for (int px = ix0; px < ix1; px++) {
                            float lo = (xa > (float)px) ? xa : (float)px;
                            float hi = (xb < (float)(px + 1)) ? xb : (float)(px + 1);
                            float frac = hi - lo;
                            if (frac > 0.0f) {
                                int add = (int)(frac * 63.75f + 0.5f);
                                int v = (int)cov[px] + add;
                                cov[px] = (uint8_t)(v > 255 ? 255 : v);
                            }
                        }
                    }
                }
            }
        }
    }
    free(b.edges);

    pdf_gc_entry_t *e = &g_gcache[slot];
    e->key = key;
    e->valid = 1;
    e->w = (uint8_t)gw;
    e->h = (uint8_t)gh;
    e->bx = (int8_t)(x0 < -127 ? -127 : (x0 > 127 ? 127 : x0));
    e->by = (int8_t)(y1 < -127 ? -127 : (y1 > 127 ? 127 : y1));
    e->adv_px = adv_px;
    e->arena_off = g_garena_used;
    g_garena_used += need;
    return e;
}

static float glyph_adv_px(int fid, unsigned char ch, float px_size,
                          int is_bold, int is_mono, int is_serif) {
    const pdf_gc_entry_t *g = ttf_get_glyph(fid, ch, px_size);
    if (g) return g->adv_px;
    return ((float)base14_char_width_em1000(ch, is_bold, is_mono, is_serif) * 0.001f) * px_size;
}

static float measure_text_px(int fid, const char *s, int len, float px_size,
                             int is_bold, int is_mono, int is_serif) {
    float tot = 0.0f;
    for (int i = 0; i < len; i++) {
        tot += glyph_adv_px(fid, (unsigned char)s[i], px_size, is_bold, is_mono, is_serif);
    }
    return tot;
}

/* ---------------- Object Index & Dictionary Lookups ---------------- */

static int index_objects(pdf_doc_t *doc) {
    const unsigned char *d = doc->raw;
    size_t len = doc->raw_len;
    int cap = 128;
    int cnt = 0;
    pdf_obj_entry_t *arr = (pdf_obj_entry_t *)malloc((size_t)cap * sizeof(pdf_obj_entry_t));
    if (!arr) return -1;

    size_t i = 0;
    while (i + 7 < len) {
        int at_line = (i == 0 || d[i - 1] == '\n' || d[i - 1] == '\r');
        if (at_line && isdigit(d[i])) {
            size_t j = i;
            int obj_num = 0;
            while (j < len && isdigit(d[j])) {
                obj_num = obj_num * 10 + (int)(d[j] - '0');
                j++;
            }
            if (j < len && (d[j] == ' ' || d[j] == '\t')) {
                while (j < len && (d[j] == ' ' || d[j] == '\t')) j++;
                if (j < len && isdigit(d[j])) {
                    while (j < len && isdigit(d[j])) j++;
                    while (j < len && (d[j] == ' ' || d[j] == '\t')) j++;
                    if (j + 3 <= len && memcmp(d + j, "obj", 3) == 0 &&
                        (j + 3 == len || is_pdf_delim(d[j + 3]))) {
                        size_t body_start = j + 3;
                        size_t k = body_start;
                        size_t body_end = len;
                        while (k + 6 <= len) {
                            if (d[k] == 's' && memcmp(d + k, "stream", 6) == 0 &&
                                (k == body_start || is_pdf_delim(d[k - 1])) &&
                                (k + 6 < len && (d[k + 6] == '\n' || d[k + 6] == '\r'))) {
                                k += 6;
                                while (k + 9 <= len) {
                                    if (d[k] == 'e' && memcmp(d + k, "endstream", 9) == 0) {
                                        k += 9;
                                        break;
                                    }
                                    k++;
                                }
                                continue;
                            }
                            if (d[k] == 'e' && memcmp(d + k, "endobj", 6) == 0 &&
                                (k == body_start || is_pdf_delim(d[k - 1]))) {
                                body_end = k;
                                break;
                            }
                            k++;
                        }
                        if (cnt >= cap) {
                            int ncap = cap * 2;
                            pdf_obj_entry_t *tmp = (pdf_obj_entry_t *)realloc(arr, (size_t)ncap * sizeof(pdf_obj_entry_t));
                            if (!tmp) break;
                            arr = tmp;
                            cap = ncap;
                        }
                        arr[cnt].obj_num = obj_num;
                        arr[cnt].body_off = body_start;
                        arr[cnt].body_len = (body_end > body_start) ? (body_end - body_start) : 0;
                        cnt++;
                        i = (body_end < len) ? body_end + 6 : len;
                        continue;
                    }
                }
            }
        }
        i++;
    }
    doc->objs = arr;
    doc->num_objs = cnt;
    return cnt;
}

static const pdf_obj_entry_t *find_obj(const pdf_doc_t *doc, int obj_num) {
    if (obj_num <= 0) return NULL;
    /* Last occurrence wins for incremental updates */
    for (int i = doc->num_objs - 1; i >= 0; i--) {
        if (doc->objs[i].obj_num == obj_num) return &doc->objs[i];
    }
    return NULL;
}

static const char *find_key(const char *s, size_t len, const char *key) {
    size_t klen = strlen(key);
    if (klen == 0) return NULL;
    char c0 = key[0];
    for (size_t i = 0; i + klen <= len; i++) {
        if (s[i] == c0 && memcmp(s + i, key, klen) == 0) {
            if (i + klen == len || is_pdf_delim((unsigned char)s[i + klen])) {
                return s + i + klen;
            }
        }
    }
    return NULL;
}

static const char *find_last_trailer(const char *raw, size_t len, size_t *out_len) {
    if (len < 7) return NULL;
    for (size_t i = len - 7; ; i--) {
        if (memcmp(raw + i, "trailer", 7) == 0 &&
            (i == 0 || is_pdf_ws((unsigned char)raw[i - 1])) &&
            (i + 7 == len || is_pdf_delim((unsigned char)raw[i + 7]))) {
            const char *t = raw + i + 7;
            size_t rem = len - (i + 7);
            const char *sx = find_key(t, rem, "startxref");
            *out_len = sx ? (size_t)(sx - t) : rem;
            return t;
        }
        if (i == 0) break;
    }
    return NULL;
}

static int parse_pdf_string(const char *s, const char *end, char *out, size_t cap, const char **out_next) {
    size_t k = 0;
    if (s >= end || *s != '(') {
        if (out && cap) out[0] = '\0';
        return 0;
    }
    s++;
    int depth = 1;
    while (s < end && depth > 0) {
        unsigned char c = (unsigned char)*s++;
        if (c == '\\' && s < end) {
            unsigned char n = (unsigned char)*s++;
            if (n == '\r') {
                if (s < end && *s == '\n') s++;
                continue; /* line continuation */
            }
            if (n == '\n') continue; /* line continuation */
            if (n == 'n' || n == 'r' || n == 't') c = ' ';
            else if (n == 'b' || n == 'f') c = ' ';
            else if (n == '(' || n == ')' || n == '\\') c = n;
            else if (n >= '0' && n <= '7') {
                int v = (int)(n - '0');
                for (int o = 0; o < 2 && s < end && *s >= '0' && *s <= '7'; o++) {
                    v = v * 8 + (int)(*s++ - '0');
                }
                c = winansi_to_ascii((unsigned char)(v & 0xFF));
            } else {
                c = winansi_to_ascii(n);
            }
            if (out && k + 1 < cap && c >= 32 && c < 127) out[k++] = (char)c;
            continue;
        }
        if (c == '(') {
            depth++;
            if (out && k + 1 < cap) out[k++] = '(';
        } else if (c == ')') {
            depth--;
            if (depth > 0 && out && k + 1 < cap) out[k++] = ')';
        } else {
            unsigned char mapped = winansi_to_ascii(c);
            if (out && k + 1 < cap) out[k++] = (char)mapped;
        }
    }
    if (out && cap) out[k] = '\0';
    if (out_next) *out_next = s;
    return (int)k;
}

static int parse_hex_string(const char *s, const char *end, char *out, size_t cap, const char **out_next) {
    if (s >= end || *s != '<') {
        if (out && cap) out[0] = '\0';
        return 0;
    }
    s++;
    unsigned char raw[512];
    size_t rlen = 0;
    int hi = -1;
    while (s < end && *s != '>') {
        char c = *s++;
        int v = -1;
        if (c >= '0' && c <= '9') v = c - '0';
        else if (c >= 'a' && c <= 'f') v = 10 + (c - 'a');
        else if (c >= 'A' && c <= 'F') v = 10 + (c - 'A');
        else continue;
        if (hi < 0) hi = v;
        else {
            if (rlen < sizeof(raw)) raw[rlen++] = (unsigned char)((hi << 4) | v);
            hi = -1;
        }
    }
    if (hi >= 0 && rlen < sizeof(raw)) raw[rlen++] = (unsigned char)(hi << 4);
    if (s < end && *s == '>') s++;

    size_t k = 0;
    if (rlen >= 2 && raw[0] == 0xFE && raw[1] == 0xFF) {
        /* UTF-16BE string */
        for (size_t i = 2; i + 1 < rlen && k + 1 < cap; i += 2) {
            uint16_t cp = (uint16_t)(((uint16_t)raw[i] << 8) | raw[i + 1]);
            if (cp >= 32 && cp < 127) out[k++] = (char)cp;
            else if (cp == 0x2013 || cp == 0x2014) out[k++] = '-';
            else if (cp == 0x2018 || cp == 0x2019) out[k++] = '\'';
            else if (cp == 0x201C || cp == 0x201D) out[k++] = '"';
            else out[k++] = ' ';
        }
    } else {
        for (size_t i = 0; i < rlen && k + 1 < cap; i++) {
            out[k++] = (char)winansi_to_ascii(raw[i]);
        }
    }
    if (out && cap) out[k] = '\0';
    if (out_next) *out_next = s;
    return (int)k;
}

static int parse_int_after(const char *s, const char *end, int *ok) {
    while (s < end && is_pdf_ws((unsigned char)*s)) s++;
    int neg = 0;
    if (s < end && *s == '-') { neg = 1; s++; }
    else if (s < end && *s == '+') { s++; }
    if (s >= end || !isdigit((unsigned char)*s)) { if (ok) *ok = 0; return 0; }
    int num = 0;
    while (s < end && isdigit((unsigned char)*s)) {
        if (num < 100000000) num = num * 10 + (int)(*s - '0');
        s++;
    }
    if (ok) *ok = 1;
    return neg ? -num : num;
}

static int parse_ref_after(const char *s, const char *end) {
    while (s < end && is_pdf_ws((unsigned char)*s)) s++;
    if (s >= end || !isdigit((unsigned char)*s)) return -1;
    int num = 0;
    while (s < end && isdigit((unsigned char)*s)) {
        num = num * 10 + (int)(*s - '0');
        s++;
    }
    return num;
}

static int parse_indirect_ref(const char *s, const char *end) {
    while (s < end && is_pdf_ws((unsigned char)*s)) s++;
    if (s >= end || !isdigit((unsigned char)*s)) return -1;
    int num = 0;
    while (s < end && isdigit((unsigned char)*s)) {
        num = num * 10 + (int)(*s - '0');
        s++;
    }
    while (s < end && is_pdf_ws((unsigned char)*s)) s++;
    if (s >= end || !isdigit((unsigned char)*s)) return -1;
    while (s < end && isdigit((unsigned char)*s)) s++;
    while (s < end && is_pdf_ws((unsigned char)*s)) s++;
    if (s < end && *s == 'R') return num;
    return -1;
}

static int parse_box_array(const char *s, const char *end, float out[4]) {
    const char *lb = memchr(s, '[', (size_t)(end - s));
    if (!lb) return 0;
    float v[4] = {0, 0, 0, 0};
    const char *p = lb + 1;
    for (int i = 0; i < 4; i++) {
        while (p < end && is_pdf_ws((unsigned char)*p)) p++;
        const char *np = NULL;
        if (!pc_parse_float(p, end, &np, &v[i])) return 0;
        p = np;
    }
    if (v[2] > v[0] && v[3] > v[1]) {
        out[0] = v[0]; out[1] = v[1]; out[2] = v[2]; out[3] = v[3];
        return 1;
    }
    return 0;
}

static int page_index_for_obj(const pdf_doc_t *doc, int obj_num) {
    for (int i = 0; i < doc->num_pages; i++) {
        if (doc->page_obj_nums[i] == obj_num) return i;
    }
    return -1;
}

static void parse_info_dict(pdf_doc_t *doc) {
    const char *raw = (const char *)doc->raw;
    size_t tlen = 0;
    const char *tr_base = find_last_trailer(raw, doc->raw_len, &tlen);
    const char *tr = tr_base ? find_key(tr_base, tlen, "/Info") : NULL;
    if (!tr) tr = find_key(raw, doc->raw_len, "/Info");
    if (!tr) return;
    int info_num = parse_ref_after(tr, raw + doc->raw_len);
    const pdf_obj_entry_t *e = find_obj(doc, info_num);
    if (!e) return;
    const char *b = raw + e->body_off;
    const char *end = b + e->body_len;
    const char *p;

    p = find_key(b, e->body_len, "/Title");
    if (p) {
        while (p < end && *p != '(' && *p != '<') p++;
        if (p < end && *p == '(') parse_pdf_string(p, end, doc->title, sizeof(doc->title), NULL);
        else if (p < end && *p == '<') parse_hex_string(p, end, doc->title, sizeof(doc->title), NULL);
    }
    p = find_key(b, e->body_len, "/Author");
    if (p) {
        while (p < end && *p != '(' && *p != '<') p++;
        if (p < end && *p == '(') parse_pdf_string(p, end, doc->author, sizeof(doc->author), NULL);
        else if (p < end && *p == '<') parse_hex_string(p, end, doc->author, sizeof(doc->author), NULL);
    }
    p = find_key(b, e->body_len, "/Subject");
    if (p) {
        while (p < end && *p != '(' && *p != '<') p++;
        if (p < end && *p == '(') parse_pdf_string(p, end, doc->subject, sizeof(doc->subject), NULL);
        else if (p < end && *p == '<') parse_hex_string(p, end, doc->subject, sizeof(doc->subject), NULL);
    }
}

typedef struct page_inh {
    float mb[4];
    int   has_mb;
    int   rotate;
    int   res_obj;
} page_inh_t;

static void collect_pages_rec(pdf_doc_t *doc, int obj_num, int depth,
                              const page_inh_t *parent, page_inh_t *leaf_inh) {
    if (depth > 16 || doc->num_pages >= PDF_MAX_PAGES) return;
    const pdf_obj_entry_t *e = find_obj(doc, obj_num);
    if (!e) return;
    const char *b = (const char *)doc->raw + e->body_off;
    const char *end = b + e->body_len;

    page_inh_t cur = *parent;
    const char *mb = find_key(b, e->body_len, "/MediaBox");
    if (mb && parse_box_array(mb, end, cur.mb)) cur.has_mb = 1;
    const char *cb = find_key(b, e->body_len, "/CropBox");
    if (cb && parse_box_array(cb, end, cur.mb)) cur.has_mb = 1;
    const char *rk = find_key(b, e->body_len, "/Rotate");
    if (rk) {
        int ok = 0;
        int rv = parse_int_after(rk, end, &ok);
        if (ok) {
            rv %= 360;
            if (rv < 0) rv += 360;
            cur.rotate = (rv / 90) * 90;
        }
    }
    const char *resk = find_key(b, e->body_len, "/Resources");
    if (resk) {
        int rr = parse_indirect_ref(resk, end);
        if (rr > 0) cur.res_obj = rr;
        else cur.res_obj = -obj_num; /* negative means inline inside obj_num */
    }

    const char *kids = find_key(b, e->body_len, "/Kids");
    if (kids) {
        const char *lb = memchr(kids, '[', (size_t)(end - kids));
        const char *rb = lb ? memchr(lb, ']', (size_t)(end - lb)) : NULL;
        if (lb && rb) {
            const char *p = lb + 1;
            while (p < rb && doc->num_pages < PDF_MAX_PAGES) {
                while (p < rb && !isdigit((unsigned char)*p)) p++;
                if (p >= rb) break;
                int num = 0;
                while (p < rb && isdigit((unsigned char)*p)) { num = num * 10 + (int)(*p - '0'); p++; }
                while (p < rb && is_pdf_ws((unsigned char)*p)) p++;
                while (p < rb && isdigit((unsigned char)*p)) p++;
                while (p < rb && is_pdf_ws((unsigned char)*p)) p++;
                if (p < rb && *p == 'R') p++;
                collect_pages_rec(doc, num, depth + 1, &cur, leaf_inh);
            }
        }
        return;
    }

    const char *tp = find_key(b, e->body_len, "/Type");
    if (tp) {
        while (tp < end && is_pdf_ws((unsigned char)*tp)) tp++;
        if (tp + 5 <= end && memcmp(tp, "/Page", 5) == 0 &&
            (tp + 5 == end || is_pdf_delim((unsigned char)tp[5]))) {
            int idx = doc->num_pages++;
            doc->page_obj_nums[idx] = obj_num;
            if (leaf_inh) leaf_inh[idx] = cur;
        }
    }
}

static void parse_page_tree(pdf_doc_t *doc, page_inh_t *leaf_inh) {
    const char *raw = (const char *)doc->raw;
    size_t tlen = 0;
    const char *tr_base = find_last_trailer(raw, doc->raw_len, &tlen);
    const char *root_k = tr_base ? find_key(tr_base, tlen, "/Root") : NULL;
    if (!root_k) root_k = find_key(raw, doc->raw_len, "/Root");
    page_inh_t root_inh;
    memset(&root_inh, 0, sizeof(root_inh));
    root_inh.mb[0] = 0; root_inh.mb[1] = 0; root_inh.mb[2] = 612.0f; root_inh.mb[3] = 792.0f;
    if (root_k) {
        int cat_num = parse_ref_after(root_k, raw + doc->raw_len);
        const pdf_obj_entry_t *cat = find_obj(doc, cat_num);
        if (cat) {
            const char *cb = raw + cat->body_off;
            const char *pg_k = find_key(cb, cat->body_len, "/Pages");
            if (pg_k) {
                int pages_num = parse_ref_after(pg_k, cb + cat->body_len);
                collect_pages_rec(doc, pages_num, 0, &root_inh, leaf_inh);
            }
        }
    }
    if (doc->num_pages == 0) {
        for (int i = 0; i < doc->num_objs && doc->num_pages < PDF_MAX_PAGES; i++) {
            const char *b = raw + doc->objs[i].body_off;
            size_t bl = doc->objs[i].body_len;
            const char *tp = find_key(b, bl, "/Type");
            if (tp) {
                const char *end = b + bl;
                while (tp < end && is_pdf_ws((unsigned char)*tp)) tp++;
                if (tp + 5 <= end && memcmp(tp, "/Page", 5) == 0 &&
                    (tp + 5 == end || is_pdf_delim((unsigned char)tp[5]))) {
                    int idx = doc->num_pages++;
                    doc->page_obj_nums[idx] = doc->objs[i].obj_num;
                    if (leaf_inh) leaf_inh[idx] = root_inh;
                }
            }
        }
    }
}

static void parse_outlines(pdf_doc_t *doc) {
    const char *raw = (const char *)doc->raw;
    size_t tlen = 0;
    const char *tr_base = find_last_trailer(raw, doc->raw_len, &tlen);
    const char *root_k = tr_base ? find_key(tr_base, tlen, "/Root") : NULL;
    if (!root_k) root_k = find_key(raw, doc->raw_len, "/Root");
    if (!root_k) return;
    int cat_num = parse_ref_after(root_k, raw + doc->raw_len);
    const pdf_obj_entry_t *cat = find_obj(doc, cat_num);
    if (!cat) return;
    const char *ok = find_key(raw + cat->body_off, cat->body_len, "/Outlines");
    if (!ok) return;
    int out_num = parse_ref_after(ok, raw + cat->body_off + cat->body_len);
    const pdf_obj_entry_t *oroot = find_obj(doc, out_num);
    if (!oroot) return;
    const char *fk = find_key(raw + oroot->body_off, oroot->body_len, "/First");
    if (!fk) return;
    int cur = parse_ref_after(fk, raw + oroot->body_off + oroot->body_len);
    int safety = 0;
    while (cur > 0 && doc->num_outlines < PDF_MAX_OUTLINES && safety++ < 256) {
        const pdf_obj_entry_t *oe = find_obj(doc, cur);
        if (!oe) break;
        const char *ob = raw + oe->body_off;
        const char *oend = ob + oe->body_len;
        pdf_outline_item_t *it = &doc->outlines[doc->num_outlines];
        memset(it, 0, sizeof(*it));
        const char *tk = find_key(ob, oe->body_len, "/Title");
        if (tk) {
            while (tk < oend && *tk != '(' && *tk != '<') tk++;
            if (tk < oend && *tk == '(') parse_pdf_string(tk, oend, it->title, sizeof(it->title), NULL);
            else if (tk < oend && *tk == '<') parse_hex_string(tk, oend, it->title, sizeof(it->title), NULL);
        }
        if (it->title[0] == ' ' && it->title[1] == ' ') {
            it->level = 2;
            memmove(it->title, it->title + 2, strlen(it->title + 2) + 1);
        } else {
            it->level = 1;
        }
        const char *dk = find_key(ob, oe->body_len, "/Dest");
        if (dk) {
            const char *lb = memchr(dk, '[', (size_t)(oend - dk));
            if (lb) {
                int tgt_obj = parse_ref_after(lb + 1, oend);
                int pidx = page_index_for_obj(doc, tgt_obj);
                it->page_idx = (pidx >= 0) ? pidx : 0;
            }
        }
        if (it->title[0]) doc->num_outlines++;
        const char *nk = find_key(ob, oe->body_len, "/Next");
        cur = nk ? parse_ref_after(nk, oend) : -1;
    }
}

/* ---------------- Stream Decompression ---------------- */

static int decode_rle(const unsigned char *src, size_t slen, unsigned char **out_buf, size_t *out_len) {
    size_t cap = slen * 2 + 256;
    if (cap > 4U * 1024U * 1024U) cap = 4U * 1024U * 1024U;
    unsigned char *dst = (unsigned char *)malloc(cap + 1);
    if (!dst) return -1;
    size_t i = 0, o = 0;
    while (i < slen) {
        unsigned char b = src[i++];
        if (b == 128) break;
        if (b < 128) {
            size_t run = (size_t)b + 1;
            if (o + run > cap) {
                size_t ncap = cap * 2 + run;
                if (ncap > 8U * 1024U * 1024U) { free(dst); return -1; }
                unsigned char *tmp = (unsigned char *)realloc(dst, ncap + 1);
                if (!tmp) { free(dst); return -1; }
                dst = tmp; cap = ncap;
            }
            for (size_t r = 0; r < run && i < slen; r++) dst[o++] = src[i++];
        } else {
            size_t run = (size_t)(257 - b);
            unsigned char val = (i < slen) ? src[i++] : 0;
            if (o + run > cap) {
                size_t ncap = cap * 2 + run;
                if (ncap > 8U * 1024U * 1024U) { free(dst); return -1; }
                unsigned char *tmp = (unsigned char *)realloc(dst, ncap + 1);
                if (!tmp) { free(dst); return -1; }
                dst = tmp; cap = ncap;
            }
            for (size_t r = 0; r < run; r++) dst[o++] = val;
        }
    }
    dst[o] = 0;
    *out_buf = dst;
    *out_len = o;
    return 0;
}

static int decode_ascii_hex(const unsigned char *src, size_t slen, unsigned char **out_buf, size_t *out_len) {
    unsigned char *dst = (unsigned char *)malloc(slen / 2 + 4);
    if (!dst) return -1;
    size_t o = 0;
    int hi = -1;
    for (size_t i = 0; i < slen; i++) {
        unsigned char c = src[i];
        if (c == '>') break;
        int v = -1;
        if (c >= '0' && c <= '9') v = c - '0';
        else if (c >= 'a' && c <= 'f') v = 10 + (c - 'a');
        else if (c >= 'A' && c <= 'F') v = 10 + (c - 'A');
        else continue;
        if (hi < 0) hi = v;
        else { dst[o++] = (unsigned char)((hi << 4) | v); hi = -1; }
    }
    if (hi >= 0) dst[o++] = (unsigned char)(hi << 4);
    dst[o] = 0;
    *out_buf = dst;
    *out_len = o;
    return 0;
}

static int decode_ascii85(const unsigned char *src, size_t slen, unsigned char **out_buf, size_t *out_len) {
    unsigned char *dst = (unsigned char *)malloc(slen + 16);
    if (!dst) return -1;
    size_t o = 0;
    uint32_t acc = 0;
    int cnt = 0;
    for (size_t i = 0; i < slen; i++) {
        unsigned char c = src[i];
        if (is_pdf_ws(c)) continue;
        if (c == '~') break;
        if (c == 'z' && cnt == 0) {
            dst[o++] = 0; dst[o++] = 0; dst[o++] = 0; dst[o++] = 0;
            continue;
        }
        if (c < '!' || c > 'u') continue;
        acc = acc * 85U + (uint32_t)(c - '!');
        cnt++;
        if (cnt == 5) {
            dst[o++] = (unsigned char)(acc >> 24);
            dst[o++] = (unsigned char)(acc >> 16);
            dst[o++] = (unsigned char)(acc >> 8);
            dst[o++] = (unsigned char)acc;
            acc = 0; cnt = 0;
        }
    }
    if (cnt > 1) {
        for (int k = cnt; k < 5; k++) acc = acc * 85U + 84U;
        for (int k = 0; k < cnt - 1; k++) dst[o++] = (unsigned char)(acc >> (24 - k * 8));
    }
    dst[o] = 0;
    *out_buf = dst;
    *out_len = o;
    return 0;
}

static int decode_flate(const unsigned char *src, size_t slen, unsigned char **out_buf, size_t *out_len) {
    if (!src || slen == 0) return -1;
    z_stream zs;
    memset(&zs, 0, sizeof(zs));
    zs.next_in = (Bytef *)src;
    zs.avail_in = (uInt)slen;
    if (inflateInit(&zs) != Z_OK) return -1;
    size_t cap = slen * 4 + 4096;
    if (cap < 16384) cap = 16384;
    if (cap > 8U * 1024U * 1024U) cap = 8U * 1024U * 1024U;
    unsigned char *dst = (unsigned char *)malloc(cap + 1);
    if (!dst) { inflateEnd(&zs); return -1; }
    int rc = Z_OK;
    while (rc == Z_OK) {
        if (zs.total_out >= cap) {
            if (cap >= 8U * 1024U * 1024U) break;
            size_t ncap = cap * 2;
            unsigned char *tmp = (unsigned char *)realloc(dst, ncap + 1);
            if (!tmp) { free(dst); inflateEnd(&zs); return -1; }
            dst = tmp; cap = ncap;
        }
        zs.next_out = dst + zs.total_out;
        zs.avail_out = (uInt)(cap - zs.total_out);
        rc = inflate(&zs, Z_NO_FLUSH);
    }
    size_t total = zs.total_out;
    inflateEnd(&zs);
    if ((rc != Z_STREAM_END && rc != Z_BUF_ERROR) || total == 0) {
        free(dst);
        return -1;
    }
    dst[total] = 0;
    *out_buf = dst;
    *out_len = total;
    return 0;
}

static int apply_filter_name(const char *name, const unsigned char *src, size_t slen,
                             unsigned char **out, size_t *olen) {
    if (strcmp(name, "FlateDecode") == 0 || strcmp(name, "Fl") == 0)
        return decode_flate(src, slen, out, olen);
    if (strcmp(name, "RunLengthDecode") == 0 || strcmp(name, "RL") == 0)
        return decode_rle(src, slen, out, olen);
    if (strcmp(name, "ASCIIHexDecode") == 0 || strcmp(name, "AHx") == 0)
        return decode_ascii_hex(src, slen, out, olen);
    if (strcmp(name, "ASCII85Decode") == 0 || strcmp(name, "A85") == 0)
        return decode_ascii85(src, slen, out, olen);
    return -1;
}

static unsigned char *extract_stream(const pdf_doc_t *doc, int obj_num, size_t *out_len) {
    const pdf_obj_entry_t *e = find_obj(doc, obj_num);
    if (!e) return NULL;
    const unsigned char *b = doc->raw + e->body_off;
    size_t bl = e->body_len;
    const char *st = NULL;
    for (size_t i = 0; i + 6 < bl; i++) {
        if (memcmp(b + i, "stream", 6) == 0 && (i == 0 || is_pdf_delim(b[i - 1])) &&
            (b[i + 6] == '\n' || b[i + 6] == '\r')) {
            st = (const char *)(b + i);
            break;
        }
    }
    if (!st) return NULL;
    const unsigned char *data = (const unsigned char *)(st + 6);
    if (*data == '\r') data++;
    if (*data == '\n') data++;
    const unsigned char *end_all = b + bl;
    size_t dict_len = (size_t)((const unsigned char *)st - b);

    /* Prefer /Length (direct integer or indirect object ref) */
    size_t dlen = 0;
    int got_len = 0;
    const char *lk = find_key((const char *)b, dict_len, "/Length");
    if (lk) {
        int lref = parse_indirect_ref(lk, (const char *)st);
        int lval = 0, lok = 0;
        if (lref > 0) {
            const pdf_obj_entry_t *le = find_obj(doc, lref);
            if (le) lval = parse_int_after((const char *)doc->raw + le->body_off,
                                           (const char *)doc->raw + le->body_off + le->body_len, &lok);
        } else {
            lval = parse_int_after(lk, (const char *)st, &lok);
        }
        if (lok && lval >= 0 && data + (size_t)lval <= end_all) {
            dlen = (size_t)lval;
            got_len = 1;
        }
    }
    if (!got_len) {
        const unsigned char *es = NULL;
        for (const unsigned char *p = data; p + 9 <= end_all; p++) {
            if (memcmp(p, "endstream", 9) == 0) { es = p; break; }
        }
        if (!es) return NULL;
        dlen = (size_t)(es - data);
        /* Strip at most one EOL before endstream */
        if (dlen >= 2 && data[dlen - 2] == '\r' && data[dlen - 1] == '\n') dlen -= 2;
        else if (dlen >= 1 && (data[dlen - 1] == '\n' || data[dlen - 1] == '\r')) dlen -= 1;
    }

    const char *fk = find_key((const char *)b, dict_len, "/Filter");
    if (fk) {
        const char *dict_end = (const char *)b + dict_len;
        while (fk < dict_end && is_pdf_ws((unsigned char)*fk)) fk++;
        char filters[4][32];
        int nfilt = 0;
        if (fk < dict_end && *fk == '/') {
            fk++;
            size_t k = 0;
            while (fk < dict_end && !is_pdf_delim((unsigned char)*fk) && k + 1 < 32)
                filters[0][k++] = *fk++;
            filters[0][k] = '\0';
            if (k > 0) nfilt = 1;
        } else if (fk < dict_end && *fk == '[') {
            fk++;
            while (fk < dict_end && *fk != ']' && nfilt < 4) {
                while (fk < dict_end && is_pdf_ws((unsigned char)*fk)) fk++;
                if (fk < dict_end && *fk == '/') {
                    fk++;
                    size_t k = 0;
                    while (fk < dict_end && !is_pdf_delim((unsigned char)*fk) && k + 1 < 32)
                        filters[nfilt][k++] = *fk++;
                    filters[nfilt][k] = '\0';
                    if (k > 0) nfilt++;
                } else {
                    break;
                }
            }
        }
        if (nfilt > 0) {
            const unsigned char *cur = data;
            size_t cur_len = dlen;
            unsigned char *owned = NULL;
            for (int fi = 0; fi < nfilt; fi++) {
                unsigned char *next = NULL;
                size_t next_len = 0;
                if (apply_filter_name(filters[fi], cur, cur_len, &next, &next_len) != 0) {
                    free(owned);
                    return NULL; /* NEVER fall through to raw compressed bytes */
                }
                free(owned);
                owned = next;
                cur = owned;
                cur_len = next_len;
            }
            if (out_len) *out_len = cur_len;
            return owned;
        }
    }

    unsigned char *cp = (unsigned char *)malloc(dlen + 1);
    if (!cp) return NULL;
    if (dlen > 0) memcpy(cp, data, dlen);
    cp[dlen] = 0;
    if (out_len) *out_len = dlen;
    return cp;
}

/* ---------------- Font Resource Map ---------------- */

typedef struct pdf_font_info {
    char name[32];
    int  is_bold;
    int  is_italic;
    int  is_mono;
    int  is_serif;
} pdf_font_info_t;

typedef struct pdf_font_map {
    pdf_font_info_t items[32];
    int             count;
} pdf_font_map_t;

static int str_ci_has(const char *hay, const char *needle) {
    if (!hay || !needle) return 0;
    return ci_find_substr(hay, (int)strlen(hay), needle) >= 0;
}

static void classify_basefont(const char *bf, int *is_bold, int *is_italic, int *is_mono, int *is_serif) {
    *is_bold = str_ci_has(bf, "Bold") || str_ci_has(bf, "Black") || str_ci_has(bf, "Heavy");
    *is_italic = str_ci_has(bf, "Italic") || str_ci_has(bf, "Oblique");
    *is_mono = str_ci_has(bf, "Cour") || str_ci_has(bf, "Mono") || str_ci_has(bf, "Fixed") || str_ci_has(bf, "Consol");
    *is_serif = str_ci_has(bf, "Times") || str_ci_has(bf, "Serif") || str_ci_has(bf, "Roman") || str_ci_has(bf, "Georgia");
}

static void parse_page_fonts(const pdf_doc_t *doc, int res_obj, const char *page_body, size_t page_len,
                             pdf_font_map_t *fm) {
    memset(fm, 0, sizeof(*fm));
    const char *rb = NULL;
    size_t rlen = 0;
    if (res_obj > 0) {
        const pdf_obj_entry_t *re = find_obj(doc, res_obj);
        if (re) { rb = (const char *)doc->raw + re->body_off; rlen = re->body_len; }
    } else if (res_obj < 0) {
        const pdf_obj_entry_t *re = find_obj(doc, -res_obj);
        if (re) { rb = (const char *)doc->raw + re->body_off; rlen = re->body_len; }
    } else {
        rb = page_body; rlen = page_len;
    }
    if (!rb) return;
    const char *res_k = (res_obj > 0) ? rb : find_key(rb, rlen, "/Resources");
    if (!res_k) return;
    size_t rrem = (size_t)((rb + rlen) - res_k);
    const char *fk = find_key(res_k, rrem, "/Font");
    if (!fk) return;
    const char *fend = rb + rlen;
    const char *fb = NULL;
    size_t flen = 0;
    int fref = parse_indirect_ref(fk, fend);
    if (fref > 0) {
        const pdf_obj_entry_t *fe = find_obj(doc, fref);
        if (fe) { fb = (const char *)doc->raw + fe->body_off; flen = fe->body_len; }
    } else {
        while (fk < fend && is_pdf_ws((unsigned char)*fk)) fk++;
        if (fk + 1 < fend && fk[0] == '<' && fk[1] == '<') {
            fb = fk + 2;
            const char *ce = strstr(fb, ">>");
            flen = (ce && ce < fend) ? (size_t)(ce - fb) : (size_t)(fend - fb);
        }
    }
    if (!fb || flen == 0) return;
    const char *p = fb;
    const char *end = fb + flen;
    while (p < end && fm->count < 32) {
        while (p < end && *p != '/') p++;
        if (p >= end) break;
        p++;
        char fn[32];
        size_t k = 0;
        while (p < end && !is_pdf_delim((unsigned char)*p) && k + 1 < sizeof(fn)) fn[k++] = *p++;
        fn[k] = '\0';
        int obj = parse_indirect_ref(p, end);
        if (obj > 0 && k > 0) {
            const pdf_obj_entry_t *fo = find_obj(doc, obj);
            if (fo) {
                const char *fob = (const char *)doc->raw + fo->body_off;
                const char *foe = fob + fo->body_len;
                const char *bfk = find_key(fob, fo->body_len, "/BaseFont");
                char bf[64]; bf[0] = '\0';
                if (bfk) {
                    while (bfk < foe && *bfk != '/') bfk++;
                    if (bfk < foe) {
                        bfk++;
                        size_t bk = 0;
                        while (bfk < foe && !is_pdf_delim((unsigned char)*bfk) && bk + 1 < sizeof(bf))
                            bf[bk++] = *bfk++;
                        bf[bk] = '\0';
                    }
                }
                pdf_font_info_t *fi = &fm->items[fm->count++];
                pc_copy_str(fi->name, sizeof(fi->name), fn);
                classify_basefont(bf, &fi->is_bold, &fi->is_italic, &fi->is_mono, &fi->is_serif);
            }
        }
    }
}

static void lookup_font(const pdf_font_map_t *fm, const char *name,
                        int *is_bold, int *is_italic, int *is_mono, int *is_serif) {
    if (fm) {
        for (int i = 0; i < fm->count; i++) {
            if (strcmp(fm->items[i].name, name) == 0) {
                *is_bold = fm->items[i].is_bold;
                *is_italic = fm->items[i].is_italic;
                *is_mono = fm->items[i].is_mono;
                *is_serif = fm->items[i].is_serif;
                return;
            }
        }
    }
    /* Fallback heuristics when /Resources font table is absent */
    *is_bold = (strcmp(name, "F2") == 0 || strcmp(name, "F5") == 0 || str_ci_has(name, "Bold"));
    *is_italic = (strcmp(name, "F3") == 0 || str_ci_has(name, "Ital") || str_ci_has(name, "Obl"));
    *is_mono = (strcmp(name, "F4") == 0 || strcmp(name, "F5") == 0 || str_ci_has(name, "Cour") || str_ci_has(name, "Mono"));
    *is_serif = str_ci_has(name, "Times") || str_ci_has(name, "Serif");
}

/* ---------------- Content Stream Parser ---------------- */

static void page_add_rect(pdf_page_data_t *pg, const pdf_rect_cmd_t *r) {
    if (!pc_isfinitef(r->x) || !pc_isfinitef(r->y) || !pc_isfinitef(r->w) || !pc_isfinitef(r->h)) return;
    if (pg->num_rects >= pg->cap_rects) {
        int ncap = pg->cap_rects ? pg->cap_rects * 2 : 64;
        pdf_rect_cmd_t *tmp = (pdf_rect_cmd_t *)realloc(pg->rects, (size_t)ncap * sizeof(pdf_rect_cmd_t));
        if (!tmp) return;
        pg->rects = tmp;
        pg->cap_rects = ncap;
    }
    pg->rects[pg->num_rects++] = *r;
}

static void page_add_line(pdf_page_data_t *pg, float x0, float y0, float x1, float y1,
                          float width, uint32_t argb) {
    if (!pc_isfinitef(x0) || !pc_isfinitef(y0) || !pc_isfinitef(x1) || !pc_isfinitef(y1)) return;
    if (pg->num_lines >= pg->cap_lines) {
        int ncap = pg->cap_lines ? pg->cap_lines * 2 : 64;
        pdf_line_cmd_t *tmp = (pdf_line_cmd_t *)realloc(pg->lines, (size_t)ncap * sizeof(pdf_line_cmd_t));
        if (!tmp) return;
        pg->lines = tmp;
        pg->cap_lines = ncap;
    }
    pdf_line_cmd_t *lc = &pg->lines[pg->num_lines++];
    lc->x0 = x0; lc->y0 = y0; lc->x1 = x1; lc->y1 = y1;
    lc->width = width > 0.25f ? width : 0.75f;
    lc->argb = argb;
}

static void page_add_run(pdf_page_data_t *pg, float x, float y, float fsz, uint32_t argb,
                         int is_bold, int is_italic, int is_mono, int is_serif,
                         const char *txt, int len) {
    if (len <= 0 || !pc_isfinitef(x) || !pc_isfinitef(y) || !pc_isfinitef(fsz)) return;
    if (pg->num_runs >= pg->cap_runs) {
        int ncap = pg->cap_runs ? pg->cap_runs * 2 : 128;
        pdf_text_run_t *tmp = (pdf_text_run_t *)realloc(pg->runs, (size_t)ncap * sizeof(pdf_text_run_t));
        if (!tmp) return;
        pg->runs = tmp;
        pg->cap_runs = ncap;
    }
    pdf_text_run_t *tr = &pg->runs[pg->num_runs++];
    tr->x = x;
    tr->y = y;
    tr->font_size = fsz > 1.0f ? (fsz < 200.0f ? fsz : 200.0f) : 9.0f;
    tr->argb = argb;
    tr->is_bold = is_bold;
    tr->is_italic = is_italic;
    tr->is_mono = is_mono;
    tr->is_serif = is_serif;
    tr->text = pc_strdup(txt, (size_t)len);
    tr->len = tr->text ? len : 0;
}

typedef struct pdf_gstate {
    float ctm[6];
    float fill_r, fill_g, fill_b;
    float stroke_r, stroke_g, stroke_b;
    float line_w;
    float fsz;
    float tc, tw, tz, tl, ts;
    int   is_bold, is_italic, is_mono, is_serif;
} pdf_gstate_t;

static void ctm_mul(float out[6], const float m[6], const float cur[6]) {
    float r[6];
    r[0] = m[0] * cur[0] + m[1] * cur[2];
    r[1] = m[0] * cur[1] + m[1] * cur[3];
    r[2] = m[2] * cur[0] + m[3] * cur[2];
    r[3] = m[2] * cur[1] + m[3] * cur[3];
    r[4] = m[4] * cur[0] + m[5] * cur[2] + cur[4];
    r[5] = m[4] * cur[1] + m[5] * cur[3] + cur[5];
    memcpy(out, r, sizeof(r));
}

static void ctm_pt(const float ctm[6], float x, float y, float *ox, float *oy) {
    *ox = ctm[0] * x + ctm[2] * y + ctm[4];
    *oy = ctm[1] * x + ctm[3] * y + ctm[5];
}

static float ctm_scale_y(const float ctm[6]) {
    float s = pc_sqrtf(ctm[2] * ctm[2] + ctm[3] * ctm[3]);
    return (s > 0.01f && s < 100.0f) ? s : 1.0f;
}

static void parse_content_stream(pdf_page_data_t *pg, const pdf_font_map_t *fm,
                                 const unsigned char *cs, size_t len) {
    pdf_gstate_t gst_stk[32];
    int gsp = 0;
    pdf_gstate_t gs;
    memset(&gs, 0, sizeof(gs));
    gs.ctm[0] = 1.0f; gs.ctm[3] = 1.0f;
    gs.line_w = 0.75f;
    gs.fsz = 9.5f;
    gs.tz = 100.0f;
    gs.tl = 12.0f;

    float nums[16];
    int nnums = 0;
    int in_bt = 0;
    float tm[6] = {1, 0, 0, 1, 0, 0};
    float tlm[6] = {1, 0, 0, 1, 0, 0};

    typedef struct { float x, y, w, h; } p_rect_t;
    typedef struct { float x0, y0, x1, y1; } p_line_t;
    p_rect_t prects[64]; int nprects = 0;
    p_line_t plines[64]; int nplines = 0;
    int is_clip = 0;
    float cur_px = 0.0f, cur_py = 0.0f, start_px = 0.0f, start_py = 0.0f;
    int has_path_pt = 0;

    char last_str[512];
    int last_str_len = 0;
    char last_name[32];
    last_name[0] = '\0';

    const char *p = (const char *)cs;
    const char *end = p + len;

    while (p < end) {
        while (p < end && is_pdf_ws((unsigned char)*p)) p++;
        if (p >= end) break;
        if (*p == '%') {
            while (p < end && *p != '\n' && *p != '\r') p++;
            continue;
        }
        /* Skip inline dictionaries << ... >> (e.g. marked content BDC) */
        if (p + 1 < end && p[0] == '<' && p[1] == '<') {
            int dd = 1;
            p += 2;
            while (p < end && dd > 0) {
                if (p + 1 < end && p[0] == '<' && p[1] == '<') { dd++; p += 2; }
                else if (p + 1 < end && p[0] == '>' && p[1] == '>') { dd--; p += 2; }
                else if (*p == '(') { parse_pdf_string(p, end, NULL, 0, &p); }
                else p++;
            }
            continue;
        }
        if (*p == '(') {
            last_str_len = parse_pdf_string(p, end, last_str, sizeof(last_str), &p);
            continue;
        }
        if (*p == '<' && p + 1 < end && p[1] != '<') {
            last_str_len = parse_hex_string(p, end, last_str, sizeof(last_str), &p);
            continue;
        }
        if (*p == '[') {
            /* Delay TJ processing until we see the operator token */
            const char *arr_start = p;
            p++;
            int depth = 1;
            while (p < end && depth > 0) {
                if (*p == '(') parse_pdf_string(p, end, NULL, 0, &p);
                else if (*p == '<' && p + 1 < end && p[1] != '<') parse_hex_string(p, end, NULL, 0, &p);
                else if (*p == '[') { depth++; p++; }
                else if (*p == ']') { depth--; p++; }
                else p++;
            }
            const char *arr_end = p;
            /* Peek next token for TJ */
            const char *q = p;
            while (q < end && is_pdf_ws((unsigned char)*q)) q++;
            if (in_bt && q + 2 <= end && q[0] == 'T' && q[1] == 'J' &&
                (q + 2 == end || is_pdf_delim((unsigned char)q[2]))) {
                p = q + 2;
                char acc[512];
                int alen = 0;
                float tm_sy = pc_sqrtf(tm[2] * tm[2] + tm[3] * tm[3]);
                if (tm_sy < 0.01f) tm_sy = 1.0f;
                float eff_fsz = gs.fsz * tm_sy * ctm_scale_y(gs.ctm);
                float tz_fac = (gs.tz > 1.0f ? gs.tz : 100.0f) * 0.01f;
                uint32_t col = rgb_floats_to_argb(gs.fill_r, gs.fill_g, gs.fill_b);
                const char *ap = arr_start + 1;
                while (ap < arr_end - 1) {
                    while (ap < arr_end - 1 && is_pdf_ws((unsigned char)*ap)) ap++;
                    if (ap >= arr_end - 1) break;
                    if (*ap == '(' || (*ap == '<' && ap + 1 < arr_end && ap[1] != '<')) {
                        char part[256];
                        int plen = (*ap == '(')
                            ? parse_pdf_string(ap, arr_end, part, sizeof(part), &ap)
                            : parse_hex_string(ap, arr_end, part, sizeof(part), &ap);
                        if (plen > 0) {
                            if (alen + plen >= (int)sizeof(acc) - 1) {
                                float wx, wy;
                                ctm_pt(gs.ctm, tm[4], tm[5] + gs.ts, &wx, &wy);
                                page_add_run(pg, wx, wy, eff_fsz, col, gs.is_bold, gs.is_italic, gs.is_mono, gs.is_serif, acc, alen);
                                float adv = pdf_measure_text_pt(acc, alen, gs.fsz * tm_sy, gs.is_bold, gs.is_italic, gs.is_mono, gs.is_serif);
                                tm[4] += (adv + (float)alen * gs.tc) * tz_fac;
                                alen = 0;
                            }
                            if (alen + plen < (int)sizeof(acc) - 1) {
                                memcpy(acc + alen, part, (size_t)plen);
                                alen += plen;
                                acc[alen] = '\0';
                            }
                        }
                    } else {
                        const char *np = NULL;
                        float adj = 0.0f;
                        if (!pc_parse_float(ap, arr_end - 1, &np, &adj)) { ap++; continue; }
                        ap = np;
                        if (adj <= -600.0f || adj >= 200.0f) {
                            if (alen > 0) {
                                float wx, wy;
                                ctm_pt(gs.ctm, tm[4], tm[5] + gs.ts, &wx, &wy);
                                page_add_run(pg, wx, wy, eff_fsz, col, gs.is_bold, gs.is_italic, gs.is_mono, gs.is_serif, acc, alen);
                                float adv = pdf_measure_text_pt(acc, alen, gs.fsz * tm_sy, gs.is_bold, gs.is_italic, gs.is_mono, gs.is_serif);
                                tm[4] += (adv + (float)alen * gs.tc) * tz_fac;
                                alen = 0;
                            }
                            tm[4] += (-adj * 0.001f) * gs.fsz * tm_sy * tz_fac;
                        } else if (adj <= -120.0f) {
                            if (alen > 0 && acc[alen - 1] != ' ' && alen + 1 < (int)sizeof(acc) - 1) {
                                acc[alen++] = ' ';
                                acc[alen] = '\0';
                            }
                        }
                    }
                }
                if (alen > 0) {
                    float wx, wy;
                    ctm_pt(gs.ctm, tm[4], tm[5] + gs.ts, &wx, &wy);
                    page_add_run(pg, wx, wy, eff_fsz, col, gs.is_bold, gs.is_italic, gs.is_mono, gs.is_serif, acc, alen);
                    float adv = pdf_measure_text_pt(acc, alen, gs.fsz * tm_sy, gs.is_bold, gs.is_italic, gs.is_mono, gs.is_serif);
                    tm[4] += (adv + (float)alen * gs.tc) * tz_fac;
                }
                nnums = 0;
            }
            continue;
        }
        if (*p == '/') {
            p++;
            size_t k = 0;
            while (p < end && !is_pdf_delim((unsigned char)*p) && k + 1 < sizeof(last_name)) {
                last_name[k++] = *p++;
            }
            last_name[k] = '\0';
            continue;
        }
        if (isdigit((unsigned char)*p) || *p == '-' || *p == '+' || *p == '.') {
            const char *np = NULL;
            float val = 0.0f;
            if (pc_parse_float(p, end, &np, &val)) {
                if (nnums < 16) nums[nnums++] = pc_clampf(val, -1.0e6f, 1.0e6f);
                p = np;
                continue;
            }
        }

        char op[24];
        size_t ok = 0;
        while (p < end && !is_pdf_delim((unsigned char)*p) && ok + 1 < sizeof(op)) {
            op[ok++] = *p++;
        }
        op[ok] = '\0';
        if (ok == 0) { p++; continue; }

        /* Skip inline images BI ... ID <binary> EI */
        if (strcmp(op, "BI") == 0) {
            while (p + 2 < end) {
                if (is_pdf_ws((unsigned char)p[-1]) && p[0] == 'I' && p[1] == 'D' && is_pdf_ws((unsigned char)p[2])) {
                    p += 3;
                    break;
                }
                p++;
            }
            while (p + 2 <= end) {
                if (is_pdf_ws((unsigned char)p[-1]) && p[0] == 'E' && p[1] == 'I' &&
                    (p + 2 == end || is_pdf_delim((unsigned char)p[2]))) {
                    p += 2;
                    break;
                }
                p++;
            }
            nnums = 0;
            continue;
        }

        if (strcmp(op, "q") == 0) {
            if (gsp < 32) gst_stk[gsp++] = gs;
            nnums = 0;
        } else if (strcmp(op, "Q") == 0) {
            if (gsp > 0) gs = gst_stk[--gsp];
            nnums = 0;
        } else if (strcmp(op, "cm") == 0 && nnums >= 6) {
            float m[6];
            for (int i = 0; i < 6; i++) m[i] = nums[nnums - 6 + i];
            ctm_mul(gs.ctm, m, gs.ctm);
            nnums = 0;
        } else if (strcmp(op, "w") == 0 && nnums >= 1) {
            gs.line_w = nums[nnums - 1];
            nnums = 0;
        } else if (strcmp(op, "BT") == 0) {
            in_bt = 1;
            tm[0] = 1; tm[1] = 0; tm[2] = 0; tm[3] = 1; tm[4] = 0; tm[5] = 0;
            memcpy(tlm, tm, sizeof(tm));
            nnums = 0;
        } else if (strcmp(op, "ET") == 0) {
            in_bt = 0;
            nnums = 0;
        } else if (strcmp(op, "rg") == 0 && nnums >= 3) {
            gs.fill_r = nums[nnums - 3]; gs.fill_g = nums[nnums - 2]; gs.fill_b = nums[nnums - 1];
            nnums = 0;
        } else if (strcmp(op, "RG") == 0 && nnums >= 3) {
            gs.stroke_r = nums[nnums - 3]; gs.stroke_g = nums[nnums - 2]; gs.stroke_b = nums[nnums - 1];
            nnums = 0;
        } else if (strcmp(op, "g") == 0 && nnums >= 1) {
            gs.fill_r = gs.fill_g = gs.fill_b = nums[nnums - 1];
            nnums = 0;
        } else if (strcmp(op, "G") == 0 && nnums >= 1) {
            gs.stroke_r = gs.stroke_g = gs.stroke_b = nums[nnums - 1];
            nnums = 0;
        } else if (strcmp(op, "k") == 0 && nnums >= 4) {
            float c = nums[nnums - 4], m = nums[nnums - 3], y = nums[nnums - 2], k = nums[nnums - 1];
            gs.fill_r = (1.0f - c) * (1.0f - k);
            gs.fill_g = (1.0f - m) * (1.0f - k);
            gs.fill_b = (1.0f - y) * (1.0f - k);
            nnums = 0;
        } else if (strcmp(op, "K") == 0 && nnums >= 4) {
            float c = nums[nnums - 4], m = nums[nnums - 3], y = nums[nnums - 2], k = nums[nnums - 1];
            gs.stroke_r = (1.0f - c) * (1.0f - k);
            gs.stroke_g = (1.0f - m) * (1.0f - k);
            gs.stroke_b = (1.0f - y) * (1.0f - k);
            nnums = 0;
        } else if (strcmp(op, "re") == 0 && nnums >= 4) {
            if (nprects < 64) {
                prects[nprects].x = nums[nnums - 4];
                prects[nprects].y = nums[nnums - 3];
                prects[nprects].w = nums[nnums - 2];
                prects[nprects].h = nums[nnums - 1];
                nprects++;
            }
            nnums = 0;
        } else if (strcmp(op, "m") == 0 && nnums >= 2) {
            cur_px = start_px = nums[nnums - 2];
            cur_py = start_py = nums[nnums - 1];
            has_path_pt = 1;
            nnums = 0;
        } else if (strcmp(op, "l") == 0 && nnums >= 2) {
            float nx = nums[nnums - 2], ny = nums[nnums - 1];
            if (has_path_pt && nplines < 64) {
                plines[nplines].x0 = cur_px; plines[nplines].y0 = cur_py;
                plines[nplines].x1 = nx;     plines[nplines].y1 = ny;
                nplines++;
            }
            cur_px = nx; cur_py = ny;
            has_path_pt = 1;
            nnums = 0;
        } else if (strcmp(op, "h") == 0) {
            if (has_path_pt && nplines < 64) {
                plines[nplines].x0 = cur_px; plines[nplines].y0 = cur_py;
                plines[nplines].x1 = start_px; plines[nplines].y1 = start_py;
                nplines++;
            }
            cur_px = start_px; cur_py = start_py;
            nnums = 0;
        } else if (strcmp(op, "W") == 0 || strcmp(op, "W*") == 0) {
            is_clip = 1;
            nnums = 0;
        } else if (strcmp(op, "n") == 0) {
            nprects = 0; nplines = 0; has_path_pt = 0; is_clip = 0;
            nnums = 0;
        } else if (strcmp(op, "f") == 0 || strcmp(op, "F") == 0 || strcmp(op, "f*") == 0 ||
                   strcmp(op, "S") == 0 || strcmp(op, "s") == 0 ||
                   strcmp(op, "B") == 0 || strcmp(op, "B*") == 0 ||
                   strcmp(op, "b") == 0 || strcmp(op, "b*") == 0) {
            if (!is_clip) {
                int do_fill = (op[0] == 'f' || op[0] == 'F' || op[0] == 'B' || op[0] == 'b');
                int do_stroke = (op[0] == 'S' || op[0] == 's' || op[0] == 'B' || op[0] == 'b');
                uint32_t fcol = rgb_floats_to_argb(gs.fill_r, gs.fill_g, gs.fill_b);
                uint32_t scol = rgb_floats_to_argb(gs.stroke_r, gs.stroke_g, gs.stroke_b);
                for (int ri = 0; ri < nprects; ri++) {
                    float ax, ay, bx, by;
                    ctm_pt(gs.ctm, prects[ri].x, prects[ri].y, &ax, &ay);
                    ctm_pt(gs.ctm, prects[ri].x + prects[ri].w, prects[ri].y + prects[ri].h, &bx, &by);
                    pdf_rect_cmd_t rc;
                    memset(&rc, 0, sizeof(rc));
                    rc.x = (ax < bx) ? ax : bx;
                    rc.y = (ay < by) ? ay : by;
                    rc.w = pc_fabsf(bx - ax);
                    rc.h = pc_fabsf(by - ay);
                    rc.fill_argb = fcol;
                    rc.stroke_argb = scol;
                    rc.has_fill = do_fill;
                    rc.has_stroke = do_stroke;
                    page_add_rect(pg, &rc);
                }
                if (do_stroke) {
                    float lw = gs.line_w * ctm_scale_y(gs.ctm);
                    for (int li = 0; li < nplines; li++) {
                        float ax, ay, bx, by;
                        ctm_pt(gs.ctm, plines[li].x0, plines[li].y0, &ax, &ay);
                        ctm_pt(gs.ctm, plines[li].x1, plines[li].y1, &bx, &by);
                        page_add_line(pg, ax, ay, bx, by, lw, scol);
                    }
                }
            }
            nprects = 0; nplines = 0; has_path_pt = 0; is_clip = 0;
            nnums = 0;
        } else if (strcmp(op, "Tf") == 0 && nnums >= 1) {
            gs.fsz = pc_fabsf(nums[nnums - 1]);
            lookup_font(fm, last_name, &gs.is_bold, &gs.is_italic, &gs.is_mono, &gs.is_serif);
            nnums = 0;
        } else if (strcmp(op, "TL") == 0 && nnums >= 1) {
            gs.tl = nums[nnums - 1];
            nnums = 0;
        } else if (strcmp(op, "Tc") == 0 && nnums >= 1) {
            gs.tc = nums[nnums - 1];
            nnums = 0;
        } else if (strcmp(op, "Tw") == 0 && nnums >= 1) {
            gs.tw = nums[nnums - 1];
            nnums = 0;
        } else if (strcmp(op, "Tz") == 0 && nnums >= 1) {
            gs.tz = nums[nnums - 1];
            nnums = 0;
        } else if (strcmp(op, "Ts") == 0 && nnums >= 1) {
            gs.ts = nums[nnums - 1];
            nnums = 0;
        } else if ((strcmp(op, "Td") == 0 || strcmp(op, "TD") == 0) && nnums >= 2) {
            float dx = nums[nnums - 2], dy = nums[nnums - 1];
            if (strcmp(op, "TD") == 0) gs.tl = -dy;
            tlm[4] += dx * tlm[0] + dy * tlm[2];
            tlm[5] += dx * tlm[1] + dy * tlm[3];
            memcpy(tm, tlm, sizeof(tm));
            nnums = 0;
        } else if (strcmp(op, "Tm") == 0 && nnums >= 6) {
            for (int i = 0; i < 6; i++) tm[i] = tlm[i] = nums[nnums - 6 + i];
            nnums = 0;
        } else if (strcmp(op, "T*") == 0) {
            tlm[4] += (-gs.tl) * tlm[2];
            tlm[5] += (-gs.tl) * tlm[3];
            memcpy(tm, tlm, sizeof(tm));
            nnums = 0;
        } else if (in_bt && strcmp(op, "Tj") == 0) {
            if (last_str_len > 0) {
                float tm_sy = pc_sqrtf(tm[2] * tm[2] + tm[3] * tm[3]);
                if (tm_sy < 0.01f) tm_sy = 1.0f;
                float eff_fsz = gs.fsz * tm_sy * ctm_scale_y(gs.ctm);
                float tz_fac = (gs.tz > 1.0f ? gs.tz : 100.0f) * 0.01f;
                float wx, wy;
                ctm_pt(gs.ctm, tm[4], tm[5] + gs.ts, &wx, &wy);
                page_add_run(pg, wx, wy, eff_fsz, rgb_floats_to_argb(gs.fill_r, gs.fill_g, gs.fill_b),
                             gs.is_bold, gs.is_italic, gs.is_mono, gs.is_serif, last_str, last_str_len);
                float adv = pdf_measure_text_pt(last_str, last_str_len, gs.fsz * tm_sy,
                                                gs.is_bold, gs.is_italic, gs.is_mono, gs.is_serif);
                int spaces = 0;
                for (int si = 0; si < last_str_len; si++) if (last_str[si] == ' ') spaces++;
                tm[4] += (adv + (float)last_str_len * gs.tc + (float)spaces * gs.tw) * tz_fac;
            }
            last_str_len = 0;
            nnums = 0;
        } else if (in_bt && (strcmp(op, "'") == 0 || strcmp(op, "\"") == 0)) {
            if (strcmp(op, "\"") == 0 && nnums >= 2) {
                gs.tw = nums[nnums - 2];
                gs.tc = nums[nnums - 1];
            }
            tlm[4] += (-gs.tl) * tlm[2];
            tlm[5] += (-gs.tl) * tlm[3];
            memcpy(tm, tlm, sizeof(tm));
            if (last_str_len > 0) {
                float tm_sy = pc_sqrtf(tm[2] * tm[2] + tm[3] * tm[3]);
                if (tm_sy < 0.01f) tm_sy = 1.0f;
                float eff_fsz = gs.fsz * tm_sy * ctm_scale_y(gs.ctm);
                float wx, wy;
                ctm_pt(gs.ctm, tm[4], tm[5] + gs.ts, &wx, &wy);
                page_add_run(pg, wx, wy, eff_fsz, rgb_floats_to_argb(gs.fill_r, gs.fill_g, gs.fill_b),
                             gs.is_bold, gs.is_italic, gs.is_mono, gs.is_serif, last_str, last_str_len);
            }
            last_str_len = 0;
            nnums = 0;
        } else {
            nnums = 0;
        }
    }
}

static void parse_page_annots(pdf_doc_t *doc, pdf_page_data_t *pg, const char *pb, size_t plen) {
    const char *pend = pb + plen;
    const char *ak = find_key(pb, plen, "/Annots");
    if (!ak) return;
    while (ak < pend && is_pdf_ws((unsigned char)*ak)) ak++;
    const char *ab_start = ak;
    const char *ab_end = pend;
    int aref = parse_indirect_ref(ak, pend);
    if (aref > 0) {
        const pdf_obj_entry_t *ae = find_obj(doc, aref);
        if (!ae) return;
        ab_start = (const char *)doc->raw + ae->body_off;
        ab_end = ab_start + ae->body_len;
    }
    const char *lb = memchr(ab_start, '[', (size_t)(ab_end - ab_start));
    const char *rb = lb ? memchr(lb, ']', (size_t)(ab_end - lb)) : NULL;
    if (!lb || !rb) return;
    const char *p = lb + 1;
    while (p < rb && pg->num_links < PDF_MAX_LINKS) {
        while (p < rb && !isdigit((unsigned char)*p)) p++;
        if (p >= rb) break;
        int anum = 0;
        while (p < rb && isdigit((unsigned char)*p)) { anum = anum * 10 + (int)(*p - '0'); p++; }
        while (p < rb && is_pdf_ws((unsigned char)*p)) p++;
        while (p < rb && isdigit((unsigned char)*p)) p++;
        while (p < rb && is_pdf_ws((unsigned char)*p)) p++;
        if (p < rb && *p == 'R') p++;

        const pdf_obj_entry_t *ae = find_obj(doc, anum);
        if (!ae) continue;
        const char *ab = (const char *)doc->raw + ae->body_off;
        const char *aend = ab + ae->body_len;
        const char *rk = find_key(ab, ae->body_len, "/Rect");
        const char *dk = find_key(ab, ae->body_len, "/Dest");
        if (!rk || !dk) continue;
        float rect4[4];
        if (!parse_box_array(rk, aend, rect4)) continue;
        const char *dlb = memchr(dk, '[', (size_t)(aend - dk));
        if (!dlb) continue;
        int tgt_obj = parse_ref_after(dlb + 1, aend);
        int pidx = page_index_for_obj(doc, tgt_obj);
        if (pidx >= 0) {
            pdf_link_annot_t *ln = &pg->links[pg->num_links++];
            ln->x0 = rect4[0]; ln->y0 = rect4[1]; ln->x1 = rect4[2]; ln->y1 = rect4[3];
            ln->target_page = pidx;
        }
    }
}

/* ---------------- Public Document API ---------------- */

pdf_doc_t *pdf_doc_open(const char *path) {
    if (!path || !path[0]) return NULL;
    size_t len = 0;
    unsigned char *raw = read_file_all(path, &len);
    if (!raw) return NULL;
    if (len < 8 || memcmp(raw, "%PDF-", 5) != 0) {
        free(raw);
        return NULL;
    }
    pdf_doc_t *doc = (pdf_doc_t *)calloc(1, sizeof(pdf_doc_t));
    if (!doc) { free(raw); return NULL; }
    pc_copy_str(doc->path, sizeof(doc->path), path);
    doc->raw = raw;
    doc->raw_len = len;
    size_t vk = 0;
    while (5 + vk < len && vk + 1 < sizeof(doc->version) &&
           raw[5 + vk] != '\r' && raw[5 + vk] != '\n') {
        doc->version[vk] = (char)raw[5 + vk];
        vk++;
    }
    doc->version[vk] = '\0';

    index_objects(doc);
    parse_info_dict(doc);

    page_inh_t *leaf_inh = (page_inh_t *)calloc(PDF_MAX_PAGES, sizeof(page_inh_t));
    parse_page_tree(doc, leaf_inh);
    if (doc->num_pages < 1) doc->num_pages = 1;
    doc->pages = (pdf_page_data_t *)calloc((size_t)doc->num_pages, sizeof(pdf_page_data_t));
    if (!doc->pages) {
        free(leaf_inh);
        pdf_doc_close(doc);
        return NULL;
    }
    for (int i = 0; i < doc->num_pages; i++) {
        pdf_page_data_t *pg = &doc->pages[i];
        pg->media_x0 = 0.0f;
        pg->media_y0 = 0.0f;
        pg->media_w = 612.0f;
        pg->media_h = 792.0f;
        if (leaf_inh && leaf_inh[i].has_mb) {
            pg->media_x0 = leaf_inh[i].mb[0];
            pg->media_y0 = leaf_inh[i].mb[1];
            pg->media_w = leaf_inh[i].mb[2] - leaf_inh[i].mb[0];
            pg->media_h = leaf_inh[i].mb[3] - leaf_inh[i].mb[1];
        }
        if (leaf_inh) {
            pg->page_rot = leaf_inh[i].rotate;
            pg->resources_obj = leaf_inh[i].res_obj;
        }
        if (pg->media_w < 10.0f) pg->media_w = 612.0f;
        if (pg->media_h < 10.0f) pg->media_h = 792.0f;
    }
    free(leaf_inh);
    parse_outlines(doc);
    return doc;
}

void pdf_doc_close(pdf_doc_t *doc) {
    if (!doc) return;
    if (doc->pages) {
        for (int i = 0; i < doc->num_pages; i++) {
            pdf_page_data_t *pg = &doc->pages[i];
            for (int r = 0; r < pg->num_runs; r++) free(pg->runs[r].text);
            free(pg->runs);
            free(pg->rects);
            free(pg->lines);
        }
        free(doc->pages);
    }
    free(doc->objs);
    free(doc->raw);
    free(doc);
}

int pdf_doc_ensure_page(pdf_doc_t *doc, int page_idx) {
    if (!doc || page_idx < 0 || page_idx >= doc->num_pages) return -1;
    pdf_page_data_t *pg = &doc->pages[page_idx];
    if (pg->loaded) return 0;
    pg->loaded = 1;

    int pnum = doc->page_obj_nums[page_idx];
    const pdf_obj_entry_t *pe = find_obj(doc, pnum);
    if (!pe) return 0;
    const char *pb = (const char *)doc->raw + pe->body_off;
    const char *pend = pb + pe->body_len;

    float box4[4];
    const char *mb = find_key(pb, pe->body_len, "/MediaBox");
    if (mb && parse_box_array(mb, pend, box4)) {
        pg->media_x0 = box4[0];
        pg->media_y0 = box4[1];
        pg->media_w = box4[2] - box4[0];
        pg->media_h = box4[3] - box4[1];
    }
    const char *cb = find_key(pb, pe->body_len, "/CropBox");
    if (cb && parse_box_array(cb, pend, box4)) {
        pg->media_x0 = box4[0];
        pg->media_y0 = box4[1];
        pg->media_w = box4[2] - box4[0];
        pg->media_h = box4[3] - box4[1];
    }
    if (pg->media_w < 10.0f) pg->media_w = 612.0f;
    if (pg->media_h < 10.0f) pg->media_h = 792.0f;

    pdf_font_map_t fm;
    parse_page_fonts(doc, pg->resources_obj, pb, pe->body_len, &fm);
    parse_page_annots(doc, pg, pb, pe->body_len);

    const char *ck = find_key(pb, pe->body_len, "/Contents");
    if (!ck) return 0;
    while (ck < pend && is_pdf_ws((unsigned char)*ck)) ck++;
    if (ck < pend && *ck == '[') {
        const char *rb = memchr(ck, ']', (size_t)(pend - ck));
        if (rb) {
            const char *p = ck + 1;
            while (p < rb) {
                while (p < rb && !isdigit((unsigned char)*p)) p++;
                if (p >= rb) break;
                int cid = 0;
                while (p < rb && isdigit((unsigned char)*p)) { cid = cid * 10 + (int)(*p - '0'); p++; }
                while (p < rb && is_pdf_ws((unsigned char)*p)) p++;
                while (p < rb && isdigit((unsigned char)*p)) p++;
                while (p < rb && is_pdf_ws((unsigned char)*p)) p++;
                if (p < rb && *p == 'R') p++;
                size_t clen = 0;
                unsigned char *cs = extract_stream(doc, cid, &clen);
                if (cs) {
                    parse_content_stream(pg, &fm, cs, clen);
                    free(cs);
                }
            }
        }
    } else {
        int cid = parse_ref_after(ck, pend);
        size_t clen = 0;
        unsigned char *cs = extract_stream(doc, cid, &clen);
        if (cs) {
            parse_content_stream(pg, &fm, cs, clen);
            free(cs);
        }
    }
    return 0;
}

int pdf_doc_search(pdf_doc_t *doc, int doc_idx, const char *query,
                   pdf_search_hit_t *hits, int max_hits) {
    if (!doc || !query || !query[0] || !hits || max_hits <= 0) return 0;
    int found = 0;
    int qlen = (int)strlen(query);
    const char *base_title = doc->title[0] ? doc->title : doc->path;

    for (int pi = 0; pi < doc->num_pages && found < max_hits; pi++) {
        pdf_doc_ensure_page(doc, pi);
        const pdf_page_data_t *pg = &doc->pages[pi];
        for (int ri = 0; ri < pg->num_runs && found < max_hits; ri++) {
            const pdf_text_run_t *tr = &pg->runs[ri];
            int col = ci_find_substr(tr->text, tr->len, query);
            if (col >= 0) {
                pdf_search_hit_t *h = &hits[found++];
                memset(h, 0, sizeof(*h));
                h->doc_idx = doc_idx;
                h->page_idx = pi;
                h->run_idx = ri;
                h->col = col;
                h->len = qlen;
                int s0 = col > 18 ? col - 18 : 0;
                int sl = tr->len - s0;
                if (sl > (int)sizeof(h->snippet) - 1) sl = (int)sizeof(h->snippet) - 1;
                memcpy(h->snippet, tr->text + s0, (size_t)sl);
                h->snippet[sl] = '\0';
                pc_copy_str(h->doc_title, sizeof(h->doc_title), base_title);
                pc_copy_str(h->doc_path, sizeof(h->doc_path), doc->path);
            }
        }
    }
    return found;
}

int pdf_doc_export_text(pdf_doc_t *doc, int single_page, char *out_buf, size_t cap) {
    if (!doc || !out_buf || cap == 0) return 0;
    size_t pos = 0;
    int p0 = single_page >= 0 ? single_page : 0;
    int p1 = single_page >= 0 ? single_page + 1 : doc->num_pages;
    if (p0 < 0) p0 = 0;
    if (p1 > doc->num_pages) p1 = doc->num_pages;
    for (int pi = p0; pi < p1 && pos + 32 < cap; pi++) {
        pdf_doc_ensure_page(doc, pi);
        pos += (size_t)snprintf(out_buf + pos, cap - pos, "--- Page %d ---\n", pi + 1);
        const pdf_page_data_t *pg = &doc->pages[pi];
        float prev_y = -9999.0f;
        for (int ri = 0; ri < pg->num_runs && pos + 4 < cap; ri++) {
            const pdf_text_run_t *tr = &pg->runs[ri];
            if (prev_y > -9000.0f && (prev_y - tr->y > 4.0f || tr->y - prev_y > 4.0f)) {
                out_buf[pos++] = '\n';
            } else if (ri > 0 && pos + 1 < cap) {
                out_buf[pos++] = ' ';
            }
            size_t cp = (size_t)tr->len;
            if (pos + cp + 2 >= cap) cp = cap - pos - 2;
            memcpy(out_buf + pos, tr->text, cp);
            pos += cp;
            prev_y = tr->y;
        }
        if (pos + 2 < cap) {
            out_buf[pos++] = '\n';
            out_buf[pos++] = '\n';
        }
    }
    out_buf[pos] = '\0';
    return (int)pos;
}

/* ---------------- Pixel Drawing, Blending & Page Renderer ---------------- */

static inline void blend_px(uint32_t *fb, int fw, int fh,
                            int cx0, int cy0, int cx1, int cy1,
                            int px, int py, uint32_t fg, uint8_t a) {
    if (a == 0 || px < cx0 || px >= cx1 || py < cy0 || py >= cy1 ||
        px < 0 || px >= fw || py < 0 || py >= fh) return;
    uint32_t *dp = &fb[py * fw + px];
    if (a >= 250) { *dp = fg | 0xFF000000U; return; }
    uint32_t bg = *dp;
    uint32_t ia = 255U - (uint32_t)a;
    uint32_t r = (((fg >> 16) & 0xFFU) * a + ((bg >> 16) & 0xFFU) * ia + 127U) / 255U;
    uint32_t g = (((fg >> 8)  & 0xFFU) * a + ((bg >> 8)  & 0xFFU) * ia + 127U) / 255U;
    uint32_t b = (( fg        & 0xFFU) * a + ( bg        & 0xFFU) * ia + 127U) / 255U;
    *dp = 0xFF000000U | (r << 16) | (g << 8) | b;
}

static void clip_fill_rect(uint32_t *fb, int fw, int fh,
                           int cx0, int cy0, int cx1, int cy1,
                           int x, int y, int w, int h, uint32_t argb) {
    if (w <= 0 || h <= 0) return;
    int x0 = x < cx0 ? cx0 : x;
    int y0 = y < cy0 ? cy0 : y;
    int x1 = (x + w) > cx1 ? cx1 : (x + w);
    int y1 = (y + h) > cy1 ? cy1 : (y + h);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > fw) x1 = fw;
    if (y1 > fh) y1 = fh;
    for (int py = y0; py < y1; py++) {
        uint32_t *row = fb + py * fw;
        for (int px = x0; px < x1; px++) row[px] = argb;
    }
}

static void clip_stroke_rect(uint32_t *fb, int fw, int fh,
                             int cx0, int cy0, int cx1, int cy1,
                             int x, int y, int w, int h, uint32_t argb) {
    if (w <= 0 || h <= 0) return;
    clip_fill_rect(fb, fw, fh, cx0, cy0, cx1, cy1, x, y, w, 1, argb);
    clip_fill_rect(fb, fw, fh, cx0, cy0, cx1, cy1, x, y + h - 1, w, 1, argb);
    clip_fill_rect(fb, fw, fh, cx0, cy0, cx1, cy1, x, y, 1, h, argb);
    clip_fill_rect(fb, fw, fh, cx0, cy0, cx1, cy1, x + w - 1, y, 1, h, argb);
}

static void clip_draw_line(uint32_t *fb, int fw, int fh,
                           int cx0, int cy0, int cx1, int cy1,
                           int x0, int y0, int x1, int y1, int thick, uint32_t argb) {
    if (thick < 1) thick = 1;
    if (y0 == y1) {
        int lx = x0 < x1 ? x0 : x1;
        int lw = (x0 < x1 ? x1 - x0 : x0 - x1) + 1;
        clip_fill_rect(fb, fw, fh, cx0, cy0, cx1, cy1, lx, y0 - thick / 2, lw, thick, argb);
        return;
    }
    if (x0 == x1) {
        int ly = y0 < y1 ? y0 : y1;
        int lh = (y0 < y1 ? y1 - y0 : y0 - y1) + 1;
        clip_fill_rect(fb, fw, fh, cx0, cy0, cx1, cy1, x0 - thick / 2, ly, thick, lh, argb);
        return;
    }
    int dx = x1 - x0; if (dx < 0) dx = -dx;
    int dy = y1 - y0; if (dy < 0) dy = -dy;
    int sx = (x0 < x1) ? 1 : -1;
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx - dy;
    int steps = 0;
    while (steps++ < 4096) {
        clip_fill_rect(fb, fw, fh, cx0, cy0, cx1, cy1, x0 - thick / 2, y0 - thick / 2, thick, thick, argb);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx)  { err += dx; y0 += sy; }
    }
}

/* Map glyph-local (du along baseline, dv upward above baseline) -> screen (px, py) */
static inline void rot_glyph_px(int ox, int oy, int du, int dv, int rot, int *px, int *py) {
    switch (rot) {
        case 90:  *px = ox + dv; *py = oy + du; break;
        case 180: *px = ox - du; *py = oy + dv; break;
        case 270: *px = ox - dv; *py = oy - du; break;
        default:  *px = ox + du; *py = oy - dv; break;
    }
}

/* Area-filtered box resampling fallback over g_bp_ascii_8x16: NEVER drops thin strokes like '-' or '=' */
static void draw_fallback_glyph_aa(uint32_t *fb, int fw, int fh,
                                   int cx0, int cy0, int cx1, int cy1,
                                   int base_x, int base_y, int rot,
                                   unsigned char ch, float px_size, int is_bold,
                                   float adv_px, uint32_t argb) {
    if (ch < 32 || ch > 126) ch = ' ';
    if (ch == ' ') return;
    const uint8_t *glyph = g_bp_ascii_8x16[ch - 32];
    float gh_f = px_size * 1.15f;
    if (gh_f < 4.0f) gh_f = 4.0f;
    if (gh_f > 72.0f) gh_f = 72.0f;
    int gh = (int)(gh_f + 0.5f);
    int gw = (int)(adv_px + 0.5f);
    if (gw < 2) gw = 2;
    if (gw > 64) gw = 64;
    int desc = (int)(gh_f * 0.22f + 0.5f);

    for (int dy = 0; dy < gh; dy++) {
        float sy0 = (float)dy * 16.0f / (float)gh;
        float sy1 = (float)(dy + 1) * 16.0f / (float)gh;
        int iy0 = (int)sy0;
        int iy1 = (int)(sy1 + 0.9999f);
        if (iy1 > 16) iy1 = 16;
        if (iy1 <= iy0) iy1 = iy0 + 1;

        int dv = (gh - 1 - dy) - desc;
        for (int dx = 0; dx < gw; dx++) {
            float sx0 = (float)dx * 8.0f / (float)gw;
            float sx1 = (float)(dx + 1) * 8.0f / (float)gw;
            int ix0 = (int)sx0;
            int ix1 = (int)(sx1 + 0.9999f);
            if (ix1 > 8) ix1 = 8;
            if (ix1 <= ix0) ix1 = ix0 + 1;

            float hits = 0.0f, area = 0.0f;
            for (int sy = iy0; sy < iy1; sy++) {
                float wy = ((sy1 < (float)(sy + 1)) ? sy1 : (float)(sy + 1)) -
                           ((sy0 > (float)sy) ? sy0 : (float)sy);
                if (wy <= 0.0f) continue;
                uint8_t bits = glyph[sy];
                for (int sx = ix0; sx < ix1; sx++) {
                    float wx = ((sx1 < (float)(sx + 1)) ? sx1 : (float)(sx + 1)) -
                               ((sx0 > (float)sx) ? sx0 : (float)sx);
                    if (wx <= 0.0f) continue;
                    float w = wx * wy;
                    area += w;
                    if (bits & (0x80U >> sx)) hits += w;
                }
            }
            if (hits > 0.0f && area > 0.0f) {
                float cov = (hits / area) * (is_bold ? 1.55f : 1.25f);
                if (cov > 1.0f) cov = 1.0f;
                int a = (int)(cov * 255.0f + 0.5f);
                int px, py;
                rot_glyph_px(base_x, base_y, dx, dv, rot, &px, &py);
                blend_px(fb, fw, fh, cx0, cy0, cx1, cy1, px, py, argb, (uint8_t)a);
            }
        }
    }
}

static void draw_text_slice_rot(uint32_t *fb, int fw, int fh,
                                int cx0, int cy0, int cx1, int cy1,
                                int base_x, int base_y, int rot,
                                int fid, const char *s, int len, float px_size,
                                int is_bold, int is_mono, int is_serif,
                                float *pen_io, uint32_t argb) {
    if (!s || len <= 0 || px_size < 2.5f || !pen_io) return;
    float pen = *pen_io;
    for (int i = 0; i < len; i++) {
        unsigned char ch = (unsigned char)s[i];
        int ox = base_x, oy = base_y;
        int ipen = (int)(pen + 0.5f);
        if (rot == 90)       oy += ipen;
        else if (rot == 180) ox -= ipen;
        else if (rot == 270) oy -= ipen;
        else                 ox += ipen;

        const pdf_gc_entry_t *g = ttf_get_glyph(fid, ch, px_size);
        if (g) {
            if (g->w > 0 && g->h > 0) {
                const uint8_t *alpha = g_garena + g->arena_off;
                int gw = (int)g->w, gh = (int)g->h;
                int bx = (int)g->bx, by = (int)g->by;
                for (int gy = 0; gy < gh; gy++) {
                    int dv = by - 1 - gy;
                    const uint8_t *row = alpha + gy * gw;
                    for (int gx = 0; gx < gw; gx++) {
                        uint8_t a = row[gx];
                        if (!a) continue;
                        int px, py;
                        rot_glyph_px(ox, oy, bx + gx, dv, rot, &px, &py);
                        blend_px(fb, fw, fh, cx0, cy0, cx1, cy1, px, py, argb, a);
                    }
                }
            }
            pen += g->adv_px;
        } else {
            float adv = ((float)base14_char_width_em1000(ch, is_bold, is_mono, is_serif) * 0.001f) * px_size;
            draw_fallback_glyph_aa(fb, fw, fh, cx0, cy0, cx1, cy1, ox, oy, rot, ch, px_size, is_bold, adv, argb);
            pen += adv;
        }
    }
    *pen_io = pen;
}

static void draw_text_run_rot(uint32_t *fb, int fw, int fh,
                              int cx0, int cy0, int cx1, int cy1,
                              int base_x, int base_y, int rot,
                              const pdf_text_run_t *tr, float px_size, uint32_t argb) {
    if (!tr || !tr->text || tr->len <= 0 || px_size < 2.5f) return;
    int fid = select_face_id(tr->is_bold, tr->is_italic, tr->is_mono, tr->is_serif);
    float pen = 0.0f;
    draw_text_slice_rot(fb, fw, fh, cx0, cy0, cx1, cy1, base_x, base_y, rot,
                        fid, tr->text, tr->len, px_size, tr->is_bold, tr->is_mono, tr->is_serif,
                        &pen, argb);
}

static uint32_t theme_map_bg(uint32_t argb, int theme) {
    if (theme == PDF_THEME_LIGHT) return argb;
    int r = (int)((argb >> 16) & 0xFFU);
    int g = (int)((argb >> 8) & 0xFFU);
    int b = (int)(argb & 0xFFU);
    if (theme == PDF_THEME_SEPIA) {
        int nr = (r * 98) / 100;
        int ng = (g * 93) / 100;
        int nb = (b * 80) / 100;
        return 0xFF000000U | ((uint32_t)nr << 16) | ((uint32_t)ng << 8) | (uint32_t)nb;
    }
    int luma = (r * 3 + g * 6 + b) / 10;
    if (luma > 180) return 0xFF1E2430U;
    if (luma > 120) return 0xFF2B3546U;
    return argb;
}

static uint32_t theme_map_fg(uint32_t argb, int theme) {
    if (theme == PDF_THEME_LIGHT) return argb;
    int r = (int)((argb >> 16) & 0xFFU);
    int g = (int)((argb >> 8) & 0xFFU);
    int b = (int)(argb & 0xFFU);
    if (theme == PDF_THEME_SEPIA) {
        if (r < 80 && g < 80 && b < 80) return 0xFF342718U;
        return argb;
    }
    int luma = (r * 3 + g * 6 + b) / 10;
    if (luma < 110) return 0xFFE2E8F0U;
    return argb;
}

static void transform_pt(float px, float py, float mx0, float my0,
                         float mw, float mh, int rot, float *ox, float *oy) {
    float lx = px - mx0;
    float ly = py - my0;
    switch (rot) {
        case 90:
            *ox = ly;
            *oy = lx;
            break;
        case 180:
            *ox = mw - lx;
            *oy = ly;
            break;
        case 270:
            *ox = mh - ly;
            *oy = mw - lx;
            break;
        default:
            *ox = lx;
            *oy = mh - ly;
            break;
    }
}

void pdf_render_page(uint32_t *fb, int fw, int fh, int vx, int vy, int vw, int vh,
                     pdf_doc_t *doc, int page_idx, const pdf_render_opts_t *opts,
                     pdf_render_metrics_t *out_m) {
    if (!fb || !doc || page_idx < 0 || page_idx >= doc->num_pages || vw <= 0 || vh <= 0) return;
    pdf_doc_ensure_page(doc, page_idx);
    const pdf_page_data_t *pg = &doc->pages[page_idx];

    int zoom = opts ? opts->zoom_pct : 100;
    if (zoom < 25) zoom = 25;
    if (zoom > 400) zoom = 400;
    int rot = opts ? ((opts->rotate_deg + pg->page_rot) % 360) : (pg->page_rot % 360);
    if (rot < 0) rot += 360;
    rot = (rot / 90) * 90;
    int theme = opts ? opts->theme : PDF_THEME_LIGHT;
    int sx = opts ? opts->scroll_x : 0;
    int sy = opts ? opts->scroll_y : 0;
    int fit = opts ? opts->fit_mode : PDF_FIT_WIDTH;

    float eff_w = (rot == 90 || rot == 270) ? pg->media_h : pg->media_w;
    float eff_h = (rot == 90 || rot == 270) ? pg->media_w : pg->media_h;
    if (eff_w < 10.0f) eff_w = 612.0f;
    if (eff_h < 10.0f) eff_h = 792.0f;

    float base_scale;
    if (fit == PDF_FIT_PAGE) {
        float sw = (float)(vw > 24 ? vw - 24 : vw) / eff_w;
        float sh = (float)(vh > 20 ? vh - 20 : vh) / eff_h;
        base_scale = (sw < sh) ? sw : sh;
    } else if (fit == PDF_FIT_ACTUAL) {
        base_scale = 96.0f / 72.0f;
    } else {
        base_scale = (float)(vw > 24 ? vw - 24 : vw) / eff_w;
    }
    float scale = base_scale * ((float)zoom / 100.0f);
    if (scale < 0.15f) scale = 0.15f;
    if (scale > 8.0f) scale = 8.0f;

    int pw = (int)(eff_w * scale + 0.5f);
    int ph = (int)(eff_h * scale + 0.5f);

    int ox = vx + ((pw < vw) ? (vw - pw) / 2 : 12) - sx;
    int oy = vy + ((ph < vh) ? (vh - ph) / 2 : 10) - sy;

    if (out_m) {
        out_m->doc_pixel_w = pw + 24;
        out_m->doc_pixel_h = ph + 20;
        out_m->page_ox = ox;
        out_m->page_oy = oy;
        out_m->page_pw = pw;
        out_m->page_ph = ph;
        out_m->scale = scale;
        out_m->rotate_deg = rot;
    }

    int vx0 = vx, vy0 = vy, vx1 = vx + vw, vy1 = vy + vh;
    uint32_t paper_bg = (theme == PDF_THEME_NIGHT) ? 0xFF1A202CU :
                        (theme == PDF_THEME_SEPIA) ? 0xFFF4ECD8U : 0xFFFFFFFFU;
    uint32_t shadow = (theme == PDF_THEME_NIGHT) ? 0xFF0A0D12U : 0xFF343E4CU;

    clip_fill_rect(fb, fw, fh, vx0, vy0, vx1, vy1, ox + 4, oy + 4, pw, ph, shadow);
    clip_fill_rect(fb, fw, fh, vx0, vy0, vx1, vy1, ox, oy, pw, ph, paper_bg);
    clip_stroke_rect(fb, fw, fh, vx0, vy0, vx1, vy1, ox, oy, pw, ph, 0xFF607080U);

    /* Intersect content clip with BOTH viewport AND page paper bounds */
    int cx0 = (ox > vx0) ? ox : vx0;
    int cy0 = (oy > vy0) ? oy : vy0;
    int cx1 = (ox + pw < vx1) ? (ox + pw) : vx1;
    int cy1 = (oy + ph < vy1) ? (oy + ph) : vy1;
    if (cx0 >= cx1 || cy0 >= cy1) return;

    /* Background rectangles & rules */
    for (int i = 0; i < pg->num_rects; i++) {
        const pdf_rect_cmd_t *rc = &pg->rects[i];
        float ax, ay, bx, by;
        transform_pt(rc->x, rc->y, pg->media_x0, pg->media_y0, pg->media_w, pg->media_h, rot, &ax, &ay);
        transform_pt(rc->x + rc->w, rc->y + rc->h, pg->media_x0, pg->media_y0, pg->media_w, pg->media_h, rot, &bx, &by);
        float lx = ax < bx ? ax : bx;
        float rx = ax > bx ? ax : bx;
        float ty = ay < by ? ay : by;
        float by2 = ay > by ? ay : by;
        int ix = ox + (int)(lx * scale + 0.5f);
        int iy = oy + (int)(ty * scale + 0.5f);
        int iw = (int)((rx - lx) * scale + 0.5f);
        int ih = (int)((by2 - ty) * scale + 0.5f);
        if (iw < 1) iw = 1;
        if (ih < 1) ih = 1;
        if (ix + iw < cx0 || ix >= cx1 || iy + ih < cy0 || iy >= cy1) continue;
        if (rc->has_fill) {
            clip_fill_rect(fb, fw, fh, cx0, cy0, cx1, cy1, ix, iy, iw, ih, theme_map_bg(rc->fill_argb, theme));
        }
        if (rc->has_stroke) {
            clip_stroke_rect(fb, fw, fh, cx0, cy0, cx1, cy1, ix, iy, iw, ih, theme_map_fg(rc->stroke_argb, theme));
        }
    }

    /* Vector lines */
    for (int i = 0; i < pg->num_lines; i++) {
        const pdf_line_cmd_t *lc = &pg->lines[i];
        float ax, ay, bx, by;
        transform_pt(lc->x0, lc->y0, pg->media_x0, pg->media_y0, pg->media_w, pg->media_h, rot, &ax, &ay);
        transform_pt(lc->x1, lc->y1, pg->media_x0, pg->media_y0, pg->media_w, pg->media_h, rot, &bx, &by);
        int x0 = ox + (int)(ax * scale + 0.5f);
        int y0 = oy + (int)(ay * scale + 0.5f);
        int x1 = ox + (int)(bx * scale + 0.5f);
        int y1 = oy + (int)(by * scale + 0.5f);
        int th = (int)(lc->width * scale + 0.5f);
        clip_draw_line(fb, fw, fh, cx0, cy0, cx1, cy1, x0, y0, x1, y1, th, theme_map_fg(lc->argb, theme));
    }

    /* Search highlights + proportional anti-aliased text runs */
    const char *hl = (opts && opts->highlight && opts->highlight[0]) ? opts->highlight : NULL;
    int hl_len = hl ? (int)strlen(hl) : 0;

    for (int i = 0; i < pg->num_runs; i++) {
        const pdf_text_run_t *tr = &pg->runs[i];
        float px, py;
        transform_pt(tr->x, tr->y, pg->media_x0, pg->media_y0, pg->media_w, pg->media_h, rot, &px, &py);
        float px_size = tr->font_size * scale;
        int ix = ox + (int)(px * scale + 0.5f);
        int iy = oy + (int)(py * scale + 0.5f);

        /* Coarse visibility cull */
        int pad = (int)(px_size * 2.0f) + 16;
        if (rot == 0 && (iy + pad < cy0 || iy - pad > cy1 || ix > cx1)) continue;
        if (rot == 90 && (ix + pad < cx0 || ix - pad > cx1 || iy > cy1)) continue;
        if (rot == 180 && (iy + pad < cy0 || iy - pad > cy1 || ix < cx0)) continue;
        if (rot == 270 && (ix + pad < cx0 || ix - pad > cx1 || iy < cy0)) continue;

        int fid = select_face_id(tr->is_bold, tr->is_italic, tr->is_mono, tr->is_serif);
        uint32_t normal_col = theme_map_fg(tr->argb, theme);
        if (hl) {
            int pos = 0;
            while (pos < tr->len) {
                int col = ci_find_substr_from(tr->text, tr->len, pos, hl);
                if (col < 0) break;
                int is_active = (opts->active_hit_page == page_idx && opts->active_hit_run == i);
                uint32_t hcol = is_active ? 0xFFFFB703U : 0xFFFFF066U;
                float u0 = measure_text_px(fid, tr->text, col, px_size, tr->is_bold, tr->is_mono, tr->is_serif) - 1.0f;
                float u1 = u0 + measure_text_px(fid, tr->text + col, hl_len, px_size, tr->is_bold, tr->is_mono, tr->is_serif) + 2.0f;
                float v0 = -px_size * 0.25f;
                float v1 =  px_size * 0.88f;
                int x_a, y_a, x_b, y_b;
                rot_glyph_px(ix, iy, (int)u0, (int)v0, rot, &x_a, &y_a);
                rot_glyph_px(ix, iy, (int)u1, (int)v1, rot, &x_b, &y_b);
                int hx0 = x_a < x_b ? x_a : x_b;
                int hy0 = y_a < y_b ? y_a : y_b;
                int hw = (x_a < x_b ? x_b - x_a : x_a - x_b) + 1;
                int hh = (y_a < y_b ? y_b - y_a : y_a - y_b) + 1;
                clip_fill_rect(fb, fw, fh, cx0, cy0, cx1, cy1, hx0, hy0, hw, hh, hcol);
                pos = col + hl_len;
            }
            float pen = 0.0f;
            pos = 0;
            while (pos < tr->len) {
                int col = ci_find_substr_from(tr->text, tr->len, pos, hl);
                if (col < 0) {
                    draw_text_slice_rot(fb, fw, fh, cx0, cy0, cx1, cy1, ix, iy, rot,
                                        fid, tr->text + pos, tr->len - pos, px_size,
                                        tr->is_bold, tr->is_mono, tr->is_serif, &pen, normal_col);
                    break;
                }
                if (col > pos) {
                    draw_text_slice_rot(fb, fw, fh, cx0, cy0, cx1, cy1, ix, iy, rot,
                                        fid, tr->text + pos, col - pos, px_size,
                                        tr->is_bold, tr->is_mono, tr->is_serif, &pen, normal_col);
                }
                draw_text_slice_rot(fb, fw, fh, cx0, cy0, cx1, cy1, ix, iy, rot,
                                    fid, tr->text + col, hl_len, px_size,
                                    tr->is_bold, tr->is_mono, tr->is_serif, &pen, 0xFF101010U);
                pos = col + hl_len;
            }
        } else {
            draw_text_run_rot(fb, fw, fh, cx0, cy0, cx1, cy1, ix, iy, rot, tr, px_size, normal_col);
        }
    }
}

void pdf_render_thumb(uint32_t *fb, int fw, int fh, int tx, int ty, int tw, int th,
                      pdf_doc_t *doc, int page_idx, int theme) {
    if (!fb || !doc || page_idx < 0 || page_idx >= doc->num_pages || tw <= 0 || th <= 0) return;
    pdf_doc_ensure_page(doc, page_idx);
    const pdf_page_data_t *pg = &doc->pages[page_idx];
    uint32_t paper = (theme == PDF_THEME_NIGHT) ? 0xFF1E2430U :
                     (theme == PDF_THEME_SEPIA) ? 0xFFF4ECD8U : 0xFFFFFFFFU;
    clip_fill_rect(fb, fw, fh, tx, ty, tx + tw, ty + th, tx, ty, tw, th, paper);
    float sx = (float)tw / pg->media_w;
    float sy = (float)th / pg->media_h;
    for (int i = 0; i < pg->num_rects; i++) {
        const pdf_rect_cmd_t *rc = &pg->rects[i];
        if (!rc->has_fill) continue;
        int ix = tx + (int)((rc->x - pg->media_x0) * sx);
        int iy = ty + (int)((pg->media_h - ((rc->y - pg->media_y0) + rc->h)) * sy);
        int iw = (int)(rc->w * sx);
        int ih = (int)(rc->h * sy);
        if (iw < 1) iw = 1;
        if (ih < 1) ih = 1;
        clip_fill_rect(fb, fw, fh, tx, ty, tx + tw, ty + th, ix, iy, iw, ih,
                       theme_map_bg(rc->fill_argb, theme));
    }
    for (int i = 0; i < pg->num_runs; i++) {
        const pdf_text_run_t *tr = &pg->runs[i];
        int ix = tx + (int)((tr->x - pg->media_x0) * sx);
        int iy = ty + (int)((pg->media_h - (tr->y - pg->media_y0)) * sy);
        float wpt = pdf_measure_text_pt(tr->text, tr->len, tr->font_size,
                                        tr->is_bold, tr->is_italic, tr->is_mono, tr->is_serif);
        int iw = (int)(wpt * sx);
        if (iw < 2) iw = 2;
        uint32_t lc = (theme == PDF_THEME_NIGHT) ? 0xFF9FB0C8U : 0xFF556070U;
        clip_fill_rect(fb, fw, fh, tx, ty, tx + tw, ty + th, ix, iy, iw, 1, lc);
    }
    clip_stroke_rect(fb, fw, fh, tx, ty, tx + tw, ty + th, tx, ty, tw, th, 0xFF708090U);
}

int pdf_hit_link(pdf_doc_t *doc, int page_idx, const pdf_render_metrics_t *m,
                 int mx, int my) {
    if (!doc || !m || page_idx < 0 || page_idx >= doc->num_pages || m->scale <= 0.0f) return -1;
    const pdf_page_data_t *pg = &doc->pages[page_idx];
    float rx = (float)(mx - m->page_ox) / m->scale;
    float ry = (float)(my - m->page_oy) / m->scale;
    float lx, ly;
    switch (m->rotate_deg) {
        case 90:
            lx = ry;
            ly = rx;
            break;
        case 180:
            lx = pg->media_w - rx;
            ly = ry;
            break;
        case 270:
            lx = pg->media_w - ry;
            ly = pg->media_h - rx;
            break;
        default:
            lx = rx;
            ly = pg->media_h - ry;
            break;
    }
    float px = lx + pg->media_x0;
    float py = ly + pg->media_y0;
    for (int i = 0; i < pg->num_links; i++) {
        const pdf_link_annot_t *ln = &pg->links[i];
        if (px >= ln->x0 && px <= ln->x1 && py >= ln->y0 && py <= ln->y1) {
            return ln->target_page;
        }
    }
    return -1;
}

/* ---------------- Catalog & Cross-Manual Search ---------------- */

int pdf_catalog_load(const char *dir_path, pdf_catalog_t *out_cat) {
    if (!dir_path || !out_cat) return 0;
    memset(out_cat, 0, sizeof(*out_cat));
    char cat_file[320];
    snprintf(cat_file, sizeof(cat_file), "%s/catalog.txt", dir_path);
    FILE *fp = fopen(cat_file, "r");
    if (fp) {
        char line[512];
        while (fgets(line, sizeof(line), fp) && out_cat->count < PDF_MAX_CATALOG) {
            size_t l = strlen(line);
            while (l > 0 && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = '\0';
            if (!line[0]) continue;
            pdf_catalog_entry_t *e = &out_cat->items[out_cat->count];
            memset(e, 0, sizeof(*e));
            char *p = line;
            char *f1 = strchr(p, '|');
            if (!f1) continue;
            *f1 = '\0'; pc_copy_str(e->filename, sizeof(e->filename), p); p = f1 + 1;
            char *f2 = strchr(p, '|');
            if (f2) { *f2 = '\0'; pc_copy_str(e->slug, sizeof(e->slug), p); p = f2 + 1; }
            char *f3 = strchr(p, '|');
            if (f3) { *f3 = '\0'; pc_copy_str(e->category, sizeof(e->category), p); p = f3 + 1; }
            char *f4 = strchr(p, '|');
            if (f4) { *f4 = '\0'; pc_copy_str(e->title, sizeof(e->title), p); p = f4 + 1; }
            char *f5 = strchr(p, '|');
            if (f5) { *f5 = '\0'; e->pages = atoi(p); p = f5 + 1; }
            pc_copy_str(e->summary, sizeof(e->summary), p);
            char tmp_path[256];
            snprintf(tmp_path, sizeof(tmp_path), "%s/%s", dir_path, e->filename);
            pc_copy_str(e->path, sizeof(e->path), tmp_path);
            out_cat->count++;
        }
        fclose(fp);
    }

    DIR *dp = opendir(dir_path);
    if (dp) {
        struct dirent *de;
        while ((de = readdir(dp)) != NULL && out_cat->count < PDF_MAX_CATALOG) {
            const char *nm = de->d_name;
            size_t nl = strlen(nm);
            if (nl < 5 || strcasecmp(nm + nl - 4, ".pdf") != 0) continue;
            int dup = 0;
            for (int i = 0; i < out_cat->count; i++) {
                if (strcmp(out_cat->items[i].filename, nm) == 0) { dup = 1; break; }
            }
            if (dup) continue;
            pdf_catalog_entry_t *e = &out_cat->items[out_cat->count++];
            memset(e, 0, sizeof(*e));
            pc_copy_str(e->filename, sizeof(e->filename), nm);
            pc_copy_str(e->slug, sizeof(e->slug), nm);
            pc_copy_str(e->category, sizeof(e->category), "Other");
            pc_copy_str(e->title, sizeof(e->title), nm);
            snprintf(e->path, sizeof(e->path), "%.120s/%.120s", dir_path, nm);
        }
        closedir(dp);
    }
    return out_cat->count;
}

int pdf_catalog_search(const pdf_catalog_t *cat, const char *query,
                       pdf_search_hit_t *hits, int max_hits) {
    if (!cat || !query || !query[0] || !hits || max_hits <= 0) return 0;
    int total = 0;
    for (int di = 0; di < cat->count && total < max_hits; di++) {
        pdf_doc_t *doc = pdf_doc_open(cat->items[di].path);
        if (!doc) continue;
        int n = pdf_doc_search(doc, di, query, hits + total, max_hits - total);
        for (int k = 0; k < n; k++) {
            pc_copy_str(hits[total + k].doc_title, sizeof(hits[total + k].doc_title), cat->items[di].title);
        }
        total += n;
        pdf_doc_close(doc);
    }
    return total;
}
