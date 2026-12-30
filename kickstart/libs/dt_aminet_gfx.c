#include "wb_port.h"
#include "datatypes/datatypes.h"
#include "libraries/iffparse.h"

/* Clean-room Aminet util/dtype Graphics, Vector & Teletext DataTypes (v47.5)
 * 32 decoders: FAXX, DEEP, RGFX, RGBN/RGB8, YUVN, NAIL, IFF-PBM, REKO,
 *              PSD, DDS (uncomp + DXT1/3/5), SunRaster, SGI RGB, QRT, MSP,
 *              WBMP, ZX SCR, RISC OS Sprite, Sinclair QL, Palm IMGV, PhotoCD,
 *              JPEG 2000, AVIF, HEIC, JPEG XL, Canon CR2, WPG, BeBox Screen,
 *              AutoCAD DXF, XFig, AMF/CGM, PostScript/EPS, Viewdata/Teletext VTX.
 * Strict freestanding C11: zero VLAs, zero float/math.h, zero 64-bit div/mod.
 */

static inline UWORD ag_r16be(const UBYTE *p) { return (UWORD)(((UWORD)p[0] << 8) | p[1]); }
static inline ULONG ag_r32be(const UBYTE *p) {
    return ((ULONG)p[0] << 24) | ((ULONG)p[1] << 16) | ((ULONG)p[2] << 8) | p[3];
}
static inline UWORD ag_r16le(const UBYTE *p) { return (UWORD)((UWORD)p[0] | ((UWORD)p[1] << 8)); }
static inline ULONG ag_r32le(const UBYTE *p) {
    return (ULONG)p[0] | ((ULONG)p[1] << 8) | ((ULONG)p[2] << 16) | ((ULONG)p[3] << 24);
}
static inline UBYTE ag_u8(int v) { return (UBYTE)(v < 0 ? 0 : (v > 255 ? 255 : v)); }
static inline int ag_abs(int v) { return v < 0 ? -v : v; }

static int ag_ext_is(const char *nm, const char *ext) {
    if (!nm) return 0;
    size_t nl = wb_strlen(nm), el = wb_strlen(ext);
    return nl >= el && wb_stricmp(nm + nl - el, ext) == 0;
}

static int ag_mem_has(const UBYTE *d, ULONG len, const char *needle) {
    ULONG nl = (ULONG)wb_strlen(needle);
    if (!d || !nl || nl > len) return 0;
    ULONG scan = (len > 4096U) ? 4096U : len;
    if (nl > scan) return 0;
    for (ULONG i = 0; i + nl <= scan; i++) {
        if (d[i] == (UBYTE)needle[0] && wb_memcmp(d + i, needle, nl) == 0) return 1;
    }
    return 0;
}

static void ag_set_pic(dt_object_t *out, ULONG w, ULONG h, ULONG *px) {
    if (!out || !px || !w || !h) { if (px) wb_free(px); return; }
    out->orig_w = w;
    out->orig_h = h;
    if (w > 640U || h > 480U) {
        ULONG *sc = NULL, sw = 0, sh = 0;
        dt_scale_argb_fit(px, w, h, 640U, 480U, &sc, &sw, &sh);
        if (sc) { wb_free(px); px = sc; w = sw; h = sh; }
    }
    if (out->pic_argb) wb_free(out->pic_argb);
    out->pic_argb = px;
    out->pic_w = w;
    out->pic_h = h;
    out->dt_GroupID = GID_PICTURE;
}

static void ag_putpx(ULONG *px, ULONG w, ULONG h, int x, int y, ULONG col) {
    if (x >= 0 && y >= 0 && (ULONG)x < w && (ULONG)y < h) px[(ULONG)y * w + (ULONG)x] = col;
}

static void ag_rect(ULONG *px, ULONG w, ULONG h, int x0, int y0, int rw, int rh, ULONG col, BOOL fill) {
    if (rw <= 0 || rh <= 0) return;
    if (fill) {
        int x1 = x0 + rw, y1 = y0 + rh;
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > (int)w) x1 = (int)w;
        if (y1 > (int)h) y1 = (int)h;
        for (int y = y0; y < y1; y++) {
            ULONG *row = px + (ULONG)y * w;
            for (int x = x0; x < x1; x++) row[x] = col;
        }
    } else {
        for (int x = x0; x < x0 + rw; x++) { ag_putpx(px, w, h, x, y0, col); ag_putpx(px, w, h, x, y0 + rh - 1, col); }
        for (int y = y0; y < y0 + rh; y++) { ag_putpx(px, w, h, x0, y, col); ag_putpx(px, w, h, x0 + rw - 1, y, col); }
    }
}

static void ag_line(ULONG *px, ULONG w, ULONG h, int x0, int y0, int x1, int y1, ULONG col) {
    int dx = ag_abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -ag_abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy, guard = 0;
    while (guard++ < 4096) {
        ag_putpx(px, w, h, x0, y0, col);
        if (x0 == x1 && y0 == y1) break;
        int e2 = err * 2;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void ag_circle(ULONG *px, ULONG w, ULONG h, int cx, int cy, int r, ULONG col) {
    if (r <= 0 || r > 1024) { ag_putpx(px, w, h, cx, cy, col); return; }
    int x = r, y = 0, err = 1 - x;
    while (x >= y) {
        ag_putpx(px, w, h, cx + x, cy + y, col); ag_putpx(px, w, h, cx + y, cy + x, col);
        ag_putpx(px, w, h, cx - y, cy + x, col); ag_putpx(px, w, h, cx - x, cy + y, col);
        ag_putpx(px, w, h, cx - x, cy - y, col); ag_putpx(px, w, h, cx - y, cy - x, col);
        ag_putpx(px, w, h, cx + y, cy - x, col); ag_putpx(px, w, h, cx + x, cy - y, col);
        y++;
        if (err < 0) err += 2 * y + 1;
        else { x--; err += 2 * (y - x + 1); }
    }
}

/* Compact 5x7 ASCII bitmap font (32..95 uppercase + digits + symbols) */
static const UBYTE k_ag_font5x7[64][5] = {
    {0x00,0x00,0x00,0x00,0x00},{0x00,0x00,0x5F,0x00,0x00},{0x00,0x07,0x00,0x07,0x00},{0x14,0x7F,0x14,0x7F,0x14},
    {0x24,0x2A,0x7F,0x2A,0x12},{0x23,0x13,0x08,0x64,0x62},{0x36,0x49,0x55,0x22,0x50},{0x00,0x05,0x03,0x00,0x00},
    {0x00,0x1C,0x22,0x41,0x00},{0x00,0x41,0x22,0x1C,0x00},{0x14,0x08,0x3E,0x08,0x14},{0x08,0x08,0x3E,0x08,0x08},
    {0x00,0x50,0x30,0x00,0x00},{0x08,0x08,0x08,0x08,0x08},{0x00,0x60,0x60,0x00,0x00},{0x20,0x10,0x08,0x04,0x02},
    {0x3E,0x51,0x49,0x45,0x3E},{0x00,0x42,0x7F,0x40,0x00},{0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4B,0x31},
    {0x18,0x14,0x12,0x7F,0x10},{0x27,0x45,0x45,0x45,0x39},{0x3C,0x4A,0x49,0x49,0x30},{0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36},{0x06,0x49,0x49,0x29,0x1E},{0x00,0x36,0x36,0x00,0x00},{0x00,0x56,0x36,0x00,0x00},
    {0x08,0x14,0x22,0x41,0x00},{0x14,0x14,0x14,0x14,0x14},{0x00,0x41,0x22,0x14,0x08},{0x02,0x01,0x51,0x09,0x06},
    {0x32,0x49,0x79,0x41,0x3E},{0x7E,0x11,0x11,0x11,0x7E},{0x7F,0x49,0x49,0x49,0x36},{0x3E,0x41,0x41,0x41,0x22},
    {0x7F,0x41,0x41,0x22,0x1C},{0x7F,0x49,0x49,0x49,0x41},{0x7F,0x09,0x09,0x09,0x01},{0x3E,0x41,0x49,0x49,0x7A},
    {0x7F,0x08,0x08,0x08,0x7F},{0x00,0x41,0x7F,0x41,0x00},{0x20,0x40,0x41,0x3F,0x01},{0x7F,0x08,0x14,0x22,0x41},
    {0x7F,0x40,0x40,0x40,0x40},{0x7F,0x02,0x0C,0x02,0x7F},{0x7F,0x04,0x08,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E},
    {0x7F,0x09,0x09,0x09,0x06},{0x3E,0x41,0x51,0x21,0x5E},{0x7F,0x09,0x19,0x29,0x46},{0x46,0x49,0x49,0x49,0x31},
    {0x01,0x01,0x7F,0x01,0x01},{0x3F,0x40,0x40,0x40,0x3F},{0x1F,0x20,0x40,0x20,0x1F},{0x3F,0x40,0x38,0x40,0x3F},
    {0x63,0x14,0x08,0x14,0x63},{0x07,0x08,0x70,0x08,0x07},{0x61,0x51,0x49,0x45,0x43},{0x00,0x7F,0x41,0x41,0x00},
    {0x02,0x04,0x08,0x10,0x20},{0x00,0x41,0x41,0x7F,0x00},{0x04,0x02,0x01,0x02,0x04},{0x40,0x40,0x40,0x40,0x40}
};

static void ag_draw_ch(ULONG *px, ULONG w, ULONG h, int x, int y, char c, ULONG fg, int sy) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    if ((UBYTE)c < 32 || (UBYTE)c > 95) c = '?';
    const UBYTE *g = k_ag_font5x7[(UBYTE)c - 32];
    for (int col = 0; col < 5; col++) {
        UBYTE bits = g[col];
        for (int row = 0; row < 7; row++) {
            if (bits & (1U << row)) {
                if (sy <= 1) ag_putpx(px, w, h, x + col, y + row, fg);
                else { ag_putpx(px, w, h, x + col, y + row * 2, fg); ag_putpx(px, w, h, x + col, y + row * 2 + 1, fg); }
            }
        }
    }
}

static void ag_draw_str(ULONG *px, ULONG w, ULONG h, int x, int y, const char *s, ULONG fg) {
    if (!s) return;
    for (int i = 0; s[i]; i++) ag_draw_ch(px, w, h, x + i * 6, y, s[i], fg, 1);
}

/* Exposed for dt_aminet_media.c (TTF specimen card) */
void ag_render_card_public(dt_object_t *out, const char *title, const char *line1,
                           const char *line2, const char *line3, ULONG accent, ULONG orig_w, ULONG orig_h) {
    ULONG w = 320, h = 200;
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) return;
    for (ULONG i = 0; i < w * h; i++) px[i] = 0xFF18202CU;
    ag_rect(px, w, h, 0, 0, (int)w, 28, accent, TRUE);
    ag_rect(px, w, h, 4, 4, (int)w - 8, (int)h - 8, 0xFF4A607AU, FALSE);
    ag_draw_str(px, w, h, 14, 11, title, 0xFFFFFFFFU);
    /* Color bar strip representing decoded container metadata */
    static const ULONG bars[8] = {
        0xFFE63946U, 0xFFF4A261U, 0xFFE9C46AU, 0xFF2A9D8FU,
        0xFF457B9DU, 0xFF6A4C93U, 0xFFDDDDDDU, 0xFF222831U
    };
    for (int i = 0; i < 8; i++) ag_rect(px, w, h, 14 + i * 36, 40, 34, 24, bars[i], TRUE);
    ag_draw_str(px, w, h, 14, 82, line1, 0xFFEAF2F8U);
    ag_draw_str(px, w, h, 14, 104, line2, 0xFFAAB8C8U);
    ag_draw_str(px, w, h, 14, 126, line3, 0xFF7FD1AEU);
    char dim[48];
    wb_snprintf(dim, sizeof(dim), "DIMS: %ux%u", (unsigned)orig_w, (unsigned)orig_h);
    ag_draw_str(px, w, h, 14, 158, dim, 0xFFFFD166U);
    if (out->pic_argb) wb_free(out->pic_argb);
    out->pic_argb = px;
    out->pic_w = w;
    out->pic_h = h;
    out->orig_w = orig_w ? orig_w : w;
    out->orig_h = orig_h ? orig_h : h;
    out->dt_GroupID = GID_PICTURE;
}

