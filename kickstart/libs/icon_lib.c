#include "wb_port.h"
#include "workbench/workbench.h"
#include "libraries/iffparse.h"
#include "datatypes/datatypes.h"

#ifdef PFS3_FREESTANDING
#include "xexp_guest.h"
#endif

/* Clean-room icon.library v47.5 (TrueColor & Expanded Multi-Format):
 * - Classic AmigaOS 3.1/3.2 Planar .info (1..8bpp, magic 0xE310, up to 256x256)
 * - MagicWB 8-color Planar (3bpp, authentic MagicWB palette)
 * - NewIcons tooltype-encoded IM1=/IM2= (7-bit packed RLE, preserves user tooltypes)
 * - OS 3.5/3.9/3.2 GlowIcons FORM ICON (FACE + palette-mapped IMAG, raw & RLE)
 * - OS4 Zlib-compressed FORM ICON ARGB32 (TrueColor w/ 8-bit alpha, compressed)
 * - Raw TrueColor FORM ICON ARGB32 (clean-room uncompressed 32-bit extension)
 * - PNG / Dual-PNG TrueColor .info (RGBA32 + icOn metadata + aiXI format chunk)
 * - Full DrawerData, DefaultTool, ToolWindow, ToolTypes[], StackSize, CurrentX/Y
 * - Bilinear/Nearest resize, color-depth quantization w/ Floyd-Steinberg dither,
 *   selected-state generator, DataTypes graphics import, metadata-preserving apply! */

static const ULONG g_os31_pal[16] = {
    0xFFAAAAAAU, 0xFF000000U, 0xFFFFFFFFU, 0xFF6688BBU,
    0xFFEE4444U, 0xFF44AA44U, 0xFFEEAA22U, 0xFF777777U,
    0xFF335588U, 0xFFCCCCDDU, 0xFF88AAEEU, 0xFFDDBB66U,
    0xFF666666U, 0xFF224466U, 0xFF88CC88U, 0xFFFFCC44U
};

static const ULONG g_mwb_pal[8] = {
    0xFF959595U, 0xFF000000U, 0xFFFFFFFFU, 0xFF3B67A2U,
    0xFF7B7B7BU, 0xFFAFAFAFU, 0xFFAA907CU, 0xFFFFA997U
};

static const ULONG g_wb13_pal[4] = {
    0xFF0055AAU, 0xFFFFFFFFU, 0xFF000000U, 0xFFFF8800U
};

static const ULONG g_mono_pal[2] = {
    0xFFFFFFFFU, 0xFF000000U
};

static const UBYTE g_png_sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };

#define ICON_PAD_CUSTOM_MARK 0xA1U
#define NI_MARKER "*** DON'T EDIT THE FOLLOWING LINES ***"

const char *icon_format_name(UBYTE fmt) {
    switch (fmt) {
        case ICON_FMT_PLANAR:        return "Planar";
        case ICON_FMT_MAGICWB:       return "MagicWB";
        case ICON_FMT_NEWICON:       return "NewIcon";
        case ICON_FMT_GLOWICON:      return "GlowIcon";
        case ICON_FMT_OS4_ARGB:      return "OS4 ARGB";
        case ICON_FMT_PNG:           return "PNG TrueColor";
        case ICON_FMT_RAW_TRUECOLOR: return "GlowIcon ARGB";
        default:                     return "Unknown";
    }
}

static void build_info_path(const char *name, char *out, size_t out_sz) {
    size_t l = wb_strlen(name);
    if (l >= 5 && wb_stricmp(name + l - 5, ".info") == 0) {
        wb_strncpy(out, name, out_sz - 1);
        out[out_sz - 1] = '\0';
    } else {
        wb_snprintf(out, out_sz, "%s.info", name);
    }
}

static void strip_info_ext(const char *name, char *out, size_t out_sz) {
    size_t l = wb_strlen(name);
    if (l > 5 && wb_stricmp(name + l - 5, ".info") == 0) {
        size_t n = l - 5;
        if (n >= out_sz) n = out_sz - 1;
        wb_memcpy(out, name, n);
        out[n] = '\0';
    } else {
        wb_strncpy(out, name, out_sz - 1);
        out[out_sz - 1] = '\0';
    }
}

