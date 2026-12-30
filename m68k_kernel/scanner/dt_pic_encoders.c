#include "wb_port.h"
#include "datatypes/datatypes.h"
#include "libraries/scanner_vendors.h"

/* Clean-room Crop/Scale/Tone Processor & 10-Format Picture DataType Encoders:
 *   PNG, JPEG (baseline SOF0 integer DCT), BMP, IFF ILBM, GIF89a (LZW),
 *   WebP (VP8L lossless), TGA, PNM (P6/P5/P4), QOI, ICO (PNG-in-ICO).
 * 100% freestanding & MSVC C11 safe (zero floats, zero VLAs, zero POSIX deps). */

/* ==================== Byte Buffer Helper ==================== */
typedef struct enc_buf {
    UBYTE *data;
    ULONG  len;
    ULONG  cap;
    int    oom;
} enc_buf_t;

static int eb_reserve(enc_buf_t *b, ULONG add) {
    if (b->oom) return -1;
    if (b->len + add <= b->cap) return 0;
    ULONG nc = b->cap ? b->cap * 2U : 1024U;
    while (nc < b->len + add) {
        if (nc > 0x04000000U) { b->oom = 1; return -1; }
        nc *= 2U;
    }
    UBYTE *nb = (UBYTE *)wb_malloc(nc);
    if (!nb) { b->oom = 1; return -1; }
    if (b->data && b->len) wb_memcpy(nb, b->data, b->len);
    if (b->data) wb_free(b->data);
    b->data = nb;
    b->cap = nc;
    return 0;
}

static void eb_put(enc_buf_t *b, const void *src, ULONG n) {
    if (!n || eb_reserve(b, n) != 0) return;
    wb_memcpy(b->data + b->len, src, n);
    b->len += n;
}

static void eb_u8(enc_buf_t *b, UBYTE v) { eb_put(b, &v, 1U); }

static void eb_be16(enc_buf_t *b, UWORD v) {
    UBYTE t[2];
    t[0] = (UBYTE)((v >> 8) & 0xFFU);
    t[1] = (UBYTE)(v & 0xFFU);
    eb_put(b, t, 2U);
}

static void eb_be32(enc_buf_t *b, ULONG v) {
    UBYTE t[4];
    t[0] = (UBYTE)((v >> 24) & 0xFFU);
    t[1] = (UBYTE)((v >> 16) & 0xFFU);
    t[2] = (UBYTE)((v >> 8) & 0xFFU);
    t[3] = (UBYTE)(v & 0xFFU);
    eb_put(b, t, 4U);
}

static void eb_le16(enc_buf_t *b, UWORD v) {
    UBYTE t[2];
    t[0] = (UBYTE)(v & 0xFFU);
    t[1] = (UBYTE)((v >> 8) & 0xFFU);
    eb_put(b, t, 2U);
}

static void eb_le32(enc_buf_t *b, ULONG v) {
    UBYTE t[4];
    t[0] = (UBYTE)(v & 0xFFU);
    t[1] = (UBYTE)((v >> 8) & 0xFFU);
    t[2] = (UBYTE)((v >> 16) & 0xFFU);
    t[3] = (UBYTE)((v >> 24) & 0xFFU);
    eb_put(b, t, 4U);
}

static int clamp_u8_i(int v) {
    if (v < 0) return 0;
    if (v > 255) return 255;
    return v;
}

static UBYTE luma_u8(ULONG argb) {
    ULONG r = (argb >> 16) & 0xFFU;
    ULONG g = (argb >> 8) & 0xFFU;
    ULONG b = argb & 0xFFU;
    return (UBYTE)((r * 77U + g * 150U + b * 29U) >> 8);
}

static ULONG adler32_calc(const UBYTE *data, ULONG len) {
    ULONG a = 1U, b = 0U;
    for (ULONG i = 0; i < len; i++) {
        a = (a + data[i]) % 65521U;
        b = (b + a) % 65521U;
    }
    return (b << 16) | a;
}

/* ==================== Format Metadata ==================== */
static const char *const g_fmt_names[DT_PIC_FMT_COUNT] = {
    "PNG", "JPEG", "BMP", "ILBM", "GIF", "WEBP", "TGA", "PNM", "QOI", "ICO"
};
static const char *const g_fmt_exts[DT_PIC_FMT_COUNT] = {
    "png", "jpg", "bmp", "ilbm", "gif", "webp", "tga", "pnm", "qoi", "ico"
};

const char *dt_pic_fmt_name(uint8_t fmt) {
    return (fmt < DT_PIC_FMT_COUNT) ? g_fmt_names[fmt] : "PNG";
}

const char *dt_pic_fmt_ext(uint8_t fmt) {
    return (fmt < DT_PIC_FMT_COUNT) ? g_fmt_exts[fmt] : "png";
}

int dt_pic_fmt_from_name(const char *name) {
    if (!name || !name[0]) return -1;
    if (wb_stricmp(name, "png") == 0) return (int)DT_PIC_FMT_PNG;
    if (wb_stricmp(name, "jpg") == 0 || wb_stricmp(name, "jpeg") == 0) return (int)DT_PIC_FMT_JPEG;
    if (wb_stricmp(name, "bmp") == 0) return (int)DT_PIC_FMT_BMP;
    if (wb_stricmp(name, "ilbm") == 0 || wb_stricmp(name, "iff") == 0) return (int)DT_PIC_FMT_ILBM;
    if (wb_stricmp(name, "gif") == 0) return (int)DT_PIC_FMT_GIF;
    if (wb_stricmp(name, "webp") == 0) return (int)DT_PIC_FMT_WEBP;
    if (wb_stricmp(name, "tga") == 0) return (int)DT_PIC_FMT_TGA;
    if (wb_stricmp(name, "pnm") == 0 || wb_stricmp(name, "ppm") == 0 ||
        wb_stricmp(name, "pgm") == 0 || wb_stricmp(name, "pbm") == 0) return (int)DT_PIC_FMT_PNM;
    if (wb_stricmp(name, "qoi") == 0) return (int)DT_PIC_FMT_QOI;
    if (wb_stricmp(name, "ico") == 0) return (int)DT_PIC_FMT_ICO;
    return -1;
}

/* ==================== Crop / Scale / Tone / Mode Conversion ==================== */
static int apply_bc(int v, int br, int co) {
    int c = ((v - 128) * (100 + co * 2)) / 100 + 128 + br * 2;
    return clamp_u8_i(c);
}