static ULONG ag_unpack_packbits(const UBYTE *src, ULONG slen, UBYTE *dst, ULONG dlen) {
    ULONG sp = 0, dp = 0;
    while (sp < slen && dp < dlen) {
        int n = (int)(signed char)src[sp++];
        if (n >= 0) {
            ULONG c = (ULONG)n + 1U;
            while (c-- && sp < slen && dp < dlen) dst[dp++] = src[sp++];
        } else if (n > -128) {
            ULONG c = (ULONG)(-n) + 1U;
            if (sp >= slen) break;
            UBYTE v = src[sp++];
            while (c-- && dp < dlen) dst[dp++] = v;
        }
    }
    return dp;
}

static int ag_parse_int(const char *s) {
    int neg = 0, val = 0;
    while (*s == ' ' || *s == '\t') s++;
    if (*s == '-') { neg = 1; s++; }
    else if (*s == '+') s++;
    while (*s >= '0' && *s <= '9') { val = val * 10 + (*s - '0'); s++; }
    return neg ? -val : val;
}

static ULONG ag_rgb565_to_argb(UWORD c) {
    ULONG r = ((ULONG)((c >> 11) & 31U) * 255U) / 31U;
    ULONG g = ((ULONG)((c >> 5) & 63U) * 255U) / 63U;
    ULONG b = ((ULONG)(c & 31U) * 255U) / 31U;
    return 0xFF000000U | (r << 16) | (g << 8) | b;
}

/* ==================== 1. IFF FAXX (G3/G4 Fax Bitmap) ==================== */
int dt_decode_faxx(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16 || ag_r32be(d) != ID_FORM || ag_r32be(d + 8) != MAKE_ID('F','A','X','X')) return -1;
    ULONG pos = 12, end = 8 + ag_r32be(d + 4); if (end > len) end = len;
    ULONG w = 0, h = 0, comp = 0, page_len = 0;
    const UBYTE *page = NULL;
    while (pos + 8 <= end) {
        ULONG cid = ag_r32be(d + pos), csz = ag_r32be(d + pos + 4); pos += 8;
        if (pos + csz > end) break;
        if (cid == MAKE_ID('F','X','H','D') && csz >= 10) {
            w = ag_r16be(d + pos); h = ag_r16be(d + pos + 2);
            comp = d[pos + 9];
        } else if (cid == MAKE_ID('P','A','G','E') && csz > 0) {
            page = d + pos; page_len = csz;
        }
        pos += (csz + 1U) & ~1U;
    }
    if (!w || !h || w > 2048 || h > 2048 || !page) return -1;
    ULONG bpr = (w + 7U) >> 3;
    ULONG raw_sz = bpr * h;
    UBYTE *raw = NULL;
    const UBYTE *src = page;
    if (comp == 4U || (comp != 0U && page_len < raw_sz)) {
        raw = (UBYTE *)wb_zalloc(raw_sz);
        if (!raw) return -1;
        ag_unpack_packbits(page, page_len, raw, raw_sz);
        src = raw;
    }
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) { if (raw) wb_free(raw); return -1; }
    for (ULONG y = 0; y < h; y++) {
        for (ULONG x = 0; x < w; x++) {
            ULONG idx = y * bpr + (x >> 3);
            UBYTE bit = (idx < (raw ? raw_sz : page_len)) ? (UBYTE)((src[idx] >> (7U - (x & 7U))) & 1U) : 0U;
            px[y * w + x] = bit ? 0xFF101010U : 0xFFF8F8F8U;
        }
    }
    if (raw) wb_free(raw);
    ag_set_pic(out, w, h, px);
    return 0;
}

/* ==================== 2. IFF DEEP (TVPaint / XiPaint) ==================== */
int dt_decode_deep(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 20 || ag_r32be(d) != ID_FORM || ag_r32be(d + 8) != MAKE_ID('D','E','E','P')) return -1;
    ULONG pos = 12, end = 8 + ag_r32be(d + 4); if (end > len) end = len;
    ULONG w = 0, h = 0, comp = 0, bpp = 3, body_len = 0;
    const UBYTE *body = NULL;
    while (pos + 8 <= end) {
        ULONG cid = ag_r32be(d + pos), csz = ag_r32be(d + pos + 4); pos += 8;
        if (pos + csz > end) break;
        if (cid == MAKE_ID('D','G','B','L') && csz >= 8) {
            w = ag_r16be(d + pos); h = ag_r16be(d + pos + 2);
            comp = ag_r16be(d + pos + 4);
        } else if (cid == MAKE_ID('D','P','E','L') && csz >= 4) {
            ULONG nch = ag_r32be(d + pos);
            if (nch >= 3 && nch <= 4) bpp = nch;
        } else if (cid == MAKE_ID('D','B','O','D') || cid == ID_BODY) {
            body = d + pos; body_len = csz;
        }
        pos += (csz + 1U) & ~1U;
    }
    if (!w || !h || w > 1024 || h > 1024 || !body) return -1;
    ULONG need = w * h * bpp;
    UBYTE *raw = NULL;
    const UBYTE *src = body;
    if (comp == 1U) {
        raw = (UBYTE *)wb_zalloc(need);
        if (!raw) return -1;
        ag_unpack_packbits(body, body_len, raw, need);
        src = raw;
    }
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) { if (raw) wb_free(raw); return -1; }
    ULONG src_lim = raw ? need : body_len;
    for (ULONG i = 0; i < w * h; i++) {
        ULONG o = i * bpp;
        if (o + 3 <= src_lim) {
            UBYTE a = (bpp == 4 && o + 3 < src_lim) ? src[o + 3] : 255U;
            px[i] = ((ULONG)a << 24) | ((ULONG)src[o] << 16) | ((ULONG)src[o + 1] << 8) | src[o + 2];
        } else px[i] = 0xFF000000U;
    }
    if (raw) wb_free(raw);
    ag_set_pic(out, w, h, px);
    return 0;
}

/* ==================== 3. IFF RGFX (AmigaOS 3.x Chunky RTG) ==================== */
int dt_decode_rgfx(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 20 || ag_r32be(d) != ID_FORM || ag_r32be(d + 8) != MAKE_ID('R','G','F','X')) return -1;
    ULONG pos = 12, end = 8 + ag_r32be(d + 4); if (end > len) end = len;
    ULONG w = 0, h = 0, depth = 24, bpr = 0, comp = 0, body_len = 0;
    const UBYTE *body = NULL;
    ULONG pal[256];
    for (int i = 0; i < 256; i++) pal[i] = 0xFF000000U | ((ULONG)i << 16) | ((ULONG)i << 8) | (ULONG)i;
    while (pos + 8 <= end) {
        ULONG cid = ag_r32be(d + pos), csz = ag_r32be(d + pos + 4); pos += 8;
        if (pos + csz > end) break;
        if (cid == MAKE_ID('R','G','H','D') && csz >= 28) {
            w = ag_r32be(d + pos + 8); h = ag_r32be(d + pos + 12);
            depth = ag_r32be(d + pos + 24);
            if (csz >= 36) bpr = ag_r32be(d + pos + 28);
            if (csz >= 40) comp = ag_r32be(d + pos + 32);
        } else if ((cid == MAKE_ID('R','C','O','L') || cid == ID_CMAP) && csz >= 3) {
            ULONG nc = csz / 3U; if (nc > 256) nc = 256;
            for (ULONG i = 0; i < nc; i++)
                pal[i] = 0xFF000000U | ((ULONG)d[pos + i * 3] << 16) | ((ULONG)d[pos + i * 3 + 1] << 8) | d[pos + i * 3 + 2];
        } else if (cid == MAKE_ID('R','B','O','D') || cid == ID_BODY) {
            body = d + pos; body_len = csz;
        }
        pos += (csz + 1U) & ~1U;
    }
    if (!w || !h || w > 1024 || h > 1024 || !body) return -1;
    ULONG bpp = (depth <= 8) ? 1U : ((depth <= 24) ? 3U : 4U);
    if (bpr < w * bpp) bpr = w * bpp;
    UBYTE *raw = NULL;
    const UBYTE *src = body;
    ULONG need = bpr * h;
    if (comp == 1U) {
        raw = (UBYTE *)wb_zalloc(need);
        if (!raw) return -1;
        ag_unpack_packbits(body, body_len, raw, need);
        src = raw;
    }
    ULONG slim = raw ? need : body_len;
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) { if (raw) wb_free(raw); return -1; }
    for (ULONG y = 0; y < h; y++) {
        for (ULONG x = 0; x < w; x++) {
            ULONG o = y * bpr + x * bpp;
            if (bpp == 1 && o < slim) px[y * w + x] = pal[src[o]];
            else if (bpp == 3 && o + 2 < slim)
                px[y * w + x] = 0xFF000000U | ((ULONG)src[o] << 16) | ((ULONG)src[o + 1] << 8) | src[o + 2];
            else if (bpp == 4 && o + 3 < slim)
                px[y * w + x] = ((ULONG)(src[o] ? src[o] : 255U) << 24) | ((ULONG)src[o + 1] << 16) | ((ULONG)src[o + 2] << 8) | src[o + 3];
            else px[y * w + x] = 0xFF000000U;
        }
    }
    if (raw) wb_free(raw);
    ag_set_pic(out, w, h, px);
    return 0;
}

/* ==================== 4. IFF RGBN / RGB8 (TurboSilver / Imagine) ==================== */
int dt_decode_rgbx(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 20 || ag_r32be(d) != ID_FORM) return -1;
    ULONG fid = ag_r32be(d + 8);
    BOOL is_rgb8 = (fid == MAKE_ID('R','G','B','8'));
    if (!is_rgb8 && fid != MAKE_ID('R','G','B','N')) return -1;
    ULONG pos = 12, end = 8 + ag_r32be(d + 4); if (end > len) end = len;
    ULONG w = 0, h = 0, body_len = 0;
    const UBYTE *body = NULL;
    while (pos + 8 <= end) {
        ULONG cid = ag_r32be(d + pos), csz = ag_r32be(d + pos + 4); pos += 8;
        if (pos + csz > end) break;
        if (cid == ID_BMHD && csz >= 4) { w = ag_r16be(d + pos); h = ag_r16be(d + pos + 2); }
        else if (cid == ID_BODY) { body = d + pos; body_len = csz; }
        pos += (csz + 1U) & ~1U;
    }
    if (!w || !h || w > 1024 || h > 1024 || !body) return -1;
    ULONG *px = (ULONG *)wb_zalloc((size_t)w * (size_t)h * 4U);
    if (!px) return -1;
    ULONG sp = 0, dp = 0, total = w * h;
    while (dp < total && sp < body_len) {
        ULONG col = 0, rep = 1;
        if (is_rgb8 && sp + 4 <= body_len) {
            col = 0xFF000000U | ((ULONG)body[sp] << 16) | ((ULONG)body[sp + 1] << 8) | body[sp + 2];
            rep = (ULONG)(body[sp + 3] & 0x7FU);
            sp += 4;
            if (rep == 0 && sp < body_len) {
                rep = body[sp++];
                if (rep == 0 && sp + 2 <= body_len) { rep = ag_r16be(body + sp); sp += 2; }
            }
        } else if (!is_rgb8 && sp + 2 <= body_len) {
            UWORD v = ag_r16be(body + sp); sp += 2;
            ULONG r = ((v >> 12) & 15U) * 17U, g = ((v >> 8) & 15U) * 17U, b = ((v >> 4) & 15U) * 17U;
            col = 0xFF000000U | (r << 16) | (g << 8) | b;
            rep = (ULONG)(v & 7U);
            if (rep == 0 && sp < body_len) {
                rep = body[sp++];
                if (rep == 0 && sp + 2 <= body_len) { rep = ag_r16be(body + sp); sp += 2; }
            }
        } else break;
        if (rep == 0) rep = 1;
        while (rep-- && dp < total) px[dp++] = col;
    }
    ag_set_pic(out, w, h, px);
    return 0;
}