static int ic_clampi(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static ULONG adler32_icon(const UBYTE *data, ULONG len) {
    ULONG s1 = 1U, s2 = 0U;
    for (ULONG i = 0; i < len; i++) {
        s1 = (s1 + data[i]) % 65521U;
        s2 = (s2 + s1) % 65521U;
    }
    return (s2 << 16) | s1;
}

static ULONG icon_crc32_buf(const UBYTE *data, ULONG len) {
#ifdef PFS3_FREESTANDING
    if (data && len >= 64U && xexp_ready(XEXP_CAP_DATATYPES)) {
        uint32_t rc = xexp_k_call(XEXP_OP_DT_CRC32, data, NULL, len, 0U, 0,0,0,0,0,0);
        if (rc != 0xFFFFFFFFU) return (ULONG)rc;
    }
#endif
    return dt_crc32(data, len);
}

static ULONG icon_zlib_wrap(const UBYTE *raw, ULONG raw_len, UBYTE **out_buf, ULONG *out_len) {
    UBYTE *defl = NULL;
    ULONG dlen = 0U;
    if (dt_deflate_raw(raw, raw_len, &defl, &dlen) != 0 || !defl) return 0U;
    UBYTE *zb = (UBYTE *)wb_malloc(dlen + 6U);
    if (!zb) { wb_free(defl); return 0U; }
    ULONG adl = adler32_icon(raw, raw_len);
    zb[0] = 0x78U;
    zb[1] = 0x01U;
    wb_memcpy(zb + 2U, defl, dlen);
    wb_wbe32(zb + 2U + dlen, adl);
    wb_free(defl);
    *out_buf = zb;
    *out_len = dlen + 6U;
    return dlen + 6U;
}

static int icon_zlib_unwrap(const UBYTE *src, ULONG slen, UBYTE *dst, ULONG dcap, ULONG *out_len) {
    if (!src || slen < 6U || !dst || dcap == 0U) return -1;
    if ((src[0] & 0x0FU) != 8U) return -1;
    ULONG hdr = 2U;
    if (src[1] & 0x20U) {
        if (slen < 10U) return -1;
        hdr = 6U;
    }
    return dt_inflate_raw(src + hdr, slen - hdr - 4U, dst, dcap, out_len);
}

static void build_pal256(ULONG pal[256]) {
    int idx = 0;
    for (int r = 0; r < 6; r++) {
        for (int g = 0; g < 6; g++) {
            for (int b = 0; b < 6; b++) {
                pal[idx++] = 0xFF000000U | ((ULONG)(r * 51) << 16) | ((ULONG)(g * 51) << 8) | (ULONG)(b * 51);
            }
        }
    }
    /* 40 grays & classic Amiga accent colors */
    for (int i = 0; i < 24; i++) {
        ULONG v = (ULONG)((i * 255) / 23);
        pal[idx++] = 0xFF000000U | (v << 16) | (v << 8) | v;
    }
    for (int i = 0; i < 16; i++) pal[idx++] = g_os31_pal[i];
}

static ULONG nearest_in_pal(ULONG rgb, const ULONG *pal, int n) {
    int r = (int)((rgb >> 16) & 255U);
    int g = (int)((rgb >> 8) & 255U);
    int b = (int)(rgb & 255U);
    int best = 0;
    int best_d = 0x7FFFFFFF;
    for (int i = 0; i < n; i++) {
        int pr = (int)((pal[i] >> 16) & 255U);
        int pg = (int)((pal[i] >> 8) & 255U);
        int pb = (int)(pal[i] & 255U);
        int dr = r - pr, dg = g - pg, db = b - pb;
        int d = dr * dr * 3 + dg * dg * 4 + db * db * 2;
        if (d < best_d) {
            best_d = d;
            best = i;
            if (d == 0) break;
        }
    }
    return (ULONG)best;
}

static void buf_append(UBYTE **pbuf, ULONG *psz, ULONG *pcap, const void *src, ULONG len) {
    if (len == 0) return;
    if (*psz + len > *pcap) {
        ULONG ncap = (*pcap ? *pcap : 4096U) * 2U;
        while (ncap < *psz + len) ncap *= 2U;
        UBYTE *nb = (UBYTE *)wb_malloc(ncap);
        if (!nb) return;
        if (*pbuf) { wb_memcpy(nb, *pbuf, *psz); wb_free(*pbuf); }
        *pbuf = nb; *pcap = ncap;
    }
    wb_memcpy(*pbuf + *psz, src, len);
    *psz += len;
}

static void buf_append_u8(UBYTE **pbuf, ULONG *psz, ULONG *pcap, UBYTE v) {
    buf_append(pbuf, psz, pcap, &v, 1U);
}

static void buf_append_bstr(UBYTE **pbuf, ULONG *psz, ULONG *pcap, const char *s) {
    ULONG len = s ? (ULONG)wb_strlen(s) + 1U : 0U;
    UBYTE hdr[4]; wb_wbe32(hdr, len);
    buf_append(pbuf, psz, pcap, hdr, 4);
    if (len > 0) buf_append(pbuf, psz, pcap, s, len);
}

/* ==================== Procedural Deficons ==================== */
static void fill_px(ULONG *buf, int w, int h, int x, int y, ULONG c) {
    if (x >= 0 && x < w && y >= 0 && y < h) buf[y * w + x] = c;
}
static void fill_box(ULONG *buf, int w, int h, int x, int y, int bw, int bh, ULONG c) {
    for (int r = 0; r < bh; r++) for (int k = 0; k < bw; k++) fill_px(buf, w, h, x + k, y + r, c);
}
static void frame_box(ULONG *buf, int w, int h, int x, int y, int bw, int bh, ULONG hi, ULONG lo) {
    fill_box(buf, w, h, x, y, bw, 1, hi);
    fill_box(buf, w, h, x, y, 1, bh, hi);
    fill_box(buf, w, h, x, y + bh - 1, bw, 1, lo);
    fill_box(buf, w, h, x + bw - 1, y, 1, bh, lo);
}

static void make_procedural_icon(int wb_type, const char *hint, ULONG *nrm, ULONG *sel, int w, int h) {
    wb_memset(nrm, 0, (size_t)w * (size_t)h * 4);
    wb_memset(sel, 0, (size_t)w * (size_t)h * 4);
    ULONG blk = 0xFF000000U, wht = 0xFFFFFFFFU, gry = 0xFFAAAAAAU, dgy = 0xFF686868U;
    ULONG blu = 0xFF5580BBU, dbl = 0xFF2B4C7EU, lbu = 0xFF99BBEAU, gld = 0xFFEFB838U;
    ULONG red = 0xFFDD4433U, grn = 0xFF44AA55U, org = 0xFFEE8822U;

    if (wb_type == WBDISK || wb_type == WBDEVICE) {
        fill_box(nrm, w, h, 3, 9, 34, 21, gry);
        frame_box(nrm, w, h, 3, 9, 34, 21, wht, blk);
        fill_box(nrm, w, h, 5, 11, 30, 11, blu);
        fill_box(nrm, w, h, 5, 11, 30, 3, lbu);
        fill_box(nrm, w, h, 9, 25, 16, 2, dgy);
        fill_box(nrm, w, h, 29, 24, 5, 3, grn);
        if (hint && (wb_strstr(hint, "RAM") || wb_strstr(hint, "ram"))) {
            fill_box(nrm, w, h, 5, 11, 30, 11, gld);
            fill_box(nrm, w, h, 10, 14, 20, 5, wht);
            fill_box(nrm, w, h, 12, 16, 4, 2, dbl);
            fill_box(nrm, w, h, 18, 16, 4, 2, dbl);
            fill_box(nrm, w, h, 24, 16, 4, 2, dbl);
        } else if (hint && (wb_strstr(hint, "GDRIVE") || wb_strstr(hint, "gdrive") ||
                            wb_strstr(hint, "GD0") || wb_strstr(hint, "Google"))) {
            ULONG gblu = 0xFF4285F4U, ggrn = 0xFF34A853U, gylw = 0xFFFBBC05U, sky = 0xFF4A9BE8U;
            fill_box(nrm, w, h, 5, 11, 30, 11, sky);
            fill_box(nrm, w, h, 5, 11, 30, 2, lbu);
            fill_box(nrm, w, h, 12, 17, 16, 4, wht);
            fill_box(nrm, w, h, 14, 14, 11, 4, wht);
            fill_box(nrm, w, h, 17, 12, 6, 3, wht);
            fill_box(nrm, w, h, 6, 25, 7, 2, gblu);
            fill_box(nrm, w, h, 13, 25, 7, 2, ggrn);
            fill_box(nrm, w, h, 20, 25, 7, 2, gylw);
        }
        wb_memcpy(sel, nrm, (size_t)w * (size_t)h * 4);
        fill_box(sel, w, h, 5, 11, 30, 11, org);
        fill_box(sel, w, h, 29, 24, 5, 3, gld);
        frame_box(sel, w, h, 2, 8, 36, 23, gld, blk);
    } else if (wb_type == WBDRAWER) {
        fill_box(nrm, w, h, 3, 8, 34, 22, blu);
        frame_box(nrm, w, h, 3, 8, 34, 22, lbu, blk);
        fill_box(nrm, w, h, 5, 10, 30, 2, dbl);
        fill_box(nrm, w, h, 5, 13, 30, 14, (hint && wb_strstr(hint, "NDK")) ? gld : gry);
        frame_box(nrm, w, h, 5, 13, 30, 14, wht, dgy);
        fill_box(nrm, w, h, 15, 18, 10, 3, blk);
        fill_box(nrm, w, h, 16, 18, 8, 2, gld);

        fill_box(sel, w, h, 3, 8, 34, 15, blu);
        frame_box(sel, w, h, 3, 8, 34, 15, lbu, blk);
        fill_box(sel, w, h, 8, 5, 22, 11, wht);
        frame_box(sel, w, h, 8, 5, 22, 11, wht, dgy);
        fill_box(sel, w, h, 11, 8, 16, 1, dbl);
        fill_box(sel, w, h, 11, 11, 12, 1, blu);
        fill_box(sel, w, h, 2, 16, 36, 16, gry);
        frame_box(sel, w, h, 2, 16, 36, 16, wht, blk);
        fill_box(sel, w, h, 14, 22, 12, 3, blk);
        fill_box(sel, w, h, 15, 22, 10, 2, gld);
    } else if (wb_type == WBGARBAGE) {
        fill_box(nrm, w, h, 10, 10, 20, 22, gry);
        frame_box(nrm, w, h, 10, 10, 20, 22, wht, blk);
        fill_box(nrm, w, h, 14, 14, 2, 14, dgy);
        fill_box(nrm, w, h, 19, 14, 2, 14, dgy);
        fill_box(nrm, w, h, 24, 14, 2, 14, dgy);
        fill_box(nrm, w, h, 8, 7, 24, 4, blu);
        frame_box(nrm, w, h, 8, 7, 24, 4, lbu, blk);
        fill_box(nrm, w, h, 16, 4, 8, 3, dgy);
        wb_memcpy(sel, nrm, (size_t)w * (size_t)h * 4);
        fill_box(sel, w, h, 6, 3, 24, 4, red);
        frame_box(sel, w, h, 6, 3, 24, 4, wht, blk);
    } else if (wb_type == WBTOOL) {
        fill_box(nrm, w, h, 4, 5, 32, 26, gry);
        frame_box(nrm, w, h, 4, 5, 32, 26, wht, blk);
        fill_box(nrm, w, h, 6, 7, 28, 5, blu);
        ULONG accent = org;
        if (hint && (wb_strstr(hint, "Calc") || wb_strstr(hint, "calc"))) accent = grn;
        else if (hint && (wb_strstr(hint, "Clock") || wb_strstr(hint, "clock"))) accent = lbu;
        else if (hint && (wb_strstr(hint, "Font") || wb_strstr(hint, "font"))) accent = gld;
        else if (hint && (wb_strstr(hint, "Multi") || wb_strstr(hint, "View"))) accent = red;
        else if (hint && (wb_strstr(hint, "Shell") || wb_strstr(hint, "shell"))) accent = dbl;
        else if (hint && (wb_strstr(hint, "Palette") || wb_strstr(hint, "palette"))) accent = gld;
        fill_box(nrm, w, h, 7, 14, 26, 14, accent);
        frame_box(nrm, w, h, 7, 14, 26, 14, wht, blk);
        fill_box(nrm, w, h, 11, 17, 6, 3, wht);
        fill_box(nrm, w, h, 19, 17, 10, 2, blk);
        fill_box(nrm, w, h, 11, 22, 18, 2, wht);
        wb_memcpy(sel, nrm, (size_t)w * (size_t)h * 4);
        frame_box(sel, w, h, 3, 4, 34, 28, gld, blk);
        fill_box(sel, w, h, 6, 7, 28, 5, gld);
    } else {
        fill_box(nrm, w, h, 7, 4, 26, 28, wht);
        frame_box(nrm, w, h, 7, 4, 26, 28, wht, blk);
        fill_box(nrm, w, h, 27, 4, 6, 6, gry);
        frame_box(nrm, w, h, 27, 4, 6, 6, blk, blk);
        ULONG stripe = blu;
        if (hint && (wb_strstr(hint, ".png") || wb_strstr(hint, ".ilbm") || wb_strstr(hint, ".bmp") ||
                     wb_strstr(hint, ".jpg") || wb_strstr(hint, ".jpeg") || wb_strstr(hint, ".gif") ||
                     wb_strstr(hint, ".webp") || wb_strstr(hint, ".tga") || wb_strstr(hint, ".qoi") ||
                     wb_strstr(hint, ".ppm") || wb_strstr(hint, ".ico"))) stripe = red;
        else if (hint && (wb_strstr(hint, ".8svx") || wb_strstr(hint, ".wav") || wb_strstr(hint, ".mp3") ||
                          wb_strstr(hint, ".mp2") || wb_strstr(hint, ".flac") || wb_strstr(hint, ".aiff") ||
                          wb_strstr(hint, ".au") || wb_strstr(hint, ".m4a"))) stripe = grn;
        else if (hint && wb_strstr(hint, ".guide")) stripe = gld;
        else if (hint && (wb_strstr(hint, ".anim") || wb_strstr(hint, ".mp4") || wb_strstr(hint, ".m4v") ||
                          wb_strstr(hint, ".mov") || wb_strstr(hint, ".avi") || wb_strstr(hint, ".mpg") ||
                          wb_strstr(hint, ".mpeg"))) stripe = org;
        else if (hint && (wb_strstr(hint, ".zip") || wb_strstr(hint, ".7z") || wb_strstr(hint, ".gz") ||
                          wb_strstr(hint, ".tgz") || wb_strstr(hint, ".tar") || wb_strstr(hint, ".lha") ||
                          wb_strstr(hint, ".lzh") || wb_strstr(hint, ".lhz") || wb_strstr(hint, ".rar") ||
                          wb_strstr(hint, ".bz2") || wb_strstr(hint, ".xz"))) stripe = dbl;
        else if (hint && (wb_strstr(hint, ".adf") || wb_strstr(hint, ".adz") || wb_strstr(hint, ".hdf") ||
                          wb_strstr(hint, ".iso") || wb_strstr(hint, ".bin") || wb_strstr(hint, ".cue") ||
                          wb_strstr(hint, ".img") || wb_strstr(hint, ".ima"))) stripe = lbu;
        fill_box(nrm, w, h, 10, 8, 14, 5, stripe);
        for (int row = 16; row <= 26; row += 3) fill_box(nrm, w, h, 10, row, 19, 1, dgy);
        wb_memcpy(sel, nrm, (size_t)w * (size_t)h * 4);
        fill_box(sel, w, h, 10, 8, 14, 5, org);
        frame_box(sel, w, h, 6, 3, 28, 30, gld, blk);
    }
}

struct DiskObject *icon_make_deficon_for_path(const char *path, BOOL is_dir, int wb_type) {
    struct DiskObject *dob = (struct DiskObject *)wb_zalloc(sizeof(struct DiskObject));
    if (!dob) return NULL;
    dob->do_Magic = WB_DISKMAGIC;
    dob->do_Version = WB_DISKVERSION;
    dob->do_Type = (UBYTE)(wb_type ? wb_type : (is_dir ? WBDRAWER : WBPROJECT));
    dob->do_CurrentX = NO_ICON_POSITION;
    dob->do_CurrentY = NO_ICON_POSITION;
    dob->do_StackSize = 16384;
    dob->do_ImgW = 40;
    dob->do_ImgH = 36;
    dob->do_Gadget.Width = 40;
    dob->do_Gadget.Height = 36;
    dob->do_ARGBNormal = (ULONG *)wb_zalloc(40U * 36U * 4U);
    dob->do_ARGBSelected = (ULONG *)wb_zalloc(40U * 36U * 4U);
    dob->do_HasGlow = TRUE;
    dob->do_IconFormat = ICON_FMT_RAW_TRUECOLOR;
    dob->do_ColorDepth = 32;
    dob->do_IconFlags = ICONF_HAS_ALPHA | ICONF_DUAL_IMAGE;
    make_procedural_icon(dob->do_Type, path ? path : "", dob->do_ARGBNormal, dob->do_ARGBSelected, 40, 36);
    {
        extern BOOL iconset_apply_to_diskobject(struct DiskObject *dob, const char *path, BOOL is_deficon);
        (void)iconset_apply_to_diskobject(dob, path ? path : "", TRUE);
    }
    if (dob->do_Type == WBDISK || dob->do_Type == WBDRAWER || dob->do_Type == WBGARBAGE) {
        dob->do_DrawerData = (struct DrawerData *)wb_zalloc(sizeof(struct DrawerData));
        dob->do_DrawerData->dd_NewWindow.LeftEdge = 80;
        dob->do_DrawerData->dd_NewWindow.TopEdge = 60;
        dob->do_DrawerData->dd_NewWindow.Width = 460;
        dob->do_DrawerData->dd_NewWindow.Height = 290;
        dob->do_DrawerData->dd_Flags = DDFLAGS_SHOWICONS;
        dob->do_DrawerData->dd_ViewModes = DDVM_BYICON;
    }
    if (dob->do_Type == WBPROJECT) {
        const char *tool = "SYS:Utilities/MultiView";
        dob->do_DefaultTool = (STRPTR)wb_malloc(wb_strlen(tool) + 1);
        wb_strcpy(dob->do_DefaultTool, tool);
    }
    return dob;
}

/* ==================== Image Processing Helpers ==================== */
ULONG *icon_resize_argb(const ULONG *src, UWORD sw, UWORD sh, UWORD dw, UWORD dh, BOOL bilinear) {
    if (!src || sw == 0 || sh == 0) return NULL;
    if (dw < 8) dw = 8;
    if (dh < 8) dh = 8;
    if (dw > ICON_MAX_DIM) dw = ICON_MAX_DIM;
    if (dh > ICON_MAX_DIM) dh = ICON_MAX_DIM;
    ULONG *dst = (ULONG *)wb_malloc((size_t)dw * (size_t)dh * 4U);
    if (!dst) return NULL;
    if (sw == dw && sh == dh) {
        wb_memcpy(dst, src, (size_t)dw * (size_t)dh * 4U);
        return dst;
    }
#ifdef PFS3_FREESTANDING
    if ((ULONG)dw * (ULONG)dh >= 64U && xexp_ready(XEXP_CAP_DATATYPES)) {
        uint32_t op = bilinear ? XEXP_OP_DT_SCALE_BILINEAR : XEXP_OP_DT_SCALE_NEAREST;
        if (xexp_k_call(op, src, dst, sw, sh, dw, dh, 0,0,0,0) == 0U) return dst;
    }
#endif
    if (!bilinear) {
        for (UWORD y = 0; y < dh; y++) {
            ULONG sy = ((ULONG)y * (ULONG)sh) / (ULONG)dh;
            if (sy >= sh) sy = sh - 1U;
            for (UWORD x = 0; x < dw; x++) {
                ULONG sx = ((ULONG)x * (ULONG)sw) / (ULONG)dw;
                if (sx >= sw) sx = sw - 1U;
                dst[(ULONG)y * dw + x] = src[sy * sw + sx];
            }
        }
        return dst;
    }
    /* Alpha-weighted 16.16 fixed-point bilinear interpolation (no dark fringes!) */
    ULONG step_x = (dw > 1) ? ((((ULONG)sw - 1U) << 16) / ((ULONG)dw - 1U)) : 0U;
    ULONG step_y = (dh > 1) ? ((((ULONG)sh - 1U) << 16) / ((ULONG)dh - 1U)) : 0U;
    for (UWORD y = 0; y < dh; y++) {
        ULONG fy = (ULONG)y * step_y;
        ULONG y0 = fy >> 16;
        ULONG y1 = (y0 + 1U < sh) ? (y0 + 1U) : y0;
        ULONG wy = (fy & 0xFFFFU) >> 8; /* 0..255 */
        ULONG wyi = 256U - wy;
        for (UWORD x = 0; x < dw; x++) {
            ULONG fx = (ULONG)x * step_x;
            ULONG x0 = fx >> 16;
            ULONG x1 = (x0 + 1U < sw) ? (x0 + 1U) : x0;
            ULONG wx = (fx & 0xFFFFU) >> 8;
            ULONG wxi = 256U - wx;

            ULONG w00 = (wxi * wyi) >> 8;
            ULONG w10 = (wx  * wyi) >> 8;
            ULONG w01 = (wxi * wy)  >> 8;
            ULONG w11 = (wx  * wy)  >> 8;

            ULONG c00 = src[y0 * sw + x0];
            ULONG c10 = src[y0 * sw + x1];
            ULONG c01 = src[y1 * sw + x0];
            ULONG c11 = src[y1 * sw + x1];

            ULONG a00 = (c00 >> 24) & 255U;
            ULONG a10 = (c10 >> 24) & 255U;
            ULONG a01 = (c01 >> 24) & 255U;
            ULONG a11 = (c11 >> 24) & 255U;

            ULONG wa00 = w00 * a00, wa10 = w10 * a10, wa01 = w01 * a01, wa11 = w11 * a11;
            ULONG wa_sum = wa00 + wa10 + wa01 + wa11;
            ULONG w_sum = w00 + w10 + w01 + w11;
            ULONG a_out = w_sum ? ((wa_sum + (w_sum >> 1)) / w_sum) : 0U;
            if (a_out > 255U) a_out = 255U;
            if (wa_sum == 0U || a_out == 0U) {
                dst[(ULONG)y * dw + x] = 0U;
            } else {
                ULONG r = (wa00 * ((c00 >> 16) & 255U) + wa10 * ((c10 >> 16) & 255U) +
                           wa01 * ((c01 >> 16) & 255U) + wa11 * ((c11 >> 16) & 255U) + (wa_sum >> 1)) / wa_sum;
                ULONG g = (wa00 * ((c00 >> 8) & 255U)  + wa10 * ((c10 >> 8) & 255U) +
                           wa01 * ((c01 >> 8) & 255U)  + wa11 * ((c11 >> 8) & 255U) + (wa_sum >> 1)) / wa_sum;
                ULONG b = (wa00 * (c00 & 255U)         + wa10 * (c10 & 255U) +
                           wa01 * (c01 & 255U)         + wa11 * (c11 & 255U) + (wa_sum >> 1)) / wa_sum;
                if (r > 255U) r = 255U;
                if (g > 255U) g = 255U;
                if (b > 255U) b = 255U;
                dst[(ULONG)y * dw + x] = (a_out << 24) | (r << 16) | (g << 8) | b;
            }
        }
    }
    return dst;
}

void icon_convert_depth(ULONG *px, UWORD w, UWORD h, UBYTE target_bpp, BOOL dither) {
    if (!px || w == 0 || h == 0) return;
    if (target_bpp >= 32) return;
    ULONG n = (ULONG)w * (ULONG)h;
    if (target_bpp == 24) {
        for (ULONG i = 0; i < n; i++) {
            ULONG a = (px[i] >> 24) & 255U;
            px[i] = (a >= 128U) ? (px[i] | 0xFF000000U) : 0U;
        }
        return;
    }

    const ULONG *pal = NULL;
    int pal_n = 0;
    ULONG pal256[256];
    if (target_bpp == 8) { build_pal256(pal256); pal = pal256; pal_n = 256; }
    else if (target_bpp == 4) { pal = g_os31_pal; pal_n = 16; }
    else if (target_bpp == 3) { pal = g_mwb_pal;  pal_n = 8; }
    else if (target_bpp == 2) { pal = g_wb13_pal; pal_n = 4; }
    else if (target_bpp == 1) { pal = g_mono_pal; pal_n = 2; }

    int *err_r = NULL, *err_g = NULL, *err_b = NULL;
    if (dither) {
        err_r = (int *)wb_zalloc((size_t)n * sizeof(int));
        err_g = (int *)wb_zalloc((size_t)n * sizeof(int));
        err_b = (int *)wb_zalloc((size_t)n * sizeof(int));
        if (!err_r || !err_g || !err_b) {
            if (err_r) wb_free(err_r);
            if (err_g) wb_free(err_g);
            if (err_b) wb_free(err_b);
            err_r = err_g = err_b = NULL;
            dither = FALSE;
        }
    }

    for (UWORD y = 0; y < h; y++) {
        for (UWORD x = 0; x < w; x++) {
            ULONG idx = (ULONG)y * w + x;
            ULONG c = px[idx];
            ULONG a = (c >> 24) & 255U;
            if (a < 128U) {
                px[idx] = (target_bpp == 16) ? (c & 0x00FFFFFFU) | (a << 24) : 0U;
                if (target_bpp == 16 && a < 16U) px[idx] = 0U;
                continue;
            }
            int r = (int)((c >> 16) & 255U);
            int g = (int)((c >> 8) & 255U);
            int b = (int)(c & 255U);
            if (dither) {
                r = ic_clampi(r + (err_r[idx] >> 4), 0, 255);
                g = ic_clampi(g + (err_g[idx] >> 4), 0, 255);
                b = ic_clampi(b + (err_b[idx] >> 4), 0, 255);
            }
            int nr, ng, nb;
            ULONG oa = (target_bpp == 16) ? a : 255U;
            if (target_bpp == 16) {
                nr = (r & 0xF8) | (r >> 5);
                ng = (g & 0xFC) | (g >> 6);
                nb = (b & 0xF8) | (b >> 5);
            } else {
                ULONG qc = pal[nearest_in_pal(((ULONG)r << 16) | ((ULONG)g << 8) | (ULONG)b, pal, pal_n)];
                nr = (int)((qc >> 16) & 255U);
                ng = (int)((qc >> 8) & 255U);
                nb = (int)(qc & 255U);
            }
            px[idx] = (oa << 24) | ((ULONG)nr << 16) | ((ULONG)ng << 8) | (ULONG)nb;
            if (dither) {
                int er = r - nr, eg = g - ng, eb = b - nb;
                if (x + 1U < w && ((px[idx + 1U] >> 24) >= 128U)) {
                    err_r[idx + 1U] += er * 7; err_g[idx + 1U] += eg * 7; err_b[idx + 1U] += eb * 7;
                }
                if (y + 1U < h) {
                    ULONG row = idx + w;
                    if (x > 0U && ((px[row - 1U] >> 24) >= 128U)) {
                        err_r[row - 1U] += er * 3; err_g[row - 1U] += eg * 3; err_b[row - 1U] += eb * 3;
                    }
                    if ((px[row] >> 24) >= 128U) {
                        err_r[row] += er * 5; err_g[row] += eg * 5; err_b[row] += eb * 5;
                    }
                    if (x + 1U < w && ((px[row + 1U] >> 24) >= 128U)) {
                        err_r[row + 1U] += er; err_g[row + 1U] += eg; err_b[row + 1U] += eb;
                    }
                }
            }
        }
    }
    if (err_r) wb_free(err_r);
    if (err_g) wb_free(err_g);
    if (err_b) wb_free(err_b);
}

ULONG *icon_generate_selected(const ULONG *nrm, UWORD w, UWORD h, int style) {
    if (!nrm || w == 0 || h == 0) return NULL;
    ULONG n = (ULONG)w * (ULONG)h;
    ULONG *sel = (ULONG *)wb_zalloc((size_t)n * 4U);
    if (!sel) return NULL;
    for (UWORD y = 0; y < h; y++) {
        for (UWORD x = 0; x < w; x++) {
            ULONG i = (ULONG)y * w + x;
            ULONG c = nrm[i];
            ULONG a = (c >> 24) & 255U;
            ULONG r = (c >> 16) & 255U;
            ULONG g = (c >> 8) & 255U;
            ULONG b = c & 255U;
            if (style == ICON_SEL_INVERT) {
                if (a) sel[i] = (a << 24) | ((255U - r) << 16) | ((255U - g) << 8) | (255U - b);
            } else if (style == ICON_SEL_DARKEN) {
                if (a) sel[i] = (a << 24) | (((r * 3U) / 4U) << 16) | (((g * 3U) / 4U) << 8) | ((b * 3U) / 4U);
            } else if (style == ICON_SEL_EMBOSS) {
                if (y > 0 && x > 0) {
                    ULONG sc = nrm[(ULONG)(y - 1U) * w + (x - 1U)];
                    ULONG sa = (sc >> 24) & 255U;
                    if (sa) {
                        ULONG sr = (sc >> 16) & 255U, sg = (sc >> 8) & 255U, sb = sc & 255U;
                        sr = (sr + 24U > 255U) ? 255U : sr + 24U;
                        sg = (sg + 16U > 255U) ? 255U : sg + 16U;
                        sel[i] = (sa << 24) | (sr << 16) | (sg << 8) | sb;
                    }
                }
            } else if (style == ICON_SEL_HALO) {
                if (a >= 32U) {
                    ULONG nr = (r + 22U > 255U) ? 255U : r + 22U;
                    ULONG ng = (g + 16U > 255U) ? 255U : g + 16U;
                    sel[i] = (a << 24) | (nr << 16) | (ng << 8) | b;
                } else {
                    BOOL near_op = FALSE;
                    for (int dy = -2; dy <= 2 && !near_op; dy++) {
                        int ny = (int)y + dy;
                        if (ny < 0 || ny >= (int)h) continue;
                        for (int dx = -2; dx <= 2; dx++) {
                            int nx = (int)x + dx;
                            if (nx < 0 || nx >= (int)w) continue;
                            if ((nrm[(ULONG)ny * w + (ULONG)nx] >> 24) >= 128U) { near_op = TRUE; break; }
                        }
                    }
                    if (near_op) sel[i] = 0xCCFFD040U;
                }
            } else { /* ICON_SEL_GLOW */
                if (a >= 16U) {
                    ULONG nr = (r * 3U + 255U) / 4U;
                    ULONG ng = (g * 3U + 215U) / 4U;
                    ULONG nb = (b * 3U + 80U) / 4U;
                    if (nr > 255U) nr = 255U;
                    if (ng > 255U) ng = 255U;
                    if (nb > 255U) nb = 255U;
                    sel[i] = (a << 24) | (nr << 16) | (ng << 8) | nb;
                }
            }
        }
    }
    return sel;
}

/* ==================== PNG Encoder / Decoder (RGBA32 + icOn/aiXI + Dual-PNG) ==================== */
static void png_append_chunk(UBYTE **pbuf, ULONG *psz, ULONG *pcap, const char tag[4], const UBYTE *data, ULONG dlen) {
    UBYTE hdr[8];
    wb_wbe32(hdr, dlen);
    wb_memcpy(hdr + 4, tag, 4);
    buf_append(pbuf, psz, pcap, hdr, 8);
    if (dlen > 0 && data) buf_append(pbuf, psz, pcap, data, dlen);
    UBYTE *crc_in = (UBYTE *)wb_malloc(4U + dlen);
    ULONG crc = 0U;
    if (crc_in) {
        wb_memcpy(crc_in, tag, 4);
        if (dlen > 0 && data) wb_memcpy(crc_in + 4, data, dlen);
        crc = icon_crc32_buf(crc_in, 4U + dlen);
        wb_free(crc_in);
    }
    UBYTE cb[4];
    wb_wbe32(cb, crc);
    buf_append(pbuf, psz, pcap, cb, 4);
}

BOOL icon_encode_png_rgba(const ULONG *px, UWORD w, UWORD h, const UBYTE *icon_meta, ULONG icon_meta_len,
                          const UBYTE *aixi_meta, ULONG aixi_meta_len, UBYTE **out_buf, ULONG *out_len) {
    if (!px || w == 0 || h == 0 || w > ICON_MAX_DIM || h > ICON_MAX_DIM || !out_buf || !out_len) return FALSE;
    ULONG stride = 1U + (ULONG)w * 4U;
    UBYTE *raw = (UBYTE *)wb_malloc((size_t)stride * (size_t)h);
    if (!raw) return FALSE;
    for (UWORD y = 0; y < h; y++) {
        UBYTE *row = raw + (ULONG)y * stride;
        row[0] = 0U; /* filter None */
        for (UWORD x = 0; x < w; x++) {
            ULONG c = px[(ULONG)y * w + x];
            row[1U + (ULONG)x * 4U + 0U] = (UBYTE)((c >> 16) & 255U);
            row[1U + (ULONG)x * 4U + 1U] = (UBYTE)((c >> 8) & 255U);
            row[1U + (ULONG)x * 4U + 2U] = (UBYTE)(c & 255U);
            row[1U + (ULONG)x * 4U + 3U] = (UBYTE)((c >> 24) & 255U);
        }
    }
    UBYTE *zlib_buf = NULL;
    ULONG zlen = icon_zlib_wrap(raw, stride * (ULONG)h, &zlib_buf, &zlen);
    wb_free(raw);
    if (!zlen || !zlib_buf) return FALSE;

    UBYTE *buf = NULL; ULONG sz = 0, cap = 0;
    buf_append(&buf, &sz, &cap, g_png_sig, 8);
    UBYTE ihdr[13];
    wb_wbe32(ihdr + 0, (ULONG)w);
    wb_wbe32(ihdr + 4, (ULONG)h);
    ihdr[8] = 8; ihdr[9] = 6; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0; /* 8-bit RGBA */
    png_append_chunk(&buf, &sz, &cap, "IHDR", ihdr, 13);
    if (icon_meta && icon_meta_len > 0) png_append_chunk(&buf, &sz, &cap, "icOn", icon_meta, icon_meta_len);
    if (aixi_meta && aixi_meta_len > 0) png_append_chunk(&buf, &sz, &cap, "aiXI", aixi_meta, aixi_meta_len);
    png_append_chunk(&buf, &sz, &cap, "IDAT", zlib_buf, zlen);
    png_append_chunk(&buf, &sz, &cap, "IEND", NULL, 0);
    wb_free(zlib_buf);
    if (!buf) return FALSE;
    *out_buf = buf;
    *out_len = sz;
    return TRUE;
}

/* ==================== Planar Helper ==================== */
static UBYTE nearest_pen_pal(ULONG argb, const ULONG *pal, int n) {
    if ((argb >> 24) < 128) return 0;
    return (UBYTE)nearest_in_pal(argb, pal, n);
}

static void write_planar_image(UBYTE **pbuf, ULONG *psz, ULONG *pcap, const ULONG *argb, int w, int h, int depth, BOOL use_mwb) {
    int word_w = (w + 15) / 16;
    ULONG plane_bytes = (ULONG)(word_w * 2 * h);
    ULONG total = 20U + plane_bytes * (ULONG)depth;
    UBYTE *o = (UBYTE *)wb_zalloc(total);
    if (!o) return;
    wb_wbe16(o + 4, (UWORD)w);
    wb_wbe16(o + 6, (UWORD)h);
    wb_wbe16(o + 8, (UWORD)depth);
    o[14] = (UBYTE)((depth >= 8) ? 0xFFU : ((1U << depth) - 1U)); /* PlanePick */
    UBYTE *pl = o + 20;
    ULONG pal256[256];
    const ULONG *pal = g_os31_pal;
    int pn = 16;
    if (use_mwb) { pal = g_mwb_pal; pn = 8; }
    else if (depth <= 1) { pal = g_mono_pal; pn = 2; }
    else if (depth == 2) { pal = g_wb13_pal; pn = 4; }
    else if (depth == 3) { pal = g_os31_pal; pn = 8; }
    else if (depth == 4) { pal = g_os31_pal; pn = 16; }
    else { build_pal256(pal256); pal = pal256; pn = (1 << depth); if (pn > 256) pn = 256; }

    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            UBYTE pen = nearest_pen_pal(argb[y * w + x], pal, pn);
            for (int d = 0; d < depth; d++) {
                if (pen & (1U << d)) {
                    pl[(ULONG)d * plane_bytes + (ULONG)(y * word_w * 2 + (x / 8))] |= (UBYTE)(0x80U >> (x & 7));
                }
            }
        }
    }
    buf_append(pbuf, psz, pcap, o, total);
    wb_free(o);
}