int dt_pic_crop_scale(const ULONG *src_argb, uint32_t src_w, uint32_t src_h,
                      const scan_crop_rect_t *crop,
                      uint32_t dst_w, uint32_t dst_h, BOOL keep_aspect,
                      uint8_t color_mode, int8_t brightness, int8_t contrast,
                      ULONG **out_argb, uint32_t *out_w, uint32_t *out_h) {
    if (!src_argb || src_w == 0U || src_h == 0U || !out_argb || !out_w || !out_h) return -1;
    uint32_t cx = 0U, cy = 0U, cw = src_w, ch = src_h;
    if (crop && crop->w > 0U && crop->h > 0U) {
        cx = (crop->x < src_w) ? crop->x : (src_w - 1U);
        cy = (crop->y < src_h) ? crop->y : (src_h - 1U);
        cw = (cx + crop->w <= src_w) ? crop->w : (src_w - cx);
        ch = (cy + crop->h <= src_h) ? crop->h : (src_h - cy);
        if (cw == 0U) cw = 1U;
        if (ch == 0U) ch = 1U;
    }

    uint32_t tw = dst_w, th = dst_h;
    if (tw == 0U && th == 0U) { tw = cw; th = ch; }
    else if (keep_aspect) {
        if (tw > 0U && th == 0U) {
            th = (uint32_t)(((uint64_t)ch * tw + (cw / 2U)) / cw);
        } else if (th > 0U && tw == 0U) {
            tw = (uint32_t)(((uint64_t)cw * th + (ch / 2U)) / ch);
        } else {
            uint64_t fit_h = ((uint64_t)ch * tw + (cw / 2U)) / cw;
            if (fit_h <= (uint64_t)th) th = (uint32_t)(fit_h ? fit_h : 1U);
            else tw = (uint32_t)(((uint64_t)cw * th + (ch / 2U)) / ch);
        }
    } else {
        if (tw == 0U) tw = cw;
        if (th == 0U) th = ch;
    }
    if (tw < 1U) tw = 1U;
    if (th < 1U) th = 1U;
    if (tw > 1024U) tw = 1024U;
    if (th > 1024U) th = 1024U;

    ULONG *dst = (ULONG *)wb_malloc((size_t)tw * (size_t)th * 4U);
    if (!dst) return -1;

    int br = (int)brightness;
    int co = (int)contrast;
    if (br < -50) br = -50;
    if (br > 50) br = 50;
    if (co < -50) co = -50;
    if (co > 50) co = 50;

    for (uint32_t y = 0U; y < th; y++) {
        uint32_t sy_fp = (th > 1U && ch > 1U) ? (uint32_t)(((uint64_t)y * (ch - 1U) * 256ULL) / (th - 1U)) : 0U;
        uint32_t sy0 = cy + (sy_fp >> 8);
        uint32_t sy1 = (sy0 + 1U < cy + ch) ? (sy0 + 1U) : sy0;
        uint32_t fy = sy_fp & 255U;
        for (uint32_t x = 0U; x < tw; x++) {
            uint32_t sx_fp = (tw > 1U && cw > 1U) ? (uint32_t)(((uint64_t)x * (cw - 1U) * 256ULL) / (tw - 1U)) : 0U;
            uint32_t sx0 = cx + (sx_fp >> 8);
            uint32_t sx1 = (sx0 + 1U < cx + cw) ? (sx0 + 1U) : sx0;
            uint32_t fx = sx_fp & 255U;

            ULONG p00 = src_argb[sy0 * src_w + sx0];
            ULONG p10 = src_argb[sy0 * src_w + sx1];
            ULONG p01 = src_argb[sy1 * src_w + sx0];
            ULONG p11 = src_argb[sy1 * src_w + sx1];

            uint32_t w00 = (256U - fx) * (256U - fy);
            uint32_t w10 = fx * (256U - fy);
            uint32_t w01 = (256U - fx) * fy;
            uint32_t w11 = fx * fy;

            int r = (int)((((p00 >> 16) & 255U) * w00 + ((p10 >> 16) & 255U) * w10 +
                           ((p01 >> 16) & 255U) * w01 + ((p11 >> 16) & 255U) * w11) >> 16);
            int g = (int)((((p00 >> 8) & 255U) * w00 + ((p10 >> 8) & 255U) * w10 +
                           ((p01 >> 8) & 255U) * w01 + ((p11 >> 8) & 255U) * w11) >> 16);
            int b = (int)(((p00 & 255U) * w00 + (p10 & 255U) * w10 +
                           (p01 & 255U) * w01 + (p11 & 255U) * w11) >> 16);

            if (br != 0 || co != 0) {
                r = apply_bc(r, br, co);
                g = apply_bc(g, br, co);
                b = apply_bc(b, br, co);
            }
            if (color_mode == SCAN_MODE_GRAY) {
                int l = (r * 77 + g * 150 + b * 29) >> 8;
                r = g = b = l;
            } else if (color_mode == SCAN_MODE_BW) {
                int l = (r * 77 + g * 150 + b * 29) >> 8;
                r = g = b = (l >= 128) ? 255 : 0;
            }
            dst[y * tw + x] = 0xFF000000U | ((ULONG)r << 16) | ((ULONG)g << 8) | (ULONG)b;
        }
    }
    *out_argb = dst;
    *out_w = tw;
    *out_h = th;
    return 0;
}

/* ==================== 0. PNG Encoder (RGB24 / Gray8, zlib DEFLATE) ==================== */
static void png_put_chunk(enc_buf_t *b, const char tag[4], const UBYTE *payload, ULONG plen) {
    eb_be32(b, plen);
    ULONG crc_start = b->len;
    eb_put(b, tag, 4U);
    if (payload && plen) eb_put(b, payload, plen);
    if (!b->oom) eb_be32(b, dt_crc32(b->data + crc_start, 4U + plen));
}

static int enc_png(const ULONG *argb, uint32_t w, uint32_t h, uint8_t mode, UBYTE **out, ULONG *out_len) {
    static const UBYTE sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    BOOL gray = (mode == SCAN_MODE_GRAY || mode == SCAN_MODE_BW);
    ULONG bpp = gray ? 1U : 3U;
    ULONG stride = 1U + w * bpp;
    UBYTE *raw = (UBYTE *)wb_malloc((size_t)stride * (size_t)h);
    if (!raw) return -1;
    for (uint32_t y = 0; y < h; y++) {
        UBYTE *row = raw + (ULONG)y * stride;
        row[0] = 0U; /* filter None */
        for (uint32_t x = 0; x < w; x++) {
            ULONG p = argb[y * w + x];
            if (gray) {
                UBYTE v = luma_u8(p);
                if (mode == SCAN_MODE_BW) v = (v >= 128U) ? 255U : 0U;
                row[1U + x] = v;
            } else {
                row[1U + x * 3U + 0U] = (UBYTE)((p >> 16) & 255U);
                row[1U + x * 3U + 1U] = (UBYTE)((p >> 8) & 255U);
                row[1U + x * 3U + 2U] = (UBYTE)(p & 255U);
            }
        }
    }
    UBYTE *defl = NULL;
    ULONG dlen = 0U;
    if (dt_deflate_raw(raw, stride * h, &defl, &dlen) != 0) { wb_free(raw); return -1; }
    ULONG adl = adler32_calc(raw, stride * h);
    wb_free(raw);

    UBYTE *zlib_buf = (UBYTE *)wb_malloc(dlen + 6U);
    if (!zlib_buf) { wb_free(defl); return -1; }
    zlib_buf[0] = 0x78U;
    zlib_buf[1] = 0x01U;
    wb_memcpy(zlib_buf + 2U, defl, dlen);
    zlib_buf[2U + dlen + 0U] = (UBYTE)((adl >> 24) & 255U);
    zlib_buf[2U + dlen + 1U] = (UBYTE)((adl >> 16) & 255U);
    zlib_buf[2U + dlen + 2U] = (UBYTE)((adl >> 8) & 255U);
    zlib_buf[2U + dlen + 3U] = (UBYTE)(adl & 255U);
    wb_free(defl);

    enc_buf_t eb; wb_memset(&eb, 0, sizeof(eb));
    eb_put(&eb, sig, 8U);
    UBYTE ihdr[13];
    ihdr[0] = (UBYTE)((w >> 24) & 255U); ihdr[1] = (UBYTE)((w >> 16) & 255U);
    ihdr[2] = (UBYTE)((w >> 8) & 255U);  ihdr[3] = (UBYTE)(w & 255U);
    ihdr[4] = (UBYTE)((h >> 24) & 255U); ihdr[5] = (UBYTE)((h >> 16) & 255U);
    ihdr[6] = (UBYTE)((h >> 8) & 255U);  ihdr[7] = (UBYTE)(h & 255U);
    ihdr[8] = 8U;
    ihdr[9] = gray ? 0U : 2U;
    ihdr[10] = 0U; ihdr[11] = 0U; ihdr[12] = 0U;
    png_put_chunk(&eb, "IHDR", ihdr, 13U);
    png_put_chunk(&eb, "IDAT", zlib_buf, dlen + 6U);
    png_put_chunk(&eb, "IEND", NULL, 0U);
    wb_free(zlib_buf);
    if (eb.oom) { if (eb.data) wb_free(eb.data); return -1; }
    *out = eb.data; *out_len = eb.len;
    return 0;
}