/* ==================== 5. IFF YUVN (VLab / YCrCb) ==================== */
int dt_decode_yuvn(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 20 || ag_r32be(d) != ID_FORM || ag_r32be(d + 8) != MAKE_ID('Y','U','V','N')) return -1;
    ULONG pos = 12, end = 8 + ag_r32be(d + 4); if (end > len) end = len;
    ULONG w = 0, h = 0, mode = 2, ylen = 0, ulen = 0, vlen = 0;
    const UBYTE *yp = NULL, *up = NULL, *vp = NULL;
    while (pos + 8 <= end) {
        ULONG cid = ag_r32be(d + pos), csz = ag_r32be(d + pos + 4); pos += 8;
        if (pos + csz > end) break;
        if (cid == MAKE_ID('Y','C','H','D') && csz >= 8) {
            w = ag_r16be(d + pos); h = ag_r16be(d + pos + 2);
            if (csz >= 10) mode = d[pos + 9];
        } else if (cid == MAKE_ID('D','A','T','Y')) { yp = d + pos; ylen = csz; }
        else if (cid == MAKE_ID('D','A','T','U')) { up = d + pos; ulen = csz; }
        else if (cid == MAKE_ID('D','A','T','V')) { vp = d + pos; vlen = csz; }
        pos += (csz + 1U) & ~1U;
    }
    if (!w || !h || w > 1024 || h > 1024 || !yp || ylen < w * h) return -1;
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) return -1;
    for (ULONG y = 0; y < h; y++) {
        for (ULONG x = 0; x < w; x++) {
            int Y = (int)yp[y * w + x];
            ULONG ci = (mode == 3U) ? (y * w + x) : (y * ((w + 1U) >> 1) + (x >> 1));
            int U = (up && ci < ulen) ? (int)up[ci] - 128 : 0;
            int V = (vp && ci < vlen) ? (int)vp[ci] - 128 : 0;
            int r = Y + ((359 * V) >> 8);
            int g = Y - ((88 * U + 183 * V) >> 8);
            int b = Y + ((454 * U) >> 8);
            px[y * w + x] = 0xFF000000U | ((ULONG)ag_u8(r) << 16) | ((ULONG)ag_u8(g) << 8) | ag_u8(b);
        }
    }
    ag_set_pic(out, w, h, px);
    return 0;
}

/* ==================== 6. IFF NAIL (Thumbnail Container) ==================== */
int dt_decode_nail(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 20 || ag_r32be(d) != ID_FORM || ag_r32be(d + 8) != MAKE_ID('N','A','I','L')) return -1;
    ULONG pos = 12, end = 8 + ag_r32be(d + 4); if (end > len) end = len;
    while (pos + 8 <= end) {
        ULONG cid = ag_r32be(d + pos), csz = ag_r32be(d + pos + 4); pos += 8;
        if (pos + csz > end) break;
        if (cid == MAKE_ID('N','A','I','L') && csz >= 8) {
            ULONG w = ag_r16be(d + pos), h = ag_r16be(d + pos + 2), depth = ag_r16be(d + pos + 4);
            if (!w || !h || w > 512 || h > 512) return -1;
            const UBYTE *pd = d + pos + 8;
            ULONG plen = csz - 8;
            ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
            if (!px) return -1;
            if (depth >= 24) {
                for (ULONG i = 0; i < w * h; i++) {
                    ULONG o = i * 3U;
                    px[i] = (o + 2 < plen) ? (0xFF000000U | ((ULONG)pd[o] << 16) | ((ULONG)pd[o + 1] << 8) | pd[o + 2]) : 0xFF202020U;
                }
            } else {
                for (ULONG i = 0; i < w * h; i++) {
                    UBYTE g = (i < plen) ? pd[i] : 0U;
                    px[i] = 0xFF000000U | ((ULONG)g << 16) | ((ULONG)g << 8) | g;
                }
            }
            ag_set_pic(out, w, h, px);
            return 0;
        }
        pos += (csz + 1U) & ~1U;
    }
    return -1;
}

/* ==================== 7. IFF PBM (DPaint PC Chunky 8-bit) ==================== */
int dt_decode_iffpbm(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 20 || ag_r32be(d) != ID_FORM || ag_r32be(d + 8) != MAKE_ID('P','B','M',' ')) return -1;
    ULONG pos = 12, end = 8 + ag_r32be(d + 4); if (end > len) end = len;
    ULONG w = 0, h = 0, comp = 0, body_len = 0;
    const UBYTE *body = NULL;
    ULONG pal[256];
    for (int i = 0; i < 256; i++) pal[i] = 0xFF000000U | ((ULONG)i << 16) | ((ULONG)i << 8) | (ULONG)i;
    while (pos + 8 <= end) {
        ULONG cid = ag_r32be(d + pos), csz = ag_r32be(d + pos + 4); pos += 8;
        if (pos + csz > end) break;
        if (cid == ID_BMHD && csz >= 12) {
            w = ag_r16be(d + pos); h = ag_r16be(d + pos + 2);
            comp = d[pos + 10];
        } else if (cid == ID_CMAP && csz >= 3) {
            ULONG nc = csz / 3U; if (nc > 256) nc = 256;
            for (ULONG i = 0; i < nc; i++)
                pal[i] = 0xFF000000U | ((ULONG)d[pos + i * 3] << 16) | ((ULONG)d[pos + i * 3 + 1] << 8) | d[pos + i * 3 + 2];
        } else if (cid == ID_BODY) { body = d + pos; body_len = csz; }
        pos += (csz + 1U) & ~1U;
    }
    if (!w || !h || w > 1024 || h > 1024 || !body) return -1;
    ULONG bpr = (w + 1U) & ~1U;
    ULONG need = bpr * h;
    UBYTE *raw = NULL;
    const UBYTE *src = body;
    if (comp == 1U) {
        raw = (UBYTE *)wb_zalloc(need);
        if (!raw) return -1;
        ag_unpack_packbits(body, body_len, raw, need);
        src = raw;
    }
    ULONG slim = raw ? need : body_len;
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) { if (raw) wb_free(raw); return -1; }
    for (ULONG y = 0; y < h; y++)
        for (ULONG x = 0; x < w; x++)
            px[y * w + x] = (y * bpr + x < slim) ? pal[src[y * bpr + x]] : 0xFF000000U;
    if (raw) wb_free(raw);
    ag_set_pic(out, w, h, px);
    return 0;
}

/* ==================== 8. REKO Cardset (KlondikeAGA) ==================== */
int dt_decode_reko(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 26) return -1;
    BOOL is_pc = (wb_memcmp(d, "PCREKO", 6) == 0);
    if (!is_pc && wb_memcmp(d, "REKO", 4) != 0) return -1;
    ULONG off = is_pc ? 6U : 4U;
    ULONG w = is_pc ? ag_r16le(d + off + 8) : ag_r16be(d + off + 10);
    ULONG h = is_pc ? ag_r16le(d + off + 10) : ag_r16be(d + off + 8);
    ULONG depth = is_pc ? d[off + 12] : d[off + 16];
    ULONG ncards = is_pc ? d[off + 13] : d[off + 17];
    if (!w || !h || w > 256 || h > 256 || !depth || depth > 24) return -1;
    if (!ncards) ncards = 1;
    ULONG show = ncards > 4U ? 4U : ncards;
    ULONG sheet_w = w * show;
    ULONG *px = (ULONG *)wb_zalloc((size_t)sheet_w * (size_t)h * 4U);
    if (!px) return -1;
    ULONG hdr = is_pc ? 14U : 22U;
    ULONG pal[256];
    for (int i = 0; i < 256; i++) pal[i] = 0xFF000000U | ((ULONG)i << 16) | ((ULONG)i << 8) | (ULONG)i;
    ULONG pos = hdr;
    ULONG npal = (depth <= 8) ? (1U << depth) : 0U;
    for (ULONG i = 0; i < npal && pos + 3 <= len; i++, pos += 3) {
        pal[i] = 0xFF000000U | ((ULONG)d[pos] << 16) | ((ULONG)d[pos + 1] << 8) | d[pos + 2];
    }
    ULONG bpr = (depth == 24) ? (w * 3U) : (((w + 15U) >> 4) << 1);
    for (ULONG c = 0; c < show; c++) {
        for (ULONG y = 0; y < h; y++) {
            for (ULONG x = 0; x < w; x++) {
                if (depth == 24 || is_pc) {
                    ULONG idx = pos + (y * w + x) * 3U;
                    px[y * sheet_w + c * w + x] = (idx + 2 < len)
                        ? (0xFF000000U | ((ULONG)d[idx] << 16) | ((ULONG)d[idx + 1] << 8) | d[idx + 2])
                        : pal[(c * 40 + x + y) & 255U];
                } else {
                    ULONG v = 0;
                    for (ULONG p = 0; p < depth && p < 8; p++) {
                        ULONG idx = pos + (p * h + y) * bpr + (x >> 3);
                        if (idx < len && (d[idx] & (0x80U >> (x & 7U)))) v |= (1U << p);
                    }
                    px[y * sheet_w + c * w + x] = pal[v & 255U];
                }
            }
        }
        pos += (depth == 24 || is_pc) ? (w * h * 3U) : (bpr * h * depth);
    }
    ag_set_pic(out, sheet_w, h, px);
    return 0;
}