static ULONG *read_planar_image(const UBYTE *buf, ULONG len, ULONG *pos, UWORD *out_w, UWORD *out_h, UWORD *out_depth) {
    if (*pos + 20 > len) return NULL;
    const UBYTE *o = buf + *pos;
    UWORD w = wb_be16(o + 4);
    UWORD h = wb_be16(o + 6);
    UWORD depth = wb_be16(o + 8);
    *pos += 20;
    if (w == 0 || h == 0 || w > ICON_MAX_DIM || h > ICON_MAX_DIM || depth > 8) return NULL;
    ULONG word_w = ((ULONG)w + 15U) / 16U;
    ULONG plane_bytes = word_w * 2U * (ULONG)h;
    ULONG need = plane_bytes * (ULONG)depth;
    if (*pos + need > len) return NULL;
    const UBYTE *pl = buf + *pos;
    *pos += need;
    ULONG *argb = (ULONG *)wb_zalloc((size_t)w * (size_t)h * 4U);
    if (!argb) return NULL;
    ULONG pal256[256];
    const ULONG *pal = g_os31_pal;
    if (depth > 4) { build_pal256(pal256); pal = pal256; }
    else if (depth <= 2) pal = g_wb13_pal;
    for (UWORD y = 0; y < h; y++) {
        for (UWORD x = 0; x < w; x++) {
            ULONG pen = 0;
            for (UWORD d = 0; d < depth; d++) {
                UBYTE byte = pl[(ULONG)d * plane_bytes + (ULONG)(y * word_w * 2U + (x / 8U))];
                if (byte & (0x80U >> (x & 7U))) pen |= (1U << d);
            }
            argb[(ULONG)y * w + x] = (pen == 0) ? 0x00000000U : pal[pen & ((depth > 4) ? 255U : 15U)];
        }
    }
    *out_w = w; *out_h = h;
    if (out_depth) *out_depth = depth;
    return argb;
}