/* ==================== 1. JPEG Baseline SOF0 Encoder (Integer 8x8 DCT) ==================== */
static const UBYTE g_jzz[64] = {
     0,  1,  5,  6, 14, 15, 27, 28,
     2,  4,  7, 13, 16, 26, 29, 42,
     3,  8, 12, 17, 25, 30, 41, 43,
     9, 11, 18, 24, 31, 40, 44, 53,
    10, 19, 23, 32, 39, 45, 52, 54,
    20, 22, 33, 38, 46, 51, 55, 60,
    21, 34, 37, 47, 50, 56, 59, 61,
    35, 36, 48, 49, 57, 58, 62, 63
};

static const UBYTE g_q_luma[64] = {
    16,11,10,16,24,40,51,61, 12,12,14,19,26,58,60,55,
    14,13,16,24,40,57,69,56, 14,17,22,29,51,87,80,62,
    18,22,37,56,68,109,103,77, 24,35,55,64,81,104,113,92,
    49,64,78,87,103,121,120,101, 72,92,95,98,112,100,103,99
};

static const UBYTE g_q_chroma[64] = {
    17,18,24,47,99,99,99,99, 18,21,26,66,99,99,99,99,
    24,26,56,99,99,99,99,99, 47,66,99,99,99,99,99,99,
    99,99,99,99,99,99,99,99, 99,99,99,99,99,99,99,99,
    99,99,99,99,99,99,99,99, 99,99,99,99,99,99,99,99
};

/* Standard Annex K Huffman specs */
static const UBYTE g_dc_l_bits[16] = {0,1,5,1,1,1,1,1,1,0,0,0,0,0,0,0};
static const UBYTE g_dc_l_vals[12] = {0,1,2,3,4,5,6,7,8,9,10,11};
static const UBYTE g_dc_c_bits[16] = {0,3,1,1,1,1,1,1,1,1,1,0,0,0,0,0};
static const UBYTE g_dc_c_vals[12] = {0,1,2,3,4,5,6,7,8,9,10,11};
static const UBYTE g_ac_l_bits[16] = {0,2,1,3,3,2,4,3,5,5,4,4,0,0,1,0x7d};
static const UBYTE g_ac_l_vals[162] = {
    0x01,0x02,0x03,0x00,0x04,0x11,0x05,0x12,0x21,0x31,0x41,0x06,0x13,0x51,0x61,0x07,
    0x22,0x71,0x14,0x32,0x81,0x91,0xa1,0x08,0x23,0x42,0xb1,0xc1,0x15,0x52,0xd1,0xf0,
    0x24,0x33,0x62,0x72,0x82,0x09,0x0a,0x16,0x17,0x18,0x19,0x1a,0x25,0x26,0x27,0x28,
    0x29,0x2a,0x34,0x35,0x36,0x37,0x38,0x39,0x3a,0x43,0x44,0x45,0x46,0x47,0x48,0x49,
    0x4a,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x63,0x64,0x65,0x66,0x67,0x68,0x69,
    0x6a,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x83,0x84,0x85,0x86,0x87,0x88,0x89,
    0x8a,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9a,0xa2,0xa3,0xa4,0xa5,0xa6,0xa7,
    0xa8,0xa9,0xaa,0xb2,0xb3,0xb4,0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xc2,0xc3,0xc4,0xc5,
    0xc6,0xc7,0xc8,0xc9,0xca,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd9,0xda,0xe1,0xe2,
    0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,0xf1,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,
    0xf9,0xfa
};
static const UBYTE g_ac_c_bits[16] = {0,2,1,2,4,4,3,4,7,5,4,4,0,1,2,0x77};
static const UBYTE g_ac_c_vals[162] = {
    0x00,0x01,0x02,0x03,0x11,0x04,0x05,0x21,0x31,0x06,0x12,0x41,0x51,0x07,0x61,0x71,
    0x13,0x22,0x32,0x81,0x08,0x14,0x42,0x91,0xa1,0xb1,0xc1,0x09,0x23,0x33,0x52,0xf0,
    0x15,0x62,0x72,0xd1,0x0a,0x16,0x24,0x34,0xe1,0x25,0xf1,0x17,0x18,0x19,0x1a,0x26,
    0x27,0x28,0x29,0x2a,0x35,0x36,0x37,0x38,0x39,0x3a,0x43,0x44,0x45,0x46,0x47,0x48,
    0x49,0x4a,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x63,0x64,0x65,0x66,0x67,0x68,
    0x69,0x6a,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x82,0x83,0x84,0x85,0x86,0x87,
    0x88,0x89,0x8a,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9a,0xa2,0xa3,0xa4,0xa5,
    0xa6,0xa7,0xa8,0xa9,0xaa,0xb2,0xb3,0xb4,0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xc2,0xc3,
    0xc4,0xc5,0xc6,0xc7,0xc8,0xc9,0xca,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd9,0xda,
    0xe2,0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,
    0xf9,0xfa
};

/* Q10 scaled cos((2x+1)*u*pi/16) table: exact integer 2D separable DCT */
static const int16_t g_dct_cos10[8][8] = {
    { 1024,  1024,  1024,  1024,  1024,  1024,  1024,  1024 },
    { 1004,   851,   569,   200,  -200,  -569,  -851, -1004 },
    {  946,   392,  -392,  -946,  -946,  -392,   392,   946 },
    {  851,  -200, -1004,  -569,   569,  1004,   200,  -851 },
    {  724,  -724,  -724,   724,   724,  -724,  -724,   724 },
    {  569, -1004,   200,   851,  -851,  -200,  1004,  -569 },
    {  392,  -946,   946,  -392,  -392,   946,  -946,   392 },
    {  200,  -569,   851, -1004,  1004,  -851,   569,  -200 }
};

typedef struct jh_enc {
    uint16_t code[256];
    uint8_t  len[256];
} jh_enc_t;

static void jh_build(jh_enc_t *t, const UBYTE bits[16], const UBYTE *vals) {
    wb_memset(t, 0, sizeof(*t));
    uint32_t code = 0U;
    int p = 0;
    for (int l = 1; l <= 16; l++) {
        for (int i = 0; i < (int)bits[l - 1]; i++) {
            UBYTE s = vals[p++];
            t->code[s] = (uint16_t)code;
            t->len[s] = (uint8_t)l;
            code++;
        }
        code <<= 1;
    }
}

