#include "wb_port.h"
#include "datatypes/datatypes.h"
#include "libraries/printer_pdf.h"
#include "libraries/printer_vendors.h"

#ifdef PFS3_FREESTANDING
#include "k68_net.h"
#endif

/* Clean-room Epson, HP, and Canon USB & WiFi Printer Drivers
 * Includes:
 *   - Epson ESC/P2 raster/text & ESC/P-R (EJL 1284.4 + REMOTE1 + ESC q)
 *   - HP PCL 3 / PCL 3 GUI (PJL + TIFF PackBits) & PCL 5c (PJL + CID)
 *   - Canon BJ / BJC / PIXMA (ESC [ K + BJLSTART + ESC ( a/b/c/d/l/p/A/e)
 *   - Canon AirPrint / PWG Raster (RaS2 + 1796B BE header + PWG PackBits)
 *   - IPP/2.0 (RFC 8010/8011), Raw TCP 9100, Canon BJNP 8611, mDNS/DNS-SD
 *   - IEEE-1284 Device ID & USB VID detection
 * Zero floats/math.h, zero VLAs, zero GNU extensions, zero POSIX headers. */

/* ==================== Byte & Dynamic Buffer Helpers ==================== */

typedef struct pv_buf {
    uint8_t *data;
    uint32_t len;
    uint32_t cap;
    int      oom;
} pv_buf_t;

static void pvb_init(pv_buf_t *b, uint32_t init_cap) {
    b->cap = (init_cap < 256U) ? 256U : init_cap;
    b->data = (uint8_t *)wb_malloc(b->cap);
    b->len = 0;
    b->oom = b->data ? 0 : 1;
}

static void pvb_free(pv_buf_t *b) {
    if (b->data) wb_free(b->data);
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
}

static int pvb_reserve(pv_buf_t *b, uint32_t extra) {
    if (b->oom) return -1;
    if (extra > 0x1FFFFFFFU || b->len > 0x1FFFFFFFU - extra) {
        b->oom = 1;
        return -1;
    }
    uint32_t need = b->len + extra;
    if (need <= b->cap) return 0;
    uint32_t ncap = b->cap ? b->cap : 256U;
    while (ncap < need) {
        if (ncap >= 0x10000000U) { ncap = need; break; }
        ncap <<= 1;
    }
    uint8_t *nd = (uint8_t *)wb_malloc(ncap);
    if (!nd) { b->oom = 1; return -1; }
    if (b->data && b->len > 0) wb_memcpy(nd, b->data, b->len);
    if (b->data) wb_free(b->data);
    b->data = nd;
    b->cap = ncap;
    return 0;
}

static void pvb_bytes(pv_buf_t *b, const void *src, uint32_t n) {
    if (n == 0 || !src || pvb_reserve(b, n) != 0) return;
    wb_memcpy(b->data + b->len, src, n);
    b->len += n;
}

static void pvb_u8(pv_buf_t *b, uint8_t v) {
    pvb_bytes(b, &v, 1U);
}

static void pvb_u16_be(pv_buf_t *b, uint16_t v) {
    uint8_t t[2];
    t[0] = (uint8_t)((v >> 8) & 0xFFU);
    t[1] = (uint8_t)(v & 0xFFU);
    pvb_bytes(b, t, 2U);
}

static void pvb_u32_be(pv_buf_t *b, uint32_t v) {
    uint8_t t[4];
    t[0] = (uint8_t)((v >> 24) & 0xFFU);
    t[1] = (uint8_t)((v >> 16) & 0xFFU);
    t[2] = (uint8_t)((v >> 8) & 0xFFU);
    t[3] = (uint8_t)(v & 0xFFU);
    pvb_bytes(b, t, 4U);
}

static void pvb_u16_le(pv_buf_t *b, uint16_t v) {
    uint8_t t[2];
    t[0] = (uint8_t)(v & 0xFFU);
    t[1] = (uint8_t)((v >> 8) & 0xFFU);
    pvb_bytes(b, t, 2U);
}

static void pvb_u32_le(pv_buf_t *b, uint32_t v) {
    uint8_t t[4];
    t[0] = (uint8_t)(v & 0xFFU);
    t[1] = (uint8_t)((v >> 8) & 0xFFU);
    t[2] = (uint8_t)((v >> 16) & 0xFFU);
    t[3] = (uint8_t)((v >> 24) & 0xFFU);
    pvb_bytes(b, t, 4U);
}

static void pvb_str(pv_buf_t *b, const char *s) {
    if (!s) return;
    pvb_bytes(b, s, (uint32_t)wb_strlen(s));
}

static void pvb_printf(pv_buf_t *b, const char *fmt, ...) {
    char tmp[384];
    va_list ap;
    va_start(ap, fmt);
    int n = wb_vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (n > 0) {
        if ((uint32_t)n >= sizeof(tmp)) n = (int)sizeof(tmp) - 1;
        pvb_bytes(b, tmp, (uint32_t)n);
    }
}

static uint16_t pv_rd16_be(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static uint32_t pv_rd32_be(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static void pv_wr16_be(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)((v >> 8) & 0xFFU);
    p[1] = (uint8_t)(v & 0xFFU);
}

static void pv_wr32_be(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)((v >> 24) & 0xFFU);
    p[1] = (uint8_t)((v >> 16) & 0xFFU);
    p[2] = (uint8_t)((v >> 8) & 0xFFU);
    p[3] = (uint8_t)(v & 0xFFU);
}

static char pv_tolower(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
}

static int pv_contains_ci(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return 0;
    size_t nlen = wb_strlen(needle);
    for (size_t i = 0; hay[i]; i++) {
        size_t j = 0;
        while (j < nlen && hay[i + j] &&
               pv_tolower(hay[i + j]) == pv_tolower(needle[j])) {
            j++;
        }
        if (j == nlen) return 1;
    }
    return 0;
}