/* ==================== GlowIcons IMAG Codec (255-col + transparent) ==================== */
static void write_imag_chunk(UBYTE **pbuf, ULONG *psz, ULONG *pcap, const ULONG *px, UWORD w, UWORD h) {
    ULONG n = (ULONG)w * (ULONG)h;
    ULONG pal[256];
    int npal = 1;
    pal[0] = 0x00000000U; /* transparent slot */
    UBYTE *idxbuf = (UBYTE *)wb_zalloc(n);
    if (!idxbuf) return;
    /* Build adaptive palette up to 255 opaque colors; fallback to nearest if exceeded */
    for (ULONG i = 0; i < n; i++) {
        ULONG c = px[i];
        if ((c >> 24) < 128U) { idxbuf[i] = 0; continue; }
        ULONG rgb = c | 0xFF000000U;
        int found = -1;
        for (int p = 1; p < npal; p++) {
            if (pal[p] == rgb) { found = p; break; }
        }
        if (found < 0 && npal < 256) {
            found = npal;
            pal[npal++] = rgb;
        }
        if (found < 0) found = 1 + (int)nearest_in_pal(rgb, pal + 1, npal - 1);
        idxbuf[i] = (UBYTE)found;
    }
    /* GlowIcons IMAG header (10 bytes): trans, npal-1, flags(3=trans+pal), img_comp(0), pal_comp(0), depth(8), pad */
    ULONG csz = 10U + (ULONG)npal * 3U + n;
    UBYTE hdr[18];
    wb_wbe32(hdr + 0, MAKE_ID('I','M','A','G'));
    wb_wbe32(hdr + 4, csz);
    hdr[8]  = 0;                    /* transparent color index */
    hdr[9]  = (UBYTE)(npal - 1);    /* num colors - 1 */
    hdr[10] = 0x03U;                /* bit0: transparent, bit1: has palette */
    hdr[11] = 0;                    /* uncompressed image */
    hdr[12] = 0;                    /* uncompressed palette */
    hdr[13] = 8;                    /* 8-bit chunky */
    wb_wbe32(hdr + 14, 0U);
    buf_append(pbuf, psz, pcap, hdr, 18);
    for (int p = 0; p < npal; p++) {
        UBYTE rgb3[3] = { (UBYTE)((pal[p] >> 16) & 255U), (UBYTE)((pal[p] >> 8) & 255U), (UBYTE)(pal[p] & 255U) };
        buf_append(pbuf, psz, pcap, rgb3, 3);
    }
    buf_append(pbuf, psz, pcap, idxbuf, n);
    if (csz & 1U) buf_append_u8(pbuf, psz, pcap, 0);
    wb_free(idxbuf);
}

static ULONG *read_imag_chunk(const UBYTE *d, ULONG csz, UWORD w, UWORD h) {
    if (!d || csz < 10U || w == 0 || h == 0 || w > ICON_MAX_DIM || h > ICON_MAX_DIM) return NULL;
    UBYTE trans = d[0];
    ULONG npal = (ULONG)d[1] + 1U;
    UBYTE flags = d[2];
    UBYTE img_comp = d[3];
    UBYTE pal_comp = d[4];
    ULONG off = 10U;
    ULONG pal[256];
    for (ULONG i = 0; i < 256; i++) pal[i] = g_os31_pal[i & 15U];
    if (flags & 2U) {
        if (pal_comp != 0) {
            /* Palette compressed (simple skip if unsupported? fallback unpack PackBits-style) */
            ULONG pi = 0;
            while (off < csz && pi < npal * 3U) {
                int8_t n = (int8_t)d[off++];
                if (n >= 0) {
                    ULONG cnt = (ULONG)n + 1U;
                    while (cnt-- && off < csz && pi < npal * 3U) {
                        ULONG ci = pi / 3U, ch = pi % 3U;
                        if (ch == 0) pal[ci] = 0xFF000000U | ((ULONG)d[off++] << 16);
                        else if (ch == 1) pal[ci] |= ((ULONG)d[off++] << 8);
                        else pal[ci] |= d[off++];
                        pi++;
                    }
                } else if (n > -128 && off < csz) {
                    ULONG cnt = (ULONG)(-n) + 1U;
                    UBYTE v = d[off++];
                    while (cnt-- && pi < npal * 3U) {
                        ULONG ci = pi / 3U, ch = pi % 3U;
                        if (ch == 0) pal[ci] = 0xFF000000U | ((ULONG)v << 16);
                        else if (ch == 1) pal[ci] |= ((ULONG)v << 8);
                        else pal[ci] |= v;
                        pi++;
                    }
                }
            }
        } else {
            for (ULONG i = 0; i < npal && off + 3U <= csz; i++, off += 3U) {
                pal[i] = 0xFF000000U | ((ULONG)d[off] << 16) | ((ULONG)d[off + 1U] << 8) | d[off + 2U];
            }
        }
    }
    if (flags & 1U) pal[trans] = 0x00000000U;
    ULONG pxc = (ULONG)w * (ULONG)h;
    ULONG *px = (ULONG *)wb_zalloc((size_t)pxc * 4U);
    if (!px) return NULL;
    if (img_comp == 0) {
#ifdef PFS3_FREESTANDING
        if (pxc >= 64U && off + pxc <= csz && xexp_ready(XEXP_CAP_DATATYPES)) {
            UBYTE *pb = (UBYTE *)wb_malloc(1024U + (size_t)pxc);
            if (pb) {
                for (ULONG i = 0; i < 256U; i++) wb_wbe32(pb + i * 4U, pal[i]);
                wb_memcpy(pb + 1024U, d + off, (size_t)pxc);
                BOOL xok = (xexp_k_call(XEXP_OP_DT_CLUT8_TO_ARGB, pb, px, pxc, 0,0,0,0,0,0,0) == 0U);
                wb_free(pb);
                if (xok) return px;
            }
        }
#endif
        for (ULONG i = 0; i < pxc && off + i < csz; i++) px[i] = pal[d[off + i]];
    } else {
        /* PackBits / ByteRun1 chunky */
        ULONG dp = 0;
        while (off < csz && dp < pxc) {
            int8_t n = (int8_t)d[off++];
            if (n >= 0) {
                ULONG cnt = (ULONG)n + 1U;
                while (cnt-- && off < csz && dp < pxc) px[dp++] = pal[d[off++]];
            } else if (n > -128 && off < csz) {
                ULONG cnt = (ULONG)(-n) + 1U;
                UBYTE v = d[off++];
                while (cnt-- && dp < pxc) px[dp++] = pal[v];
            }
        }
    }
    return px;
}

/* ==================== NewIcons IM1=/IM2= 7-bit Codec ==================== */
static BOOL is_newicon_tt(const char *s) {
    if (!s) return FALSE;
    if (wb_strnicmp(s, "IM1=", 4) == 0 || wb_strnicmp(s, "IM2=", 4) == 0) return TRUE;
    if (wb_strcmp(s, NI_MARKER) == 0) return TRUE;
    return FALSE;
}

static void ni_put_bits(char **line, int *llen, int *lcap, ULONG *acc, int *nbits, ULONG val, int k) {
    *acc = (*acc << k) | (val & ((1U << k) - 1U));
    *nbits += k;
    while (*nbits >= 7) {
        *nbits -= 7;
        UBYTE v = (UBYTE)((*acc >> *nbits) & 0x7FU);
        char ch = (v <= 0x4FU) ? (char)(v + 0x20U) : (char)(v + 0x51U);
        if (*llen + 2 >= *lcap) {
            int nc = (*lcap ? *lcap : 256) * 2;
            char *nb = (char *)wb_malloc((size_t)nc);
            if (!nb) return;
            if (*line) { wb_memcpy(nb, *line, (size_t)*llen); wb_free(*line); }
            *line = nb; *lcap = nc;
        }
        (*line)[(*llen)++] = ch;
        (*line)[*llen] = '\0';
    }
}

static void ni_encode_image_tts(const char *prefix, const ULONG *px, UWORD w, UWORD h,
                                STRPTR **arr, int *cnt, int *cap) {
    if (!px || w == 0 || h == 0) return;
    UWORD ew = w > 93 ? 93 : w;
    UWORD eh = h > 93 ? 93 : h;
    ULONG n = (ULONG)ew * (ULONG)eh;
    ULONG pal[32];
    int npal = 1;
    pal[0] = 0x00000000U;
    UBYTE *idx = (UBYTE *)wb_zalloc(n);
    if (!idx) return;
    for (UWORD y = 0; y < eh; y++) {
        for (UWORD x = 0; x < ew; x++) {
            ULONG c = px[(ULONG)y * w + x];
            if ((c >> 24) < 128U) { idx[(ULONG)y * ew + x] = 0; continue; }
            ULONG rgb = c | 0xFF000000U;
            int found = -1;
            for (int p = 1; p < npal; p++) if (pal[p] == rgb) { found = p; break; }
            if (found < 0 && npal < 32) { found = npal; pal[npal++] = rgb; }
            if (found < 0) found = 1 + (int)nearest_in_pal(rgb, pal + 1, npal - 1);
            idx[(ULONG)y * ew + x] = (UBYTE)found;
        }
    }
    /* Header line: IMx=B<w+0x21><h+0x21><npal_hi><npal_lo> */
    char hdr[32];
    wb_snprintf(hdr, sizeof(hdr), "%sB%c%c%c%c", prefix,
                (char)(ew + 0x21U), (char)(eh + 0x21U),
                (char)(((npal >> 6) & 0x3FU) + 0x21U), (char)((npal & 0x3FU) + 0x21U));
    char *s = NULL; int sl = 0, sc = 0;
    ULONG acc = 0U; int nbits = 0;
    for (int p = 0; p < npal; p++) {
        ni_put_bits(&s, &sl, &sc, &acc, &nbits, (pal[p] >> 16) & 255U, 8);
        ni_put_bits(&s, &sl, &sc, &acc, &nbits, (pal[p] >> 8) & 255U, 8);
        ni_put_bits(&s, &sl, &sc, &acc, &nbits, pal[p] & 255U, 8);
    }
    int bits_px = 1;
    while ((1 << bits_px) < npal) bits_px++;
    for (ULONG i = 0; i < n; i++) ni_put_bits(&s, &sl, &sc, &acc, &nbits, idx[i], bits_px);
    if (nbits > 0) ni_put_bits(&s, &sl, &sc, &acc, &nbits, 0U, 7 - nbits);
    wb_free(idx);

    /* Append header + chunked 110-char tooltype lines */
    if (*cnt + 2 > *cap) {
        int nc = (*cap ? *cap : 16) * 2;
        STRPTR *na = (STRPTR *)wb_zalloc((size_t)(nc + 1) * sizeof(STRPTR));
        if (na) { if (*arr) { wb_memcpy(na, *arr, (size_t)(*cnt) * sizeof(STRPTR)); wb_free(*arr); } *arr = na; *cap = nc; }
    }
    (*arr)[*cnt] = (STRPTR)wb_malloc(wb_strlen(hdr) + 1);
    wb_strcpy((*arr)[*cnt], hdr);
    (*cnt)++;
    int off = 0;
    while (s && off < sl) {
        int take = sl - off;
        if (take > 110) take = 110;
        if (*cnt + 2 > *cap) {
            int nc = (*cap ? *cap : 16) * 2;
            STRPTR *na = (STRPTR *)wb_zalloc((size_t)(nc + 1) * sizeof(STRPTR));
            if (na) { if (*arr) { wb_memcpy(na, *arr, (size_t)(*cnt) * sizeof(STRPTR)); wb_free(*arr); } *arr = na; *cap = nc; }
        }
        char *tt = (char *)wb_malloc((size_t)take + 6U);
        wb_memcpy(tt, prefix, 4);
        wb_memcpy(tt + 4, s + off, (size_t)take);
        tt[4 + take] = '\0';
        (*arr)[(*cnt)++] = (STRPTR)tt;
        off += take;
    }
    if (s) wb_free(s);
}

static ULONG *ni_decode_image_tts(STRPTR *tts, int tt_cnt, const char *prefix, UWORD *out_w, UWORD *out_h) {
    char *stream = NULL;
    int slen = 0, scap = 0;
    UWORD w = 0, h = 0;
    int npal = 0;
    BOOL trans = TRUE;
    BOOL first = TRUE;
    for (int i = 0; i < tt_cnt; i++) {
        const char *tt = tts[i];
        if (!tt || wb_strnicmp(tt, prefix, 4) != 0) continue;
        const char *p = tt + 4;
        if (first) {
            if (wb_strlen(p) < 5) return NULL;
            trans = (p[0] == 'B');
            w = (UWORD)((UBYTE)p[1] - 0x21U);
            h = (UWORD)((UBYTE)p[2] - 0x21U);
            npal = (int)(((UBYTE)p[3] - 0x21U) << 6) | (int)((UBYTE)p[4] - 0x21U);
            first = FALSE;
            if (w == 0 || h == 0 || w > ICON_MAX_DIM || h > ICON_MAX_DIM || npal < 1 || npal > 256) return NULL;
            continue;
        }
        int pl = (int)wb_strlen(p);
        if (slen + pl + 1 > scap) {
            int nc = (scap ? scap : 256) * 2;
            while (nc < slen + pl + 1) nc *= 2;
            char *ns = (char *)wb_malloc((size_t)nc);
            if (!ns) { if (stream) wb_free(stream); return NULL; }
            if (stream) { wb_memcpy(ns, stream, (size_t)slen); wb_free(stream); }
            stream = ns; scap = nc;
        }
        wb_memcpy(stream + slen, p, (size_t)pl);
        slen += pl;
        stream[slen] = '\0';
    }
    if (first || !stream || w == 0 || h == 0) { if (stream) wb_free(stream); return NULL; }
    ULONG acc = 0U; int nbits = 0, pos = 0;
    ULONG pal[256];
    for (int p = 0; p < npal; p++) {
        ULONG ch[3] = { 0, 0, 0 };
        for (int k = 0; k < 3; k++) {
            while (nbits < 8 && pos < slen) {
                UBYTE c = (UBYTE)stream[pos++];
                UBYTE v = (c >= 0xA1U) ? (UBYTE)(c - 0x51U) : (UBYTE)(c - 0x20U);
                acc = (acc << 7) | (v & 0x7FU);
                nbits += 7;
            }
            if (nbits >= 8) { nbits -= 8; ch[k] = (acc >> nbits) & 0xFFU; }
        }
        pal[p] = 0xFF000000U | (ch[0] << 16) | (ch[1] << 8) | ch[2];
    }
    if (trans) pal[0] = 0x00000000U;
    int bits_px = 1;
    while ((1 << bits_px) < npal) bits_px++;
    ULONG n = (ULONG)w * (ULONG)h;
    ULONG *px = (ULONG *)wb_zalloc((size_t)n * 4U);
    if (!px) { wb_free(stream); return NULL; }
    for (ULONG i = 0; i < n; i++) {
        while (nbits < bits_px && pos < slen) {
            UBYTE c = (UBYTE)stream[pos++];
            UBYTE v = (c >= 0xA1U) ? (UBYTE)(c - 0x51U) : (UBYTE)(c - 0x20U);
            acc = (acc << 7) | (v & 0x7FU);
            nbits += 7;
        }
        ULONG idx = 0;
        if (nbits >= bits_px) { nbits -= bits_px; idx = (acc >> nbits) & ((1U << bits_px) - 1U); }
        px[i] = pal[idx < (ULONG)npal ? idx : 0U];
    }
    wb_free(stream);
    *out_w = w; *out_h = h;
    return px;
}