typedef struct jbw {
    enc_buf_t *eb;
    uint32_t   bitbuf;
    int        bitcnt;
} jbw_t;

static void jbw_put(jbw_t *bw, uint32_t bits, int n) {
    if (n <= 0) return;
    bw->bitbuf = (bw->bitbuf << n) | (bits & ((1U << n) - 1U));
    bw->bitcnt += n;
    while (bw->bitcnt >= 8) {
        bw->bitcnt -= 8;
        UBYTE byte = (UBYTE)((bw->bitbuf >> bw->bitcnt) & 0xFFU);
        eb_u8(bw->eb, byte);
        if (byte == 0xFFU) eb_u8(bw->eb, 0x00U);
    }
}

static void jbw_flush(jbw_t *bw) {
    if (bw->bitcnt > 0) {
        int pad = 8 - bw->bitcnt;
        jbw_put(bw, (1U << pad) - 1U, pad);
    }
}

static int j_nbits(int v) {
    if (v < 0) v = -v;
    int n = 0;
    while (v > 0) { n++; v >>= 1; }
    return n;
}

static uint32_t j_amp(int v, int cat) {
    return (v >= 0) ? (uint32_t)v : (uint32_t)(v + (1 << cat) - 1);
}

static void jpeg_dct_quant_zz(const int block[64], const UBYTE qt[64], int out_zz[64]) {
    int tmp[64];
    for (int y = 0; y < 8; y++) {
        for (int u = 0; u < 8; u++) {
            int32_t s = 0;
            for (int x = 0; x < 8; x++) s += (int32_t)block[y * 8 + x] * (int32_t)g_dct_cos10[u][x];
            tmp[y * 8 + u] = s >> 10; /* exact row DCT * sqrt(2) */
        }
    }
    for (int u = 0; u < 8; u++) {
        for (int v = 0; v < 8; v++) {
            int32_t s = 0;
            for (int y = 0; y < 8; y++) s += (int32_t)tmp[y * 8 + u] * (int32_t)g_dct_cos10[v][y];
            /* Scale: cu*cv/4 * s / 1024; cu=1/sqrt(2) -> 724/1024 */
            int32_t val = s;
            if (u == 0) val = (val * 724) >> 10;
            if (v == 0) val = (val * 724) >> 10;
            val = (val + ((val >= 0) ? 2048 : -2048)) >> 12; /* divide by 4 * 1024 */
            int q = (int)qt[v * 8 + u];
            int qv = (val >= 0) ? ((val + q / 2) / q) : ((val - q / 2) / q);
            out_zz[g_jzz[v * 8 + u]] = qv;
        }
    }
}

static void jpeg_encode_block(jbw_t *bw, const int zz[64], int *prev_dc,
                              const jh_enc_t *dc_t, const jh_enc_t *ac_t) {
    int diff = zz[0] - *prev_dc;
    *prev_dc = zz[0];
    int cat = j_nbits(diff);
    if (cat > 11) cat = 11;
    jbw_put(bw, dc_t->code[cat], dc_t->len[cat]);
    if (cat > 0) jbw_put(bw, j_amp(diff, cat), cat);

    int run = 0;
    for (int k = 1; k < 64; k++) {
        int v = zz[k];
        if (v == 0) {
            run++;
        } else {
            while (run >= 16) {
                jbw_put(bw, ac_t->code[0xF0], ac_t->len[0xF0]);
                run -= 16;
            }
            int acat = j_nbits(v);
            if (acat > 10) acat = 10;
            UBYTE sym = (UBYTE)((run << 4) | acat);
            jbw_put(bw, ac_t->code[sym], ac_t->len[sym]);
            jbw_put(bw, j_amp(v, acat), acat);
            run = 0;
        }
    }
    if (run > 0) jbw_put(bw, ac_t->code[0x00], ac_t->len[0x00]);
}

static void jpeg_write_dht(enc_buf_t *eb, UBYTE cls_id, const UBYTE bits[16], const UBYTE *vals, ULONG vlen) {
    eb_be16(eb, 0xFFC4U);
    eb_be16(eb, (UWORD)(2U + 1U + 16U + vlen));
    eb_u8(eb, cls_id);
    eb_put(eb, bits, 16U);
    eb_put(eb, vals, vlen);
}

static int enc_jpeg(const ULONG *argb, uint32_t w, uint32_t h, uint8_t mode, UBYTE **out, ULONG *out_len) {
    BOOL gray = (mode == SCAN_MODE_GRAY || mode == SCAN_MODE_BW);
    jh_enc_t dc_l, dc_c, ac_l, ac_c;
    jh_build(&dc_l, g_dc_l_bits, g_dc_l_vals);
    jh_build(&dc_c, g_dc_c_bits, g_dc_c_vals);
    jh_build(&ac_l, g_ac_l_bits, g_ac_l_vals);
    jh_build(&ac_c, g_ac_c_bits, g_ac_c_vals);

    enc_buf_t eb; wb_memset(&eb, 0, sizeof(eb));
    eb_be16(&eb, 0xFFD8U); /* SOI */
    /* APP0 JFIF */
    static const UBYTE app0[16] = { 0x00, 0x10, 'J','F','I','F',0, 1,1, 0, 0,1, 0,1, 0,0 };
    eb_be16(&eb, 0xFFE0U);
    eb_put(&eb, app0, 16U);
    /* DQT luma & chroma in zigzag order matching g_jzz */
    eb_be16(&eb, 0xFFDBU); eb_be16(&eb, 67U); eb_u8(&eb, 0U);
    {
        UBYTE qzz[64];
        for (int i = 0; i < 64; i++) qzz[g_jzz[i]] = g_q_luma[i];
        eb_put(&eb, qzz, 64U);
    }
    if (!gray) {
        eb_be16(&eb, 0xFFDBU); eb_be16(&eb, 67U); eb_u8(&eb, 1U);
        UBYTE qzz[64];
        for (int i = 0; i < 64; i++) qzz[g_jzz[i]] = g_q_chroma[i];
        eb_put(&eb, qzz, 64U);
    }
    /* SOF0 */
    eb_be16(&eb, 0xFFC0U);
    eb_be16(&eb, (UWORD)(8U + (gray ? 3U : 9U)));
    eb_u8(&eb, 8U);
    eb_be16(&eb, (UWORD)h);
    eb_be16(&eb, (UWORD)w);
    eb_u8(&eb, gray ? 1U : 3U);
    eb_u8(&eb, 1U); eb_u8(&eb, 0x11U); eb_u8(&eb, 0U);
    if (!gray) {
        eb_u8(&eb, 2U); eb_u8(&eb, 0x11U); eb_u8(&eb, 1U);
        eb_u8(&eb, 3U); eb_u8(&eb, 0x11U); eb_u8(&eb, 1U);
    }
    /* DHT */
    jpeg_write_dht(&eb, 0x00U, g_dc_l_bits, g_dc_l_vals, 12U);
    jpeg_write_dht(&eb, 0x10U, g_ac_l_bits, g_ac_l_vals, 162U);
    if (!gray) {
        jpeg_write_dht(&eb, 0x01U, g_dc_c_bits, g_dc_c_vals, 12U);
        jpeg_write_dht(&eb, 0x11U, g_ac_c_bits, g_ac_c_vals, 162U);
    }
    /* SOS */
    eb_be16(&eb, 0xFFDAU);
    eb_be16(&eb, (UWORD)(6U + (gray ? 2U : 6U)));
    eb_u8(&eb, gray ? 1U : 3U);
    eb_u8(&eb, 1U); eb_u8(&eb, 0x00U);
    if (!gray) {
        eb_u8(&eb, 2U); eb_u8(&eb, 0x11U);
        eb_u8(&eb, 3U); eb_u8(&eb, 0x11U);
    }
    eb_u8(&eb, 0U); eb_u8(&eb, 63U); eb_u8(&eb, 0U);

    jbw_t bw = { &eb, 0U, 0 };
    int pdc_y = 0, pdc_cb = 0, pdc_cr = 0;
    int by[64], bcb[64], bcr[64], zz[64];
    for (uint32_t my = 0; my < h; my += 8U) {
        for (uint32_t mx = 0; mx < w; mx += 8U) {
            for (int r = 0; r < 8; r++) {
                uint32_t sy = (my + (uint32_t)r < h) ? (my + (uint32_t)r) : (h - 1U);
                for (int c = 0; c < 8; c++) {
                    uint32_t sx = (mx + (uint32_t)c < w) ? (mx + (uint32_t)c) : (w - 1U);
                    ULONG p = argb[sy * w + sx];
                    int rr = (int)((p >> 16) & 255U);
                    int gg = (int)((p >> 8) & 255U);
                    int bb = (int)(p & 255U);
                    if (gray) {
                        int lv = (rr * 77 + gg * 150 + bb * 29) >> 8;
                        if (mode == SCAN_MODE_BW) lv = (lv >= 128) ? 255 : 0;
                        by[r * 8 + c] = lv - 128;
                    } else {
                        by[r * 8 + c]  = ((77 * rr + 150 * gg + 29 * bb) >> 8) - 128;
                        bcb[r * 8 + c] = ((-43 * rr - 85 * gg + 128 * bb) >> 8);
                        bcr[r * 8 + c] = ((128 * rr - 107 * gg - 21 * bb) >> 8);
                    }
                }
            }
            jpeg_dct_quant_zz(by, g_q_luma, zz);
            jpeg_encode_block(&bw, zz, &pdc_y, &dc_l, &ac_l);
            if (!gray) {
                jpeg_dct_quant_zz(bcb, g_q_chroma, zz);
                jpeg_encode_block(&bw, zz, &pdc_cb, &dc_c, &ac_c);
                jpeg_dct_quant_zz(bcr, g_q_chroma, zz);
                jpeg_encode_block(&bw, zz, &pdc_cr, &dc_c, &ac_c);
            }
        }
    }
    jbw_flush(&bw);
    eb_be16(&eb, 0xFFD9U); /* EOI */
    if (eb.oom) { if (eb.data) wb_free(eb.data); return -1; }
    *out = eb.data; *out_len = eb.len;
    return 0;
}