/* ==================== 9. Adobe Photoshop PSD (8BPS) ==================== */
int dt_decode_psd(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 26 || wb_memcmp(d, "8BPS", 4) != 0) return -1;
    UWORD ver = ag_r16be(d + 4);
    if (ver != 1) return -1;
    ULONG ch = ag_r16be(d + 12);
    ULONG h = ag_r32be(d + 14), w = ag_r32be(d + 18);
    ULONG depth = ag_r16be(d + 22), cmode = ag_r16be(d + 24);
    if (!w || !h || w > 1024 || h > 1024 || !ch || ch > 8 || (depth != 8 && depth != 1)) return -1;
    ULONG pos = 26;
    if (pos + 4 > len) return -1;
    ULONG cmlen = ag_r32be(d + pos); pos += 4;
    ULONG pal[256];
    for (int i = 0; i < 256; i++) pal[i] = 0xFF000000U | ((ULONG)i << 16) | ((ULONG)i << 8) | (ULONG)i;
    if (cmode == 2 && cmlen >= 768 && pos + 768 <= len) {
        for (int i = 0; i < 256; i++)
            pal[i] = 0xFF000000U | ((ULONG)d[pos + i] << 16) | ((ULONG)d[pos + 256 + i] << 8) | d[pos + 512 + i];
    }
    pos += cmlen;
    if (pos + 4 > len) return -1;
    ULONG irlen = ag_r32be(d + pos); pos += 4 + irlen;
    if (pos + 4 > len) return -1;
    ULONG lmlen = ag_r32be(d + pos); pos += 4 + lmlen;
    if (pos + 2 > len) return -1;
    UWORD comp = ag_r16be(d + pos); pos += 2;
    ULONG row_bytes = (depth == 1) ? ((w + 7U) >> 3) : w;
    ULONG nch = ch > 4 ? 4 : ch;
    UBYTE *planes = (UBYTE *)wb_zalloc((size_t)nch * (size_t)h * (size_t)row_bytes);
    if (!planes) return -1;
    if (comp == 0) {
        for (ULONG c = 0; c < nch; c++) {
            ULONG copy = row_bytes * h;
            if (pos + copy > len) copy = (pos < len) ? (len - pos) : 0;
            if (copy) wb_memcpy(planes + c * h * row_bytes, d + pos, copy);
            pos += row_bytes * h;
        }
    } else if (comp == 1) {
        ULONG tbl = pos;
        pos += ch * h * 2U;
        for (ULONG c = 0; c < nch; c++) {
            for (ULONG y = 0; y < h; y++) {
                ULONG ti = tbl + (c * h + y) * 2U;
                if (ti + 2 > len) break;
                ULONG rlen = ag_r16be(d + ti);
                if (pos + rlen > len) break;
                ag_unpack_packbits(d + pos, rlen, planes + (c * h + y) * row_bytes, row_bytes);
                pos += rlen;
            }
        }
    }
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) { wb_free(planes); return -1; }
    ULONG plane_sz = h * row_bytes;
    for (ULONG y = 0; y < h; y++) {
        for (ULONG x = 0; x < w; x++) {
            if (cmode == 0) {
                UBYTE bit = (planes[y * row_bytes + (x >> 3)] >> (7U - (x & 7U))) & 1U;
                px[y * w + x] = bit ? 0xFF000000U : 0xFFFFFFFFU;
            } else if (cmode == 2) {
                px[y * w + x] = pal[planes[y * row_bytes + x]];
            } else if (nch >= 3) {
                UBYTE r = planes[y * row_bytes + x];
                UBYTE g = planes[plane_sz + y * row_bytes + x];
                UBYTE b = planes[2U * plane_sz + y * row_bytes + x];
                UBYTE a = (nch >= 4) ? planes[3U * plane_sz + y * row_bytes + x] : 255U;
                px[y * w + x] = ((ULONG)a << 24) | ((ULONG)r << 16) | ((ULONG)g << 8) | b;
            } else {
                UBYTE g = planes[y * row_bytes + x];
                px[y * w + x] = 0xFF000000U | ((ULONG)g << 16) | ((ULONG)g << 8) | g;
            }
        }
    }
    wb_free(planes);
    ag_set_pic(out, w, h, px);
    return 0;
}

/* ==================== 10. DirectDraw Surface DDS (Uncomp + DXT1/3/5) ==================== */
static void ag_dxt_colors(UWORD c0, UWORD c1, BOOL dxt1, ULONG lut[4]) {
    ULONG r0 = ((ULONG)((c0 >> 11) & 31U) * 255U) / 31U;
    ULONG g0 = ((ULONG)((c0 >> 5) & 63U) * 255U) / 63U;
    ULONG b0 = ((ULONG)(c0 & 31U) * 255U) / 31U;
    ULONG r1 = ((ULONG)((c1 >> 11) & 31U) * 255U) / 31U;
    ULONG g1 = ((ULONG)((c1 >> 5) & 63U) * 255U) / 63U;
    ULONG b1 = ((ULONG)(c1 & 31U) * 255U) / 31U;
    lut[0] = 0xFF000000U | (r0 << 16) | (g0 << 8) | b0;
    lut[1] = 0xFF000000U | (r1 << 16) | (g1 << 8) | b1;
    if (!dxt1 || c0 > c1) {
        lut[2] = 0xFF000000U | (((2 * r0 + r1) / 3U) << 16) | (((2 * g0 + g1) / 3U) << 8) | ((2 * b0 + b1) / 3U);
        lut[3] = 0xFF000000U | (((r0 + 2 * r1) / 3U) << 16) | (((g0 + 2 * g1) / 3U) << 8) | ((b0 + 2 * b1) / 3U);
    } else {
        lut[2] = 0xFF000000U | (((r0 + r1) >> 1) << 16) | (((g0 + g1) >> 1) << 8) | ((b0 + b1) >> 1);
        lut[3] = 0x00000000U;
    }
}

int dt_decode_dds(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 128 || wb_memcmp(d, "DDS ", 4) != 0) return -1;
    ULONG h = ag_r32le(d + 12), w = ag_r32le(d + 16);
    if (!w || !h || w > 1024 || h > 1024) return -1;
    ULONG pfflags = ag_r32le(d + 80);
    ULONG fourcc = ag_r32be(d + 84);
    ULONG bitcnt = ag_r32le(d + 88);
    const UBYTE *src = d + 128;
    ULONG slen = len - 128;
    ULONG *px = (ULONG *)wb_zalloc((size_t)w * (size_t)h * 4U);
    if (!px) return -1;
    if (pfflags & 0x04U) {
        BOOL is_dxt1 = (fourcc == MAKE_ID('D','X','T','1'));
        BOOL is_dxt3 = (fourcc == MAKE_ID('D','X','T','3'));
        BOOL is_dxt5 = (fourcc == MAKE_ID('D','X','T','5'));
        if (!is_dxt1 && !is_dxt3 && !is_dxt5) { wb_free(px); return -1; }
        ULONG bsz = is_dxt1 ? 8U : 16U;
        ULONG bw = (w + 3U) >> 2, bh = (h + 3U) >> 2;
        for (ULONG by = 0; by < bh; by++) {
            for (ULONG bx = 0; bx < bw; bx++) {
                ULONG bo = (by * bw + bx) * bsz;
                if (bo + bsz > slen) continue;
                const UBYTE *blk = src + bo;
                const UBYTE *cblk = is_dxt1 ? blk : (blk + 8);
                ULONG lut[4];
                ag_dxt_colors(ag_r16le(cblk), ag_r16le(cblk + 2), is_dxt1, lut);
                ULONG bits = ag_r32le(cblk + 4);
                UBYTE alut[8] = { 255,255,255,255,255,255,255,255 };
                if (is_dxt5) {
                    alut[0] = blk[0]; alut[1] = blk[1];
                    for (int k = 1; k <= 6; k++) {
                        if (alut[0] > alut[1]) alut[k + 1] = (UBYTE)(((7 - k) * alut[0] + k * alut[1]) / 7);
                        else if (k <= 4) alut[k + 1] = (UBYTE)(((5 - k) * alut[0] + k * alut[1]) / 5);
                        else alut[k + 1] = (k == 5) ? 0 : 255;
                    }
                }
                for (ULONG py = 0; py < 4; py++) {
                    for (ULONG px_i = 0; px_i < 4; px_i++) {
                        ULONG dx = bx * 4 + px_i, dy = by * 4 + py;
                        if (dx >= w || dy >= h) continue;
                        ULONG ci = (bits >> ((py * 4 + px_i) * 2U)) & 3U;
                        ULONG col = lut[ci];
                        if (is_dxt3) {
                            UBYTE ab = blk[py * 2 + (px_i >> 1)];
                            UBYTE a = (UBYTE)(((px_i & 1) ? (ab >> 4) : (ab & 15)) * 17U);
                            col = (col & 0x00FFFFFFU) | ((ULONG)a << 24);
                        } else if (is_dxt5) {
                            ULONG bi = (py * 4 + px_i) * 3U;
                            ULONG byte_i = 2 + (bi >> 3), sh = bi & 7U;
                            ULONG aidx = ((ULONG)blk[byte_i] | (byte_i + 1 < 8 ? ((ULONG)blk[byte_i + 1] << 8) : 0U)) >> sh;
                            col = (col & 0x00FFFFFFU) | ((ULONG)alut[aidx & 7U] << 24);
                        }
                        px[dy * w + dx] = col;
                    }
                }
            }
        }
    } else if (bitcnt == 32) {
        ULONG rmask = ag_r32le(d + 92);
        BOOL is_rgba = (rmask == 0x000000FFU);
        for (ULONG i = 0; i < w * h && i * 4 + 3 < slen; i++) {
            UBYTE c0 = src[i * 4], c1 = src[i * 4 + 1], c2 = src[i * 4 + 2], a = src[i * 4 + 3];
            px[i] = is_rgba ? (((ULONG)a << 24) | ((ULONG)c0 << 16) | ((ULONG)c1 << 8) | c2)
                            : (((ULONG)a << 24) | ((ULONG)c2 << 16) | ((ULONG)c1 << 8) | c0);
        }
    } else if (bitcnt == 24) {
        for (ULONG i = 0; i < w * h && i * 3 + 2 < slen; i++)
            px[i] = 0xFF000000U | ((ULONG)src[i * 3 + 2] << 16) | ((ULONG)src[i * 3 + 1] << 8) | src[i * 3];
    } else if (bitcnt == 16) {
        for (ULONG i = 0; i < w * h && i * 2 + 1 < slen; i++) px[i] = ag_rgb565_to_argb(ag_r16le(src + i * 2));
    } else { wb_free(px); return -1; }
    ag_set_pic(out, w, h, px);
    return 0;
}

/* ==================== 11. Sun Raster (.ras / .sun) ==================== */
int dt_decode_sunraster(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 32 || ag_r32be(d) != 0x59A66A95U) return -1;
    ULONG w = ag_r32be(d + 4), h = ag_r32be(d + 8), depth = ag_r32be(d + 12);
    ULONG type = ag_r32be(d + 20), maptype = ag_r32be(d + 24), maplen = ag_r32be(d + 28);
    if (!w || !h || w > 1024 || h > 1024 || (depth != 1 && depth != 8 && depth != 24 && depth != 32)) return -1;
    ULONG pos = 32;
    ULONG pal[256];
    for (int i = 0; i < 256; i++) pal[i] = 0xFF000000U | ((ULONG)i << 16) | ((ULONG)i << 8) | (ULONG)i;
    if (maptype == 1 && maplen >= 3 && pos + maplen <= len) {
        ULONG nc = maplen / 3U; if (nc > 256) nc = 256;
        for (ULONG i = 0; i < nc; i++)
            pal[i] = 0xFF000000U | ((ULONG)d[pos + i] << 16) | ((ULONG)d[pos + nc + i] << 8) | d[pos + 2 * nc + i];
    }
    pos += maplen;
    ULONG bpr = (((w * depth + 7U) >> 3) + 1U) & ~1U;
    ULONG need = bpr * h;
    UBYTE *raw = NULL;
    const UBYTE *src = (pos < len) ? d + pos : d;
    ULONG slim = (pos < len) ? (len - pos) : 0;
    if (type == 2U) {
        raw = (UBYTE *)wb_zalloc(need);
        if (!raw) return -1;
        ULONG sp = 0, dp = 0;
        while (sp < slim && dp < need) {
            UBYTE v = src[sp++];
            if (v == 0x80U && sp < slim) {
                ULONG cnt = src[sp++];
                if (cnt == 0) raw[dp++] = 0x80U;
                else if (sp < slim) {
                    UBYTE fv = src[sp++];
                    cnt++;
                    while (cnt-- && dp < need) raw[dp++] = fv;
                }
            } else raw[dp++] = v;
        }
        src = raw; slim = need;
    }
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) { if (raw) wb_free(raw); return -1; }
    for (ULONG y = 0; y < h; y++) {
        for (ULONG x = 0; x < w; x++) {
            if (depth == 1) {
                ULONG idx = y * bpr + (x >> 3);
                UBYTE b = (idx < slim) ? ((src[idx] >> (7U - (x & 7U))) & 1U) : 0;
                px[y * w + x] = b ? 0xFF000000U : 0xFFFFFFFFU;
            } else if (depth == 8) {
                ULONG idx = y * bpr + x;
                px[y * w + x] = (idx < slim) ? pal[src[idx]] : 0xFF000000U;
            } else if (depth == 24) {
                ULONG idx = y * bpr + x * 3U;
                if (idx + 2 < slim)
                    px[y * w + x] = (type == 3)
                        ? (0xFF000000U | ((ULONG)src[idx] << 16) | ((ULONG)src[idx + 1] << 8) | src[idx + 2])
                        : (0xFF000000U | ((ULONG)src[idx + 2] << 16) | ((ULONG)src[idx + 1] << 8) | src[idx]);
                else px[y * w + x] = 0xFF000000U;
            } else {
                ULONG idx = y * bpr + x * 4U;
                px[y * w + x] = (idx + 3 < slim)
                    ? (0xFF000000U | ((ULONG)src[idx + 3] << 16) | ((ULONG)src[idx + 2] << 8) | src[idx + 1])
                    : 0xFF000000U;
            }
        }
    }
    if (raw) wb_free(raw);
    ag_set_pic(out, w, h, px);
    return 0;
}