/* ==================== Core DiskObject Serialization ==================== */
static void write_classic_metadata_and_images(const struct DiskObject *dob, BOOL include_images,
                                                UBYTE **out_buf, ULONG *out_len) {
    UBYTE *buf = NULL; ULONG sz = 0, cap = 0;
    UBYTE hdr[78];
    wb_memset(hdr, 0, sizeof(hdr));
    wb_wbe16(hdr + 0, WB_DISKMAGIC);
    wb_wbe16(hdr + 2, WB_DISKVERSION);
    int iw = dob->do_ImgW ? dob->do_ImgW : 40;
    int ih = dob->do_ImgH ? dob->do_ImgH : 36;
    wb_wbe16(hdr + 12, (UWORD)iw);
    wb_wbe16(hdr + 14, (UWORD)ih);
    wb_wbe32(hdr + 22, (include_images && dob->do_ARGBNormal) ? 1U : 0U);
    wb_wbe32(hdr + 26, (include_images && dob->do_ARGBSelected) ? 1U : 0U);
    hdr[48] = dob->do_Type;
    hdr[49] = (dob->do_IconFlags & ICONF_CUSTOM) ? ICON_PAD_CUSTOM_MARK : 0U;
    wb_wbe32(hdr + 50, dob->do_DefaultTool ? 1U : 0U);

    /* Build effective tooltype list (add NewIcons IM1=/IM2= when ICON_FMT_NEWICON) */
    STRPTR *eff_tt = NULL; int eff_cnt = 0, eff_cap = 0;
    BOOL free_eff = FALSE;
    if (dob->do_IconFormat == ICON_FMT_NEWICON && dob->do_ARGBNormal) {
        free_eff = TRUE;
        eff_cap = dob->do_ToolTypeCount + 16;
        eff_tt = (STRPTR *)wb_zalloc((size_t)(eff_cap + 1) * sizeof(STRPTR));
        for (int i = 0; i < dob->do_ToolTypeCount; i++) {
            if (!dob->do_ToolTypes[i] || is_newicon_tt(dob->do_ToolTypes[i])) continue;
            eff_tt[eff_cnt] = (STRPTR)wb_malloc(wb_strlen(dob->do_ToolTypes[i]) + 1);
            wb_strcpy(eff_tt[eff_cnt], dob->do_ToolTypes[i]);
            eff_cnt++;
        }
        if (eff_cnt + 2 > eff_cap) {
            int nc = eff_cap * 2;
            STRPTR *na = (STRPTR *)wb_zalloc((size_t)(nc + 1) * sizeof(STRPTR));
            if (na) { wb_memcpy(na, eff_tt, (size_t)eff_cnt * sizeof(STRPTR)); wb_free(eff_tt); eff_tt = na; eff_cap = nc; }
        }
        eff_tt[eff_cnt] = (STRPTR)wb_malloc(wb_strlen(NI_MARKER) + 1);
        wb_strcpy(eff_tt[eff_cnt], NI_MARKER);
        eff_cnt++;
        ni_encode_image_tts("IM1=", dob->do_ARGBNormal, (UWORD)iw, (UWORD)ih, &eff_tt, &eff_cnt, &eff_cap);
        if (dob->do_ARGBSelected) {
            ni_encode_image_tts("IM2=", dob->do_ARGBSelected, (UWORD)iw, (UWORD)ih, &eff_tt, &eff_cnt, &eff_cap);
        }
    } else {
        eff_tt = dob->do_ToolTypes;
        eff_cnt = dob->do_ToolTypeCount;
    }

    wb_wbe32(hdr + 54, eff_cnt > 0 ? 1U : 0U);
    wb_wbe32(hdr + 58, (ULONG)dob->do_CurrentX);
    wb_wbe32(hdr + 62, (ULONG)dob->do_CurrentY);
    wb_wbe32(hdr + 66, dob->do_DrawerData ? 1U : 0U);
    wb_wbe32(hdr + 70, dob->do_ToolWindow ? 1U : 0U);
    wb_wbe32(hdr + 74, dob->do_StackSize ? (ULONG)dob->do_StackSize : 16384U);
    buf_append(&buf, &sz, &cap, hdr, 78);

    if (dob->do_DrawerData) {
        UBYTE dd[56]; wb_memset(dd, 0, sizeof(dd));
        wb_wbe16(dd + 0, (UWORD)dob->do_DrawerData->dd_NewWindow.LeftEdge);
        wb_wbe16(dd + 2, (UWORD)dob->do_DrawerData->dd_NewWindow.TopEdge);
        wb_wbe16(dd + 4, (UWORD)dob->do_DrawerData->dd_NewWindow.Width);
        wb_wbe16(dd + 6, (UWORD)dob->do_DrawerData->dd_NewWindow.Height);
        wb_wbe32(dd + 42, (ULONG)dob->do_DrawerData->dd_CurrentX);
        wb_wbe32(dd + 46, (ULONG)dob->do_DrawerData->dd_CurrentY);
        wb_wbe32(dd + 50, dob->do_DrawerData->dd_Flags);
        wb_wbe16(dd + 54, dob->do_DrawerData->dd_ViewModes);
        buf_append(&buf, &sz, &cap, dd, 56);
    }

    if (include_images) {
        int pdepth = (dob->do_IconFormat == ICON_FMT_MAGICWB) ? 3 :
                     ((dob->do_IconFormat == ICON_FMT_PLANAR && dob->do_ColorDepth >= 1 && dob->do_ColorDepth <= 8)
                      ? (int)dob->do_ColorDepth : 3);
        BOOL mwb = (dob->do_IconFormat == ICON_FMT_MAGICWB);
        if (dob->do_ARGBNormal) write_planar_image(&buf, &sz, &cap, dob->do_ARGBNormal, iw, ih, pdepth, mwb);
        if (dob->do_ARGBSelected) write_planar_image(&buf, &sz, &cap, dob->do_ARGBSelected, iw, ih, pdepth, mwb);
    }
    if (dob->do_DefaultTool) buf_append_bstr(&buf, &sz, &cap, dob->do_DefaultTool);
    if (eff_cnt > 0 && eff_tt) {
        UBYTE cntb[4]; wb_wbe32(cntb, (ULONG)((eff_cnt + 1) * 4));
        buf_append(&buf, &sz, &cap, cntb, 4);
        for (int i = 0; i < eff_cnt; i++) {
            buf_append_bstr(&buf, &sz, &cap, eff_tt[i] ? eff_tt[i] : "");
        }
    }
    if (dob->do_ToolWindow) buf_append_bstr(&buf, &sz, &cap, dob->do_ToolWindow);
    if (free_eff && eff_tt) {
        for (int i = 0; i < eff_cnt; i++) if (eff_tt[i]) wb_free(eff_tt[i]);
        wb_free(eff_tt);
    }
    *out_buf = buf;
    *out_len = sz;
}

BOOL icon_write_info_buf(const struct DiskObject *dob, UBYTE **out_buf, ULONG *out_len) {
    if (!dob || !out_buf || !out_len) return FALSE;
    int iw = dob->do_ImgW ? dob->do_ImgW : 40;
    int ih = dob->do_ImgH ? dob->do_ImgH : 36;
    UBYTE fmt = dob->do_IconFormat;

    /* Default legacy callers that didn't set format get RAW_TRUECOLOR when ARGB exists */
    if (fmt == ICON_FMT_PLANAR && dob->do_HasGlow && dob->do_ColorDepth == 0) {
        fmt = ICON_FMT_RAW_TRUECOLOR;
    }

    /* 1. PNG / Dual-PNG TrueColor .info (with icOn metadata + aiXI chunk) */
    if (fmt == ICON_FMT_PNG && dob->do_ARGBNormal) {
        UBYTE *meta = NULL; ULONG mlen = 0;
        write_classic_metadata_and_images(dob, FALSE, &meta, &mlen);
        UBYTE aixi[4] = {
            ICON_FMT_PNG,
            dob->do_ColorDepth ? dob->do_ColorDepth : 32,
            (UBYTE)((dob->do_IconFlags >> 8) & 0xFFU),
            (UBYTE)(dob->do_IconFlags & 0xFFU)
        };
        UBYTE *p1 = NULL; ULONG p1l = 0;
        BOOL ok = icon_encode_png_rgba(dob->do_ARGBNormal, (UWORD)iw, (UWORD)ih,
                                       meta, mlen, aixi, 4, &p1, &p1l);
        if (meta) wb_free(meta);
        if (!ok) return FALSE;
        if (dob->do_ARGBSelected) {
            UBYTE *p2 = NULL; ULONG p2l = 0;
            if (icon_encode_png_rgba(dob->do_ARGBSelected, (UWORD)iw, (UWORD)ih,
                                     NULL, 0, NULL, 0, &p2, &p2l)) {
                UBYTE *comb = (UBYTE *)wb_malloc(p1l + p2l);
                if (comb) {
                    wb_memcpy(comb, p1, p1l);
                    wb_memcpy(comb + p1l, p2, p2l);
                    wb_free(p1); wb_free(p2);
                    *out_buf = comb; *out_len = p1l + p2l;
                    return TRUE;
                }
                wb_free(p2);
            }
        }
        *out_buf = p1; *out_len = p1l;
        return TRUE;
    }

    /* 2. Classic .info base (78B hdr + DrawerData + Planar images + DefaultTool + ToolTypes + ToolWindow) */
    UBYTE *buf = NULL; ULONG sz = 0, cap = 0;
    write_classic_metadata_and_images(dob, TRUE, &buf, &sz);
    cap = sz;
    if (!buf) return FALSE;

    /* 3. Append FORM ICON extension for GlowIcons IMAG, OS4 zlib ARGB, or Raw TrueColor ARGB */
    if (dob->do_ARGBNormal && iw > 0 && ih > 0 &&
        (fmt == ICON_FMT_GLOWICON || fmt == ICON_FMT_OS4_ARGB || fmt == ICON_FMT_RAW_TRUECOLOR)) {
        UBYTE fflags = (dob->do_IconFlags & ICONF_CUSTOM) ? 0x01U : 0x00U;
        UBYTE *ext = NULL; ULONG esz = 0, ecap = 0;

        if (fmt == ICON_FMT_GLOWICON) {
            UBYTE face[20];
            wb_wbe32(face + 0, MAKE_ID('F','A','C','E'));
            wb_wbe32(face + 4, 12U);
            wb_wbe16(face + 8, (UWORD)iw);
            wb_wbe16(face + 10, (UWORD)ih);
            face[12] = dob->do_ARGBSelected ? 2 : 1;
            face[13] = fflags;
            wb_wbe16(face + 14, 0x0101U);
            wb_wbe32(face + 16, 0U);
            buf_append(&ext, &esz, &ecap, face, 20);
            write_imag_chunk(&ext, &esz, &ecap, dob->do_ARGBNormal, (UWORD)iw, (UWORD)ih);
            if (dob->do_ARGBSelected) write_imag_chunk(&ext, &esz, &ecap, dob->do_ARGBSelected, (UWORD)iw, (UWORD)ih);
        } else if (fmt == ICON_FMT_OS4_ARGB) {
            ULONG pxc = (ULONG)iw * (ULONG)ih;
            ULONG raw_sz = pxc * 4U * (dob->do_ARGBSelected ? 2U : 1U);
            UBYTE *raw = (UBYTE *)wb_malloc(raw_sz);
            UBYTE *zbuf = NULL; ULONG zlen = 0;
            if (raw) {
                for (ULONG i = 0; i < pxc; i++) wb_wbe32(raw + i * 4U, dob->do_ARGBNormal[i]);
                if (dob->do_ARGBSelected) {
                    for (ULONG i = 0; i < pxc; i++) wb_wbe32(raw + (pxc + i) * 4U, dob->do_ARGBSelected[i]);
                }
                zlen = icon_zlib_wrap(raw, raw_sz, &zbuf, &zlen);
                wb_free(raw);
            }
            if (zbuf && zlen > 0) {
                fflags |= 0x02U; /* compressed ARGB */
                UBYTE face[20];
                wb_wbe32(face + 0, MAKE_ID('F','A','C','E'));
                wb_wbe32(face + 4, 12U);
                wb_wbe16(face + 8, (UWORD)iw);
                wb_wbe16(face + 10, (UWORD)ih);
                face[12] = dob->do_ARGBSelected ? 2 : 1;
                face[13] = fflags;
                wb_wbe16(face + 14, 0x0101U);
                wb_wbe32(face + 16, 0U);
                buf_append(&ext, &esz, &ecap, face, 20);
                UBYTE ahdr[8];
                wb_wbe32(ahdr + 0, MAKE_ID('A','R','G','B'));
                wb_wbe32(ahdr + 4, zlen);
                buf_append(&ext, &esz, &ecap, ahdr, 8);
                buf_append(&ext, &esz, &ecap, zbuf, zlen);
                if (zlen & 1U) buf_append_u8(&ext, &esz, &ecap, 0);
                wb_free(zbuf);
            }
        } else { /* ICON_FMT_RAW_TRUECOLOR */
            ULONG pxc = (ULONG)iw * (ULONG)ih;
            ULONG argb_sz = pxc * 4U * (dob->do_ARGBSelected ? 2U : 1U);
            UBYTE face[20];
            wb_wbe32(face + 0, MAKE_ID('F','A','C','E'));
            wb_wbe32(face + 4, 12U);
            wb_wbe16(face + 8, (UWORD)iw);
            wb_wbe16(face + 10, (UWORD)ih);
            face[12] = dob->do_ARGBSelected ? 2 : 1;
            face[13] = fflags;
            wb_wbe16(face + 14, 0x0101U);
            wb_wbe32(face + 16, 0U);
            buf_append(&ext, &esz, &ecap, face, 20);
            UBYTE ahdr[8];
            wb_wbe32(ahdr + 0, MAKE_ID('A','R','G','B'));
            wb_wbe32(ahdr + 4, argb_sz);
            buf_append(&ext, &esz, &ecap, ahdr, 8);
            for (ULONG i = 0; i < pxc; i++) {
                UBYTE px[4]; wb_wbe32(px, dob->do_ARGBNormal[i]);
                buf_append(&ext, &esz, &ecap, px, 4);
            }
            if (dob->do_ARGBSelected) {
                for (ULONG i = 0; i < pxc; i++) {
                    UBYTE px[4]; wb_wbe32(px, dob->do_ARGBSelected[i]);
                    buf_append(&ext, &esz, &ecap, px, 4);
                }
            }
        }

        if (ext && esz > 0) {
            UBYTE ihdr[12];
            wb_wbe32(ihdr + 0, ID_FORM);
            wb_wbe32(ihdr + 4, 4U + esz);
            wb_wbe32(ihdr + 8, MAKE_ID('I','C','O','N'));
            buf_append(&buf, &sz, &cap, ihdr, 12);
            buf_append(&buf, &sz, &cap, ext, esz);
            wb_free(ext);
        }
    }

    *out_buf = buf;
    *out_len = sz;
    return TRUE;
}