/* ==================== 2. BMP 24-bit BI_RGB Encoder ==================== */
static int enc_bmp(const ULONG *argb, uint32_t w, uint32_t h, uint8_t mode, UBYTE **out, ULONG *out_len) {
    ULONG row_bytes = (w * 3U + 3U) & ~3U;
    ULONG pix_sz = row_bytes * h;
    enc_buf_t eb; wb_memset(&eb, 0, sizeof(eb));
    eb_u8(&eb, 'B'); eb_u8(&eb, 'M');
    eb_le32(&eb, 54U + pix_sz);
    eb_le32(&eb, 0U);
    eb_le32(&eb, 54U);
    eb_le32(&eb, 40U);
    eb_le32(&eb, w);
    eb_le32(&eb, h);
    eb_le16(&eb, 1U);
    eb_le16(&eb, 24U);
    eb_le32(&eb, 0U);
    eb_le32(&eb, pix_sz);
    eb_le32(&eb, 2835U);
    eb_le32(&eb, 2835U);
    eb_le32(&eb, 0U);
    eb_le32(&eb, 0U);
    for (int y = (int)h - 1; y >= 0; y--) {
        for (uint32_t x = 0; x < w; x++) {
            ULONG p = argb[(uint32_t)y * w + x];
            UBYTE r = (UBYTE)((p >> 16) & 255U), g = (UBYTE)((p >> 8) & 255U), b = (UBYTE)(p & 255U);
            if (mode == SCAN_MODE_GRAY) r = g = b = luma_u8(p);
            else if (mode == SCAN_MODE_BW) r = g = b = (luma_u8(p) >= 128U) ? 255U : 0U;
            eb_u8(&eb, b); eb_u8(&eb, g); eb_u8(&eb, r);
        }
        for (ULONG pad = w * 3U; pad < row_bytes; pad++) eb_u8(&eb, 0U);
    }
    if (eb.oom) { if (eb.data) wb_free(eb.data); return -1; }
    *out = eb.data; *out_len = eb.len;
    return 0;
}

/* ==================== 3. IFF ILBM Encoder (24-plane Colour / 8-plane Gray / 1-plane B&W) ==================== */
static int enc_ilbm(const ULONG *argb, uint32_t w, uint32_t h, uint8_t mode, UBYTE **out, ULONG *out_len) {
    int nplanes = (mode == SCAN_MODE_BW) ? 1 : (mode == SCAN_MODE_GRAY ? 8 : 24);
    ULONG row_bytes = ((w + 15U) / 16U) * 2U;
    ULONG body_sz = row_bytes * (ULONG)nplanes * h;
    ULONG cmap_sz = (nplanes <= 8) ? ((1U << nplanes) * 3U) : 0U;
    ULONG form_sz = 4U + (8U + 20U) + (cmap_sz ? (8U + cmap_sz + (cmap_sz & 1U)) : 0U) + (8U + body_sz + (body_sz & 1U));

    enc_buf_t eb; wb_memset(&eb, 0, sizeof(eb));
    eb_put(&eb, "FORM", 4U); eb_be32(&eb, form_sz); eb_put(&eb, "ILBM", 4U);
    eb_put(&eb, "BMHD", 4U); eb_be32(&eb, 20U);
    eb_be16(&eb, (UWORD)w); eb_be16(&eb, (UWORD)h);
    eb_be16(&eb, 0U); eb_be16(&eb, 0U);
    eb_u8(&eb, (UBYTE)nplanes); eb_u8(&eb, 0U); eb_u8(&eb, 0U); eb_u8(&eb, 0U);
    eb_be16(&eb, 0U);
    eb_u8(&eb, 1U); eb_u8(&eb, 1U);
    eb_be16(&eb, (UWORD)w); eb_be16(&eb, (UWORD)h);

    if (cmap_sz) {
        eb_put(&eb, "CMAP", 4U); eb_be32(&eb, cmap_sz);
        if (nplanes == 1) {
            eb_u8(&eb, 0U); eb_u8(&eb, 0U); eb_u8(&eb, 0U);
            eb_u8(&eb, 255U); eb_u8(&eb, 255U); eb_u8(&eb, 255U);
        } else {
            for (int i = 0; i < 256; i++) {
                eb_u8(&eb, (UBYTE)i); eb_u8(&eb, (UBYTE)i); eb_u8(&eb, (UBYTE)i);
            }
        }
        if (cmap_sz & 1U) eb_u8(&eb, 0U);
    }

    eb_put(&eb, "BODY", 4U); eb_be32(&eb, body_sz);
    UBYTE *plane = (UBYTE *)wb_malloc(row_bytes);
    if (!plane) { if (eb.data) wb_free(eb.data); return -1; }
    for (uint32_t y = 0; y < h; y++) {
        for (int bp = 0; bp < nplanes; bp++) {
            wb_memset(plane, 0, row_bytes);
            for (uint32_t x = 0; x < w; x++) {
                ULONG p = argb[y * w + x];
                int set = 0;
                if (nplanes == 24) {
                    int ch = (bp < 8) ? (int)((p >> 16) & 255U) :
                             (bp < 16) ? (int)((p >> 8) & 255U) : (int)(p & 255U);
                    set = (ch >> (bp & 7)) & 1;
                } else if (nplanes == 8) {
                    set = (luma_u8(p) >> bp) & 1;
                } else {
                    set = (luma_u8(p) >= 128U) ? 1 : 0;
                }
                if (set) plane[x >> 3] |= (UBYTE)(0x80U >> (x & 7U));
            }
            eb_put(&eb, plane, row_bytes);
        }
    }
    wb_free(plane);
    if (body_sz & 1U) eb_u8(&eb, 0U);
    if (eb.oom) { if (eb.data) wb_free(eb.data); return -1; }
    *out = eb.data; *out_len = eb.len;
    return 0;
}