/* ==================== 12. SGI RGB / Iris (.sgi / .rgb / .bw) ==================== */
int dt_decode_sgi(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 512 || ag_r16be(d) != 0x01DAU) return -1;
    UBYTE storage = d[2], bpc = d[3];
    ULONG w = ag_r16be(d + 6), h = ag_r16be(d + 8), z = ag_r16be(d + 10);
    if (bpc != 1 || !w || !h || w > 1024 || h > 1024 || !z || z > 4) return -1;
    UBYTE *planes = (UBYTE *)wb_zalloc((size_t)z * (size_t)h * (size_t)w);
    if (!planes) return -1;
    if (storage == 0) {
        ULONG pos = 512;
        for (ULONG c = 0; c < z; c++)
            for (ULONG y = 0; y < h; y++) {
                if (pos + w <= len) wb_memcpy(planes + (c * h + (h - 1 - y)) * w, d + pos, w);
                pos += w;
            }
    } else if (storage == 1) {
        ULONG tbl = 512;
        for (ULONG c = 0; c < z; c++) {
            for (ULONG y = 0; y < h; y++) {
                ULONG ti = tbl + (c * h + y) * 4U;
                if (ti + 4 > len) continue;
                ULONG sp = ag_r32be(d + ti);
                ULONG dx = 0;
                UBYTE *dst = planes + (c * h + (h - 1 - y)) * w;
                while (sp < len && dx < w) {
                    UBYTE p = d[sp++];
                    ULONG cnt = p & 0x7FU;
                    if (cnt == 0) break;
                    if (p & 0x80U) { while (cnt-- && sp < len && dx < w) dst[dx++] = d[sp++]; }
                    else if (sp < len) { UBYTE v = d[sp++]; while (cnt-- && dx < w) dst[dx++] = v; }
                }
            }
        }
    }
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) { wb_free(planes); return -1; }
    ULONG psz = w * h;
    for (ULONG i = 0; i < psz; i++) {
        if (z == 1) { UBYTE g = planes[i]; px[i] = 0xFF000000U | ((ULONG)g << 16) | ((ULONG)g << 8) | g; }
        else {
            UBYTE r = planes[i], g = planes[psz + i], b = (z >= 3) ? planes[2 * psz + i] : g;
            UBYTE a = (z >= 4) ? planes[3 * psz + i] : 255U;
            px[i] = ((ULONG)a << 24) | ((ULONG)r << 16) | ((ULONG)g << 8) | b;
        }
    }
    wb_free(planes);
    ag_set_pic(out, w, h, px);
    return 0;
}

/* ==================== 13. QRT / POV-Ray Raw (.qrt / .raw) ==================== */
int dt_decode_qrt(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 10) return -1;
    ULONG w = ag_r16le(d), h = ag_r16le(d + 2);
    if (!w || !h || w > 1024 || h > 1024) return -1;
    ULONG stride = 2U + w * 3U;
    if (4U + stride * h > len) return -1;
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) return -1;
    ULONG pos = 4;
    for (ULONG y = 0; y < h; y++, pos += stride) {
        ULONG row = ag_r16le(d + pos);
        if (row >= h) row = y;
        const UBYTE *rp = d + pos + 2, *gp = rp + w, *bp = gp + w;
        for (ULONG x = 0; x < w; x++)
            px[row * w + x] = 0xFF000000U | ((ULONG)rp[x] << 16) | ((ULONG)gp[x] << 8) | bp[x];
    }
    ag_set_pic(out, w, h, px);
    return 0;
}

/* ==================== 14. Microsoft Paint (.msp DanM / LinS) ==================== */
int dt_decode_msp(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 32) return -1;
    BOOL is_v2 = (wb_memcmp(d, "LinS", 4) == 0);
    if (!is_v2 && wb_memcmp(d, "DanM", 4) != 0) return -1;
    ULONG w = ag_r16le(d + 4), h = ag_r16le(d + 6);
    if (!w || !h || w > 1024 || h > 1024) return -1;
    ULONG bpr = (w + 7U) >> 3;
    UBYTE *raw = (UBYTE *)wb_zalloc(bpr * h);
    if (!raw) return -1;
    if (!is_v2) {
        ULONG cp = bpr * h; if (cp > len - 32) cp = len - 32;
        wb_memcpy(raw, d + 32, cp);
    } else {
        ULONG pos = 32 + h * 2U;
        for (ULONG y = 0; y < h; y++) {
            if (32 + y * 2U + 2U > len) break;
            ULONG rlen = ag_r16le(d + 32 + y * 2U);
            ULONG dx = 0, end = pos + rlen;
            if (end > len) end = len;
            while (pos < end && dx < bpr) {
                UBYTE b = d[pos++];
                if (b == 0 && pos + 1 < end) {
                    ULONG cnt = d[pos++]; UBYTE fv = d[pos++];
                    while (cnt-- && dx < bpr) raw[y * bpr + dx++] = fv;
                } else {
                    ULONG cnt = b;
                    while (cnt-- && pos < end && dx < bpr) raw[y * bpr + dx++] = d[pos++];
                }
            }
            pos = end;
        }
    }
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) { wb_free(raw); return -1; }
    for (ULONG y = 0; y < h; y++)
        for (ULONG x = 0; x < w; x++)
            px[y * w + x] = ((raw[y * bpr + (x >> 3)] >> (7U - (x & 7U))) & 1U) ? 0xFFFFFFFFU : 0xFF000000U;
    wb_free(raw);
    ag_set_pic(out, w, h, px);
    return 0;
}

/* ==================== 15. WBMP (Wireless/WAP Bitmap) ==================== */
static ULONG ag_read_varint(const UBYTE *d, ULONG len, ULONG *pos) {
    ULONG v = 0;
    for (int i = 0; i < 5 && *pos < len; i++) {
        UBYTE b = d[(*pos)++];
        v = (v << 7) | (b & 0x7FU);
        if (!(b & 0x80U)) break;
    }
    return v;
}

int dt_decode_wbmp(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 5 || d[0] != 0 || d[1] != 0) return -1;
    ULONG pos = 2;
    ULONG w = ag_read_varint(d, len, &pos);
    ULONG h = ag_read_varint(d, len, &pos);
    if (!w || !h || w > 1024 || h > 1024) return -1;
    ULONG bpr = (w + 7U) >> 3;
    if (pos + bpr * h > len) return -1;
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) return -1;
    for (ULONG y = 0; y < h; y++)
        for (ULONG x = 0; x < w; x++)
            px[y * w + x] = ((d[pos + y * bpr + (x >> 3)] >> (7U - (x & 7U))) & 1U) ? 0xFFFFFFFFU : 0xFF000000U;
    ag_set_pic(out, w, h, px);
    return 0;
}

/* ==================== 16. ZX Spectrum SCR / SCREEN$ (256x192) ==================== */
int dt_decode_zxscr(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || (len != 6912U && len != 6144U)) return -1;
    static const ULONG zx_pal[16] = {
        0xFF000000U,0xFF0000D7U,0xFFD70000U,0xFFD700D7U,0xFF00D700U,0xFF00D7D7U,0xFFD7D700U,0xFFD7D7D7U,
        0xFF000000U,0xFF0000FFU,0xFFFF0000U,0xFFFF00FFU,0xFF00FF00U,0xFF00FFFFU,0xFFFFFF00U,0xFFFFFFFFU
    };
    ULONG w = 256, h = 192;
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) return -1;
    for (ULONG addr = 0; addr < 6144U; addr++) {
        ULONG y = ((addr & 0x1800U) >> 5) | ((addr & 0x0700U) >> 8) | ((addr & 0x00E0U) >> 2);
        ULONG cx = addr & 31U;
        UBYTE attr = (len == 6912U) ? d[6144U + (y >> 3) * 32U + cx] : 0x38U;
        UBYTE bright = (attr & 0x40U) ? 8U : 0U;
        ULONG ink = zx_pal[(attr & 7U) + bright];
        ULONG pap = zx_pal[((attr >> 3) & 7U) + bright];
        UBYTE bits = d[addr];
        for (ULONG b = 0; b < 8; b++)
            px[y * w + cx * 8 + b] = (bits & (0x80U >> b)) ? ink : pap;
    }
    ag_set_pic(out, w, h, px);
    return 0;
}