static void pv_copy_str(char *dst, size_t dst_sz, const char *src) {
    if (!dst || dst_sz == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t i = 0;
    while (src[i] && i + 1U < dst_sz) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

#ifdef PFS3_FREESTANDING
static uint16_t pv_parse_hex16(const char *s) {
    uint16_t v = 0;
    if (!s) return 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    for (int i = 0; i < 4 && s[i]; i++) {
        char c = s[i];
        uint16_t d = 0;
        if (c >= '0' && c <= '9') d = (uint16_t)(c - '0');
        else if (c >= 'a' && c <= 'f') d = (uint16_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') d = (uint16_t)(c - 'A' + 10);
        else break;
        v = (uint16_t)((v << 4) | d);
    }
    return v;
}
#endif

/* ==================== Vendor Metadata & IEEE-1284 ==================== */

uint8_t prn_vendor_from_usb_vid(uint16_t vid) {
    if (vid == PRN_USB_VID_EPSON) return PRN_VENDOR_EPSON;
    if (vid == PRN_USB_VID_HP)    return PRN_VENDOR_HP;
    if (vid == PRN_USB_VID_CANON) return PRN_VENDOR_CANON;
    return PRN_VENDOR_GENERIC;
}

uint8_t prn_vendor_from_string(const char *s) {
    if (!s || !s[0]) return PRN_VENDOR_GENERIC;
    if (pv_contains_ci(s, "epson") || pv_contains_ci(s, "seiko") ||
        pv_contains_ci(s, "escpr") || pv_contains_ci(s, "escp")) {
        return PRN_VENDOR_EPSON;
    }
    if (pv_contains_ci(s, "hewlett") || pv_contains_ci(s, "deskjet") ||
        pv_contains_ci(s, "laserjet") || pv_contains_ci(s, "officejet") ||
        pv_contains_ci(s, "envy") || pv_contains_ci(s, "pcl3") ||
        pv_contains_ci(s, "pcl5") || pv_contains_ci(s, "hp ") ||
        wb_stricmp(s, "HP") == 0) {
        return PRN_VENDOR_HP;
    }
    if (pv_contains_ci(s, "canon") || pv_contains_ci(s, "pixma") ||
        pv_contains_ci(s, "bjc") || pv_contains_ci(s, "bjnp") ||
        pv_contains_ci(s, "maxify") || pv_contains_ci(s, "imageclass")) {
        return PRN_VENDOR_CANON;
    }
    return PRN_VENDOR_GENERIC;
}

const char *prn_vendor_name(uint8_t vendor) {
    if (vendor == PRN_VENDOR_EPSON) return "Epson";
    if (vendor == PRN_VENDOR_HP)    return "HP";
    if (vendor == PRN_VENDOR_CANON) return "Canon";
    return "Generic";
}

const char *prn_vendor_driver_name(uint8_t driver_mode) {
    switch (driver_mode) {
        case PRN_DRV_PDF:         return "Graphics PDF 1.4";
        case PRN_DRV_ESCP2:       return "Generic ESC/P2";
        case PRN_DRV_PS:          return "PostScript Level 2";
        case PRN_DRV_RAW:         return "Raw Text / USB";
        case PRN_DRV_EPSON_ESCP2: return "Epson ESC/P2";
        case PRN_DRV_EPSON_ESCPR: return "Epson ESC/P-R";
        case PRN_DRV_HP_PCL3:     return "HP PCL 3 / GUI";
        case PRN_DRV_HP_PCL5:     return "HP PCL 5c / PJL";
        case PRN_DRV_CANON_BJC:   return "Canon BJ/BJC/PIXMA";
        case PRN_DRV_CANON_PWG:   return "Canon AirPrint PWG";
        default:                  return "Graphics PDF 1.4";
    }
}

const char *prn_vendor_driver_ext(uint8_t driver_mode) {
    switch (driver_mode) {
        case PRN_DRV_PDF:         return "pdf";
        case PRN_DRV_ESCP2:
        case PRN_DRV_EPSON_ESCP2: return "escp";
        case PRN_DRV_EPSON_ESCPR: return "escpr";
        case PRN_DRV_PS:          return "ps";
        case PRN_DRV_HP_PCL3:
        case PRN_DRV_HP_PCL5:     return "pcl";
        case PRN_DRV_CANON_BJC:   return "bjc";
        case PRN_DRV_CANON_PWG:   return "pwg";
        default:                  return "txt";
    }
}

const char *prn_vendor_transport_name(uint8_t transport) {
    switch (transport) {
        case PRN_TRANS_FILE:         return "File / Spool";
        case PRN_TRANS_USB:          return "USB Printer";
        case PRN_TRANS_WIFI_IPP:     return "WiFi IPP/2.0";
        case PRN_TRANS_WIFI_RAW9100: return "WiFi Raw 9100";
        case PRN_TRANS_WIFI_BJNP:    return "WiFi Canon BJNP";
        default:                     return "File / Spool";
    }
}

const char *prn_vendor_mime_type(uint8_t driver_mode) {
    switch (driver_mode) {
        case PRN_DRV_PDF:         return "application/pdf";
        case PRN_DRV_PS:          return "application/postscript";
        case PRN_DRV_CANON_PWG:   return "image/pwg-raster";
        case PRN_DRV_HP_PCL3:
        case PRN_DRV_HP_PCL5:     return "application/vnd.hp-pcl";
        case PRN_DRV_RAW:         return "text/plain";
        default:                  return "application/octet-stream";
    }
}

uint8_t prn_recommend_driver(uint8_t vendor, const char *pdl_hint, uint8_t transport) {
    if (vendor == PRN_VENDOR_EPSON) {
        if (pdl_hint && (pv_contains_ci(pdl_hint, "escpr") || pv_contains_ci(pdl_hint, "esc/p-r") ||
                         pv_contains_ci(pdl_hint, "escp-r") || pv_contains_ci(pdl_hint, "epr"))) {
            return PRN_DRV_EPSON_ESCPR;
        }
        return (transport == PRN_TRANS_WIFI_IPP) ? PRN_DRV_EPSON_ESCPR : PRN_DRV_EPSON_ESCP2;
    }
    if (vendor == PRN_VENDOR_HP) {
        if (pdl_hint && (pv_contains_ci(pdl_hint, "pcl5") || pv_contains_ci(pdl_hint, "pcl 5") ||
                         pv_contains_ci(pdl_hint, "laser") || pv_contains_ci(pdl_hint, "pclxl"))) {
            return PRN_DRV_HP_PCL5;
        }
        return PRN_DRV_HP_PCL3;
    }
    if (vendor == PRN_VENDOR_CANON) {
        if (transport == PRN_TRANS_WIFI_IPP ||
            (pdl_hint && (pv_contains_ci(pdl_hint, "pwg") || pv_contains_ci(pdl_hint, "urf") ||
                          pv_contains_ci(pdl_hint, "airprint")))) {
            return PRN_DRV_CANON_PWG;
        }
        return PRN_DRV_CANON_BJC;
    }
    return PRN_DRV_PDF;
}

static void pv_extract_kv(const char *src, const char *key, char *out, size_t out_sz) {
    if (!src || !key || !out || out_sz == 0) return;
    size_t klen = wb_strlen(key);
    const char *p = src;
    while (*p) {
        while (*p == ' ' || *p == ';' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        if (!*p) break;
        const char *seg = p;
        size_t j = 0;
        while (j < klen && seg[j] && pv_tolower(seg[j]) == pv_tolower(key[j])) j++;
        if (j == klen && seg[j] == ':') {
            seg += j + 1U;
            size_t oi = 0;
            while (*seg && *seg != ';' && oi + 1U < out_sz) {
                out[oi++] = *seg++;
            }
            out[oi] = '\0';
            return;
        }
        while (*p && *p != ';') p++;
    }
}

int prn_parse_ieee1284_id(const char *id_str, prn_discovered_t *out) {
    if (!id_str || !out) return -1;
    pv_copy_str(out->raw_id, sizeof(out->raw_id), id_str);
    pv_extract_kv(id_str, "MFG", out->mfg, sizeof(out->mfg));
    if (!out->mfg[0]) pv_extract_kv(id_str, "MANUFACTURER", out->mfg, sizeof(out->mfg));
    pv_extract_kv(id_str, "MDL", out->model, sizeof(out->model));
    if (!out->model[0]) pv_extract_kv(id_str, "MODEL", out->model, sizeof(out->model));
    pv_extract_kv(id_str, "CMD", out->pdl_hint, sizeof(out->pdl_hint));
    if (!out->pdl_hint[0]) pv_extract_kv(id_str, "COMMAND SET", out->pdl_hint, sizeof(out->pdl_hint));
    if (out->vendor == PRN_VENDOR_GENERIC) {
        out->vendor = prn_vendor_from_string(out->mfg);
    }
    if (out->vendor == PRN_VENDOR_GENERIC) {
        out->vendor = prn_vendor_from_string(out->model);
    }
    if (out->vendor == PRN_VENDOR_GENERIC && !out->mfg[0] && !out->model[0]) {
        out->vendor = prn_vendor_from_string(out->raw_id);
    }
    out->rec_driver = prn_recommend_driver(out->vendor, out->pdl_hint, out->transport);
    return 0;
}

/* ==================== Colour, Dithering & Compression ==================== */

static const uint8_t g_bayer4[16] = {
      8, 136,  40, 168,
    200,  72, 232, 104,
     56, 184,  24, 152,
    248, 120, 216,  88
};

static const uint8_t g_halftone4[16] = {
    192, 128, 112, 176,
    208,  32,  16, 144,
    224,  48,  64, 160,
    240,  96,  80, 250
};

static uint8_t pv_luma(uint8_t r, uint8_t g, uint8_t b) {
    return (uint8_t)((r * 77U + g * 150U + b * 29U) >> 8);
}

static uint8_t pv_dither_bit(uint8_t luma, uint32_t x, uint32_t y, uint8_t dither_mode) {
    uint8_t thresh = 128U;
    if (dither_mode == 0U) thresh = g_bayer4[((y & 3U) << 2) | (x & 3U)];
    else if (dither_mode == 2U) thresh = g_halftone4[((y & 3U) << 2) | (x & 3U)];
    /* Returns 1 for dark/ink dot, 0 for white paper */
    return (luma < thresh) ? 1U : 0U;
}

static void pv_rgb_to_cmyk(uint8_t r, uint8_t g, uint8_t b,
                           uint8_t *c, uint8_t *m, uint8_t *y, uint8_t *k) {
    uint8_t ci = (uint8_t)(255U - r);
    uint8_t mi = (uint8_t)(255U - g);
    uint8_t yi = (uint8_t)(255U - b);
    uint8_t kk = ci;
    if (mi < kk) kk = mi;
    if (yi < kk) kk = yi;
    if (kk == 255U) {
        *c = 0; *m = 0; *y = 0; *k = 255U;
    } else {
        uint32_t div = 255U - (uint32_t)kk;
        *c = (uint8_t)(((uint32_t)(ci - kk) * 255U) / div);
        *m = (uint8_t)(((uint32_t)(mi - kk) * 255U) / div);
        *y = (uint8_t)(((uint32_t)(yi - kk) * 255U) / div);
        *k = kk;
    }
}

static uint8_t pv_is_mono_argb(const ULONG *argb, uint32_t w, uint32_t h) {
    uint32_t total = w * h;
    for (uint32_t i = 0; i < total; i++) {
        uint32_t px = (uint32_t)argb[i];
        uint8_t r = (uint8_t)((px >> 16) & 0xFFU);
        uint8_t g = (uint8_t)((px >> 8) & 0xFFU);
        uint8_t b = (uint8_t)(px & 0xFFU);
        int dr = (int)r - (int)g;
        int dg = (int)g - (int)b;
        if (dr < -2 || dr > 2 || dg < -2 || dg > 2) return 0U;
    }
    return 1U;
}

static int pv_scale_argb(const ULONG *src, uint32_t sw, uint32_t sh, uint32_t max_w,
                         ULONG **dst_out, uint32_t *dw_out, uint32_t *dh_out) {
    if (!src || sw == 0 || sh == 0) return -1;
    if (max_w > 1024U) max_w = 1024U;
    uint32_t dw = sw, dh = sh;
    if (dw > max_w) {
        dw = max_w;
        dh = (uint32_t)(((uint64_t)sh * dw + (sw / 2U)) / sw);
        if (dh == 0) dh = 1U;
    }
    if (dh > 1024U) {
        dh = 1024U;
        dw = (uint32_t)(((uint64_t)sw * dh + (sh / 2U)) / sh);
        if (dw == 0) dw = 1U;
    }
    ULONG *dst = (ULONG *)wb_malloc((size_t)dw * (size_t)dh * sizeof(ULONG));
    if (!dst) return -1;
    for (uint32_t y = 0; y < dh; y++) {
        uint32_t sy = (uint32_t)(((uint64_t)y * sh) / dh);
        for (uint32_t x = 0; x < dw; x++) {
            uint32_t sx = (uint32_t)(((uint64_t)x * sw) / dw);
            dst[(size_t)y * dw + x] = src[(size_t)sy * sw + sx];
        }
    }
    *dst_out = dst;
    *dw_out = dw;
    *dh_out = dh;
    return 0;
}

/* TIFF / HP PCL Mode 2 PackBits (0..127 literal N+1 bytes, 129..255 repeat 257-N times) */
static void pv_packbits_tiff(pv_buf_t *dst, const uint8_t *src, uint32_t len) {
    uint32_t i = 0;
    while (i < len && !dst->oom) {
        uint32_t run = 1U;
        while (i + run < len && run < 128U && src[i + run] == src[i]) run++;
        if (run >= 3U) {
            pvb_u8(dst, (uint8_t)(257U - run));
            pvb_u8(dst, src[i]);
            i += run;
        } else {
            uint32_t start = i;
            uint32_t lit = 0;
            while (i < len && lit < 128U) {
                uint32_t r2 = 1U;
                while (i + r2 < len && r2 < 128U && src[i + r2] == src[i]) r2++;
                if (r2 >= 3U && lit > 0) break;
                i++;
                lit++;
            }
            if (lit > 0) {
                pvb_u8(dst, (uint8_t)(lit - 1U));
                pvb_bytes(dst, src + start, lit);
            }
        }
    }
}

/* PWG 5102.4 PackBits (0..127 repeat pixel N+1 times, 129..255 literal 257-N pixels) */
static void pv_packbits_pwg(pv_buf_t *dst, const uint8_t *src, uint32_t px_count, uint32_t bpp) {
    uint32_t i = 0;
    while (i < px_count && !dst->oom) {
        const uint8_t *cur = src + i * bpp;
        uint32_t run = 1U;
        while (i + run < px_count && run < 128U &&
               wb_memcmp(src + (i + run) * bpp, cur, bpp) == 0) {
            run++;
        }
        if (run >= 2U || i + 1U == px_count) {
            pvb_u8(dst, (uint8_t)(run - 1U));
            pvb_bytes(dst, cur, bpp);
            i += run;
        } else {
            uint32_t start = i;
            uint32_t lit = 0;
            while (i < px_count && lit < 128U) {
                uint32_t r2 = 1U;
                if (i + 1U < px_count &&
                    wb_memcmp(src + (i + 1U) * bpp, src + i * bpp, bpp) == 0) {
                    r2 = 2U;
                }
                if (r2 >= 2U && lit > 0) break;
                i++;
                lit++;
            }
            if (lit == 1U) {
                pvb_u8(dst, 0U);
                pvb_bytes(dst, src + start * bpp, bpp);
            } else if (lit > 1U) {
                pvb_u8(dst, (uint8_t)(257U - lit));
                pvb_bytes(dst, src + start * bpp, lit * bpp);
            }
        }
    }
}

/* ==================== Minimal 5x7 Bitmap Font (for PWG text rasterization) ==================== */

static const uint8_t g_mini_font[96][5] = {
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
    {0x02,0x04,0x08,0x10,0x20},{0x00,0x41,0x41,0x7F,0x00},{0x04,0x02,0x01,0x02,0x04},{0x40,0x40,0x40,0x40,0x40},
    {0x00,0x01,0x02,0x04,0x00},{0x20,0x54,0x54,0x54,0x78},{0x7F,0x48,0x44,0x44,0x38},{0x38,0x44,0x44,0x44,0x20},
    {0x38,0x44,0x44,0x48,0x7F},{0x38,0x54,0x54,0x54,0x18},{0x08,0x7E,0x09,0x01,0x02},{0x0C,0x52,0x52,0x52,0x3E},
    {0x7F,0x08,0x04,0x04,0x78},{0x00,0x44,0x7D,0x40,0x00},{0x20,0x40,0x44,0x3D,0x00},{0x7F,0x10,0x28,0x44,0x00},
    {0x00,0x41,0x7F,0x40,0x00},{0x7C,0x04,0x18,0x04,0x78},{0x7C,0x08,0x04,0x04,0x78},{0x38,0x44,0x44,0x44,0x38},
    {0x7C,0x14,0x14,0x14,0x08},{0x08,0x14,0x14,0x18,0x7C},{0x7C,0x08,0x04,0x04,0x08},{0x48,0x54,0x54,0x54,0x20},
    {0x04,0x3F,0x44,0x40,0x20},{0x3C,0x40,0x40,0x20,0x7C},{0x1C,0x20,0x40,0x20,0x1C},{0x3C,0x40,0x30,0x40,0x3C},
    {0x44,0x28,0x10,0x28,0x44},{0x0C,0x50,0x50,0x50,0x3C},{0x44,0x64,0x54,0x4C,0x44},{0x00,0x08,0x36,0x41,0x00},
    {0x00,0x00,0x7F,0x00,0x00},{0x00,0x41,0x36,0x08,0x00},{0x10,0x08,0x08,0x10,0x08},{0x00,0x00,0x00,0x00,0x00}
};

static int pv_render_text_argb(const char *text, uint32_t len,
                               ULONG **argb_out, uint32_t *w_out, uint32_t *h_out) {
    uint32_t w = 320U;
    uint32_t h = 240U;
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * sizeof(ULONG));
    if (!px) return -1;
    for (uint32_t i = 0; i < w * h; i++) px[i] = 0xFFFFFFFFUL;
    uint32_t cx = 8U, cy = 8U;
    for (uint32_t i = 0; i < len && text[i]; i++) {
        uint8_t ch = (uint8_t)text[i];
        if (ch == '\r') continue;
        if (ch == '\n') {
            cx = 8U;
            cy += 9U;
            if (cy + 8U >= h) break;
            continue;
        }
        if (ch == '\t') { cx += 24U; continue; }
        if (ch < 32U || ch > 127U) ch = ' ';
        const uint8_t *col = g_mini_font[ch - 32U];
        if (cx + 6U >= w) {
            cx = 8U;
            cy += 9U;
            if (cy + 8U >= h) break;
        }
        for (uint32_t gx = 0; gx < 5U; gx++) {
            uint8_t bits = col[gx];
            for (uint32_t gy = 0; gy < 7U; gy++) {
                if (bits & (1U << gy)) {
                    px[(size_t)(cy + gy) * w + (cx + gx)] = 0xFF000000UL;
                }
            }
        }
        cx += 6U;
    }
    *argb_out = px;
    *w_out = w;
    *h_out = h;
    return 0;
}

/* ==================== Vendor PDL Encoders ==================== */

static uint16_t pv_opts_dpi(const prn_pdl_opts_t *opts) {
    return (opts && opts->quality) ? 300U : 150U;
}

static void pv_opts_paper_pt(const prn_pdl_opts_t *opts, uint32_t *pw, uint32_t *ph) {
    uint32_t w = 595U, h = 842U; /* A4 */
    if (opts && (opts->paper_size == 1U || opts->paper_size == 2U)) {
        w = 612U;
        h = 792U;
    }
    if (opts && opts->orientation == 1U) {
        uint32_t t = w; w = h; h = t;
    }
    *pw = w;
    *ph = h;
}

static uint8_t pv_resolve_mono(const ULONG *argb, uint32_t w, uint32_t h, const prn_pdl_opts_t *opts) {
    if (!opts) return 0U;
    if (opts->color_mode == PRN_PDF_COLOR_GRAY8 || opts->color_mode == PRN_PDF_COLOR_MONO1) return 1U;
    if (opts->color_mode == PRN_PDF_COLOR_FORCE_RGB) return 0U;
    return pv_is_mono_argb(argb, w, h);
}

/* 1. Epson ESC/P2 */
static void enc_epson_escp2_raster(pv_buf_t *b, const ULONG *argb, uint32_t w, uint32_t h,
                                   uint8_t is_mono, const prn_pdl_opts_t *opts) {
    static const uint8_t cmd_init[] = { 0x1B, '@' };
    static const uint8_t cmd_gfx[]  = { 0x1B, '(', 'G', 0x01, 0x00, 0x01 };
    uint8_t unit = opts->quality ? 0x0AU : 0x18U;
    uint8_t cmd_u[] = { 0x1B, '(', 'U', 0x01, 0x00, unit };
    uint16_t plen = (opts->paper_size == 1U) ? 3960U : 4209U;
    uint8_t cmd_c[] = { 0x1B, '(', 'C', 0x02, 0x00, (uint8_t)(plen & 0xFFU), (uint8_t)(plen >> 8) };
    uint16_t top = 60U, bot = (uint16_t)(plen - 60U);
    uint8_t cmd_m[] = { 0x1B, '(', 'c', 0x04, 0x00,
                        (uint8_t)(top & 0xFFU), (uint8_t)(top >> 8),
                        (uint8_t)(bot & 0xFFU), (uint8_t)(bot >> 8) };
    uint8_t cmd_k[] = { 0x1B, '(', 'K', 0x02, 0x00, 0x00, (uint8_t)(is_mono ? 0x01U : 0x02U) };
    uint8_t cmd_v[] = { 0x1B, '(', 'v', 0x02, 0x00, 0x01, 0x00 };

    pvb_bytes(b, cmd_init, sizeof(cmd_init));
    pvb_bytes(b, cmd_gfx, sizeof(cmd_gfx));
    pvb_bytes(b, cmd_u, sizeof(cmd_u));
    pvb_bytes(b, cmd_c, sizeof(cmd_c));
    pvb_bytes(b, cmd_m, sizeof(cmd_m));
    pvb_bytes(b, cmd_k, sizeof(cmd_k));

    uint32_t row_b = (w + 7U) >> 3;
    uint8_t *plane = (uint8_t *)wb_malloc(row_b);
    if (!plane) { b->oom = 1; return; }
    static const uint8_t planes_cmyk[4] = { 0x00U, 0x02U, 0x01U, 0x04U }; /* K, C, M, Y */
    uint32_t np = is_mono ? 1U : 4U;

    for (uint32_t y = 0; y < h && !b->oom; y++) {
        for (uint32_t pi = 0; pi < np; pi++) {
            wb_memset(plane, 0, row_b);
            uint8_t pc = planes_cmyk[pi];
            for (uint32_t x = 0; x < w; x++) {
                uint32_t px = (uint32_t)argb[(size_t)y * w + x];
                uint8_t r = (uint8_t)((px >> 16) & 0xFFU);
                uint8_t g = (uint8_t)((px >> 8) & 0xFFU);
                uint8_t bl = (uint8_t)(px & 0xFFU);
                uint8_t ink = 0;
                if (is_mono) {
                    ink = pv_dither_bit(pv_luma(r, g, bl), x, y, opts->dither_mode);
                } else {
                    uint8_t cc, mm, yy, kk;
                    pv_rgb_to_cmyk(r, g, bl, &cc, &mm, &yy, &kk);
                    uint8_t v = (pc == 0U) ? kk : (pc == 2U) ? cc : (pc == 1U) ? mm : yy;
                    ink = pv_dither_bit((uint8_t)(255U - v), x, y, opts->dither_mode);
                }
                if (ink) plane[x >> 3] |= (uint8_t)(0x80U >> (x & 7U));
            }
            if (!is_mono) {
                uint8_t cmd_r[] = { 0x1B, '(', 'r', 0x02, 0x00, 0x00, pc };
                pvb_bytes(b, cmd_r, sizeof(cmd_r));
            }
            uint8_t cmd_dot[] = { 0x1B, '.', 0x00U, unit, unit, 0x01U,
                                  (uint8_t)(w & 0xFFU), (uint8_t)(w >> 8) };
            pvb_bytes(b, cmd_dot, sizeof(cmd_dot));
            pvb_bytes(b, plane, row_b);
            pvb_u8(b, '\r');
        }
        pvb_bytes(b, cmd_v, sizeof(cmd_v));
    }
    wb_free(plane);
    pvb_u8(b, '\f');
    pvb_bytes(b, cmd_init, sizeof(cmd_init));
}

/* 2. Epson ESC/P-R (EJL 1284.4 + REMOTE1 + ESC q packets) */
static void enc_epson_escpr_raster(pv_buf_t *b, const ULONG *argb, uint32_t w, uint32_t h,
                                   uint8_t is_mono, const prn_pdl_opts_t *opts) {
    static const uint8_t ejl[] = {
        0x00, 0x00, 0x00, 0x1B, 0x01, '@', 'E', 'J', 'L', ' ', '1', '2', '8', '4', '.', '4', '\n',
        '@', 'E', 'J', 'L', ' ', ' ', ' ', ' ', ' ', '\n', 0x1B, '@'
    };
    static const uint8_t rem[] = {
        0x1B, '(', 'R', 0x08, 0x00, 0x00, 'R', 'E', 'M', 'O', 'T', 'E', '1',
        0x1B, 0x00, 0x00, 0x00
    };
    pvb_bytes(b, ejl, sizeof(ejl));
    pvb_bytes(b, rem, sizeof(rem));

    /* ESC q 'st' start job */
    pvb_u8(b, 0x1B); pvb_u8(b, 'q'); pvb_str(b, "st");
    pvb_u32_le(b, 6U);
    pvb_u16_le(b, pv_opts_dpi(opts));
    pvb_u8(b, is_mono ? 0x01U : 0x00U);
    pvb_u8(b, opts->copies ? opts->copies : 1U);
    pvb_u16_le(b, (uint16_t)opts->paper_size);

    /* ESC q 'sp' start page */
    pvb_u8(b, 0x1B); pvb_u8(b, 'q'); pvb_str(b, "sp");
    pvb_u32_le(b, 8U);
    pvb_u32_le(b, w);
    pvb_u32_le(b, h);

    /* ESC q 'ds' band payload (PackBits RGB24 or Gray8) */
    uint32_t bpp = is_mono ? 1U : 3U;
    uint32_t row_len = w * bpp;
    uint8_t *row = (uint8_t *)wb_malloc(row_len);
    pv_buf_t rle;
    pvb_init(&rle, row_len + 32U);
    if (!row || rle.oom) {
        if (row) wb_free(row);
        pvb_free(&rle);
        b->oom = 1;
        return;
    }
    for (uint32_t y = 0; y < h && !b->oom; y++) {
        for (uint32_t x = 0; x < w; x++) {
            uint32_t px = (uint32_t)argb[(size_t)y * w + x];
            uint8_t r = (uint8_t)((px >> 16) & 0xFFU);
            uint8_t g = (uint8_t)((px >> 8) & 0xFFU);
            uint8_t bl = (uint8_t)(px & 0xFFU);
            if (is_mono) row[x] = pv_luma(r, g, bl);
            else { row[x * 3U] = r; row[x * 3U + 1U] = g; row[x * 3U + 2U] = bl; }
        }
        rle.len = 0;
        pv_packbits_tiff(&rle, row, row_len);
        pvb_u8(b, 0x1B); pvb_u8(b, 'q'); pvb_str(b, "ds");
        pvb_u32_le(b, 4U + rle.len);
        pvb_u16_le(b, (uint16_t)y);
        pvb_u16_le(b, (uint16_t)bpp);
        pvb_bytes(b, rle.data, rle.len);
    }
    wb_free(row);
    pvb_free(&rle);

    /* ESC q 'ep' & 'ej' */
    pvb_u8(b, 0x1B); pvb_u8(b, 'q'); pvb_str(b, "ep"); pvb_u32_le(b, 0U);
    pvb_u8(b, 0x1B); pvb_u8(b, 'q'); pvb_str(b, "ej"); pvb_u32_le(b, 0U);
    pvb_u8(b, '\f');
    pvb_u8(b, 0x1B); pvb_u8(b, '@');
}

/* 3. HP PCL 3 / PCL 3 GUI */
static void enc_hp_pcl3_raster(pv_buf_t *b, const ULONG *argb, uint32_t w, uint32_t h,
                               uint8_t is_mono, const prn_pdl_opts_t *opts) {
    uint16_t dpi = pv_opts_dpi(opts);
    uint8_t paper = (opts->paper_size == 1U) ? 2U : 26U; /* Letter=2, A4=26 */
    uint8_t orient = opts->orientation ? 1U : 0U;
    uint8_t copies = opts->copies ? opts->copies : 1U;

    pvb_str(b, "\x1B%-12345X@PJL JOB NAME=\"AmigaOS68k\"\r\n");
    pvb_str(b, "@PJL ENTER LANGUAGE=PCL3GUI\r\n");
    pvb_printf(b, "\x1B" "E\x1B&l%uA\x1B&l%uO\x1B&l%uX\x1B*t%uR\x1B*r%uS\x1B*r%uT\x1B*r%uU\x1B*r1A\x1B*b2M",
               (unsigned)paper, (unsigned)orient, (unsigned)copies, (unsigned)dpi,
               (unsigned)w, (unsigned)h, (unsigned)(is_mono ? 1U : 3U));

    uint32_t row_b = (w + 7U) >> 3;
    uint8_t *plane = (uint8_t *)wb_malloc(row_b);
    pv_buf_t rle;
    pvb_init(&rle, row_b + 32U);
    if (!plane || rle.oom) {
        if (plane) wb_free(plane);
        pvb_free(&rle);
        b->oom = 1;
        return;
    }
    uint32_t np = is_mono ? 1U : 3U;
    for (uint32_t y = 0; y < h && !b->oom; y++) {
        for (uint32_t pi = 0; pi < np; pi++) {
            wb_memset(plane, 0, row_b);
            for (uint32_t x = 0; x < w; x++) {
                uint32_t px = (uint32_t)argb[(size_t)y * w + x];
                uint8_t r = (uint8_t)((px >> 16) & 0xFFU);
                uint8_t g = (uint8_t)((px >> 8) & 0xFFU);
                uint8_t bl = (uint8_t)(px & 0xFFU);
                uint8_t dot = 0;
                if (is_mono) dot = pv_dither_bit(pv_luma(r, g, bl), x, y, opts->dither_mode);
                else {
                    uint8_t ch = (pi == 0U) ? r : (pi == 1U) ? g : bl;
                    dot = (ch >= 128U) ? 1U : 0U;
                }
                if (dot) plane[x >> 3] |= (uint8_t)(0x80U >> (x & 7U));
            }
            rle.len = 0;
            pv_packbits_tiff(&rle, plane, row_b);
            pvb_printf(b, "\x1B*b%u%c", (unsigned)rle.len, (pi + 1U == np) ? 'W' : 'V');
            pvb_bytes(b, rle.data, rle.len);
        }
    }
    wb_free(plane);
    pvb_free(&rle);
    pvb_str(b, "\x1B*rC\f\x1B" "E\x1B%-12345X@PJL EOJ\r\n\x1B%-12345X");
}

/* 4. HP PCL 5c / PJL (Configure Image Data + PackBits) */
static void enc_hp_pcl5_raster(pv_buf_t *b, const ULONG *argb, uint32_t w, uint32_t h,
                               uint8_t is_mono, const prn_pdl_opts_t *opts) {
    uint16_t dpi = pv_opts_dpi(opts);
    uint8_t paper = (opts->paper_size == 1U) ? 2U : 26U;
    uint8_t orient = opts->orientation ? 1U : 0U;
    uint8_t copies = opts->copies ? opts->copies : 1U;

    pvb_str(b, "\x1B%-12345X@PJL JOB NAME=\"AmigaOS68k\"\r\n");
    pvb_printf(b, "@PJL SET RESOLUTION=%u\r\n@PJL SET RENDERMODE=%s\r\n@PJL SET COPIES=%u\r\n",
               (unsigned)dpi, is_mono ? "GRAYSCALE" : "COLOR", (unsigned)copies);
    pvb_str(b, "@PJL ENTER LANGUAGE=PCL\r\n");
    pvb_printf(b, "\x1B" "E\x1B&l%uA\x1B&l%uO\x1B&l%uX\x1B*t%uR\x1B*v6W",
               (unsigned)paper, (unsigned)orient, (unsigned)copies, (unsigned)dpi);
    /* Configure Image Data (6 bytes): space, encoding, bpi, bpc1, bpc2, bpc3 */
    uint8_t cid[6];
    cid[0] = is_mono ? 0x01U : 0x00U; /* 1=CMY/Gray-like indexed, 0=RGB */
    cid[1] = 0x03U;                   /* Direct by pixel */
    cid[2] = 0x00U;
    cid[3] = 0x08U;
    cid[4] = 0x08U;
    cid[5] = 0x08U;
    pvb_bytes(b, cid, 6U);
    pvb_printf(b, "\x1B*r%uS\x1B*r%uT\x1B*r1A\x1B*b2M", (unsigned)w, (unsigned)h);

    uint32_t bpp = is_mono ? 1U : 3U;
    uint32_t row_len = w * bpp;
    uint8_t *row = (uint8_t *)wb_malloc(row_len);
    pv_buf_t rle;
    pvb_init(&rle, row_len + 32U);
    if (!row || rle.oom) {
        if (row) wb_free(row);
        pvb_free(&rle);
        b->oom = 1;
        return;
    }
    for (uint32_t y = 0; y < h && !b->oom; y++) {
        for (uint32_t x = 0; x < w; x++) {
            uint32_t px = (uint32_t)argb[(size_t)y * w + x];
            uint8_t r = (uint8_t)((px >> 16) & 0xFFU);
            uint8_t g = (uint8_t)((px >> 8) & 0xFFU);
            uint8_t bl = (uint8_t)(px & 0xFFU);
            if (is_mono) row[x] = pv_luma(r, g, bl);
            else { row[x * 3U] = r; row[x * 3U + 1U] = g; row[x * 3U + 2U] = bl; }
        }
        rle.len = 0;
        pv_packbits_tiff(&rle, row, row_len);
        pvb_printf(b, "\x1B*b%uW", (unsigned)rle.len);
        pvb_bytes(b, rle.data, rle.len);
    }
    wb_free(row);
    pvb_free(&rle);
    pvb_str(b, "\x1B*rC\f\x1B" "E\x1B%-12345X@PJL EOJ\r\n\x1B%-12345X");
}

/* 5. Canon BJ / BJC / PIXMA */
static void enc_canon_bjc_raster(pv_buf_t *b, const ULONG *argb, uint32_t w, uint32_t h,
                                 uint8_t is_mono, const prn_pdl_opts_t *opts) {
    uint16_t dpi = pv_opts_dpi(opts);
    static const uint8_t bj_init[] = { 0x1B, '[', 'K', 0x02, 0x00, 0x00, 0x0F };
    static const uint8_t bj_a[]    = { 0x1B, '(', 'a', 0x01, 0x00, 0x01 };
    static const uint8_t bj_b[]    = { 0x1B, '(', 'b', 0x01, 0x00, 0x00 };
    uint8_t bj_c[] = { 0x1B, '(', 'c', 0x03, 0x00, 0x00, (uint8_t)(is_mono ? 0x01U : 0x02U), (uint8_t)(opts->quality ? 0x02U : 0x01U) };
    uint8_t bj_d[] = { 0x1B, '(', 'd', 0x04, 0x00, (uint8_t)(dpi >> 8), (uint8_t)(dpi & 0xFFU), (uint8_t)(dpi >> 8), (uint8_t)(dpi & 0xFFU) };
    uint8_t bj_l[] = { 0x1B, '(', 'l', 0x02, 0x00, 0x01, (uint8_t)(opts->paper_size == 1U ? 0x01U : 0x03U) };
    uint32_t pw = 0, ph = 0;
    pv_opts_paper_pt(opts, &pw, &ph);
    uint8_t bj_p[] = { 0x1B, '(', 'p', 0x04, 0x00, (uint8_t)(ph >> 8), (uint8_t)(ph & 0xFFU), (uint8_t)(pw >> 8), (uint8_t)(pw & 0xFFU) };
    static const uint8_t bj_e[] = { 0x1B, '(', 'e', 0x02, 0x00, 0x00, 0x01 };

    pvb_bytes(b, bj_init, sizeof(bj_init));
    pvb_bytes(b, bj_a, sizeof(bj_a));
    pvb_str(b, "BJLSTART\nControlMode=Common\nBJLEND\n");
    pvb_bytes(b, bj_b, sizeof(bj_b));
    pvb_bytes(b, bj_c, sizeof(bj_c));
    pvb_bytes(b, bj_d, sizeof(bj_d));
    pvb_bytes(b, bj_l, sizeof(bj_l));
    pvb_bytes(b, bj_p, sizeof(bj_p));

    uint32_t row_b = (w + 7U) >> 3;
    uint8_t *plane = (uint8_t *)wb_malloc(row_b);
    if (!plane) { b->oom = 1; return; }
    static const uint8_t pchars[4] = { 'K', 'C', 'M', 'Y' };
    uint32_t np = is_mono ? 1U : 4U;

    for (uint32_t y = 0; y < h && !b->oom; y++) {
        for (uint32_t pi = 0; pi < np; pi++) {
            wb_memset(plane, 0, row_b);
            for (uint32_t x = 0; x < w; x++) {
                uint32_t px = (uint32_t)argb[(size_t)y * w + x];
                uint8_t r = (uint8_t)((px >> 16) & 0xFFU);
                uint8_t g = (uint8_t)((px >> 8) & 0xFFU);
                uint8_t bl = (uint8_t)(px & 0xFFU);
                uint8_t ink = 0;
                if (is_mono) ink = pv_dither_bit(pv_luma(r, g, bl), x, y, opts->dither_mode);
                else {
                    uint8_t cc, mm, yy, kk;
                    pv_rgb_to_cmyk(r, g, bl, &cc, &mm, &yy, &kk);
                    uint8_t v = (pi == 0U) ? kk : (pi == 1U) ? cc : (pi == 2U) ? mm : yy;
                    ink = pv_dither_bit((uint8_t)(255U - v), x, y, opts->dither_mode);
                }
                if (ink) plane[x >> 3] |= (uint8_t)(0x80U >> (x & 7U));
            }
            uint16_t cmd_len = (uint16_t)(row_b + 1U);
            uint8_t hdr_a[] = { 0x1B, '(', 'A', (uint8_t)(cmd_len & 0xFFU), (uint8_t)(cmd_len >> 8), pchars[pi] };
            pvb_bytes(b, hdr_a, sizeof(hdr_a));
            pvb_bytes(b, plane, row_b);
        }
        pvb_bytes(b, bj_e, sizeof(bj_e));
    }
    wb_free(plane);
    pvb_u8(b, '\f');
    pvb_u8(b, 0x1B); pvb_u8(b, '@');
}

/* 6. PWG Raster RaS2 (1796-byte BE header + PWG PackBits scanlines) */
static void enc_pwg_raster(pv_buf_t *b, const ULONG *argb, uint32_t w, uint32_t h,
                           uint8_t is_mono, const prn_pdl_opts_t *opts) {
    uint16_t dpi = pv_opts_dpi(opts);
    uint32_t pw = 0, ph = 0;
    pv_opts_paper_pt(opts, &pw, &ph);
    uint32_t bpp = is_mono ? 1U : 3U;

    pvb_str(b, "RaS2");
    uint8_t hdr[1796];
    wb_memset(hdr, 0, sizeof(hdr));
    pv_copy_str((char *)(hdr + 0), 64, "PwgRaster");
    pv_copy_str((char *)(hdr + 64), 64, "white");
    pv_copy_str((char *)(hdr + 128), 64, "stationery");
    pv_wr32_be(hdr + 276, dpi);
    pv_wr32_be(hdr + 280, dpi);
    pv_wr32_be(hdr + 340, opts->copies ? opts->copies : 1U);
    pv_wr32_be(hdr + 352, pw);
    pv_wr32_be(hdr + 356, ph);
    pv_wr32_be(hdr + 372, w);
    pv_wr32_be(hdr + 376, h);
    pv_wr32_be(hdr + 384, 8U);
    pv_wr32_be(hdr + 388, bpp * 8U);
    pv_wr32_be(hdr + 392, w * bpp);
    pv_wr32_be(hdr + 396, 0U);                    /* Chunky */
    pv_wr32_be(hdr + 400, is_mono ? 18U : 19U);   /* SGRAY=18, SRGB=19 */
    pv_wr32_be(hdr + 420, bpp);                   /* NumColors */
    pv_wr32_be(hdr + 428, pw);
    pv_wr32_be(hdr + 432, ph);
    pv_wr32_be(hdr + 452, 1U);                    /* TotalPageCount */
    pv_wr32_be(hdr + 456, 1U);                    /* CrossFeedTransform */
    pv_wr32_be(hdr + 460, 1U);                    /* FeedTransform */
    pv_copy_str((char *)(hdr + 1668), 64, "perceptual");
    pv_copy_str((char *)(hdr + 1732), 64, (opts->paper_size == 1U) ? "na_letter_8.5x11in" : "iso_a4_210x297mm");
    pvb_bytes(b, hdr, sizeof(hdr));

    uint8_t *row = (uint8_t *)wb_malloc(w * bpp);
    if (!row) { b->oom = 1; return; }
    for (uint32_t y = 0; y < h && !b->oom; y++) {
        for (uint32_t x = 0; x < w; x++) {
            uint32_t px = (uint32_t)argb[(size_t)y * w + x];
            uint8_t r = (uint8_t)((px >> 16) & 0xFFU);
            uint8_t g = (uint8_t)((px >> 8) & 0xFFU);
            uint8_t bl = (uint8_t)(px & 0xFFU);
            if (is_mono) row[x] = pv_luma(r, g, bl);
            else { row[x * 3U] = r; row[x * 3U + 1U] = g; row[x * 3U + 2U] = bl; }
        }
        pvb_u8(b, 0x00U); /* PWG line repeat count = 1 line */
        pv_packbits_pwg(b, row, w, bpp);
    }
    wb_free(row);
}

static uint8_t pv_vendor_for_drv(uint8_t drv) {
    if (drv == PRN_DRV_EPSON_ESCP2 || drv == PRN_DRV_EPSON_ESCPR || drv == PRN_DRV_ESCP2) return PRN_VENDOR_EPSON;
    if (drv == PRN_DRV_HP_PCL3 || drv == PRN_DRV_HP_PCL5) return PRN_VENDOR_HP;
    if (drv == PRN_DRV_CANON_BJC || drv == PRN_DRV_CANON_PWG) return PRN_VENDOR_CANON;
    return PRN_VENDOR_GENERIC;
}

int prn_vendor_encode_image(const ULONG *argb, uint32_t w, uint32_t h,
                            const prn_pdl_opts_t *opts,
                            uint8_t **out_buf, uint32_t *out_len,
                            prn_pdl_job_t *job_out) {
    if (!argb || w == 0 || h == 0 || !out_buf || !out_len) return -1;
    prn_pdl_opts_t lo;
    if (opts) lo = *opts;
    else { wb_memset(&lo, 0, sizeof(lo)); lo.driver_mode = PRN_DRV_EPSON_ESCP2; lo.quality = 1; lo.copies = 1; }
    if (!lo.copies) lo.copies = 1;

    uint32_t max_w = lo.quality ? 640U : 320U;
    if (max_w > 1024U) max_w = 1024U;
    ULONG *scaled = NULL;
    uint32_t sw = w, sh = h;
    const ULONG *src = argb;
    if (w > max_w || h > 1024U) {
        if (pv_scale_argb(argb, w, h, max_w, &scaled, &sw, &sh) != 0) return -1;
        src = scaled;
    }

    uint8_t is_mono = pv_resolve_mono(src, sw, sh, &lo);
    pv_buf_t b;
    pvb_init(&b, sw * sh + 4096U);

    switch (lo.driver_mode) {
        case PRN_DRV_EPSON_ESCPR: enc_epson_escpr_raster(&b, src, sw, sh, is_mono, &lo); break;
        case PRN_DRV_HP_PCL3:     enc_hp_pcl3_raster(&b, src, sw, sh, is_mono, &lo); break;
        case PRN_DRV_HP_PCL5:     enc_hp_pcl5_raster(&b, src, sw, sh, is_mono, &lo); break;
        case PRN_DRV_CANON_BJC:   enc_canon_bjc_raster(&b, src, sw, sh, is_mono, &lo); break;
        case PRN_DRV_CANON_PWG:   enc_pwg_raster(&b, src, sw, sh, is_mono, &lo); break;
        case PRN_DRV_ESCP2:
        case PRN_DRV_EPSON_ESCP2:
        default:                  enc_epson_escp2_raster(&b, src, sw, sh, is_mono, &lo); break;
    }

    if (scaled) wb_free(scaled);
    if (b.oom || !b.data) { pvb_free(&b); return -1; }

    *out_buf = b.data;
    *out_len = b.len;
    if (job_out) {
        wb_memset(job_out, 0, sizeof(*job_out));
        job_out->driver_mode = lo.driver_mode;
        job_out->vendor = pv_vendor_for_drv(lo.driver_mode);
        job_out->is_mono = is_mono;
        job_out->bpc = (lo.driver_mode == PRN_DRV_EPSON_ESCPR || lo.driver_mode == PRN_DRV_HP_PCL5 ||
                        lo.driver_mode == PRN_DRV_CANON_PWG) ? 8U : 1U;
        job_out->is_text = 0;
        job_out->copies = lo.copies;
        job_out->dpi = pv_opts_dpi(&lo);
        job_out->img_w = sw;
        job_out->img_h = sh;
        job_out->out_bytes = b.len;
        pv_copy_str(job_out->fmt_name, sizeof(job_out->fmt_name), prn_vendor_driver_name(lo.driver_mode));
    }
    return 0;
}

static void pv_append_crlf_text(pv_buf_t *b, const char *text, uint32_t len) {
    for (uint32_t i = 0; i < len && !b->oom; i++) {
        uint8_t c = (uint8_t)text[i];
        if (c == '\n') { pvb_u8(b, '\r'); pvb_u8(b, '\n'); }
        else if (c != '\r') pvb_u8(b, c);
    }
}

int prn_vendor_encode_text(const char *text, uint32_t len,
                           const prn_pdl_opts_t *opts,
                           uint8_t **out_buf, uint32_t *out_len,
                           prn_pdl_job_t *job_out) {
    if (!text || !out_buf || !out_len) return -1;
    prn_pdl_opts_t lo;
    if (opts) lo = *opts;
    else { wb_memset(&lo, 0, sizeof(lo)); lo.driver_mode = PRN_DRV_EPSON_ESCP2; lo.quality = 1; lo.copies = 1; }
    if (!lo.copies) lo.copies = 1;

    if (lo.driver_mode == PRN_DRV_CANON_PWG) {
        ULONG *px = NULL;
        uint32_t pw = 0, ph = 0;
        if (pv_render_text_argb(text, len, &px, &pw, &ph) != 0) return -1;
        lo.color_mode = PRN_PDF_COLOR_GRAY8;
        int rc = prn_vendor_encode_image(px, pw, ph, &lo, out_buf, out_len, job_out);
        wb_free(px);
        if (rc == 0 && job_out) job_out->is_text = 1;
        return rc;
    }

    pv_buf_t b;
    pvb_init(&b, len + 512U);
    uint8_t paper = (lo.paper_size == 1U) ? 2U : 26U;
    uint16_t dpi = pv_opts_dpi(&lo);

    switch (lo.driver_mode) {
        case PRN_DRV_EPSON_ESCPR: {
            static const uint8_t ejl[] = {
                0x00, 0x00, 0x00, 0x1B, 0x01, '@', 'E', 'J', 'L', ' ', '1', '2', '8', '4', '.', '4', '\n',
                '@', 'E', 'J', 'L', ' ', ' ', ' ', ' ', ' ', '\n', 0x1B, '@'
            };
            static const uint8_t rem[] = {
                0x1B, '(', 'R', 0x08, 0x00, 0x00, 'R', 'E', 'M', 'O', 'T', 'E', '1',
                0x1B, 0x00, 0x00, 0x00
            };
            pvb_bytes(&b, ejl, sizeof(ejl));
            pvb_bytes(&b, rem, sizeof(rem));
            pvb_u8(&b, 0x1B); pvb_u8(&b, 'q'); pvb_str(&b, "st");
            pvb_u32_le(&b, 6U); pvb_u16_le(&b, dpi); pvb_u8(&b, 1U); pvb_u8(&b, lo.copies); pvb_u16_le(&b, lo.paper_size);
            pvb_u8(&b, 0x1B); pvb_u8(&b, 'q'); pvb_str(&b, "sd");
            pvb_u32_le(&b, len);
            pvb_bytes(&b, text, len);
            pvb_u8(&b, 0x1B); pvb_u8(&b, 'q'); pvb_str(&b, "ej"); pvb_u32_le(&b, 0U);
            pvb_u8(&b, '\f'); pvb_u8(&b, 0x1B); pvb_u8(&b, '@');
            break;
        }
        case PRN_DRV_HP_PCL3:
        case PRN_DRV_HP_PCL5:
            pvb_str(&b, "\x1B%-12345X@PJL JOB NAME=\"AmigaOS68k\"\r\n");
            if (lo.driver_mode == PRN_DRV_HP_PCL5) {
                pvb_printf(&b, "@PJL SET RESOLUTION=%u\r\n@PJL SET RENDERMODE=GRAYSCALE\r\n@PJL SET COPIES=%u\r\n",
                           (unsigned)dpi, (unsigned)lo.copies);
            }
            pvb_str(&b, "@PJL ENTER LANGUAGE=PCL\r\n");
            pvb_printf(&b, "\x1B" "E\x1B&l%uA\x1B&l%uO\x1B&l%uX\x1B&k2G\x1B(s0p10h0s0b4099T",
                       (unsigned)paper, (unsigned)(lo.orientation ? 1U : 0U), (unsigned)lo.copies);
            pvb_bytes(&b, text, len);
            pvb_str(&b, "\f\x1B" "E\x1B%-12345X@PJL EOJ\r\n\x1B%-12345X");
            break;
        case PRN_DRV_CANON_BJC: {
            static const uint8_t bj_init[] = { 0x1B, '[', 'K', 0x02, 0x00, 0x00, 0x0F };
            uint8_t bj_l[] = { 0x1B, '(', 'l', 0x02, 0x00, 0x01, (uint8_t)(lo.paper_size == 1U ? 0x01U : 0x03U) };
            pvb_bytes(&b, bj_init, sizeof(bj_init));
            pvb_str(&b, "BJLSTART\nControlMode=Common\nBJLEND\n");
            pvb_bytes(&b, bj_l, sizeof(bj_l));
            pv_append_crlf_text(&b, text, len);
            pvb_u8(&b, '\f'); pvb_u8(&b, 0x1B); pvb_u8(&b, '@');
            break;
        }
        case PRN_DRV_ESCP2:
        case PRN_DRV_EPSON_ESCP2:
        default: {
            uint8_t init[] = { 0x1B, '@', 0x1B, 'x', (uint8_t)(lo.quality ? 1U : 0U) };
            pvb_bytes(&b, init, sizeof(init));
            pv_append_crlf_text(&b, text, len);
            pvb_str(&b, "\r\n\f\x1B@");
            break;
        }
    }

    if (b.oom || !b.data) { pvb_free(&b); return -1; }
    *out_buf = b.data;
    *out_len = b.len;
    if (job_out) {
        wb_memset(job_out, 0, sizeof(*job_out));
        job_out->driver_mode = lo.driver_mode;
        job_out->vendor = pv_vendor_for_drv(lo.driver_mode);
        job_out->is_mono = 1;
        job_out->bpc = 8;
        job_out->is_text = 1;
        job_out->copies = lo.copies;
        job_out->dpi = dpi;
        job_out->out_bytes = b.len;
        pv_copy_str(job_out->fmt_name, sizeof(job_out->fmt_name), prn_vendor_driver_name(lo.driver_mode));
    }
    return 0;
}

int prn_vendor_encode_file(const char *src_path, const uint8_t *raw_data, uint32_t raw_len,
                           const prn_pdl_opts_t *opts,
                           uint8_t **out_buf, uint32_t *out_len,
                           prn_pdl_job_t *job_out) {
    uint8_t *owned = NULL;
    const uint8_t *data = raw_data;
    uint32_t len = raw_len;
    if (!data) {
        if (!src_path || !src_path[0]) return -1;
        if (wb_file_read_all(src_path, &owned, &len) != 0) return -1;
        data = owned;
    }

    int rc = -1;
    dt_object_t *dto = dt_open_memory(src_path ? src_path : "document", data, len);
    if (dto) {
        if ((dto->dt_GroupID == GID_PICTURE || dto->dt_GroupID == GID_ANIMATION) &&
            dto->pic_argb && dto->pic_w && dto->pic_h) {
            rc = prn_vendor_encode_image(dto->pic_argb, dto->pic_w, dto->pic_h, opts, out_buf, out_len, job_out);
        } else if (dto->text_buf) {
            rc = prn_vendor_encode_text(dto->text_buf, dto->text_len, opts, out_buf, out_len, job_out);
        }
        DisposeDTObject(dto);
    } else {
        rc = prn_vendor_encode_text((const char *)data, len, opts, out_buf, out_len, job_out);
    }
    if (owned) wb_free(owned);
    return rc;
}

static const char *pv_basename(const char *path) {
    if (!path || !path[0]) return "Document";
    const char *base = path;
    for (const char *p = path; *p; p++) {
        if (*p == '/' || *p == '\\' || *p == ':') base = p + 1;
    }
    return base[0] ? base : path;
}

static void pv_apply_preview_colors(ULONG *px, uint32_t w, uint32_t h,
                                    const prn_pdl_opts_t *opts,
                                    uint8_t *mono_out, uint8_t *bpc_out) {
    uint8_t is_mono = pv_resolve_mono(px, w, h, opts);
    uint8_t drv = opts->driver_mode;
    int bilevel_drv = (drv == PRN_DRV_ESCP2 || drv == PRN_DRV_EPSON_ESCP2 ||
                       drv == PRN_DRV_HP_PCL3 || drv == PRN_DRV_CANON_BJC);
    uint8_t bpc = 8U;
    if (opts->color_mode == PRN_PDF_COLOR_MONO1 || (is_mono && bilevel_drv)) {
        is_mono = 1U;
        bpc = 1U;
        for (uint32_t y = 0; y < h; y++) {
            for (uint32_t x = 0; x < w; x++) {
                uint32_t c = (uint32_t)px[(size_t)y * w + x];
                uint8_t luma = pv_luma((uint8_t)((c >> 16) & 0xFFU),
                                       (uint8_t)((c >> 8) & 0xFFU),
                                       (uint8_t)(c & 0xFFU));
                px[(size_t)y * w + x] = pv_dither_bit(luma, x, y, opts->dither_mode)
                                        ? 0xFF101010UL : 0xFFFFFFFFUL;
            }
        }
    } else if (is_mono) {
        bpc = 8U;
        uint32_t n = w * h;
        for (uint32_t i = 0; i < n; i++) {
            uint32_t c = (uint32_t)px[i];
            uint32_t luma = pv_luma((uint8_t)((c >> 16) & 0xFFU),
                                    (uint8_t)((c >> 8) & 0xFFU),
                                    (uint8_t)(c & 0xFFU));
            px[i] = 0xFF000000UL | (luma << 16) | (luma << 8) | luma;
        }
    }
    if (mono_out) *mono_out = is_mono;
    if (bpc_out) *bpc_out = bpc;
}

int prn_vendor_render_preview(const char *src_path, const uint8_t *raw_data, uint32_t raw_len,
                              const ULONG *src_argb, uint32_t src_w, uint32_t src_h,
                              const prn_pdl_opts_t *opts,
                              prn_preview_info_t *info_out,
                              ULONG **out_argb, uint32_t *out_w, uint32_t *out_h,
                              char **out_text, uint32_t *out_text_len) {
    if (out_argb) *out_argb = NULL;
    if (out_w) *out_w = 0;
    if (out_h) *out_h = 0;
    if (out_text) *out_text = NULL;
    if (out_text_len) *out_text_len = 0;
    if (info_out) wb_memset(info_out, 0, sizeof(*info_out));

    prn_pdl_opts_t lo;
    if (opts) lo = *opts;
    else { wb_memset(&lo, 0, sizeof(lo)); lo.driver_mode = PRN_DRV_PDF; lo.quality = 1; lo.copies = 1; lo.margin_pt = 36; }
    if (!lo.copies) lo.copies = 1;
    if (!lo.margin_pt) lo.margin_pt = 36;

    uint32_t pw = 0, ph = 0;
    pv_opts_paper_pt(&lo, &pw, &ph);
    uint16_t dpi = pv_opts_dpi(&lo);

    ULONG *prev_px = NULL;
    uint32_t prev_w = 0, prev_h = 0;
    char *prev_txt = NULL;
    uint32_t prev_tlen = 0;
    uint8_t is_mono = 0, bpc = 8, is_text = 0;
    uint16_t pages = 1;
    uint32_t est_bytes = 0;
    char title[96];
    pv_copy_str(title, sizeof(title), (lo.title && lo.title[0]) ? lo.title : pv_basename(src_path));

    if (src_argb && src_w > 0 && src_h > 0) {
        if (pv_scale_argb(src_argb, src_w, src_h, 320U, &prev_px, &prev_w, &prev_h) != 0) return -1;
        pv_apply_preview_colors(prev_px, prev_w, prev_h, &lo, &is_mono, &bpc);
        est_bytes = (prev_w * prev_h * (bpc == 1U ? 1U : (is_mono ? 8U : 24U))) / 8U + 2048U;
    } else {
        uint8_t *owned = NULL;
        const uint8_t *data = raw_data;
        uint32_t len = raw_len;
        if (!data) {
            if (!src_path || !src_path[0]) return -1;
            if (wb_file_read_all(src_path, &owned, &len) != 0) return -1;
            data = owned;
        }
        if (len >= 5U && wb_memcmp(data, "%PDF-", 5) == 0) {
            prn_pdf_result_t pinfo;
            wb_memset(&pinfo, 0, sizeof(pinfo));
            if (prn_pdf_decode_preview(data, len, &pinfo, &prev_px, &prev_w, &prev_h,
                                       &prev_txt, &prev_tlen) != 0) {
                if (owned) wb_free(owned);
                return -1;
            }
            if (pinfo.title[0]) pv_copy_str(title, sizeof(title), pinfo.title);
            pages = pinfo.pages ? pinfo.pages : 1U;
            est_bytes = pinfo.pdf_bytes ? pinfo.pdf_bytes : len;
            if (prev_px && prev_w && prev_h) {
                pv_apply_preview_colors(prev_px, prev_w, prev_h, &lo, &is_mono, &bpc);
            } else {
                is_text = 1;
                is_mono = (lo.color_mode == PRN_PDF_COLOR_GRAY8 || lo.color_mode == PRN_PDF_COLOR_MONO1 ||
                           lo.driver_mode == PRN_DRV_RAW) ? 1U : pinfo.is_mono;
            }
        } else {
            dt_object_t *dto = dt_open_memory(src_path ? src_path : "document", data, len);
            if (dto && (dto->dt_GroupID == GID_PICTURE || dto->dt_GroupID == GID_ANIMATION) &&
                dto->pic_argb && dto->pic_w && dto->pic_h) {
                if (pv_scale_argb(dto->pic_argb, dto->pic_w, dto->pic_h, 320U,
                                  &prev_px, &prev_w, &prev_h) == 0) {
                    pv_apply_preview_colors(prev_px, prev_w, prev_h, &lo, &is_mono, &bpc);
                    est_bytes = (prev_w * prev_h * (bpc == 1U ? 1U : (is_mono ? 8U : 24U))) / 8U + 2048U;
                }
            } else {
                const char *ts = (dto && dto->text_buf) ? dto->text_buf : (const char *)data;
                uint32_t tl = (dto && dto->text_buf) ? dto->text_len : len;
                if (tl > 32768U) tl = 32768U;
                prev_txt = (char *)wb_malloc(tl + 1U);
                if (prev_txt) {
                    if (tl > 0) wb_memcpy(prev_txt, ts, tl);
                    prev_txt[tl] = '\0';
                    prev_tlen = tl;
                    is_text = 1;
                    is_mono = (lo.color_mode == PRN_PDF_COLOR_GRAY8 || lo.color_mode == PRN_PDF_COLOR_MONO1 ||
                               lo.driver_mode == PRN_DRV_RAW) ? 1U : 0U;
                    uint32_t lines = 1U;
                    for (uint32_t i = 0; i < tl; i++) if (prev_txt[i] == '\n') lines++;
                    uint32_t usable_h = (ph > (uint32_t)lo.margin_pt * 2U + 40U)
                                        ? (ph - (uint32_t)lo.margin_pt * 2U - 40U) : 400U;
                    uint32_t lpp = usable_h / 12U;
                    if (lpp == 0) lpp = 1U;
                    pages = (uint16_t)((lines + lpp - 1U) / lpp);
                    if (pages == 0) pages = 1U;
                    est_bytes = tl + 512U;
                }
            }
            if (dto) DisposeDTObject(dto);
        }
        if (owned) wb_free(owned);
    }

    if (!prev_px && !prev_txt) return -1;

    if (out_argb && prev_px) { *out_argb = prev_px; prev_px = NULL; }
    if (out_w) *out_w = prev_w;
    if (out_h) *out_h = prev_h;
    if (out_text && prev_txt) { *out_text = prev_txt; prev_txt = NULL; }
    if (out_text_len) *out_text_len = prev_tlen;
    if (prev_px) wb_free(prev_px);
    if (prev_txt) wb_free(prev_txt);

    if (info_out) {
        info_out->driver_mode = lo.driver_mode;
        info_out->is_mono = is_mono;
        info_out->bpc = bpc;
        info_out->is_text = is_text;
        info_out->dpi = dpi;
        info_out->pages = pages;
        info_out->page_w_pt = pw;
        info_out->page_h_pt = ph;
        info_out->img_w = prev_w;
        info_out->img_h = prev_h;
        info_out->est_bytes = est_bytes * (uint32_t)lo.copies;
        pv_copy_str(info_out->title, sizeof(info_out->title), title);
        pv_copy_str(info_out->driver_name, sizeof(info_out->driver_name),
                    prn_vendor_driver_name(lo.driver_mode));
    }
    return 0;
}

/* ==================== IPP/2.0 Codec (RFC 8010/8011) ==================== */

static void ipp_put_attr(pv_buf_t *b, uint8_t tag, const char *name, const char *val) {
    uint16_t nlen = name ? (uint16_t)wb_strlen(name) : 0U;
    uint16_t vlen = val ? (uint16_t)wb_strlen(val) : 0U;
    pvb_u8(b, tag);
    pvb_u16_be(b, nlen);
    if (nlen) pvb_bytes(b, name, nlen);
    pvb_u16_be(b, vlen);
    if (vlen) pvb_bytes(b, val, vlen);
}

int prn_ipp_build_get_attrs(const char *uri, uint32_t req_id,
                            uint8_t **out_buf, uint32_t *out_len) {
    if (!uri || !out_buf || !out_len) return -1;
    pv_buf_t b;
    pvb_init(&b, 512U);
    pvb_u8(&b, 0x02U); /* IPP/2.0 major */
    pvb_u8(&b, 0x00U); /* minor */
    pvb_u16_be(&b, PRN_IPP_OP_GET_PRN_ATTRS);
    pvb_u32_be(&b, req_id ? req_id : 1U);
    pvb_u8(&b, 0x01U); /* operation-attributes-tag */
    ipp_put_attr(&b, 0x47U, "attributes-charset", "utf-8");
    ipp_put_attr(&b, 0x48U, "attributes-natural-language", "en");
    ipp_put_attr(&b, 0x45U, "printer-uri", uri);
    ipp_put_attr(&b, 0x42U, "requesting-user-name", "amigaos");
    ipp_put_attr(&b, 0x44U, "requested-attributes", "printer-state");
    ipp_put_attr(&b, 0x44U, NULL, "printer-state-reasons");
    ipp_put_attr(&b, 0x44U, NULL, "printer-name");
    ipp_put_attr(&b, 0x44U, NULL, "printer-make-and-model");
    ipp_put_attr(&b, 0x44U, NULL, "document-format-supported");
    pvb_u8(&b, 0x03U); /* end-of-attributes-tag */
    if (b.oom || !b.data) { pvb_free(&b); return -1; }
    *out_buf = b.data;
    *out_len = b.len;
    return 0;
}

int prn_ipp_build_print_job(const char *uri, uint32_t req_id,
                            const char *job_name, const char *doc_format,
                            const uint8_t *doc_data, uint32_t doc_len,
                            uint8_t **out_buf, uint32_t *out_len) {
    if (!uri || !out_buf || !out_len) return -1;
    pv_buf_t b;
    pvb_init(&b, 512U + doc_len);
    pvb_u8(&b, 0x02U);
    pvb_u8(&b, 0x00U);
    pvb_u16_be(&b, PRN_IPP_OP_PRINT_JOB);
    pvb_u32_be(&b, req_id ? req_id : 1U);
    pvb_u8(&b, 0x01U);
    ipp_put_attr(&b, 0x47U, "attributes-charset", "utf-8");
    ipp_put_attr(&b, 0x48U, "attributes-natural-language", "en");
    ipp_put_attr(&b, 0x45U, "printer-uri", uri);
    ipp_put_attr(&b, 0x42U, "requesting-user-name", "amigaos");
    ipp_put_attr(&b, 0x42U, "job-name", (job_name && job_name[0]) ? job_name : "AmigaOS68k-Job");
    ipp_put_attr(&b, 0x49U, "document-format", (doc_format && doc_format[0]) ? doc_format : "application/octet-stream");
    pvb_u8(&b, 0x03U);
    if (doc_data && doc_len > 0) pvb_bytes(&b, doc_data, doc_len);
    if (b.oom || !b.data) { pvb_free(&b); return -1; }
    *out_buf = b.data;
    *out_len = b.len;
    return 0;
}

static void pv_append_csv(char *dst, size_t dst_sz, const uint8_t *val, uint16_t vlen) {
    if (!dst || dst_sz == 0 || !val || vlen == 0) return;
    size_t cur = wb_strlen(dst);
    if (cur > 0 && cur + 2U < dst_sz) { dst[cur++] = ','; dst[cur] = '\0'; }
    size_t i = 0;
    while (i < (size_t)vlen && cur + 1U < dst_sz) {
        dst[cur++] = (char)val[i++];
    }
    dst[cur] = '\0';
}

int prn_ipp_parse_response(const uint8_t *buf, uint32_t len, prn_ipp_status_t *out) {
    if (!buf || len < 9U || !out) return -1;
    wb_memset(out, 0, sizeof(*out));
    out->status_code = pv_rd16_be(buf + 2);
    out->request_id = pv_rd32_be(buf + 4);

    uint32_t pos = 8U;
    char last_name[64];
    last_name[0] = '\0';

    while (pos < len) {
        uint8_t tag = buf[pos++];
        if (tag == 0x03U) break; /* end-of-attributes */
        if (tag <= 0x0FU) {
            last_name[0] = '\0';
            continue; /* delimiter group tag */
        }
        if (pos + 2U > len) return -1;
        uint16_t nlen = pv_rd16_be(buf + pos); pos += 2U;
        if (pos + nlen + 2U > len) return -1;
        if (nlen > 0) {
            size_t cp = (nlen < sizeof(last_name) - 1U) ? nlen : (sizeof(last_name) - 1U);
            wb_memcpy(last_name, buf + pos, cp);
            last_name[cp] = '\0';
        }
        pos += nlen;
        uint16_t vlen = pv_rd16_be(buf + pos); pos += 2U;
        if (pos + vlen > len) return -1;
        const uint8_t *vp = buf + pos;
        pos += vlen;

        if ((tag == 0x21U || tag == 0x23U) && vlen == 4U) {
            uint32_t iv = pv_rd32_be(vp);
            if (wb_stricmp(last_name, "printer-state") == 0) out->printer_state = iv;
            else if (wb_stricmp(last_name, "job-id") == 0) out->job_id = iv;
            else if (wb_stricmp(last_name, "job-state") == 0) out->job_state = iv;
        } else if (tag >= 0x41U && tag <= 0x49U) {
            if (wb_stricmp(last_name, "document-format-supported") == 0) {
                pv_append_csv(out->doc_formats, sizeof(out->doc_formats), vp, vlen);
            } else if (wb_stricmp(last_name, "printer-state-reasons") == 0 && !out->state_reason[0]) {
                size_t cp = (vlen < sizeof(out->state_reason) - 1U) ? vlen : (sizeof(out->state_reason) - 1U);
                wb_memcpy(out->state_reason, vp, cp); out->state_reason[cp] = '\0';
            } else if (wb_stricmp(last_name, "printer-name") == 0 && !out->printer_name[0]) {
                size_t cp = (vlen < sizeof(out->printer_name) - 1U) ? vlen : (sizeof(out->printer_name) - 1U);
                wb_memcpy(out->printer_name, vp, cp); out->printer_name[cp] = '\0';
            } else if (wb_stricmp(last_name, "printer-make-and-model") == 0 && !out->make_model[0]) {
                size_t cp = (vlen < sizeof(out->make_model) - 1U) ? vlen : (sizeof(out->make_model) - 1U);
                wb_memcpy(out->make_model, vp, cp); out->make_model[cp] = '\0';
            }
        }
    }
    return 0;
}

/* ==================== Canon BJNP Codec (Port 8611) ==================== */

int prn_bjnp_build_packet(uint8_t type, uint8_t cmd, uint32_t seq, uint16_t session_id,
                          const uint8_t *payload, uint32_t payload_len,
                          uint8_t **out_buf, uint32_t *out_len) {
    if (!out_buf || !out_len) return -1;
    uint32_t total = 16U + (payload ? payload_len : 0U);
    uint8_t *pkt = (uint8_t *)wb_malloc(total);
    if (!pkt) return -1;
    pkt[0] = 'B'; pkt[1] = 'J'; pkt[2] = 'N'; pkt[3] = 'P';
    pkt[4] = type;
    pkt[5] = cmd;
    pv_wr32_be(pkt + 6, seq);
    pv_wr16_be(pkt + 10, session_id);
    pv_wr32_be(pkt + 12, payload ? payload_len : 0U);
    if (payload && payload_len > 0) wb_memcpy(pkt + 16, payload, payload_len);
    *out_buf = pkt;
    *out_len = total;
    return 0;
}

int prn_bjnp_parse_packet(const uint8_t *buf, uint32_t len,
                          uint8_t *type_out, uint8_t *cmd_out,
                          uint32_t *seq_out, uint16_t *session_out,
                          const uint8_t **payload_out, uint32_t *payload_len_out) {
    if (!buf || len < 16U) return -1;
    if (buf[0] != 'B' || buf[1] != 'J' || buf[2] != 'N' || buf[3] != 'P') return -1;
    uint32_t plen = pv_rd32_be(buf + 12);
    if (16U + plen > len) return -1;
    if (type_out) *type_out = buf[4];
    if (cmd_out) *cmd_out = buf[5];
    if (seq_out) *seq_out = pv_rd32_be(buf + 6);
    if (session_out) *session_out = pv_rd16_be(buf + 10);
    if (payload_out) *payload_out = buf + 16;
    if (payload_len_out) *payload_len_out = plen;
    return 0;
}

/* ==================== mDNS / DNS-SD Codec (224.0.0.251:5353) ==================== */

int prn_mdns_build_query(const char *service_name, uint16_t tx_id,
                         uint8_t *out_buf, uint32_t max_len) {
    if (!service_name || !out_buf || max_len < 32U) return -1;
    wb_memset(out_buf, 0, 12U);
    pv_wr16_be(out_buf + 0, tx_id);
    pv_wr16_be(out_buf + 4, 1U); /* QDCOUNT = 1 */
    uint32_t pos = 12U;
    const char *p = service_name;
    while (*p) {
        const char *dot = p;
        while (*dot && *dot != '.') dot++;
        uint32_t llen = (uint32_t)(dot - p);
        if (llen == 0 || llen > 63U || pos + 1U + llen + 5U >= max_len) return -1;
        out_buf[pos++] = (uint8_t)llen;
        wb_memcpy(out_buf + pos, p, llen);
        pos += llen;
        p = (*dot == '.') ? (dot + 1) : dot;
    }
    out_buf[pos++] = 0x00U;
    pv_wr16_be(out_buf + pos, 12U);     /* QTYPE = PTR */
    pv_wr16_be(out_buf + pos + 2, 1U);  /* QCLASS = IN */
    pos += 4U;
    return (int)pos;
}

static uint32_t mdns_read_name(const uint8_t *pkt, uint32_t pkt_len, uint32_t off,
                               char *out, size_t out_sz) {
    uint32_t pos = off;
    uint32_t ret_off = 0;
    int jumped = 0;
    int hops = 0;
    size_t oi = 0;
    if (out && out_sz) out[0] = '\0';

    while (pos < pkt_len && hops < 24) {
        hops++;
        uint8_t l = pkt[pos];
        if (l == 0x00U) {
            if (!jumped) ret_off = pos + 1U;
            break;
        }
        if ((l & 0xC0U) == 0xC0U) {
            if (pos + 2U > pkt_len) return 0U;
            if (!jumped) { ret_off = pos + 2U; jumped = 1; }
            uint32_t ptr = (((uint32_t)(l & 0x3FU)) << 8) | pkt[pos + 1U];
            if (ptr >= pkt_len) return 0U;
            pos = ptr;
            continue;
        }
        if (pos + 1U + l > pkt_len) return 0U;
        pos++;
        if (out && oi > 0 && oi + 1U < out_sz) out[oi++] = '.';
        for (uint8_t i = 0; i < l; i++) {
            if (out && oi + 1U < out_sz) out[oi++] = (char)pkt[pos + i];
        }
        pos += l;
    }
    if (out && out_sz) out[oi] = '\0';
    return jumped ? ret_off : (ret_off ? ret_off : pos);
}

int prn_mdns_parse_response(const uint8_t *pkt, uint32_t len,
                            prn_discovered_t *out_list, int max_out) {
    if (!pkt || len < 12U || !out_list || max_out <= 0) return 0;
    uint16_t qd = pv_rd16_be(pkt + 4);
    uint16_t an = pv_rd16_be(pkt + 6);
    uint16_t ns = pv_rd16_be(pkt + 8);
    uint16_t ar = pv_rd16_be(pkt + 10);
    uint32_t pos = 12U;

    for (uint16_t i = 0; i < qd; i++) {
        pos = mdns_read_name(pkt, len, pos, NULL, 0);
        if (pos == 0 || pos + 4U > len) return 0;
        pos += 4U;
    }

    int count = 0;
    prn_discovered_t cur;
    wb_memset(&cur, 0, sizeof(cur));
    cur.transport = PRN_TRANS_WIFI_IPP;
    cur.port = PRN_PORT_IPP;
    pv_copy_str(cur.uri_path, sizeof(cur.uri_path), "/ipp/print");
    int have_info = 0;

    uint32_t total_rr = (uint32_t)an + (uint32_t)ns + (uint32_t)ar;
    for (uint32_t i = 0; i < total_rr && pos + 10U <= len; i++) {
        char rname[128];
        uint32_t nxt = mdns_read_name(pkt, len, pos, rname, sizeof(rname));
        if (nxt == 0 || nxt + 10U > len) break;
        uint16_t rtype = pv_rd16_be(pkt + nxt);
        uint16_t rdlen = pv_rd16_be(pkt + nxt + 8);
        uint32_t rdata = nxt + 10U;
        if (rdata + rdlen > len) break;

        if (rtype == 12U) { /* PTR */
            char target[128];
            mdns_read_name(pkt, len, rdata, target, sizeof(target));
            if (pv_contains_ci(rname, "_pdl-datastream")) {
                cur.transport = PRN_TRANS_WIFI_RAW9100;
                cur.port = PRN_PORT_RAW9100;
                cur.uri_path[0] = '\0';
            } else if (pv_contains_ci(rname, "_bjnp")) {
                cur.transport = PRN_TRANS_WIFI_BJNP;
                cur.port = PRN_PORT_BJNP;
                cur.uri_path[0] = '\0';
            }
            if (target[0] && !cur.model[0]) {
                char *dot = (char *)wb_strstr(target, "._");
                if (dot) *dot = '\0';
                pv_copy_str(cur.model, sizeof(cur.model), target);
                have_info = 1;
            }
        } else if (rtype == 33U && rdlen >= 6U) { /* SRV */
            cur.port = pv_rd16_be(pkt + rdata + 4);
            have_info = 1;
        } else if (rtype == 16U) { /* TXT */
            uint32_t tp = rdata;
            while (tp < rdata + rdlen) {
                uint8_t sl = pkt[tp++];
                if (tp + sl > rdata + rdlen) break;
                char kv[128];
                size_t cp = (sl < sizeof(kv) - 1U) ? sl : (sizeof(kv) - 1U);
                wb_memcpy(kv, pkt + tp, cp);
                kv[cp] = '\0';
                tp += sl;
                if (wb_strnicmp(kv, "ty=", 3) == 0) pv_copy_str(cur.model, sizeof(cur.model), kv + 3);
                else if (wb_strnicmp(kv, "rp=", 3) == 0) {
                    if (kv[3] == '/') pv_copy_str(cur.uri_path, sizeof(cur.uri_path), kv + 3);
                    else {
                        cur.uri_path[0] = '/';
                        pv_copy_str(cur.uri_path + 1, sizeof(cur.uri_path) - 1U, kv + 3);
                    }
                } else if (wb_strnicmp(kv, "pdl=", 4) == 0) pv_copy_str(cur.pdl_hint, sizeof(cur.pdl_hint), kv + 4);
                else if (wb_strnicmp(kv, "usb_MFG=", 8) == 0) pv_copy_str(cur.mfg, sizeof(cur.mfg), kv + 8);
                else if (wb_strnicmp(kv, "usb_MDL=", 8) == 0) pv_copy_str(cur.model, sizeof(cur.model), kv + 8);
                have_info = 1;
            }
        } else if (rtype == 1U && rdlen == 4U) { /* A */
            wb_snprintf(cur.host, sizeof(cur.host), "%u.%u.%u.%u",
                        (unsigned)pkt[rdata], (unsigned)pkt[rdata + 1],
                        (unsigned)pkt[rdata + 2], (unsigned)pkt[rdata + 3]);
            cur.online = 1;
            have_info = 1;
        }
        pos = rdata + rdlen;
    }

    if (have_info && count < max_out) {
        if (cur.vendor == PRN_VENDOR_GENERIC) cur.vendor = prn_vendor_from_string(cur.mfg);
        if (cur.vendor == PRN_VENDOR_GENERIC) cur.vendor = prn_vendor_from_string(cur.model);
        if (cur.vendor == PRN_VENDOR_GENERIC) cur.vendor = prn_vendor_from_string(cur.pdl_hint);
        cur.rec_driver = prn_recommend_driver(cur.vendor, cur.pdl_hint, cur.transport);
        out_list[count++] = cur;
    }
    return count;
}

/* ==================== Live USB & WiFi Transports ==================== */

#ifdef PFS3_FREESTANDING

static void pv_set_rcv_timeout(int s, uint32_t ms) {
    uint8_t tv[8];
    pv_wr32_be(tv + 0, ms / 1000U);
    pv_wr32_be(tv + 4, (ms % 1000U) * 1000U);
    (void)bsd_setsockopt(s, 1 /* SOL_SOCKET */, 20 /* SO_RCVTIMEO */, tv, sizeof(tv));
}

static uint32_t pv_resolve_host_be(const char *host) {
    if (!host || !host[0]) return 0U;
    uint32_t ip = bsd_inet_addr(host);
    if (ip != 0U && ip != 0xFFFFFFFFU) return ip;
    if (net_dns_resolve(host, &ip) == 0 && ip != 0U) return ip;
    return 0U;
}

static void pv_fill_sockaddr(uint8_t sa[16], uint32_t ip_be, uint16_t port) {
    wb_memset(sa, 0, 16U);
    sa[0] = 0x00U; sa[1] = (uint8_t)K68_AF_INET;
    pv_wr16_be(sa + 2, port);
    pv_wr32_be(sa + 4, ip_be);
}

static void pv_parse_host_port(const char *in, char *host_out, size_t host_sz, uint16_t *port_out) {
    pv_copy_str(host_out, host_sz, in);
    char *colon = (char *)wb_strchr(host_out, ':');
    if (colon) {
        *colon = '\0';
        int p = wb_atoi(colon + 1);
        if (p > 0 && p < 65536 && port_out) *port_out = (uint16_t)p;
    }
}

int prn_usb_query_device(prn_discovered_t *out) {
    if (!out) return -1;
    wb_memset(out, 0, sizeof(*out));
    static char info_buf[512];
    wb_memset(info_buf, 0, sizeof(info_buf));
    pv_w32(KPV_PRN_BASE + 0x08, (uint32_t)(uintptr_t)info_buf);
    pv_w32(KPV_PRN_BASE + 0x0C, sizeof(info_buf) - 1U);
    pv_w32(KPV_PRN_BASE + 0x10, 4U); /* PV_PRN_CMD GET_DEV_INFO */
    info_buf[sizeof(info_buf) - 1U] = '\0';
    if (!info_buf[0]) return -1;

    out->transport = (wb_strnicmp(info_buf, "usb|", 4) == 0) ? PRN_TRANS_USB : PRN_TRANS_FILE;
    pv_copy_str(out->host, sizeof(out->host), (out->transport == PRN_TRANS_USB) ? "USB" : "SPOOL");
    out->online = (pv_r32(KPV_PRN_BASE + 0x04) == 0U) ? 1U : 0U;

    const char *p = wb_strstr(info_buf, "|vid=");
    if (p) out->usb_vid = pv_parse_hex16(p + 5);
    p = wb_strstr(info_buf, "|pid=");
    if (p) out->usb_pid = pv_parse_hex16(p + 5);
    p = wb_strstr(info_buf, "|status=");
    if (p) out->status_byte = (uint8_t)pv_parse_hex16(p + 8);
    out->vendor = prn_vendor_from_usb_vid(out->usb_vid);
    p = wb_strstr(info_buf, "|id=");
    if (p) (void)prn_parse_ieee1284_id(p + 4, out);
    else {
        p = wb_strstr(info_buf, "|vendor=");
        if (p) {
            char vbuf[32];
            size_t i = 0; p += 8;
            while (*p && *p != '|' && i + 1U < sizeof(vbuf)) vbuf[i++] = *p++;
            vbuf[i] = '\0';
            if (out->vendor == PRN_VENDOR_GENERIC) out->vendor = prn_vendor_from_string(vbuf);
        }
        out->rec_driver = prn_recommend_driver(out->vendor, out->pdl_hint, out->transport);
    }
    return 0;
}

static int pv_ipp_http_exchange(const char *host, uint16_t port, const char *ipp_path,
                                const uint8_t *ipp_req, uint32_t ipp_len,
                                prn_ipp_status_t *out_status) {
    uint32_t ip = pv_resolve_host_be(host);
    if (ip == 0U) return -1;
    uint16_t p = port ? port : PRN_PORT_IPP;
    const char *path = (ipp_path && ipp_path[0]) ? ipp_path : "/ipp/print";

    int s = bsd_socket(K68_AF_INET, K68_SOCK_STREAM, K68_IPPROTO_TCP);
    if (s < 0) return -1;
    pv_set_rcv_timeout(s, 3000U);
    uint8_t sa[16];
    pv_fill_sockaddr(sa, ip, p);
    if (bsd_connect(s, sa, sizeof(sa)) != 0) {
        bsd_close_socket(s);
        return -1;
    }

    char hdr[384];
    int hlen = wb_snprintf(hdr, sizeof(hdr),
                           "POST %s HTTP/1.1\r\n"
                           "Host: %s:%u\r\n"
                           "Content-Type: application/ipp\r\n"
                           "Content-Length: %u\r\n"
                           "Connection: close\r\n\r\n",
                           path, host, (unsigned)p, (unsigned)ipp_len);
    if (hlen <= 0 || bsd_sendto(s, hdr, (uint32_t)hlen, 0, NULL, 0) < 0) {
        bsd_close_socket(s);
        return -1;
    }
    uint32_t sent = 0;
    while (sent < ipp_len) {
        int wr = bsd_sendto(s, ipp_req + sent, ipp_len - sent, 0, NULL, 0);
        if (wr <= 0) { bsd_close_socket(s); return -1; }
        sent += (uint32_t)wr;
    }

    uint8_t *resp = (uint8_t *)wb_malloc(4096U);
    if (!resp) { bsd_close_socket(s); return -1; }
    uint32_t rlen = 0;
    while (rlen < 4096U) {
        int got = bsd_recvfrom(s, resp + rlen, 4096U - rlen, 0, NULL, NULL);
        if (got <= 0) break;
        rlen += (uint32_t)got;
    }
    bsd_close_socket(s);

    int rc = -1;
    if (rlen > 12U) {
        uint32_t body_off = 0;
        for (uint32_t i = 0; i + 4U <= rlen; i++) {
            if (resp[i] == '\r' && resp[i + 1] == '\n' && resp[i + 2] == '\r' && resp[i + 3] == '\n') {
                body_off = i + 4U;
                break;
            }
        }
        if (body_off > 0 && body_off < rlen) {
            prn_ipp_status_t st;
            if (prn_ipp_parse_response(resp + body_off, rlen - body_off, &st) == 0) {
                if (out_status) *out_status = st;
                rc = (st.status_code < 0x0400U) ? 0 : -1;
            }
        }
    }
    wb_free(resp);
    return rc;
}

int prn_wifi_ipp_query(const char *host, uint16_t port, const char *ipp_path,
                       prn_ipp_status_t *out_status) {
    uint16_t p = port ? port : PRN_PORT_IPP;
    const char *path = (ipp_path && ipp_path[0]) ? ipp_path : "/ipp/print";
    char uri[160];
    wb_snprintf(uri, sizeof(uri), "ipp://%s:%u%s", host, (unsigned)p, path);
    uint8_t *req = NULL;
    uint32_t rlen = 0;
    if (prn_ipp_build_get_attrs(uri, 1U, &req, &rlen) != 0) return -1;
    int rc = pv_ipp_http_exchange(host, p, path, req, rlen, out_status);
    wb_free(req);
    return rc;
}

int prn_wifi_ipp_print(const char *host, uint16_t port, const char *ipp_path,
                       const char *doc_format, const char *job_name,
                       const uint8_t *doc_data, uint32_t doc_len,
                       prn_ipp_status_t *out_status) {
    uint16_t p = port ? port : PRN_PORT_IPP;
    const char *path = (ipp_path && ipp_path[0]) ? ipp_path : "/ipp/print";
    char uri[160];
    wb_snprintf(uri, sizeof(uri), "ipp://%s:%u%s", host, (unsigned)p, path);
    uint8_t *req = NULL;
    uint32_t rlen = 0;
    if (prn_ipp_build_print_job(uri, 2U, job_name, doc_format, doc_data, doc_len, &req, &rlen) != 0) return -1;
    int rc = pv_ipp_http_exchange(host, p, path, req, rlen, out_status);
    wb_free(req);
    return rc;
}

int prn_wifi_raw9100_send(const char *host, uint16_t port,
                          const uint8_t *data, uint32_t len) {
    if (!host || !data || len == 0) return -1;
    uint32_t ip = pv_resolve_host_be(host);
    if (ip == 0U) return -1;
    uint16_t p = port ? port : PRN_PORT_RAW9100;
    int s = bsd_socket(K68_AF_INET, K68_SOCK_STREAM, K68_IPPROTO_TCP);
    if (s < 0) return -1;
    pv_set_rcv_timeout(s, 3000U);
    uint8_t sa[16];
    pv_fill_sockaddr(sa, ip, p);
    if (bsd_connect(s, sa, sizeof(sa)) != 0) { bsd_close_socket(s); return -1; }
    uint32_t sent = 0;
    while (sent < len) {
        int wr = bsd_sendto(s, data + sent, len - sent, 0, NULL, 0);
        if (wr <= 0) { bsd_close_socket(s); return -1; }
        sent += (uint32_t)wr;
    }
    bsd_close_socket(s);
    return 0;
}

int prn_wifi_bjnp_query(const char *host, uint16_t port, prn_discovered_t *out_dev) {
    if (!host || !out_dev) return -1;
    uint32_t ip = pv_resolve_host_be(host);
    if (ip == 0U) return -1;
    uint16_t p = port ? port : PRN_PORT_BJNP;
    int s = bsd_socket(K68_AF_INET, K68_SOCK_DGRAM, K68_IPPROTO_UDP);
    if (s < 0) return -1;
    pv_set_rcv_timeout(s, 800U);
    uint8_t *pkt = NULL;
    uint32_t plen = 0;
    if (prn_bjnp_build_packet(0x01U, PRN_BJNP_CMD_DISCOVER, 1U, 0U, NULL, 0U, &pkt, &plen) != 0) {
        bsd_close_socket(s);
        return -1;
    }
    uint8_t sa[16];
    pv_fill_sockaddr(sa, ip, p);
    (void)bsd_sendto(s, pkt, plen, 0, sa, sizeof(sa));
    wb_free(pkt);

    uint8_t rx[512];
    uint32_t flen = sizeof(sa);
    int got = bsd_recvfrom(s, rx, sizeof(rx), 0, sa, &flen);
    bsd_close_socket(s);
    if (got < 16) return -1;

    uint8_t type = 0, cmd = 0;
    uint32_t seq = 0, rplen = 0;
    uint16_t sess = 0;
    const uint8_t *rp = NULL;
    if (prn_bjnp_parse_packet(rx, (uint32_t)got, &type, &cmd, &seq, &sess, &rp, &rplen) != 0) return -1;

    wb_memset(out_dev, 0, sizeof(*out_dev));
    out_dev->transport = PRN_TRANS_WIFI_BJNP;
    out_dev->vendor = PRN_VENDOR_CANON;
    out_dev->port = p;
    out_dev->online = 1;
    pv_copy_str(out_dev->host, sizeof(out_dev->host), host);
    if (rplen > 0) {
        char idstr[192];
        size_t cp = (rplen < sizeof(idstr) - 1U) ? rplen : (sizeof(idstr) - 1U);
        wb_memcpy(idstr, rp, cp); idstr[cp] = '\0';
        (void)prn_parse_ieee1284_id(idstr, out_dev);
    } else {
        pv_copy_str(out_dev->mfg, sizeof(out_dev->mfg), "Canon");
        pv_copy_str(out_dev->model, sizeof(out_dev->model), "BJNP Printer");
        out_dev->rec_driver = PRN_DRV_CANON_BJC;
    }
    return 0;
}

static int pv_bjnp_txn(int s, uint8_t cmd, uint32_t seq, uint16_t sess,
                       const uint8_t *payload, uint32_t payload_len,
                       uint16_t *sess_out) {
    uint8_t *pkt = NULL;
    uint32_t plen = 0;
    if (prn_bjnp_build_packet(0x01U, cmd, seq, sess, payload, payload_len, &pkt, &plen) != 0) return -1;
    uint32_t sent = 0;
    while (sent < plen) {
        int wr = bsd_sendto(s, pkt + sent, plen - sent, 0, NULL, 0);
        if (wr <= 0) { wb_free(pkt); return -1; }
        sent += (uint32_t)wr;
    }
    wb_free(pkt);
    uint8_t rx[128];
    int got = bsd_recvfrom(s, rx, sizeof(rx), 0, NULL, NULL);
    if (got < 16) return -1;
    uint8_t rtype = 0, rcmd = 0;
    uint32_t rseq = 0, rplen = 0;
    uint16_t rsess = 0;
    const uint8_t *rp = NULL;
    if (prn_bjnp_parse_packet(rx, (uint32_t)got, &rtype, &rcmd, &rseq, &rsess, &rp, &rplen) != 0) return -1;
    if (sess_out) *sess_out = rsess;
    return 0;
}

int prn_wifi_bjnp_print(const char *host, uint16_t port, const char *job_name,
                        const uint8_t *data, uint32_t len) {
    if (!host || !data || len == 0) return -1;
    uint32_t ip = pv_resolve_host_be(host);
    if (ip == 0U) return -1;
    uint16_t p = port ? port : PRN_PORT_BJNP;
    int s = bsd_socket(K68_AF_INET, K68_SOCK_STREAM, K68_IPPROTO_TCP);
    if (s < 0) return -1;
    pv_set_rcv_timeout(s, 3000U);
    uint8_t sa[16];
    pv_fill_sockaddr(sa, ip, p);
    if (bsd_connect(s, sa, sizeof(sa)) != 0) { bsd_close_socket(s); return -1; }

    uint16_t sess = 0;
    uint32_t seq = 1U;
    const char *jname = (job_name && job_name[0]) ? job_name : "AmigaOS68k";
    if (pv_bjnp_txn(s, PRN_BJNP_CMD_JOB_START, seq++, 0U,
                    (const uint8_t *)jname, (uint32_t)wb_strlen(jname), &sess) != 0) {
        bsd_close_socket(s);
        return -1;
    }

    uint32_t off = 0;
    while (off < len) {
        uint32_t ch = (len - off > 4096U) ? 4096U : (len - off);
        if (pv_bjnp_txn(s, PRN_BJNP_CMD_PRINT, seq++, sess, data + off, ch, NULL) != 0) {
            bsd_close_socket(s);
            return -1;
        }
        off += ch;
    }
    int rc = pv_bjnp_txn(s, PRN_BJNP_CMD_JOB_END, seq++, sess, NULL, 0U, NULL);
    bsd_close_socket(s);
    return rc;
}

int prn_discover_all(const char *probe_host, prn_discovered_t *out_list, int max_out) {
    if (!out_list || max_out <= 0) return 0;
    int count = 0;

    /* 1. USB / Spool device via PV_PRN_CMD = 4 */
    prn_discovered_t usb_dev;
    if (count < max_out && prn_usb_query_device(&usb_dev) == 0) {
        out_list[count++] = usb_dev;
    }

    /* 2. Direct host probe (supports "ip" or "ip:port") */
    if (probe_host && probe_host[0] && count < max_out) {
        char host[64];
        uint16_t p_override = 0;
        pv_parse_host_port(probe_host, host, sizeof(host), &p_override);

        prn_ipp_status_t ist;
        uint16_t ipp_port = p_override ? p_override : PRN_PORT_IPP;
        int ipp_ok = (prn_wifi_ipp_query(host, ipp_port, "/ipp/print", &ist) == 0);
        if (ipp_ok && count < max_out) {
            prn_discovered_t d;
            wb_memset(&d, 0, sizeof(d));
            d.transport = PRN_TRANS_WIFI_IPP;
            d.port = ipp_port;
            d.online = (ist.printer_state != 5U) ? 1U : 0U;
            pv_copy_str(d.host, sizeof(d.host), host);
            pv_copy_str(d.uri_path, sizeof(d.uri_path), "/ipp/print");
            pv_copy_str(d.model, sizeof(d.model), ist.make_model[0] ? ist.make_model : ist.printer_name);
            pv_copy_str(d.pdl_hint, sizeof(d.pdl_hint), ist.doc_formats);
            d.vendor = prn_vendor_from_string(d.model);
            if (d.vendor == PRN_VENDOR_GENERIC) d.vendor = prn_vendor_from_string(d.pdl_hint);
            d.rec_driver = prn_recommend_driver(d.vendor, d.pdl_hint, d.transport);
            out_list[count++] = d;
        }
        if (count < max_out && (!p_override || !ipp_ok)) {
            uint16_t bjnp_port = p_override ? p_override : PRN_PORT_BJNP;
            prn_discovered_t bdev;
            if (prn_wifi_bjnp_query(host, bjnp_port, &bdev) == 0) {
                out_list[count++] = bdev;
            }
        }
    }

    /* 3. mDNS / DNS-SD multicast query (224.0.0.251:5353) */
    if (count < max_out) {
        int s = bsd_socket(K68_AF_INET, K68_SOCK_DGRAM, K68_IPPROTO_UDP);
        if (s >= 0) {
            pv_set_rcv_timeout(s, 180U);
            uint8_t sa[16];
            uint32_t mcast_ip = bsd_inet_addr("224.0.0.251");
            pv_fill_sockaddr(sa, mcast_ip, PRN_PORT_MDNS);
            static const char *const svcs[3] = {
                "_ipp._tcp.local", "_pdl-datastream._tcp.local", "_bjnp._tcp.local"
            };
            uint8_t q[128];
            for (int i = 0; i < 3; i++) {
                int qlen = prn_mdns_build_query(svcs[i], (uint16_t)(0x4200U + i), q, sizeof(q));
                if (qlen > 0) (void)bsd_sendto(s, q, (uint32_t)qlen, 0, sa, sizeof(sa));
            }
            uint8_t rx[512];
            uint32_t flen = sizeof(sa);
            int got = bsd_recvfrom(s, rx, sizeof(rx), 0, sa, &flen);
            if (got >= 12) {
                count += prn_mdns_parse_response(rx, (uint32_t)got, out_list + count, max_out - count);
            }
            bsd_close_socket(s);
        }
    }

    return count;
}

#else /* !PFS3_FREESTANDING (host unit tests) */

int prn_usb_query_device(prn_discovered_t *out) { (void)out; return -1; }
int prn_wifi_ipp_query(const char *host, uint16_t port, const char *ipp_path,
                       prn_ipp_status_t *out_status) {
    (void)host; (void)port; (void)ipp_path; (void)out_status; return -1;
}
int prn_wifi_ipp_print(const char *host, uint16_t port, const char *ipp_path,
                       const char *doc_format, const char *job_name,
                       const uint8_t *doc_data, uint32_t doc_len,
                       prn_ipp_status_t *out_status) {
    (void)host; (void)port; (void)ipp_path; (void)doc_format;
    (void)job_name; (void)doc_data; (void)doc_len; (void)out_status; return -1;
}
int prn_wifi_raw9100_send(const char *host, uint16_t port,
                          const uint8_t *data, uint32_t len) {
    (void)host; (void)port; (void)data; (void)len; return -1;
}
int prn_wifi_bjnp_query(const char *host, uint16_t port, prn_discovered_t *out_dev) {
    (void)host; (void)port; (void)out_dev; return -1;
}
int prn_wifi_bjnp_print(const char *host, uint16_t port, const char *job_name,
                        const uint8_t *data, uint32_t len) {
    (void)host; (void)port; (void)job_name; (void)data; (void)len; return -1;
}
int prn_discover_all(const char *probe_host, prn_discovered_t *out_list, int max_out) {
    (void)probe_host; (void)out_list; (void)max_out; return 0;
}

#endif