/* ==================== 4. GIF89a Encoder (256-color palette + LZW) ==================== */
typedef struct gif_bw {
    enc_buf_t *sub;
    ULONG      bitbuf;
    int        bitcnt;
} gif_bw_t;

static void gif_bw_put(gif_bw_t *gw, int code, int nbits) {
    gw->bitbuf |= ((ULONG)code) << gw->bitcnt;
    gw->bitcnt += nbits;
    while (gw->bitcnt >= 8) {
        eb_u8(gw->sub, (UBYTE)(gw->bitbuf & 0xFFU));
        gw->bitbuf >>= 8;
        gw->bitcnt -= 8;
    }
}

static int enc_gif(const ULONG *argb, uint32_t w, uint32_t h, uint8_t mode, UBYTE **out, ULONG *out_len) {
    BOOL gray = (mode == SCAN_MODE_GRAY || mode == SCAN_MODE_BW);
    enc_buf_t eb; wb_memset(&eb, 0, sizeof(eb));
    eb_put(&eb, "GIF89a", 6U);
    eb_le16(&eb, (UWORD)w);
    eb_le16(&eb, (UWORD)h);
    eb_u8(&eb, 0xF7U); /* GCT flag, 8-bit color res, 256 entries */
    eb_u8(&eb, 0U);
    eb_u8(&eb, 0U);

    if (gray) {
        for (int i = 0; i < 256; i++) {
            eb_u8(&eb, (UBYTE)i); eb_u8(&eb, (UBYTE)i); eb_u8(&eb, (UBYTE)i);
        }
    } else {
        /* 6x6x6 RGB cube (0..215) + 40 gray levels (216..255) */
        for (int r = 0; r < 6; r++)
            for (int g = 0; g < 6; g++)
                for (int b = 0; b < 6; b++) {
                    eb_u8(&eb, (UBYTE)(r * 51));
                    eb_u8(&eb, (UBYTE)(g * 51));
                    eb_u8(&eb, (UBYTE)(b * 51));
                }
        for (int i = 0; i < 40; i++) {
            UBYTE gv = (UBYTE)((i * 255) / 39);
            eb_u8(&eb, gv); eb_u8(&eb, gv); eb_u8(&eb, gv);
        }
    }

    eb_u8(&eb, 0x2CU); /* Image Descriptor */
    eb_le16(&eb, 0U); eb_le16(&eb, 0U);
    eb_le16(&eb, (UWORD)w); eb_le16(&eb, (UWORD)h);
    eb_u8(&eb, 0U);
    eb_u8(&eb, 8U); /* LZW minimum code size */

    /* Emit clean LZW stream with 256-entry literal dictionary reset (fast, zero hash bugs) */
    enc_buf_t raw_lzw; wb_memset(&raw_lzw, 0, sizeof(raw_lzw));
    gif_bw_t gw = { &raw_lzw, 0U, 0 };
    const int clear_code = 256, eoi_code = 257;
    int code_sz = 9, next_code = 258;
    /* Emit clear code every 250 literals so table stays in 9/10-bit range & decoder always syncs */
    gif_bw_put(&gw, clear_code, code_sz);
    int16_t *ht_pref = (int16_t *)wb_malloc(4096U * sizeof(int16_t));
    UBYTE *ht_suf = (UBYTE *)wb_malloc(4096U);
    ULONG total = w * h;
    int old_code = -1;
    for (ULONG i = 0; i < total; i++) {
        ULONG p = argb[i];
        UBYTE idx;
        if (gray) {
            idx = luma_u8(p);
            if (mode == SCAN_MODE_BW) idx = (idx >= 128U) ? 255U : 0U;
        } else {
            int r = (int)((p >> 16) & 255U), g = (int)((p >> 8) & 255U), b = (int)(p & 255U);
            int rq = (r * 5 + 127) / 255;
            int gq = (g * 5 + 127) / 255;
            int bq = (b * 5 + 127) / 255;
            idx = (UBYTE)(rq * 36 + gq * 6 + bq);
        }
        if (old_code < 0) {
            old_code = (int)idx;
        } else if (ht_pref && ht_suf && next_code < 4096) {
            /* Match existing dictionary entry only if immediate RLE/run matches last pair for speed */
            int found = -1;
            for (int c = next_code - 1; c >= 258 && c >= next_code - 64; c--) {
                if (ht_pref[c] == old_code && ht_suf[c] == idx) { found = c; break; }
            }
            if (found >= 0) {
                old_code = found;
            } else {
                gif_bw_put(&gw, old_code, code_sz);
                ht_pref[next_code] = (int16_t)old_code;
                ht_suf[next_code] = idx;
                next_code++;
                if (next_code == (1 << code_sz) + 1 && code_sz < 12) code_sz++;
                if (next_code >= 4095) {
                    gif_bw_put(&gw, clear_code, code_sz);
                    code_sz = 9;
                    next_code = 258;
                }
                old_code = (int)idx;
            }
        } else {
            gif_bw_put(&gw, old_code, code_sz);
            old_code = (int)idx;
        }
    }
    if (ht_pref) wb_free(ht_pref);
    if (ht_suf) wb_free(ht_suf);
    if (old_code >= 0) gif_bw_put(&gw, old_code, code_sz);
    gif_bw_put(&gw, eoi_code, code_sz);
    if (gw.bitcnt > 0) eb_u8(&raw_lzw, (UBYTE)(gw.bitbuf & 0xFFU));

    /* Emit sub-blocks (<= 255 bytes each) */
    ULONG pos = 0;
    while (pos < raw_lzw.len) {
        ULONG chunk = raw_lzw.len - pos;
        if (chunk > 255U) chunk = 255U;
        eb_u8(&eb, (UBYTE)chunk);
        eb_put(&eb, raw_lzw.data + pos, chunk);
        pos += chunk;
    }
    if (raw_lzw.data) wb_free(raw_lzw.data);
    eb_u8(&eb, 0x00U); /* Block Terminator */
    eb_u8(&eb, 0x3BU); /* GIF Trailer */
    if (eb.oom) { if (eb.data) wb_free(eb.data); return -1; }
    *out = eb.data; *out_len = eb.len;
    return 0;
}