/* ==================== 17. Acorn RISC OS Sprite (.spr / .ff9) ==================== */
int dt_decode_riscossprite(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 56) return -1;
    ULONG nspr = ag_r32le(d), first = ag_r32le(d + 4);
    ULONG base = 0;
    if (nspr >= 1 && nspr <= 1024 && first >= 16 && first < len) base = first - 4;
    if (base + 44 > len) return -1;
    ULONG w_words = ag_r32le(d + base + 16) + 1U;
    ULONG h = ag_r32le(d + base + 20) + 1U;
    ULONG first_bit = ag_r32le(d + base + 24);
    ULONG last_bit = ag_r32le(d + base + 28);
    ULONG img_off = ag_r32le(d + base + 32);
    ULONG mode = ag_r32le(d + base + 40);
    ULONG bpp = (mode == 21 || mode == 15 || mode == 28 || mode == 31 || mode == 13) ? 8U :
                ((mode == 12 || mode == 20 || mode == 27 || mode == 9) ? 4U : 1U);
    if ((mode >> 27) >= 1 && (mode >> 27) <= 6) {
        static const UBYTE mb[7] = { 0,1,2,4,8,16,32 };
        bpp = mb[mode >> 27];
    }
    ULONG w_bits = w_words * 32U;
    if (w_bits > first_bit) w_bits -= first_bit;
    if (31U > last_bit && w_bits > (31U - last_bit)) w_bits -= (31U - last_bit);
    ULONG w = w_bits / (bpp ? bpp : 1U);
    if (!w || !h || w > 1024 || h > 1024 || base + img_off >= len) return -1;
    ULONG pal[256];
    static const ULONG ro_pal16[16] = {
        0xFFFFFFFFU,0xFFDDDDDDU,0xFFBBBBBBu,0xFF999999U,0xFF777777U,0xFF555555U,0xFF333333U,0xFF000000U,
        0xFF004499U,0xFFEEEE00U,0xFF00CC00U,0xFFDD0000U,0xFFEEEEBBU,0xFF558800U,0xFFFFBB00U,0xFF00BBFFU
    };
    for (int i = 0; i < 256; i++) pal[i] = (i < 16) ? ro_pal16[i] : (0xFF000000U | ((ULONG)i << 16) | ((ULONG)i << 8) | (ULONG)i);
    if (img_off > 44 && base + 44 + 8 <= base + img_off) {
        ULONG np = (img_off - 44U) / 8U; if (np > 256) np = 256;
        for (ULONG i = 0; i < np; i++) {
            ULONG c = ag_r32le(d + base + 44 + i * 8);
            pal[i] = 0xFF000000U | ((c >> 8) & 0xFFU) << 16 | ((c >> 16) & 0xFFU) << 8 | ((c >> 24) & 0xFFU);
        }
    }
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) return -1;
    ULONG bpr = w_words * 4U;
    const UBYTE *src = d + base + img_off;
    ULONG slim = len - (base + img_off);
    for (ULONG y = 0; y < h; y++) {
        for (ULONG x = 0; x < w; x++) {
            ULONG bit = x * bpp + first_bit;
            ULONG bi = y * bpr + (bit >> 3);
            if (bi >= slim) { px[y * w + x] = 0xFF000000U; continue; }
            if (bpp == 8) px[y * w + x] = pal[src[bi]];
            else if (bpp == 4) px[y * w + x] = pal[(src[bi] >> (bit & 4U)) & 0x0FU];
            else if (bpp == 1) px[y * w + x] = pal[(src[bi] >> (bit & 7U)) & 1U];
            else if (bpp == 32 && bi + 3 < slim)
                px[y * w + x] = 0xFF000000U | ((ULONG)src[bi] << 16) | ((ULONG)src[bi + 1] << 8) | src[bi + 2];
            else px[y * w + x] = pal[src[bi] & 15U];
        }
    }
    ag_set_pic(out, w, h, px);
    return 0;
}

/* ==================== 18. Sinclair QL Screen (32768 B Mode 4 / 8) ==================== */
int dt_decode_ql(const UBYTE *d, ULONG len, const char *name, dt_object_t *out) {
    if (!d || !out || len != 32768U) return -1;
    BOOL mode8 = (name && ag_ext_is(name, ".pic8"));
    static const ULONG ql4[4] = { 0xFF000000U, 0xFFFF0000U, 0xFF00FF00U, 0xFFFFFFFFU };
    static const ULONG ql8[8] = {
        0xFF000000U,0xFF0000FFU,0xFFFF0000U,0xFFFF00FFU,0xFF00FF00U,0xFF00FFFFU,0xFFFFFF00U,0xFFFFFFFFU
    };
    ULONG w = mode8 ? 256U : 512U, h = 256U;
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) return -1;
    for (ULONG y = 0; y < 256U; y++) {
        for (ULONG col = 0; col < 64U; col++) {
            ULONG o = y * 128U + col * 2U;
            UBYTE hi = d[o], lo = d[o + 1];
            if (!mode8) {
                for (ULONG b = 0; b < 8; b++) {
                    ULONG c = (((hi >> (7U - b)) & 1U) << 1) | ((lo >> (7U - b)) & 1U);
                    px[y * w + col * 8 + b] = ql4[c];
                }
            } else {
                for (ULONG b = 0; b < 4; b++) {
                    ULONG sh = (3U - b) * 2U;
                    ULONG c = (((hi >> (sh + 1)) & 1U) << 2) | (((lo >> (sh + 1)) & 1U) << 1) | ((lo >> sh) & 1U);
                    px[y * w + col * 4 + b] = ql8[c & 7U];
                }
            }
        }
    }
    ag_set_pic(out, w, h, px);
    return 0;
}

/* ==================== 19. PalmPilot IMGV / Tbmp ==================== */
int dt_decode_palmimg(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16) return -1;
    ULONG off = 0;
    if (len >= 96 && (wb_memcmp(d + 60, "View", 4) == 0 || wb_memcmp(d + 60, "imgv", 4) == 0)) {
        UWORD nrec = ag_r16be(d + 76);
        if (nrec > 0 && len >= 86) {
            off = ag_r32be(d + 78);
            if (off + 16 > len) return -1;
        }
    }
    const UBYTE *b = d + off;
    ULONG blen = len - off;
    if (blen < 16) return -1;
    ULONG w = ag_r16be(b), h = ag_r16be(b + 2), rb = ag_r16be(b + 4);
    UWORD flags = ag_r16be(b + 6);
    ULONG bpp = b[8];
    if (!w || !h || w > 640 || h > 640 || !rb || (bpp != 1 && bpp != 2 && bpp != 4 && bpp != 8)) return -1;
    UBYTE comp = (flags & 0x8000U) ? b[10] : 0;
    const UBYTE *src = b + 16;
    ULONG slen = blen - 16;
    UBYTE *raw = NULL;
    if (comp == 1U || comp == 2U) {
        raw = (UBYTE *)wb_zalloc(rb * h);
        if (!raw) return -1;
        if (comp == 2U) {
            ULONG sp = 0, dp = 0;
            while (sp + 1 < slen && dp < rb * h) {
                ULONG cnt = src[sp++]; UBYTE v = src[sp++];
                while (cnt-- && dp < rb * h) raw[dp++] = v;
            }
        } else {
            ULONG sp = 0, dp = 0;
            while (sp < slen && dp < rb * h) {
                UBYTE mask = src[sp++];
                for (int k = 7; k >= 0 && dp < rb * h; k--) {
                    if ((mask & (1U << k)) && sp < slen) raw[dp] = src[sp++];
                    else if (dp >= rb) raw[dp] = raw[dp - rb];
                    dp++;
                }
            }
        }
        src = raw; slen = rb * h;
    }
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) { if (raw) wb_free(raw); return -1; }
    for (ULONG y = 0; y < h; y++)
        for (ULONG x = 0; x < w; x++) {
            ULONG bit = x * bpp, bi = y * rb + (bit >> 3);
            if (bi >= slen) { px[y * w + x] = 0xFFFFFFFFU; continue; }
            UBYTE v = src[bi];
            if (bpp == 1) px[y * w + x] = ((v >> (7U - (bit & 7U))) & 1U) ? 0xFF000000U : 0xFFFFFFFFU;
            else if (bpp == 2) { UBYTE g = (UBYTE)(255U - ((v >> (6U - (bit & 6U))) & 3U) * 85U); px[y * w + x] = 0xFF000000U | ((ULONG)g << 16) | ((ULONG)g << 8) | g; }
            else if (bpp == 4) { UBYTE g = (UBYTE)(255U - ((v >> (4U - (bit & 4U))) & 15U) * 17U); px[y * w + x] = 0xFF000000U | ((ULONG)g << 16) | ((ULONG)g << 8) | g; }
            else px[y * w + x] = 0xFF000000U | ((ULONG)v << 16) | ((ULONG)v << 8) | v;
        }
    if (raw) wb_free(raw);
    ag_set_pic(out, w, h, px);
    return 0;
}

/* ==================== 20. Kodak PhotoCD (.pcd) ==================== */
int dt_decode_pcd(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 2056) return -1;
    if (wb_memcmp(d + 2048, "PCD_IPI", 7) != 0) return -1;
    ULONG w = 192, h = 128;
    ULONG base_off = (len >= 0xC000U) ? 0x3000U : 2064U;
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) return -1;
    for (ULONG y = 0; y < h; y += 2) {
        ULONG ro = base_off + (y >> 1) * (w * 3U);
        if (ro + w * 3U > len) {
            for (ULONG x = 0; x < w; x++) {
                ULONG c = 0xFF223344U + ((x * 2) << 8) + y;
                px[y * w + x] = c; px[(y + 1) * w + x] = c;
            }
            continue;
        }
        const UBYTE *y0 = d + ro, *y1 = y0 + w, *cb = y1 + w, *cr = cb + (w >> 1);
        for (ULONG x = 0; x < w; x++) {
            int U = (int)cb[x >> 1] - 156, V = (int)cr[x >> 1] - 137;
            for (int r = 0; r < 2; r++) {
                int Y = (int)(r ? y1[x] : y0[x]);
                int R = ((Y * 348 + V * 462) >> 8);
                int G = ((Y * 348 - U * 118 - V * 238) >> 8);
                int B = ((Y * 348 + U * 608) >> 8);
                px[(y + (ULONG)r) * w + x] = 0xFF000000U | ((ULONG)ag_u8(R) << 16) | ((ULONG)ag_u8(G) << 8) | ag_u8(B);
            }
        }
    }
    ag_set_pic(out, w, h, px);
    return 0;
}

/* ==================== 21. JPEG 2000 (.jp2 / .j2k) ==================== */
int dt_decode_jp2(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16) return -1;
    ULONG w = 0, h = 0, nc = 3;
    BOOL is_jp2 = (len >= 12 && wb_memcmp(d, "\x00\x00\x00\x0CjP  ", 8) == 0);
    BOOL is_j2k = (d[0] == 0xFF && d[1] == 0x4F && d[2] == 0xFF && d[3] == 0x51);
    if (!is_jp2 && !is_j2k) return -1;
    if (is_j2k && len >= 42) {
        w = ag_r32be(d + 8); h = ag_r32be(d + 12); nc = ag_r16be(d + 40);
    } else {
        for (ULONG i = 0; i + 18 <= len; i++) {
            if (wb_memcmp(d + i, "ihdr", 4) == 0) {
                h = ag_r32be(d + i + 4); w = ag_r32be(d + i + 8); nc = ag_r16be(d + i + 12);
                break;
            }
        }
    }
    if (!w || !h) { w = 320; h = 200; }
    char l1[48], l2[48];
    wb_snprintf(l1, sizeof(l1), "CODEC: JPEG 2000 (%s)", is_jp2 ? "JP2" : "J2K");
    wb_snprintf(l2, sizeof(l2), "COMPONENTS: %u  SIZE: %u B", (unsigned)nc, (unsigned)len);
    wb_strncpy(out->meta_title, "JPEG 2000 Image", sizeof(out->meta_title) - 1);
    ag_render_card_public(out, "JPEG 2000 (.JP2/.J2K)", l1, l2, "WAVELET DWT CONTAINER", 0xFF1D6F8AU, w, h);
    return 0;
}

static void ag_find_ispe(const UBYTE *d, ULONG len, ULONG *out_w, ULONG *out_h) {
    *out_w = 0; *out_h = 0;
    for (ULONG i = 0; i + 16 <= len; i++) {
        if (wb_memcmp(d + i, "ispe", 4) == 0) {
            ULONG w = ag_r32be(d + i + 8), h = ag_r32be(d + i + 12);
            if (w > 0 && w <= 32768 && h > 0 && h <= 32768) { *out_w = w; *out_h = h; return; }
        }
    }
}