static char *read_bstr(const UBYTE *buf, ULONG len, ULONG *pos) {
    if (*pos + 4 > len) return NULL;
    ULONG sl = wb_be32(buf + *pos); *pos += 4;
    if (sl == 0 || *pos + sl > len) return NULL;
    char *s = (char *)wb_malloc(sl + 1U);
    if (!s) return NULL;
    wb_memcpy(s, buf + *pos, sl);
    s[sl] = '\0';
    *pos += sl;
    return s;
}

static void finalize_dob_selected(struct DiskObject *dob) {
    if (!dob->do_ARGBNormal) {
        dob->do_ImgW = 40; dob->do_ImgH = 36;
        dob->do_ARGBNormal = (ULONG *)wb_zalloc(40U * 36U * 4U);
        dob->do_ARGBSelected = (ULONG *)wb_zalloc(40U * 36U * 4U);
        make_procedural_icon(dob->do_Type, "", dob->do_ARGBNormal, dob->do_ARGBSelected, 40, 36);
    }
    if (!dob->do_ARGBSelected) {
        dob->do_ARGBSelected = icon_generate_selected(dob->do_ARGBNormal, dob->do_ImgW, dob->do_ImgH, ICON_SEL_GLOW);
    }
    if (dob->do_ARGBNormal && dob->do_ARGBSelected) dob->do_IconFlags |= ICONF_DUAL_IMAGE;
    dob->do_Gadget.Width = (WORD)dob->do_ImgW;
    dob->do_Gadget.Height = (WORD)dob->do_ImgH;
}

static struct DiskObject *read_classic_info_buf(const UBYTE *buf, ULONG len) {
    if (!buf || len < 78) return NULL;
    if (wb_be16(buf + 0) != WB_DISKMAGIC) return NULL;
    struct DiskObject *dob = (struct DiskObject *)wb_zalloc(sizeof(struct DiskObject));
    if (!dob) return NULL;
    dob->do_Magic = WB_DISKMAGIC;
    dob->do_Version = wb_be16(buf + 2);
    dob->do_ImgW = wb_be16(buf + 12);
    dob->do_ImgH = wb_be16(buf + 14);
    ULONG has_nrm = wb_be32(buf + 22);
    ULONG has_sel = wb_be32(buf + 26);
    dob->do_Type = buf[48];
    if (buf[49] == ICON_PAD_CUSTOM_MARK) dob->do_IconFlags |= ICONF_CUSTOM;
    ULONG has_dt  = wb_be32(buf + 50);
    ULONG has_tt  = wb_be32(buf + 54);
    dob->do_CurrentX = wb_bes32(buf + 58);
    dob->do_CurrentY = wb_bes32(buf + 62);
    ULONG has_dd  = wb_be32(buf + 66);
    ULONG has_tw  = wb_be32(buf + 70);
    dob->do_StackSize = wb_bes32(buf + 74);
    if (dob->do_StackSize <= 0) dob->do_StackSize = 16384;

    ULONG pos = 78;
    if (has_dd && pos + 56 <= len) {
        dob->do_DrawerData = (struct DrawerData *)wb_zalloc(sizeof(struct DrawerData));
        const UBYTE *dd = buf + pos;
        dob->do_DrawerData->dd_NewWindow.LeftEdge = (WORD)wb_be16(dd + 0);
        dob->do_DrawerData->dd_NewWindow.TopEdge  = (WORD)wb_be16(dd + 2);
        dob->do_DrawerData->dd_NewWindow.Width    = (WORD)wb_be16(dd + 4);
        dob->do_DrawerData->dd_NewWindow.Height   = (WORD)wb_be16(dd + 6);
        dob->do_DrawerData->dd_CurrentX = wb_bes32(dd + 42);
        dob->do_DrawerData->dd_CurrentY = wb_bes32(dd + 46);
        dob->do_DrawerData->dd_Flags    = wb_be32(dd + 50);
        dob->do_DrawerData->dd_ViewModes = wb_be16(dd + 54);
        pos += 56;
    }
    UWORD planar_depth = 3;
    if (has_nrm) {
        UWORD iw = 0, ih = 0, dp = 0;
        dob->do_ARGBNormal = read_planar_image(buf, len, &pos, &iw, &ih, &dp);
        if (iw && ih) { dob->do_ImgW = iw; dob->do_ImgH = ih; }
        if (dp) planar_depth = dp;
    }
    if (has_sel) {
        UWORD iw = 0, ih = 0;
        dob->do_ARGBSelected = read_planar_image(buf, len, &pos, &iw, &ih, NULL);
    }
    if (has_dt) dob->do_DefaultTool = read_bstr(buf, len, &pos);
    if (has_tt && pos + 4 <= len) {
        ULONG tbl_sz = wb_be32(buf + pos); pos += 4;
        int cnt = (tbl_sz >= 4) ? (int)(tbl_sz / 4U) - 1 : 0;
        if (cnt > 0 && cnt < 256) {
            dob->do_ToolTypes = (STRPTR *)wb_zalloc((size_t)(cnt + 1) * sizeof(STRPTR));
            for (int i = 0; i < cnt; i++) dob->do_ToolTypes[i] = read_bstr(buf, len, &pos);
            dob->do_ToolTypeCount = cnt;
        }
    }
    if (has_tw) dob->do_ToolWindow = read_bstr(buf, len, &pos);

    dob->do_IconFormat = ICON_FMT_PLANAR;
    dob->do_ColorDepth = (UBYTE)planar_depth;

    /* Check for appended FORM ICON (GlowIcons IMAG / OS4 zlib ARGB / Raw TrueColor ARGB) */
    BOOL got_form = FALSE;
    if (pos + 12 <= len && wb_be32(buf + pos) == ID_FORM &&
        wb_be32(buf + pos + 8) == MAKE_ID('I','C','O','N')) {
        ULONG form_len = wb_be32(buf + pos + 4);
        ULONG end = pos + 8 + form_len;
        if (end > len) end = len;
        pos += 12;
        UWORD fw = 0, fh = 0;
        UBYTE nimgs = 1, fflags = 0;
        int imag_idx = 0;
        while (pos + 8 <= end) {
            ULONG cid = wb_be32(buf + pos);
            ULONG csz = wb_be32(buf + pos + 4);
            pos += 8;
            if (pos + csz > end) break;
            if (cid == MAKE_ID('F','A','C','E') && csz >= 6) {
                /* Disambiguate our 12-byte FACE (magic 0x0101 at +6) vs standard OS3.5 6-byte FACE */
                if (csz >= 8 && wb_be16(buf + pos + 6) == 0x0101U) {
                    fw = wb_be16(buf + pos + 0);
                    fh = wb_be16(buf + pos + 2);
                    nimgs = buf[pos + 4];
                    fflags = buf[pos + 5];
                } else {
                    fw = (UWORD)buf[pos + 0] + 1U;
                    fh = (UWORD)buf[pos + 1] + 1U;
                    nimgs = 2;
                    fflags = buf[pos + 2];
                }
                if (fflags & 0x01U) dob->do_IconFlags |= ICONF_CUSTOM;
            } else if (cid == MAKE_ID('A','R','G','B') && fw > 0 && fh > 0 && fw <= ICON_MAX_DIM && fh <= ICON_MAX_DIM) {
                ULONG pxc = (ULONG)fw * (ULONG)fh;
                BOOL is_comp = ((fflags & 0x02U) != 0) || (csz < pxc * 4U && csz >= 6U && buf[pos] == 0x78U);
                if (is_comp) {
                    ULONG raw_cap = pxc * 8U;
                    UBYTE *raw = (UBYTE *)wb_malloc(raw_cap);
                    ULONG rlen = 0;
                    if (raw && icon_zlib_unwrap(buf + pos, csz, raw, raw_cap, &rlen) == 0 && rlen >= pxc * 4U) {
                        if (dob->do_ARGBNormal) wb_free(dob->do_ARGBNormal);
                        dob->do_ARGBNormal = (ULONG *)wb_malloc(pxc * 4U);
                        for (ULONG i = 0; i < pxc; i++) dob->do_ARGBNormal[i] = wb_be32(raw + i * 4U);
                        dob->do_ImgW = fw; dob->do_ImgH = fh;
                        dob->do_HasGlow = TRUE;
                        dob->do_IconFormat = ICON_FMT_OS4_ARGB;
                        dob->do_ColorDepth = 32;
                        dob->do_IconFlags |= ICONF_HAS_ALPHA | ICONF_COMPRESSED;
                        if (rlen >= pxc * 8U) {
                            if (dob->do_ARGBSelected) wb_free(dob->do_ARGBSelected);
                            dob->do_ARGBSelected = (ULONG *)wb_malloc(pxc * 4U);
                            for (ULONG i = 0; i < pxc; i++) dob->do_ARGBSelected[i] = wb_be32(raw + (pxc + i) * 4U);
                        }
                        got_form = TRUE;
                    }
                    if (raw) wb_free(raw);
                } else {
                    if (csz >= pxc * 4U) {
                        if (dob->do_ARGBNormal) wb_free(dob->do_ARGBNormal);
                        dob->do_ARGBNormal = (ULONG *)wb_malloc(pxc * 4U);
                        for (ULONG i = 0; i < pxc; i++) dob->do_ARGBNormal[i] = wb_be32(buf + pos + i * 4U);
                        dob->do_ImgW = fw; dob->do_ImgH = fh;
                        dob->do_HasGlow = TRUE;
                        dob->do_IconFormat = ICON_FMT_RAW_TRUECOLOR;
                        dob->do_ColorDepth = 32;
                        dob->do_IconFlags |= ICONF_HAS_ALPHA;
                        got_form = TRUE;
                    }
                    if (nimgs >= 2 && csz >= pxc * 8U) {
                        if (dob->do_ARGBSelected) wb_free(dob->do_ARGBSelected);
                        dob->do_ARGBSelected = (ULONG *)wb_malloc(pxc * 4U);
                        for (ULONG i = 0; i < pxc; i++) dob->do_ARGBSelected[i] = wb_be32(buf + pos + (pxc + i) * 4U);
                    }
                }
            } else if (cid == MAKE_ID('I','M','A','G') && fw > 0 && fh > 0 && fw <= ICON_MAX_DIM && fh <= ICON_MAX_DIM) {
                ULONG *px = read_imag_chunk(buf + pos, csz, fw, fh);
                if (px) {
                    if (imag_idx == 0) {
                        if (dob->do_ARGBNormal) wb_free(dob->do_ARGBNormal);
                        dob->do_ARGBNormal = px;
                        dob->do_ImgW = fw; dob->do_ImgH = fh;
                        dob->do_HasGlow = TRUE;
                        dob->do_IconFormat = ICON_FMT_GLOWICON;
                        dob->do_ColorDepth = 8;
                        got_form = TRUE;
                    } else if (imag_idx == 1) {
                        if (dob->do_ARGBSelected) wb_free(dob->do_ARGBSelected);
                        dob->do_ARGBSelected = px;
                    } else {
                        wb_free(px);
                    }
                    imag_idx++;
                }
            }
            pos += csz;
            if (csz & 1U) pos++;
        }
    }

    /* Check for NewIcons IM1=/IM2= tooltypes if no FORM ICON present */
    if (!got_form && dob->do_ToolTypes && dob->do_ToolTypeCount > 0) {
        UWORD nw = 0, nh = 0;
        ULONG *n1 = ni_decode_image_tts(dob->do_ToolTypes, dob->do_ToolTypeCount, "IM1=", &nw, &nh);
        if (n1) {
            if (dob->do_ARGBNormal) wb_free(dob->do_ARGBNormal);
            dob->do_ARGBNormal = n1;
            dob->do_ImgW = nw; dob->do_ImgH = nh;
            dob->do_HasGlow = TRUE;
            dob->do_IconFormat = ICON_FMT_NEWICON;
            dob->do_ColorDepth = 8;
            UWORD sw = 0, sh = 0;
            ULONG *n2 = ni_decode_image_tts(dob->do_ToolTypes, dob->do_ToolTypeCount, "IM2=", &sw, &sh);
            if (n2) {
                if (sw != nw || sh != nh) {
                    ULONG *rs = icon_resize_argb(n2, sw, sh, nw, nh, FALSE);
                    wb_free(n2);
                    n2 = rs;
                }
                if (n2) {
                    if (dob->do_ARGBSelected) wb_free(dob->do_ARGBSelected);
                    dob->do_ARGBSelected = n2;
                }
            }
        }
    }

    finalize_dob_selected(dob);
    return dob;
}

static struct DiskObject *read_png_info_buf(const UBYTE *buf, ULONG len) {
    if (!buf || len < 33 || wb_memcmp(buf, g_png_sig, 8) != 0) return NULL;
    ULONG pos = 8;
    ULONG png1_end = 0;
    const UBYTE *meta = NULL; ULONG meta_len = 0;
    const UBYTE *aixi = NULL; ULONG aixi_len = 0;
    while (pos + 12 <= len) {
        ULONG csz = wb_be32(buf + pos);
        const UBYTE *tag = buf + pos + 4;
        ULONG data_off = pos + 8;
        if (data_off + csz + 4 > len) break;
        if (wb_memcmp(tag, "icOn", 4) == 0) {
            meta = buf + data_off;
            meta_len = csz;
        } else if (wb_memcmp(tag, "aiXI", 4) == 0 && csz >= 4) {
            aixi = buf + data_off;
            aixi_len = csz;
        } else if (wb_memcmp(tag, "IEND", 4) == 0) {
            png1_end = data_off + csz + 4;
            break;
        }
        pos = data_off + csz + 4;
    }
    if (png1_end == 0) png1_end = len;

    dt_object_t dto1;
    wb_memset(&dto1, 0, sizeof(dto1));
    if (dt_decode_png(buf, png1_end, &dto1) != 0 || !dto1.pic_argb || !dto1.pic_w || !dto1.pic_h) {
        if (dto1.pic_argb) wb_free(dto1.pic_argb);
        return NULL;
    }

    struct DiskObject *dob = NULL;
    if (meta && meta_len >= 78) dob = read_classic_info_buf(meta, meta_len);
    if (!dob) {
        dob = (struct DiskObject *)wb_zalloc(sizeof(struct DiskObject));
        if (!dob) { wb_free(dto1.pic_argb); return NULL; }
        dob->do_Magic = WB_DISKMAGIC;
        dob->do_Version = WB_DISKVERSION;
        dob->do_Type = WBTOOL;
        dob->do_CurrentX = NO_ICON_POSITION;
        dob->do_CurrentY = NO_ICON_POSITION;
        dob->do_StackSize = 16384;
    }