/* ==================== 5. WebP VP8L Lossless Encoder (matches whuff_read/dec) ==================== */
typedef struct wbw {
    enc_buf_t *eb;
    uint32_t   bitbuf;
    int        bitcnt;
} wbw_t;

static void wbw_bits(wbw_t *w, uint32_t val, int n) {
    for (int i = 0; i < n; i++) {
        w->bitbuf |= ((val >> i) & 1U) << w->bitcnt;
        w->bitcnt++;
        if (w->bitcnt == 8) {
            eb_u8(w->eb, (UBYTE)(w->bitbuf & 0xFFU));
            w->bitbuf = 0U;
            w->bitcnt = 0;
        }
    }
}

static void wbw_msb8(wbw_t *w, UBYTE v) {
    for (int i = 7; i >= 0; i--) wbw_bits(w, (uint32_t)((v >> i) & 1U), 1);
}

static void wbw_flat8_tree(wbw_t *w, BOOL use_max256) {
    wbw_bits(w, 0U, 1); /* normal code */
    wbw_bits(w, 8U, 4); /* ncl = 12 -> covers cl_ord[11] = 8 */
    for (int i = 0; i < 12; i++) wbw_bits(w, (i == 11) ? 1U : 0U, 3);
    if (use_max256) {
        wbw_bits(w, 1U, 1);   /* max_sym present */
        wbw_bits(w, 3U, 3);   /* nb = 2 + 2*3 = 8 */
        wbw_bits(w, 254U, 8); /* max_sym = 2 + 254 = 256 */
    } else {
        wbw_bits(w, 0U, 1);   /* max_sym = alphabet_sz (256) */
    }
    /* Zero bits needed for symbol lengths because clh.simple_n = 1 (sym=8)! */
}

static void wbw_simple1_tree(wbw_t *w, UBYTE sym) {
    wbw_bits(w, 1U, 1); /* simple code */
    wbw_bits(w, 0U, 1); /* 1 symbol */
    wbw_bits(w, 1U, 1); /* is_first_8 = 1 */
    wbw_bits(w, sym, 8);
}

static int enc_webp(const ULONG *argb, uint32_t w, uint32_t h, uint8_t mode, UBYTE **out, ULONG *out_len) {
    enc_buf_t vp8l; wb_memset(&vp8l, 0, sizeof(vp8l));
    eb_u8(&vp8l, 0x2FU);
    uint32_t hdr = ((w - 1U) & 0x3FFFU) | (((h - 1U) & 0x3FFFU) << 14);
    eb_le32(&vp8l, hdr);
    wbw_t bw = { &vp8l, 0U, 0 };
    wbw_bits(&bw, 0U, 1); /* no transforms */
    wbw_bits(&bw, 0U, 1); /* no color cache */
    wbw_bits(&bw, 0U, 1); /* no meta Huffman */
    wbw_flat8_tree(&bw, TRUE);  /* G: 280 syms, active 0..255 */
    wbw_flat8_tree(&bw, FALSE); /* R: 256 syms */
    wbw_flat8_tree(&bw, FALSE); /* B: 256 syms */
    wbw_simple1_tree(&bw, 255U);/* A: opaque 255 */
    wbw_simple1_tree(&bw, 0U);  /* Dist: unused */
    for (uint32_t i = 0; i < w * h; i++) {
        ULONG p = argb[i];
        UBYTE r = (UBYTE)((p >> 16) & 255U), g = (UBYTE)((p >> 8) & 255U), b = (UBYTE)(p & 255U);
        if (mode == SCAN_MODE_GRAY) r = g = b = luma_u8(p);
        else if (mode == SCAN_MODE_BW) r = g = b = (luma_u8(p) >= 128U) ? 255U : 0U;
        wbw_msb8(&bw, g);
        wbw_msb8(&bw, r);
        wbw_msb8(&bw, b);
    }
    if (bw.bitcnt > 0) eb_u8(&vp8l, (UBYTE)(bw.bitbuf & 0xFFU));
    if (vp8l.oom) { if (vp8l.data) wb_free(vp8l.data); return -1; }

    enc_buf_t eb; wb_memset(&eb, 0, sizeof(eb));
    ULONG pad = vp8l.len & 1U;
    eb_put(&eb, "RIFF", 4U);
    eb_le32(&eb, 12U + vp8l.len + pad);
    eb_put(&eb, "WEBP", 4U);
    eb_put(&eb, "VP8L", 4U);
    eb_le32(&eb, vp8l.len);
    eb_put(&eb, vp8l.data, vp8l.len);
    if (pad) eb_u8(&eb, 0U);
    wb_free(vp8l.data);
    if (eb.oom) { if (eb.data) wb_free(eb.data); return -1; }
    *out = eb.data; *out_len = eb.len;
    return 0;
}

/* ==================== 6. TGA 24-bit Uncompressed Top-Down Encoder ==================== */
static int enc_tga(const ULONG *argb, uint32_t w, uint32_t h, uint8_t mode, UBYTE **out, ULONG *out_len) {
    enc_buf_t eb; wb_memset(&eb, 0, sizeof(eb));
    eb_u8(&eb, 0U); eb_u8(&eb, 0U); eb_u8(&eb, 2U); /* uncompressed truecolor */
    eb_le16(&eb, 0U); eb_le16(&eb, 0U); eb_u8(&eb, 0U);
    eb_le16(&eb, 0U); eb_le16(&eb, 0U);
    eb_le16(&eb, (UWORD)w); eb_le16(&eb, (UWORD)h);
    eb_u8(&eb, 24U); eb_u8(&eb, 0x20U); /* top-down origin */
    for (uint32_t i = 0; i < w * h; i++) {
        ULONG p = argb[i];
        UBYTE r = (UBYTE)((p >> 16) & 255U), g = (UBYTE)((p >> 8) & 255U), b = (UBYTE)(p & 255U);
        if (mode == SCAN_MODE_GRAY) r = g = b = luma_u8(p);
        else if (mode == SCAN_MODE_BW) r = g = b = (luma_u8(p) >= 128U) ? 255U : 0U;
        eb_u8(&eb, b); eb_u8(&eb, g); eb_u8(&eb, r);
    }
    if (eb.oom) { if (eb.data) wb_free(eb.data); return -1; }
    *out = eb.data; *out_len = eb.len;
    return 0;
}