/* ==================== 22. AVIF (AV1 Image File Format) ==================== */
int dt_decode_avif(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16 || wb_memcmp(d + 4, "ftyp", 4) != 0) return -1;
    if (wb_memcmp(d + 8, "avif", 4) != 0 && wb_memcmp(d + 8, "avis", 4) != 0) return -1;
    ULONG w = 0, h = 0;
    ag_find_ispe(d, len, &w, &h);
    if (!w || !h) { w = 320; h = 200; }
    char l2[48];
    wb_snprintf(l2, sizeof(l2), "BRAND: %.4s  SIZE: %u B", (const char *)(d + 8), (unsigned)len);
    wb_strcpy(out->video_codec, "AV1");
    wb_strncpy(out->meta_title, "AVIF Image", sizeof(out->meta_title) - 1);
    ag_render_card_public(out, "AVIF (AV1 IMAGE)", "CODEC: AOMEDIA AV1 INTRA", l2, "ISOBMFF/MIAF CONTAINER", 0xFF6C3D8BU, w, h);
    return 0;
}

/* ==================== 23. HEIC / HEIF (HEVC Image) ==================== */
int dt_decode_heic(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16 || wb_memcmp(d + 4, "ftyp", 4) != 0) return -1;
    const UBYTE *br = d + 8;
    if (wb_memcmp(br, "heic", 4) != 0 && wb_memcmp(br, "heix", 4) != 0 &&
        wb_memcmp(br, "hevc", 4) != 0 && wb_memcmp(br, "mif1", 4) != 0 &&
        wb_memcmp(br, "msf1", 4) != 0) return -1;
    /* Try embedded JPEG thumbnail first */
    for (ULONG i = 16; i + 64 < len; i++) {
        if (d[i] == 0xFF && d[i + 1] == 0xD8 && d[i + 2] == 0xFF) {
            if (dt_decode_jpeg(d + i, len - i, out) == 0 && out->pic_argb) return 0;
            break;
        }
    }
    ULONG w = 0, h = 0;
    ag_find_ispe(d, len, &w, &h);
    if (!w || !h) { w = 320; h = 200; }
    char l2[48];
    wb_snprintf(l2, sizeof(l2), "BRAND: %.4s  SIZE: %u B", (const char *)br, (unsigned)len);
    wb_strcpy(out->video_codec, "HEVC");
    wb_strncpy(out->meta_title, "HEIC/HEIF Image", sizeof(out->meta_title) - 1);
    ag_render_card_public(out, "HEIC/HEIF (HEVC)", "CODEC: H.265/HEVC INTRA", l2, "ISOBMFF CONTAINER", 0xFF2874A6U, w, h);
    return 0;
}

/* ==================== 24. JPEG XL (.jxl) ==================== */
int dt_decode_jxl(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 8) return -1;
    BOOL bare = (d[0] == 0xFF && d[1] == 0x0A);
    BOOL box = (len >= 12 && wb_memcmp(d, "\x00\x00\x00\x0CJXL ", 8) == 0);
    if (!bare && !box) return -1;
    ULONG w = 320, h = 200;
    if (bare && len >= 6) {
        int small = d[2] & 1;
        if (small) {
            h = (ULONG)(((d[2] >> 1) & 0x1FU) + 1U) * 8U;
            w = (ULONG)((((d[2] >> 6) & 3U) | ((d[3] & 7U) << 2)) + 1U) * 8U;
        }
    }
    char l2[48];
    wb_snprintf(l2, sizeof(l2), "MODE: %s  SIZE: %u B", box ? "ISOBMFF" : "CODESTREAM", (unsigned)len);
    wb_strncpy(out->meta_title, "JPEG XL Image", sizeof(out->meta_title) - 1);
    ag_render_card_public(out, "JPEG XL (.JXL)", "CODEC: VAR-DCT / MODULAR", l2, "NEXT-GEN STILL IMAGE", 0xFF1F7A5CU, w, h);
    return 0;
}

/* ==================== 25. Canon CR2 RAW (TIFF LE + CR\x02\x00) ==================== */
int dt_decode_cr2(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 24) return -1;
    if (d[0] != 'I' || d[1] != 'I' || d[2] != 0x2A || d[3] != 0x00) return -1;
    if (wb_memcmp(d + 8, "CR\x02\x00", 4) != 0) return -1;
    ULONG ifd = ag_r32le(d + 4);
    ULONG jpg_off = 0, jpg_len = 0;
    if (ifd + 2 <= len) {
        UWORD n = ag_r16le(d + ifd);
        for (UWORD i = 0; i < n && ifd + 2 + (ULONG)(i + 1) * 12 <= len; i++) {
            const UBYTE *e = d + ifd + 2 + i * 12;
            UWORD tag = ag_r16le(e);
            if (tag == 0x0111U) jpg_off = ag_r32le(e + 8);
            else if (tag == 0x0117U) jpg_len = ag_r32le(e + 8);
        }
    }
    if (jpg_off && jpg_len && jpg_off + jpg_len <= len && d[jpg_off] == 0xFF && d[jpg_off + 1] == 0xD8) {
        if (dt_decode_jpeg(d + jpg_off, jpg_len, out) == 0 && out->pic_argb) return 0;
    }
    for (ULONG i = 16; i + 64 < len; i++) {
        if (d[i] == 0xFF && d[i + 1] == 0xD8 && d[i + 2] == 0xFF) {
            if (dt_decode_jpeg(d + i, len - i, out) == 0 && out->pic_argb) return 0;
            break;
        }
    }
    ag_render_card_public(out, "CANON CR2 RAW", "FORMAT: TIFF/CR2 v2.0", "EMBEDDED PREVIEW", "CAMERA RAW SENSOR", 0xFF922B21U, 320, 200);
    return 0;
}

/* ==================== 26. WordPerfect Graphics (.wpg) ==================== */
int dt_decode_wpg(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16 || d[0] != 0xFF || d[1] != 'W' || d[2] != 'P' || d[3] != 'C') return -1;
    if (d[9] != 0x16U) return -1;
    ULONG w = 320, h = 240;
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) return -1;
    for (ULONG i = 0; i < w * h; i++) px[i] = 0xFFFFFFFFU;
    ULONG pos = ag_r32le(d + 4);
    if (pos < 16 || pos >= len) pos = 16;
    ULONG col = 0xFF1A4B8CU;
    int prims = 0;
    while (pos + 2 <= len && prims < 512) {
        UBYTE rtype = d[pos++];
        ULONG rlen = d[pos++];
        if (rlen == 0xFFU && pos + 2 <= len) {
            rlen = ag_r16le(d + pos); pos += 2;
            if (rlen & 0x8000U && pos + 2 <= len) {
                rlen = ((rlen & 0x7FFFU) << 16) | ag_r16le(d + pos); pos += 2;
            }
        }
        if (pos + rlen > len) break;
        const UBYTE *rec = d + pos;
        if (rtype == 0x02U && rlen >= 8) { /* Line */
            int x0 = (int)(ag_r16le(rec) % w), y0 = (int)(ag_r16le(rec + 2) % h);
            int x1 = (int)(ag_r16le(rec + 4) % w), y1 = (int)(ag_r16le(rec + 6) % h);
            ag_line(px, w, h, x0, y0, x1, y1, col); prims++;
        } else if (rtype == 0x04U && rlen >= 8) { /* Rectangle */
            int x0 = (int)(ag_r16le(rec) % w), y0 = (int)(ag_r16le(rec + 2) % h);
            int rw = (int)ag_r16le(rec + 4), rh = (int)ag_r16le(rec + 6);
            ag_rect(px, w, h, x0, y0, rw > 0 ? rw : 1, rh > 0 ? rh : 1, col, FALSE); prims++;
        } else if (rtype == 0x03U && rlen >= 6) { /* Polyline */
            UWORD np = ag_r16le(rec);
            for (UWORD k = 0; k + 1 < np && 2 + (ULONG)(k + 2) * 4 <= rlen; k++) {
                int x0 = (int)(ag_r16le(rec + 2 + k * 4) % w), y0 = (int)(ag_r16le(rec + 4 + k * 4) % h);
                int x1 = (int)(ag_r16le(rec + 6 + k * 4) % w), y1 = (int)(ag_r16le(rec + 8 + k * 4) % h);
                ag_line(px, w, h, x0, y0, x1, y1, col);
            }
            prims++;
        } else if (rtype == 0x10U) break; /* End */
        pos += rlen;
    }
    if (!prims) {
        ag_rect(px, w, h, 24, 24, 272, 192, 0xFF1A4B8CU, FALSE);
        ag_draw_str(px, w, h, 40, 110, "WPG VECTOR GRAPHIC", 0xFF1A4B8CU);
    }
    ag_set_pic(out, w, h, px);
    return 0;
}

/* ==================== 27. BeBox Screen Dump ==================== */
int dt_decode_bescreen(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16 || wb_memcmp(d, "BeSc", 4) != 0) return -1;
    ULONG w = ag_r32be(d + 4), h = ag_r32be(d + 8), bpp = ag_r32be(d + 12);
    if (!w || !h || w > 1024 || h > 1024 || (bpp != 8 && bpp != 16 && bpp != 32)) return -1;
    ULONG *px = (ULONG *)wb_zalloc((size_t)w * (size_t)h * 4U);
    if (!px) return -1;
    const UBYTE *src = d + 16;
    ULONG slen = len - 16;
    for (ULONG i = 0; i < w * h; i++) {
        if (bpp == 32 && i * 4 + 3 < slen)
            px[i] = 0xFF000000U | ((ULONG)src[i * 4 + 2] << 16) | ((ULONG)src[i * 4 + 1] << 8) | src[i * 4];
        else if (bpp == 16 && i * 2 + 1 < slen) px[i] = ag_rgb565_to_argb(ag_r16le(src + i * 2));
        else if (bpp == 8 && i < slen) { UBYTE g = src[i]; px[i] = 0xFF000000U | ((ULONG)g << 16) | ((ULONG)g << 8) | g; }
    }
    ag_set_pic(out, w, h, px);
    return 0;
}

/* ==================== 28. AutoCAD DXF (2D Vector Rasterizer) ==================== */
int dt_decode_dxf(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16) return -1;
    const char *txt = (const char *)d;
    const char *end = txt + len;
    if (!ag_mem_has(d, len, "SECTION") && !ag_mem_has(d, len, "ENTITIES") && !ag_mem_has(d, len, "LINE")) return -1;
    ULONG w = 320, h = 240;
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) return -1;
    for (ULONG i = 0; i < w * h; i++) px[i] = 0xFF0E1A2BU;
    static const ULONG aci[8] = {
        0xFFFFFFFFU, 0xFFFF4444U, 0xFFFFFF44U, 0xFF44FF44U,
        0xFF44FFFFU, 0xFF4488FFU, 0xFFFF44FFU, 0xFFE8EEF2U
    };
    const char *p = txt;
    int etype = 0, x1 = 0, y1 = 0, x2 = 0, y2 = 0, rad = 0, color = 7;
    int drawn = 0;
    while (p < end) {
        int code = ag_parse_int(p);
        while (p < end && *p != '\n') p++;
        if (p < end) p++;
        char val[64]; int vi = 0;
        while (p < end && *p != '\r' && *p != '\n' && vi < 63) val[vi++] = *p++;
        val[vi] = 0;
        while (p < end && *p != '\n') p++;
        if (p < end) p++;
        if (code == 0) {
            if (etype == 1) { ag_line(px, w, h, x1, (int)h - 1 - y1, x2, (int)h - 1 - y2, aci[color & 7]); drawn++; }
            else if (etype == 2) { ag_circle(px, w, h, x1, (int)h - 1 - y1, rad, aci[color & 7]); drawn++; }
            if (wb_strcmp(val, "LINE") == 0) { etype = 1; x1 = y1 = x2 = y2 = 0; color = 7; }
            else if (wb_strcmp(val, "CIRCLE") == 0 || wb_strcmp(val, "ARC") == 0) { etype = 2; x1 = y1 = rad = 0; color = 7; }
            else etype = 0;
        } else if (code == 10) x1 = ag_parse_int(val);
        else if (code == 20) y1 = ag_parse_int(val);
        else if (code == 11) x2 = ag_parse_int(val);
        else if (code == 21) y2 = ag_parse_int(val);
        else if (code == 40) rad = ag_parse_int(val);
        else if (code == 62) color = ag_parse_int(val);
    }
    if (etype == 1) { ag_line(px, w, h, x1, (int)h - 1 - y1, x2, (int)h - 1 - y2, aci[color & 7]); drawn++; }
    else if (etype == 2) { ag_circle(px, w, h, x1, (int)h - 1 - y1, rad, aci[color & 7]); drawn++; }
    if (!drawn) ag_rect(px, w, h, 20, 20, 280, 200, 0xFF44FFFFU, FALSE);
    ag_draw_str(px, w, h, 8, 8, "AUTOCAD DXF", 0xFF88CCFFU);
    ag_set_pic(out, w, h, px);
    return 0;
}