    UWORD w = (UWORD)(dto1.pic_w > ICON_MAX_DIM ? ICON_MAX_DIM : dto1.pic_w);
    UWORD h = (UWORD)(dto1.pic_h > ICON_MAX_DIM ? ICON_MAX_DIM : dto1.pic_h);
    ULONG *nrm = NULL;
    if (dto1.pic_w == w && dto1.pic_h == h) {
        nrm = dto1.pic_argb;
        dto1.pic_argb = NULL;
    } else {
        nrm = icon_resize_argb(dto1.pic_argb, (UWORD)dto1.pic_w, (UWORD)dto1.pic_h, w, h, TRUE);
        wb_free(dto1.pic_argb);
        dto1.pic_argb = NULL;
    }
    if (!nrm) { FreeDiskObject(dob); return NULL; }
    if (dob->do_ARGBNormal) wb_free(dob->do_ARGBNormal);
    if (dob->do_ARGBSelected) wb_free(dob->do_ARGBSelected);
    dob->do_ARGBNormal = nrm;
    dob->do_ARGBSelected = NULL;
    dob->do_ImgW = w;
    dob->do_ImgH = h;
    dob->do_HasGlow = TRUE;
    dob->do_IconFormat = ICON_FMT_PNG;
    dob->do_ColorDepth = (aixi && aixi_len >= 2 && aixi[1]) ? aixi[1] : 32;
    dob->do_IconFlags = ICONF_CUSTOM | ICONF_HAS_ALPHA;
    if (aixi && aixi_len >= 4) dob->do_IconFlags |= wb_be16(aixi + 2);

    /* Dual-PNG selected state concatenated immediately after 1st IEND */
    if (png1_end + 33 <= len && wb_memcmp(buf + png1_end, g_png_sig, 8) == 0) {
        dt_object_t dto2;
        wb_memset(&dto2, 0, sizeof(dto2));
        if (dt_decode_png(buf + png1_end, len - png1_end, &dto2) == 0 && dto2.pic_argb && dto2.pic_w && dto2.pic_h) {
            if (dto2.pic_w == w && dto2.pic_h == h) {
                dob->do_ARGBSelected = dto2.pic_argb;
            } else {
                dob->do_ARGBSelected = icon_resize_argb(dto2.pic_argb, (UWORD)dto2.pic_w, (UWORD)dto2.pic_h, w, h, TRUE);
                wb_free(dto2.pic_argb);
            }
        } else if (dto2.pic_argb) {
            wb_free(dto2.pic_argb);
        }
    }

    finalize_dob_selected(dob);
    return dob;
}

struct DiskObject *icon_read_info_buf(const UBYTE *buf, ULONG len) {
    if (!buf || len < 16) return NULL;
    if (len >= 33 && wb_memcmp(buf, g_png_sig, 8) == 0) return read_png_info_buf(buf, len);
    return read_classic_info_buf(buf, len);
}

struct DiskObject *icon_get_disk_object_raw(const char *name) {
    if (!name || !name[0]) return NULL;
    char ipath[256]; build_info_path(name, ipath, sizeof(ipath));
    UBYTE *buf = NULL; ULONG len = 0;
    if (wb_file_read_all(ipath, &buf, &len) != 0) return NULL;
    struct DiskObject *dob = icon_read_info_buf(buf, len);
    wb_free(buf);
    return dob;
}

struct DiskObject *GetDiskObject(const char *name) {
    struct DiskObject *dob = icon_get_disk_object_raw(name);
    if (dob) {
        extern BOOL iconset_apply_to_diskobject(struct DiskObject *dob, const char *path, BOOL is_deficon);
        (void)iconset_apply_to_diskobject(dob, name, FALSE);
    }
    return dob;
}

static struct DiskObject *g_def_icons[9];

struct DiskObject *GetDiskObjectNew(const char *name) {
    struct DiskObject *dob = GetDiskObject(name);
    if (dob) return dob;
    BOOL is_dir = FALSE;
    int wt = WBPROJECT;
    if (name && name[0]) {
        size_t l = wb_strlen(name);
        if (name[l - 1] == ':') {
            is_dir = TRUE;
            wt = WBDISK;
        }
#ifdef PFS3_FREESTANDING
        if (!is_dir) {
            fs_stat_t st;
            if (vfs_stat(name, &st) == 0 && (st.mode & FS_MODE_IFDIR)) {
                is_dir = TRUE;
                wt = wb_strstr(name, "Trashcan") ? WBGARBAGE : WBDRAWER;
            }
        }
#endif
    }
    return icon_make_deficon_for_path(name, is_dir, wt);
}

BOOL PutDiskObject(const char *name, const struct DiskObject *diskobj) {
    if (!name || !diskobj) return FALSE;
    char ipath[256]; build_info_path(name, ipath, sizeof(ipath));
    UBYTE *buf = NULL; ULONG len = 0;
    if (!icon_write_info_buf(diskobj, &buf, &len)) return FALSE;
    int rc = wb_file_write_all(ipath, buf, len);
    wb_free(buf);
    return rc == 0;
}

BOOL icon_import_from_datatype(const char *path, ULONG **out_argb, UWORD *out_w, UWORD *out_h,
                               char *out_fmt, size_t fmt_cap) {
    if (!path || !path[0] || !out_argb || !out_w || !out_h) return FALSE;
    *out_argb = NULL; *out_w = 0; *out_h = 0;
    if (out_fmt && fmt_cap > 0) out_fmt[0] = '\0';

    dt_object_t *dto = NewDTObjectA(path, NULL);
    if (!dto) return FALSE;
    BOOL ok = FALSE;
    if (dto->pic_argb && dto->pic_w > 0 && dto->pic_h > 0) {
        UWORD tw = (UWORD)dto->pic_w;
        UWORD th = (UWORD)dto->pic_h;
        if (tw > ICON_MAX_DIM || th > ICON_MAX_DIM) {
            if (tw >= th) {
                th = (UWORD)(((ULONG)th * ICON_MAX_DIM) / tw);
                tw = ICON_MAX_DIM;
            } else {
                tw = (UWORD)(((ULONG)tw * ICON_MAX_DIM) / th);
                th = ICON_MAX_DIM;
            }
            if (tw < 8) tw = 8;
            if (th < 8) th = 8;
            *out_argb = icon_resize_argb(dto->pic_argb, (UWORD)dto->pic_w, (UWORD)dto->pic_h, tw, th, TRUE);
        } else {
            ULONG sz = (ULONG)tw * (ULONG)th * 4U;
            *out_argb = (ULONG *)wb_malloc(sz);
            if (*out_argb) wb_memcpy(*out_argb, dto->pic_argb, sz);
        }
        if (*out_argb) {
            *out_w = tw;
            *out_h = th;
            if (out_fmt && fmt_cap > 0) {
                wb_strncpy(out_fmt, dto->dt_Type.dtn_Header.dth_Name, fmt_cap - 1);
                out_fmt[fmt_cap - 1] = '\0';
            }
            ok = TRUE;
        }
    }
    DisposeDTObject(dto);
    return ok;
}

static int guess_wb_type_for_path(const char *path, BOOL *out_is_dir) {
    BOOL is_dir = FALSE;
    int wt = WBPROJECT;
    if (path && path[0]) {
        size_t l = wb_strlen(path);
        if (path[l - 1] == ':') { is_dir = TRUE; wt = WBDISK; }
#ifdef PFS3_FREESTANDING
        if (!is_dir) {
            fs_stat_t st;
            if (vfs_stat(path, &st) == 0 && (st.mode & FS_MODE_IFDIR)) {
                is_dir = TRUE;
                wt = wb_strstr(path, "Trashcan") ? WBGARBAGE : WBDRAWER;
            }
        }
#endif
        if (!is_dir) {
            /* Detect ELF / Amiga Hunk executable or system tool directories */
            UBYTE *fbuf = NULL; ULONG flen = 0;
            if (wb_file_read_all(path, &fbuf, &flen) == 0 && fbuf) {
                if (flen >= 4 && ((fbuf[0] == 0x7F && fbuf[1] == 'E' && fbuf[2] == 'L' && fbuf[3] == 'F') ||
                                  wb_be32(fbuf) == 0x000003F3U)) {
                    wt = WBTOOL;
                }
                wb_free(fbuf);
            }
            if (wt == WBPROJECT && (wb_strstr(path, "Tools/") || wb_strstr(path, "Utilities/") ||
                                    wb_strstr(path, "Prefs/") || wb_strstr(path, "System/") ||
                                    wb_strstr(path, "Apps/") || wb_strstr(path, "/usr/bin/") ||
                                    wb_strstr(path, "C:"))) {
                wt = WBTOOL;
            }
        }
    }
    if (out_is_dir) *out_is_dir = is_dir;
    return wt;
}

BOOL icon_apply_to_target(const char *target_path, const ULONG *nrm, const ULONG *sel, UWORD w, UWORD h,
                          UBYTE fmt, UBYTE depth, UWORD flags, BOOL *out_preserved_meta) {
    if (!target_path || !target_path[0] || !nrm || w == 0 || h == 0) return FALSE;
    char clean[256];
    strip_info_ext(target_path, clean, sizeof(clean));

    struct DiskObject *dob = icon_get_disk_object_raw(clean);
    BOOL preserved = FALSE;
    if (dob) {
        preserved = TRUE;
        /* Strip stale NewIcon IM1=/IM2=/marker lines if saving to non-NewIcon format */
        if (fmt != ICON_FMT_NEWICON && dob->do_ToolTypes && dob->do_ToolTypeCount > 0) {
            int dst_i = 0;
            for (int i = 0; i < dob->do_ToolTypeCount; i++) {
                if (dob->do_ToolTypes[i] && is_newicon_tt(dob->do_ToolTypes[i])) {
                    wb_free(dob->do_ToolTypes[i]);
                    dob->do_ToolTypes[i] = NULL;
                } else {
                    dob->do_ToolTypes[dst_i++] = dob->do_ToolTypes[i];
                }
            }
            dob->do_ToolTypes[dst_i] = NULL;
            dob->do_ToolTypeCount = dst_i;
        }
    } else {
        BOOL is_dir = FALSE;
        int wt = guess_wb_type_for_path(clean, &is_dir);
        dob = icon_make_deficon_for_path(clean, is_dir, wt);
        if (!dob) return FALSE;
    }

    ULONG pxc = (ULONG)w * (ULONG)h;
    ULONG *new_nrm = (ULONG *)wb_malloc((size_t)pxc * 4U);
    ULONG *new_sel = sel ? (ULONG *)wb_malloc((size_t)pxc * 4U) : icon_generate_selected(nrm, w, h, ICON_SEL_GLOW);
    if (!new_nrm || !new_sel) {
        if (new_nrm) wb_free(new_nrm);
        if (new_sel) wb_free(new_sel);
        FreeDiskObject(dob);
        return FALSE;
    }
    wb_memcpy(new_nrm, nrm, (size_t)pxc * 4U);
    if (sel) wb_memcpy(new_sel, sel, (size_t)pxc * 4U);

    if (dob->do_ARGBNormal) wb_free(dob->do_ARGBNormal);
    if (dob->do_ARGBSelected) wb_free(dob->do_ARGBSelected);
    dob->do_ARGBNormal = new_nrm;
    dob->do_ARGBSelected = new_sel;
    dob->do_ImgW = w;
    dob->do_ImgH = h;
    dob->do_Gadget.Width = (WORD)w;
    dob->do_Gadget.Height = (WORD)h;
    dob->do_IconFormat = fmt;
    dob->do_ColorDepth = depth ? depth : 32;
    dob->do_IconFlags = (UWORD)(flags | ICONF_CUSTOM | ICONF_DUAL_IMAGE |
                                ((depth >= 16 || fmt == ICON_FMT_PNG || fmt == ICON_FMT_OS4_ARGB || fmt == ICON_FMT_RAW_TRUECOLOR) ? ICONF_HAS_ALPHA : 0U));
    dob->do_HasGlow = (fmt != ICON_FMT_PLANAR && fmt != ICON_FMT_MAGICWB);

    BOOL ok = PutDiskObject(clean, dob);
    FreeDiskObject(dob);
    if (out_preserved_meta) *out_preserved_meta = preserved;
#ifdef PFS3_FREESTANDING
    if (ok) {
        extern void wb_desktop_reload_icons(void);
        wb_desktop_reload_icons();
    }
#endif
    return ok;
}

BOOL DeleteDiskObject(const char *name) {
    if (!name) return FALSE;
    char ipath[256]; build_info_path(name, ipath, sizeof(ipath));
    return wb_file_delete(ipath) == 0;
}

void FreeDiskObject(struct DiskObject *dob) {
    if (!dob) return;
    if (dob->do_DefaultTool) wb_free(dob->do_DefaultTool);
    if (dob->do_ToolWindow) wb_free(dob->do_ToolWindow);
    if (dob->do_DrawerData) wb_free(dob->do_DrawerData);
    if (dob->do_ToolTypes) {
        for (int i = 0; i < dob->do_ToolTypeCount; i++) if (dob->do_ToolTypes[i]) wb_free(dob->do_ToolTypes[i]);
        wb_free(dob->do_ToolTypes);
    }
    if (dob->do_ARGBNormal) wb_free(dob->do_ARGBNormal);
    if (dob->do_ARGBSelected) wb_free(dob->do_ARGBSelected);
    wb_free(dob);
}

struct DiskObject *GetDefDiskObject(LONG type) {
    if (type >= 1 && type <= 8 && g_def_icons[type]) {
        return DupDiskObjectA(g_def_icons[type], NULL);
    }
    return icon_make_deficon_for_path("", type == WBDRAWER || type == WBDISK || type == WBGARBAGE, (int)type);
}

BOOL PutDefDiskObject(const struct DiskObject *diskobj) {
    if (!diskobj || diskobj->do_Type < 1 || diskobj->do_Type > 8) return FALSE;
    int t = (int)diskobj->do_Type;
    if (g_def_icons[t]) FreeDiskObject(g_def_icons[t]);
    g_def_icons[t] = DupDiskObjectA(diskobj, NULL);
    return g_def_icons[t] != NULL;
}

STRPTR FindToolType(STRPTR *toolTypeArray, const char *typeName) {
    if (!toolTypeArray || !typeName) return NULL;
    size_t tl = wb_strlen(typeName);
    for (int i = 0; toolTypeArray[i]; i++) {
        const char *tt = toolTypeArray[i];
        if (tt[0] == '(') continue;
        if (wb_strnicmp(tt, typeName, tl) == 0) {
            if (tt[tl] == '=') return (STRPTR)(tt + tl + 1);
            if (tt[tl] == '\0') return (STRPTR)(tt + tl);
        }
    }
    return NULL;
}