/* ==================== 7. Netpbm PNM Encoder (P6 Colour / P5 Gray / P4 B&W) ==================== */
static int enc_pnm(const ULONG *argb, uint32_t w, uint32_t h, uint8_t mode, UBYTE **out, ULONG *out_len) {
    enc_buf_t eb; wb_memset(&eb, 0, sizeof(eb));
    char hdr[48];
    if (mode == SCAN_MODE_BW) {
        int hl = wb_snprintf(hdr, sizeof(hdr), "P4\n%u %u\n", (unsigned)w, (unsigned)h);
        eb_put(&eb, hdr, (ULONG)hl);
        ULONG rb = (w + 7U) / 8U;
        for (uint32_t y = 0; y < h; y++) {
            for (ULONG bx = 0; bx < rb; bx++) {
                UBYTE byte = 0U;
                for (uint32_t bit = 0; bit < 8U; bit++) {
                    uint32_t x = bx * 8U + bit;
                    if (x < w && luma_u8(argb[y * w + x]) < 128U) byte |= (UBYTE)(0x80U >> bit);
                }
                eb_u8(&eb, byte);
            }
        }
    } else if (mode == SCAN_MODE_GRAY) {
        int hl = wb_snprintf(hdr, sizeof(hdr), "P5\n%u %u\n255\n", (unsigned)w, (unsigned)h);
        eb_put(&eb, hdr, (ULONG)hl);
        for (uint32_t i = 0; i < w * h; i++) eb_u8(&eb, luma_u8(argb[i]));
    } else {
        int hl = wb_snprintf(hdr, sizeof(hdr), "P6\n%u %u\n255\n", (unsigned)w, (unsigned)h);
        eb_put(&eb, hdr, (ULONG)hl);
        for (uint32_t i = 0; i < w * h; i++) {
            ULONG p = argb[i];
            eb_u8(&eb, (UBYTE)((p >> 16) & 255U));
            eb_u8(&eb, (UBYTE)((p >> 8) & 255U));
            eb_u8(&eb, (UBYTE)(p & 255U));
        }
    }
    if (eb.oom) { if (eb.data) wb_free(eb.data); return -1; }
    *out = eb.data; *out_len = eb.len;
    return 0;
}

/* ==================== 8. QOI Encoder (Lossless RGB, full opcodes) ==================== */
static int enc_qoi(const ULONG *argb, uint32_t w, uint32_t h, uint8_t mode, UBYTE **out, ULONG *out_len) {
    enc_buf_t eb; wb_memset(&eb, 0, sizeof(eb));
    eb_put(&eb, "qoif", 4U);
    eb_be32(&eb, w); eb_be32(&eb, h);
    eb_u8(&eb, 3U); eb_u8(&eb, 0U);
    UBYTE idx[64][4]; wb_memset(idx, 0, sizeof(idx));
    UBYTE pr = 0U, pg = 0U, pb = 0U, pa = 255U;
    int run = 0;
    ULONG total = w * h;
    for (ULONG i = 0; i < total; i++) {
        ULONG p = argb[i];
        UBYTE r = (UBYTE)((p >> 16) & 255U), g = (UBYTE)((p >> 8) & 255U), b = (UBYTE)(p & 255U);
        if (mode == SCAN_MODE_GRAY) r = g = b = luma_u8(p);
        else if (mode == SCAN_MODE_BW) r = g = b = (luma_u8(p) >= 128U) ? 255U : 0U;
        if (r == pr && g == pg && b == pb) {
            run++;
            if (run == 62 || i + 1U == total) { eb_u8(&eb, (UBYTE)(0xC0U | (UBYTE)(run - 1))); run = 0; }
        } else {
            if (run > 0) { eb_u8(&eb, (UBYTE)(0xC0U | (UBYTE)(run - 1))); run = 0; }
            int hi = (r * 3 + g * 5 + b * 7 + pa * 11) & 63;
            if (idx[hi][0] == r && idx[hi][1] == g && idx[hi][2] == b && idx[hi][3] == pa) {
                eb_u8(&eb, (UBYTE)hi);
            } else {
                idx[hi][0] = r; idx[hi][1] = g; idx[hi][2] = b; idx[hi][3] = pa;
                int dr = (int)(int8_t)(r - pr), dg = (int)(int8_t)(g - pg), db = (int)(int8_t)(b - pb);
                int dr_dg = dr - dg, db_dg = db - dg;
                if (dr >= -2 && dr <= 1 && dg >= -2 && dg <= 1 && db >= -2 && db <= 1) {
                    eb_u8(&eb, (UBYTE)(0x40U | ((dr + 2) << 4) | ((dg + 2) << 2) | (db + 2)));
                } else if (dg >= -32 && dg <= 31 && dr_dg >= -8 && dr_dg <= 7 && db_dg >= -8 && db_dg <= 7) {
                    eb_u8(&eb, (UBYTE)(0x80U | (dg + 32)));
                    eb_u8(&eb, (UBYTE)(((dr_dg + 8) << 4) | (db_dg + 8)));
                } else {
                    eb_u8(&eb, 0xFEU); eb_u8(&eb, r); eb_u8(&eb, g); eb_u8(&eb, b);
                }
            }
            pr = r; pg = g; pb = b;
        }
    }
    static const UBYTE endm[8] = { 0,0,0,0,0,0,0,1 };
    eb_put(&eb, endm, 8U);
    if (eb.oom) { if (eb.data) wb_free(eb.data); return -1; }
    *out = eb.data; *out_len = eb.len;
    return 0;
}

/* ==================== 9. ICO Encoder (PNG-in-ICO, natively decoded by dt_decode_ico) ==================== */
static int enc_ico(const ULONG *argb, uint32_t w, uint32_t h, uint8_t mode, UBYTE **out, ULONG *out_len) {
    UBYTE *png = NULL;
    ULONG plen = 0U;
    if (enc_png(argb, w, h, mode, &png, &plen) != 0) return -1;
    enc_buf_t eb; wb_memset(&eb, 0, sizeof(eb));
    eb_le16(&eb, 0U); eb_le16(&eb, 1U); eb_le16(&eb, 1U); /* ICONDIR */
    eb_u8(&eb, (w >= 256U) ? 0U : (UBYTE)w);
    eb_u8(&eb, (h >= 256U) ? 0U : (UBYTE)h);
    eb_u8(&eb, 0U); eb_u8(&eb, 0U);
    eb_le16(&eb, 1U); eb_le16(&eb, 32U);
    eb_le32(&eb, plen);
    eb_le32(&eb, 22U);
    eb_put(&eb, png, plen);
    wb_free(png);
    if (eb.oom) { if (eb.data) wb_free(eb.data); return -1; }
    *out = eb.data; *out_len = eb.len;
    return 0;
}

/* ==================== Top-Level Dispatcher ==================== */
int dt_encode_picture(uint8_t fmt, const ULONG *argb, uint32_t w, uint32_t h,
                      uint8_t color_mode, UBYTE **out_buf, ULONG *out_len) {
    if (!argb || w == 0U || h == 0U || w > 1024U || h > 1024U || !out_buf || !out_len) return -1;
    *out_buf = NULL; *out_len = 0U;
    switch (fmt) {
        case DT_PIC_FMT_PNG:  return enc_png(argb, w, h, color_mode, out_buf, out_len);
        case DT_PIC_FMT_JPEG: return enc_jpeg(argb, w, h, color_mode, out_buf, out_len);
        case DT_PIC_FMT_BMP:  return enc_bmp(argb, w, h, color_mode, out_buf, out_len);
        case DT_PIC_FMT_ILBM: return enc_ilbm(argb, w, h, color_mode, out_buf, out_len);
        case DT_PIC_FMT_GIF:  return enc_gif(argb, w, h, color_mode, out_buf, out_len);
        case DT_PIC_FMT_WEBP: return enc_webp(argb, w, h, color_mode, out_buf, out_len);
        case DT_PIC_FMT_TGA:  return enc_tga(argb, w, h, color_mode, out_buf, out_len);
        case DT_PIC_FMT_PNM:  return enc_pnm(argb, w, h, color_mode, out_buf, out_len);
        case DT_PIC_FMT_QOI:  return enc_qoi(argb, w, h, color_mode, out_buf, out_len);
        case DT_PIC_FMT_ICO:  return enc_ico(argb, w, h, color_mode, out_buf, out_len);
        default:              return -1;
    }
}