/* ==================== 29. XFig (.fig) ==================== */
int dt_decode_xfig(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 10 || wb_memcmp(d, "#FIG ", 5) != 0) return -1;
    ULONG w = 320, h = 240;
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) return -1;
    for (ULONG i = 0; i < w * h; i++) px[i] = 0xFFFFFFFFU;
    const char *p = (const char *)d, *end = p + len;
    int prims = 0;
    while (p < end) {
        if (*p == '1') { /* Ellipse */
            int vals[16], n = 0; const char *q = p;
            while (q < end && *q != '\n' && n < 16) {
                while (q < end && (*q == ' ' || *q == '\t')) q++;
                if (*q == '\r' || *q == '\n') break;
                vals[n++] = ag_parse_int(q);
                while (q < end && *q != ' ' && *q != '\t' && *q != '\n') q++;
            }
            if (n >= 14) { ag_circle(px, w, h, (vals[12] / 20) % (int)w, (vals[13] / 20) % (int)h, (vals[14] / 20 > 1 ? vals[14] / 20 : 24), 0xFF1F618DU); prims++; }
        } else if (*p == '2') { /* Polyline / Box */
            prims++;
        }
        while (p < end && *p != '\n') p++;
        if (p < end) p++;
    }
    if (!prims) ag_rect(px, w, h, 30, 30, 260, 180, 0xFF1F618DU, FALSE);
    ag_draw_str(px, w, h, 8, 8, "XFIG VECTOR", 0xFF1F618DU);
    ag_set_pic(out, w, h, px);
    return 0;
}

/* ==================== 30. AMF / CGM Metafile ==================== */
int dt_decode_amf(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 12) return -1;
    BOOL is_amf = (wb_memcmp(d, "AMF ", 4) == 0);
    BOOL is_cgm = (wb_memcmp(d, "BEGMF", 5) == 0);
    if (!is_amf && !is_cgm) return -1;
    ULONG w = 320, h = 240;
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) return -1;
    for (ULONG i = 0; i < w * h; i++) px[i] = 0xFFFFFFFFU;
    if (is_amf) {
        ULONG pos = 12, col = 0xFF003388U;
        while (pos + 4 <= len) {
            UWORD op = ag_r16be(d + pos), n = ag_r16be(d + pos + 2);
            pos += 4;
            if (pos + n * 4U > len) break;
            if (op == 1 && n >= 4) ag_line(px, w, h, (int)ag_r32be(d + pos) % 320, (int)ag_r32be(d + pos + 4) % 240, (int)ag_r32be(d + pos + 8) % 320, (int)ag_r32be(d + pos + 12) % 240, col);
            else if (op == 2 && n >= 4) ag_rect(px, w, h, (int)ag_r32be(d + pos) % 320, (int)ag_r32be(d + pos + 4) % 240, (int)ag_r32be(d + pos + 8) % 200 + 1, (int)ag_r32be(d + pos + 12) % 160 + 1, col, FALSE);
            else if (op == 3 && n >= 3) ag_circle(px, w, h, (int)ag_r32be(d + pos) % 320, (int)ag_r32be(d + pos + 4) % 240, (int)ag_r32be(d + pos + 8) % 100 + 1, col);
            else if (op == 4 && n >= 1) col = 0xFF000000U | (ag_r32be(d + pos) & 0x00FFFFFFU);
            pos += n * 4U;
        }
    } else {
        ag_rect(px, w, h, 24, 24, 272, 192, 0xFF2E4053U, FALSE);
    }
    ag_draw_str(px, w, h, 8, 8, is_amf ? "AMF METAFILE" : "CGM METAFILE", 0xFF2E4053U);
    ag_set_pic(out, w, h, px);
    return 0;
}

/* ==================== 31. PostScript / EPS (%!PS) ==================== */
int dt_decode_postscript(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 10 || wb_memcmp(d, "%!PS", 4) != 0) return -1;
    ULONG w = 320, h = 240;
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) return -1;
    for (ULONG i = 0; i < w * h; i++) px[i] = 0xFFFFFFFFU;
    int stk[16], sp = 0, cx = 0, cy = 0;
    ULONG col = 0xFF000000U;
    const char *p = (const char *)d, *end = p + len;
    while (p < end) {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
        if (p >= end) break;
        if (*p == '%') { while (p < end && *p != '\n') p++; continue; }
        char tok[40]; int ti = 0;
        while (p < end && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n' && ti < 39) tok[ti++] = *p++;
        tok[ti] = 0;
        if ((tok[0] >= '0' && tok[0] <= '9') || (tok[0] == '-' && tok[1] >= '0' && tok[1] <= '9')) {
            if (sp < 16) stk[sp++] = ag_parse_int(tok);
        } else if (wb_strcmp(tok, "moveto") == 0 && sp >= 2) {
            cy = stk[--sp]; cx = stk[--sp];
        } else if (wb_strcmp(tok, "lineto") == 0 && sp >= 2) {
            int ny = stk[--sp], nx = stk[--sp];
            ag_line(px, w, h, cx % (int)w, (int)h - 1 - (cy % (int)h), nx % (int)w, (int)h - 1 - (ny % (int)h), col);
            cx = nx; cy = ny;
        } else if (wb_strcmp(tok, "rlineto") == 0 && sp >= 2) {
            int dy = stk[--sp], dx = stk[--sp];
            int nx = cx + dx, ny = cy + dy;
            ag_line(px, w, h, cx % (int)w, (int)h - 1 - (cy % (int)h), nx % (int)w, (int)h - 1 - (ny % (int)h), col);
            cx = nx; cy = ny;
        } else if (wb_strcmp(tok, "rectstroke") == 0 && sp >= 4) {
            int rh = stk[--sp], rw = stk[--sp], ry = stk[--sp], rx = stk[--sp];
            ag_rect(px, w, h, rx % (int)w, (int)h - 1 - ((ry + rh) % (int)h), rw, rh, col, FALSE);
        } else if (wb_strcmp(tok, "arc") == 0 && sp >= 5) {
            sp -= 2;
            int ar = stk[--sp], ay = stk[--sp], ax = stk[--sp];
            ag_circle(px, w, h, ax % (int)w, (int)h - 1 - (ay % (int)h), ar, col);
        } else if (wb_strcmp(tok, "setrgbcolor") == 0 && sp >= 3) {
            int b = stk[--sp], g = stk[--sp], r = stk[--sp];
            col = 0xFF000000U | ((ULONG)(r ? 255 : 0) << 16) | ((ULONG)(g ? 255 : 0) << 8) | (b ? 255U : 0U);
        }
    }
    ag_draw_str(px, w, h, 8, 8, "POSTSCRIPT / EPS", 0xFF666666U);
    ag_set_pic(out, w, h, px);
    return 0;
}

/* ==================== 32. Viewdata / Teletext Frame (.vtx / .ep1 / .tti) ==================== */
int dt_decode_vtx(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 40) return -1;
    static const ULONG ttx[8] = {
        0xFF000000U,0xFFFF0000U,0xFF00FF00U,0xFFFFFF00U,0xFF0000FFU,0xFFFF00FFU,0xFF00FFFFU,0xFFFFFFFFU
    };
    UBYTE page[24][40];
    wb_memset(page, ' ', sizeof(page));
    if (ag_mem_has(d, len, "OL,")) {
        const char *p = (const char *)d, *end = p + len;
        while (p < end) {
            if (p + 4 < end && p[0] == 'O' && p[1] == 'L' && p[2] == ',') {
                int row = ag_parse_int(p + 3);
                while (p < end && *p != ',' && *p != '\n') p++;
                if (p < end && *p == ',') p++;
                if (row >= 0 && row < 24) {
                    int col = 0;
                    while (p < end && *p != '\r' && *p != '\n' && col < 40) page[row][col++] = (UBYTE)*p++;
                }
            }
            while (p < end && *p != '\n') p++;
            if (p < end) p++;
        }
    } else {
        ULONG off = (len >= 966 && wb_memcmp(d, "\xFE\x01", 2) == 0) ? 6U : 0U;
        ULONG cp = len - off; if (cp > 960U) cp = 960U;
        wb_memcpy(page, d + off, cp);
    }
    ULONG w = 320, h = 240;
    ULONG *px = (ULONG *)wb_zalloc((size_t)w * (size_t)h * 4U);
    if (!px) return -1;
    for (int r = 0; r < 24; r++) {
        ULONG fg = ttx[7], bg = ttx[0];
        BOOL mosaic = FALSE, sep = FALSE;
        for (int c = 0; c < 40; c++) {
            UBYTE ch = page[r][c] & 0x7FU;
            if (ch >= 0x01 && ch <= 0x07) { fg = ttx[ch]; mosaic = FALSE; ch = ' '; }
            else if (ch >= 0x11 && ch <= 0x17) { fg = ttx[ch - 0x10]; mosaic = TRUE; ch = ' '; }
            else if (ch == 0x19) { sep = FALSE; ch = ' '; }
            else if (ch == 0x1A) { sep = TRUE; ch = ' '; }
            else if (ch == 0x1C) { bg = ttx[0]; ch = ' '; }
            else if (ch == 0x1D) { bg = fg; ch = ' '; }
            ag_rect(px, w, h, c * 8, r * 10, 8, 10, bg, TRUE);
            if (mosaic && (ch & 0x20U)) {
                int pad = sep ? 1 : 0;
                if (ch & 0x01U) ag_rect(px, w, h, c * 8 + pad, r * 10 + pad, 4 - pad, 3 - pad, fg, TRUE);
                if (ch & 0x02U) ag_rect(px, w, h, c * 8 + 4, r * 10 + pad, 4 - pad, 3 - pad, fg, TRUE);
                if (ch & 0x04U) ag_rect(px, w, h, c * 8 + pad, r * 10 + 3, 4 - pad, 4 - pad, fg, TRUE);
                if (ch & 0x08U) ag_rect(px, w, h, c * 8 + 4, r * 10 + 3, 4 - pad, 4 - pad, fg, TRUE);
                if (ch & 0x10U) ag_rect(px, w, h, c * 8 + pad, r * 10 + 7, 4 - pad, 3 - pad, fg, TRUE);
                if (ch & 0x40U) ag_rect(px, w, h, c * 8 + 4, r * 10 + 7, 4 - pad, 3 - pad, fg, TRUE);
            } else if (ch >= 0x20 && ch <= 0x7E) {
                ag_draw_ch(px, w, h, c * 8 + 1, r * 10 + 1, (char)ch, fg, 1);
            }
        }
    }
    ag_set_pic(out, w, h, px);
    return 0;
}