BOOL MatchToolValue(const char *typeString, const char *value) {
    if (!typeString || !value) return FALSE;
    size_t vl = wb_strlen(value);
    const char *p = typeString;
    while (*p) {
        const char *bar = wb_strchr(p, '|');
        size_t seg = bar ? (size_t)(bar - p) : wb_strlen(p);
        if (seg == vl && wb_strnicmp(p, value, vl) == 0) return TRUE;
        if (!bar) break;
        p = bar + 1;
    }
    return FALSE;
}

STRPTR BumpRevision(STRPTR newname, const char *oldname) {
    if (!newname || !oldname) return NULL;
    if (wb_strnicmp(oldname, "Copy_of_", 8) == 0) {
        wb_snprintf(newname, 64, "Copy_2_of_%s", oldname + 8);
    } else if (wb_strnicmp(oldname, "Copy_", 5) == 0) {
        const char *p = oldname + 5;
        int n = 0;
        while (*p >= '0' && *p <= '9') { n = n * 10 + (*p - '0'); p++; }
        if (n >= 2 && wb_strnicmp(p, "_of_", 4) == 0) {
            wb_snprintf(newname, 64, "Copy_%d_of_%s", n + 1, p + 4);
        } else {
            wb_snprintf(newname, 64, "Copy_of_%s", oldname);
        }
    } else {
        wb_snprintf(newname, 64, "Copy_of_%s", oldname);
    }
    return newname;
}

static struct Screen *g_ic_global_scr = NULL;
static LONG g_ic_precision = 16;
static struct Rectangle g_ic_emboss = { 0, 0, 3, 3 };
static ULONG g_ic_frameless = 0U;
static ULONG g_ic_newicons = 1U;
static ULONG g_ic_coloricons = 1U;
static ULONG g_ic_max_namelen = 107U;

BOOL IconControlA(struct DiskObject *icon, const struct TagItem *tags) {
    if (!tags) return FALSE;
    struct TagItem *p = (struct TagItem *)tags, *ti;
    while ((ti = NextTagItem(&p)) != NULL) {
        switch (ti->ti_Tag) {
            case ICONCTRLA_SetGlobalScreen:     g_ic_global_scr = (struct Screen *)(uintptr_t)ti->ti_Data; break;
            case ICONCTRLA_GetGlobalScreen:     if (ti->ti_Data) *(struct Screen **)(uintptr_t)ti->ti_Data = g_ic_global_scr; break;
            case ICONCTRLA_SetGlobalPrecision:  g_ic_precision = (LONG)ti->ti_Data; break;
            case ICONCTRLA_GetGlobalPrecision:  if (ti->ti_Data) *(LONG *)(uintptr_t)ti->ti_Data = g_ic_precision; break;
            case ICONCTRLA_SetGlobalEmbossRect: if (ti->ti_Data) g_ic_emboss = *(const struct Rectangle *)(uintptr_t)ti->ti_Data; break;
            case ICONCTRLA_GetGlobalEmbossRect: if (ti->ti_Data) *(struct Rectangle *)(uintptr_t)ti->ti_Data = g_ic_emboss; break;
            case ICONCTRLA_SetGlobalFrameless:  g_ic_frameless = (ULONG)ti->ti_Data; break;
            case ICONCTRLA_GetGlobalFrameless:  if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = g_ic_frameless; break;
            case ICONCTRLA_SetGlobalNewIcons:   g_ic_newicons = (ULONG)ti->ti_Data; break;
            case ICONCTRLA_GetGlobalNewIcons:   if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = g_ic_newicons; break;
            case ICONCTRLA_SetGlobalColorIcon:  g_ic_coloricons = (ULONG)ti->ti_Data; break;
            case ICONCTRLA_GetGlobalColorIcon:  if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = g_ic_coloricons; break;
            case ICONCTRLA_SetGlobalMaxNameLen: if (ti->ti_Data >= 30U && ti->ti_Data <= 255U) g_ic_max_namelen = (ULONG)ti->ti_Data; break;
            case ICONCTRLA_GetGlobalMaxNameLen: if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = g_ic_max_namelen; break;
            case ICONCTRLA_GetWidth:            if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = (icon && icon->do_ImgW) ? (ULONG)icon->do_ImgW : 40U; break;
            case ICONCTRLA_GetHeight:           if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = (icon && icon->do_ImgH) ? (ULONG)icon->do_ImgH : 36U; break;
            case ICONCTRLA_GetAspectRatio:      if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = 0x00010001U; break;
            case ICONCTRLA_IsPaletteMapped:
                if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = (icon && (icon->do_IconFormat == ICON_FMT_GLOWICON || icon->do_IconFormat == ICON_FMT_NEWICON)) ? 1U : 0U;
                break;
            case ICONCTRLA_GetScreen:           if (ti->ti_Data) *(struct Screen **)(uintptr_t)ti->ti_Data = g_ic_global_scr; break;
            case ICONCTRLA_HasRealImage2:       if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = (icon && icon->do_ARGBSelected) ? 1U : 0U; break;
            case ICONCTRLA_IsNewIcon:           if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = (icon && icon->do_IconFormat == ICON_FMT_NEWICON) ? 1U : 0U; break;
            case ICONCTRLA_IsNativeIcon:        if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = (icon && icon->do_IconFormat != ICON_FMT_NEWICON) ? 1U : 0U; break;
            case ICONCTRLA_GetImageDataFormat:
                if (ti->ti_Data && icon) {
                    if (icon->do_IconFormat == ICON_FMT_PNG || icon->do_IconFormat == ICON_FMT_OS4_ARGB || icon->do_IconFormat == ICON_FMT_RAW_TRUECOLOR)
                        *(ULONG *)(uintptr_t)ti->ti_Data = IDFMT_DIRECTMAPPED;
                    else if (icon->do_IconFormat == ICON_FMT_GLOWICON || icon->do_IconFormat == ICON_FMT_NEWICON)
                        *(ULONG *)(uintptr_t)ti->ti_Data = IDFMT_PALETTEMAPPED;
                    else
                        *(ULONG *)(uintptr_t)ti->ti_Data = IDFMT_BITMAPPED;
                }
                break;
            case ICONCTRLA_SetImageDataFormat:
                if (icon) {
                    if (ti->ti_Data == IDFMT_DIRECTMAPPED) { icon->do_IconFormat = ICON_FMT_PNG; icon->do_ColorDepth = 32; icon->do_HasGlow = TRUE; }
                    else if (ti->ti_Data == IDFMT_PALETTEMAPPED) { icon->do_IconFormat = ICON_FMT_GLOWICON; icon->do_ColorDepth = 8; icon->do_HasGlow = TRUE; }
                    else { icon->do_IconFormat = ICON_FMT_PLANAR; icon->do_HasGlow = FALSE; }
                }
                break;
            case ICONCTRLA_GetImageData1: if (ti->ti_Data && icon) *(ULONG **)(uintptr_t)ti->ti_Data = icon->do_ARGBNormal; break;
            case ICONCTRLA_SetImageData1: if (icon && ti->ti_Data) { if (icon->do_ARGBNormal) wb_free(icon->do_ARGBNormal); ULONG pxc = (ULONG)(icon->do_ImgW ? icon->do_ImgW : 40) * (ULONG)(icon->do_ImgH ? icon->do_ImgH : 36); icon->do_ARGBNormal = (ULONG *)wb_malloc(pxc * 4U); if (icon->do_ARGBNormal) wb_memcpy(icon->do_ARGBNormal, (const void *)(uintptr_t)ti->ti_Data, pxc * 4U); } break;
            case ICONCTRLA_GetImageData2: if (ti->ti_Data && icon) *(ULONG **)(uintptr_t)ti->ti_Data = icon->do_ARGBSelected; break;
            case ICONCTRLA_SetImageData2: if (icon && ti->ti_Data) { if (icon->do_ARGBSelected) wb_free(icon->do_ARGBSelected); ULONG pxc = (ULONG)(icon->do_ImgW ? icon->do_ImgW : 40) * (ULONG)(icon->do_ImgH ? icon->do_ImgH : 36); icon->do_ARGBSelected = (ULONG *)wb_malloc(pxc * 4U); if (icon->do_ARGBSelected) wb_memcpy(icon->do_ARGBSelected, (const void *)(uintptr_t)ti->ti_Data, pxc * 4U); } break;
            case ICONCTRLA_IsTrueColor:
                if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = (icon && (icon->do_ColorDepth >= 24 || icon->do_IconFormat == ICON_FMT_PNG || icon->do_IconFormat == ICON_FMT_OS4_ARGB || icon->do_IconFormat == ICON_FMT_RAW_TRUECOLOR)) ? 1U : 0U;
                break;
            case ICONCTRLA_IsPNGIcon:
                if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = (icon && icon->do_IconFormat == ICON_FMT_PNG) ? 1U : 0U;
                break;
            case ICONCTRLA_IsGlowIcon:
                if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = (icon && (icon->do_IconFormat == ICON_FMT_GLOWICON || icon->do_IconFormat == ICON_FMT_RAW_TRUECOLOR)) ? 1U : 0U;
                break;
            case ICONCTRLA_GetColorDepth:
                if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = icon ? (ULONG)(icon->do_ColorDepth ? icon->do_ColorDepth : 32) : 0U;
                break;
            case ICONCTRLA_SetColorDepth:
                if (icon) icon->do_ColorDepth = (UBYTE)ti->ti_Data;
                break;
            case ICONCTRLA_GetFormat:
                if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = icon ? (ULONG)icon->do_IconFormat : 0U;
                break;
            case ICONCTRLA_SetFormat:
                if (icon) icon->do_IconFormat = (UBYTE)ti->ti_Data;
                break;
            case ICONCTRLA_IsCustomIcon:
                if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = (icon && (icon->do_IconFlags & ICONF_CUSTOM)) ? 1U : 0U;
                break;
            case ICONCTRLA_SetCustomIcon:
                if (icon) { if (ti->ti_Data) icon->do_IconFlags |= ICONF_CUSTOM; else icon->do_IconFlags &= (UWORD)~ICONF_CUSTOM; }
                break;
            default: break;
        }
    }
    return TRUE;
}

struct DiskObject *NewDiskObject(LONG type) {
    return GetDefDiskObject(type);
}

struct DiskObject *DupDiskObjectA(const struct DiskObject *diskObject, const struct TagItem *tags) {
    (void)tags;
    if (!diskObject) return NULL;
    UBYTE *buf = NULL; ULONG len = 0;
    if (!icon_write_info_buf(diskObject, &buf, &len)) return NULL;
    struct DiskObject *copy = icon_read_info_buf(buf, len);
    wb_free(buf);
    return copy;
}

void DrawIconStateA(struct RastPort *rp, const struct DiskObject *icon, const char *label,
                    LONG leftOffset, LONG topOffset, ULONG state, const struct TagItem *tags) {
    (void)tags;
    if (!rp || !icon) return;
    ULONG *px = (state != 0 && icon->do_ARGBSelected) ? icon->do_ARGBSelected : icon->do_ARGBNormal;
    int iw = icon->do_ImgW ? icon->do_ImgW : 40;
    int ih = icon->do_ImgH ? icon->do_ImgH : 36;
    if (px) gfx_blit_argb_alpha(rp, leftOffset, topOffset, iw, ih, px, iw);
    if (label && label[0]) {
        gfx_draw_text_argb(rp, leftOffset, topOffset + ih + 10, label, -1, 0xFF000000U, 0, FALSE);
    }
}

BOOL GetIconRectangleA(struct RastPort *rp, const struct DiskObject *icon, const char *label,
                       struct Rectangle *rect, const struct TagItem *tags) {
    (void)rp; (void)tags;
    if (!icon || !rect) return FALSE;
    int iw = icon->do_ImgW ? icon->do_ImgW : 40;
    int ih = icon->do_ImgH ? icon->do_ImgH : 36;
    int lw = label ? (int)wb_strlen(label) * 8 : 0;
    int w = lw > iw ? lw : iw;
    rect->MinX = 0;
    rect->MinY = 0;
    rect->MaxX = (WORD)(w - 1);
    rect->MaxY = (WORD)(ih + (label && label[0] ? 14 : 0) - 1);
    return TRUE;
}

struct DiskObject *GetIconTagList(const char *name, const struct TagItem *tags) {
    LONG def_type = 0;
    BOOL fail_unavail = FALSE;
    ULONG *is_def_out = NULL;
    if (tags) {
        struct TagItem *p = (struct TagItem *)tags, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            if (ti->ti_Tag == ICONGETA_GetDefaultType) def_type = (LONG)ti->ti_Data;
            else if (ti->ti_Tag == ICONGETA_FailIfUnavailable) fail_unavail = (ti->ti_Data != 0);
            else if (ti->ti_Tag == ICONGETA_IsDefaultIcon) is_def_out = (ULONG *)(uintptr_t)ti->ti_Data;
        }
    }
    struct DiskObject *dob = name ? GetDiskObject(name) : NULL;
    if (dob) {
        if (is_def_out) *is_def_out = 0U;
        return dob;
    }
    if (fail_unavail) return NULL;
    if (is_def_out) *is_def_out = 1U;
    return def_type > 0 ? GetDefDiskObject(def_type) : GetDiskObjectNew(name);
}

BOOL PutIconTagList(const char *name, const struct DiskObject *icon, const struct TagItem *tags) {
    (void)tags;
    return PutDiskObject(name, icon);
}

typedef struct icon_fl_rec {
    APTR fl_owner;
    APTR fl_mem;
    ULONG fl_size;
    struct icon_fl_rec *next;
} icon_fl_rec_t;
static icon_fl_rec_t *g_icon_fl_recs = NULL;

void FreeFreeList(APTR freelist) {
    if (!freelist) return;
    icon_fl_rec_t **pp = &g_icon_fl_recs;
    while (*pp) {
        if ((*pp)->fl_owner == freelist) {
            icon_fl_rec_t *r = *pp;
            *pp = r->next;
            if (r->fl_mem) wb_free(r->fl_mem);
            wb_free(r);
        } else {
            pp = &(*pp)->next;
        }
    }
}

BOOL AddFreeList(APTR freelist, APTR mem, ULONG size) {
    if (!freelist || !mem) return FALSE;
    icon_fl_rec_t *r = (icon_fl_rec_t *)wb_zalloc(sizeof(*r));
    if (!r) return FALSE;
    r->fl_owner = freelist;
    r->fl_mem = mem;
    r->fl_size = size;
    r->next = g_icon_fl_recs;
    g_icon_fl_recs = r;
    return TRUE;
}
