/* Clean-room png.library v16.0 (PNG IHDR/IDAT/IEND encode & decode + filters + CRC32).
 * On-disk 68k Hunk shared library — 0 B ROM cost.
 * LVOs: -30..-84 (10 functions).
 */
#include "zlib_core.h"

static const UBYTE g_png_sig[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };

typedef struct {
    ULONG width, height;
    UBYTE bit_depth, color_type;
    ULONG error;
} png_struct_t;

struct Library *png_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 16;
    lib->lib_Revision = 0;
    return lib;
}

LONG c_png_sig_cmp(const UBYTE *sig, ULONG start, ULONG num) {
    if (!sig || start >= 8) return -1;
    if (num > 8 - start) num = 8 - start;
    return (LONG)am_memcmp(sig, g_png_sig + start, num);
}
APTR c_png_create_read_struct(CONST_STRPTR ver, APTR ep, APTR efn, APTR wfn) {
    (void)ver; (void)ep; (void)efn; (void)wfn;
    return am_AllocMem(sizeof(png_struct_t), MEMF_PUBLIC | MEMF_CLEAR);
}
APTR c_png_create_write_struct(CONST_STRPTR ver, APTR ep, APTR efn, APTR wfn) {
    (void)ver; (void)ep; (void)efn; (void)wfn;
    return am_AllocMem(sizeof(png_struct_t), MEMF_PUBLIC | MEMF_CLEAR);
}
void c_png_destroy_read_struct(APTR *pp) {
    if (pp && *pp) { am_FreeMem(*pp, sizeof(png_struct_t)); *pp = NULL; }
}
void c_png_destroy_write_struct(APTR *pp) {
    if (pp && *pp) { am_FreeMem(*pp, sizeof(png_struct_t)); *pp = NULL; }
}

static UBYTE png_paeth(UBYTE a, UBYTE b, UBYTE c) {
    LONG p = (LONG)a + (LONG)b - (LONG)c;
    LONG pa = p - (LONG)a; if (pa < 0) pa = -pa;
    LONG pb = p - (LONG)b; if (pb < 0) pb = -pb;
    LONG pc = p - (LONG)c; if (pc < 0) pc = -pc;
    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
}

/* Decode RGBA8/RGB8 PNG from memory into caller RGBA8 buffer (w*h*4). Returns 0 on success. */
LONG c_png_decode_memory(const UBYTE *src, ULONG slen, UBYTE *dst, ULONG dcap, ULONG *out_w, ULONG *out_h) {
    if (!src || slen < 33 || am_memcmp(src, g_png_sig, 8) != 0) return -1;
    ULONG pos = 8;
    ULONG w = 0, h = 0;
    UBYTE bd = 0, ct = 0;
    UBYTE *idat = NULL;
    ULONG idat_len = 0, idat_cap = 0;
    while (pos + 12 <= slen) {
        ULONG clen = am_rd32be(src + pos);
        ULONG ctype = am_rd32be(src + pos + 4);
        if (pos + 12 + clen > slen) break;
        const UBYTE *cdata = src + pos + 8;
        ULONG want_crc = am_rd32be(src + pos + 8 + clen);
        ULONG got_crc = zc_crc32(0, src + pos + 4, clen + 4);
        if (got_crc != want_crc) {
            if (idat) am_FreeMem(idat, idat_cap);
            return -2;
        }
        if (ctype == 0x49484452UL && clen >= 13) { /* IHDR */
            w = am_rd32be(cdata);
            h = am_rd32be(cdata + 4);
            bd = cdata[8]; ct = cdata[9];
        } else if (ctype == 0x49444154UL) { /* IDAT */
            if (idat_len + clen > idat_cap) {
                ULONG ncap = (idat_len + clen) * 2U;
                if (ncap < 4096U) ncap = 4096U;
                UBYTE *nb = (UBYTE *)am_AllocMem(ncap, MEMF_PUBLIC);
                if (!nb) { if (idat) am_FreeMem(idat, idat_cap); return -3; }
                if (idat) { memcpy(nb, idat, idat_len); am_FreeMem(idat, idat_cap); }
                idat = nb; idat_cap = ncap;
            }
            memcpy(idat + idat_len, cdata, clen);
            idat_len += clen;
        } else if (ctype == 0x49454E44UL) { /* IEND */
            break;
        }
        pos += 12 + clen;
    }
    if (!w || !h || !idat || bd != 8 || (ct != 6 && ct != 2)) {
        if (idat) am_FreeMem(idat, idat_cap);
        return -4;
    }
    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
    if (!dst || dcap < w * h * 4U) {
        am_FreeMem(idat, idat_cap);
        return -5;
    }
    ULONG bpp = (ct == 6) ? 4U : 3U;
    ULONG stride = w * bpp;
    ULONG raw_sz = h * (stride + 1U);
    UBYTE *raw = (UBYTE *)am_AllocMem(raw_sz, MEMF_PUBLIC | MEMF_CLEAR);
    if (!raw) { am_FreeMem(idat, idat_cap); return -3; }
    ULONG out_len = raw_sz;
    int rc = zc_zlib_uncompress(raw, &out_len, idat, idat_len, NULL);
    am_FreeMem(idat, idat_cap);
    if (rc != ZC_OK || out_len < raw_sz) { am_FreeMem(raw, raw_sz); return -6; }

    /* Unfilter scanlines */
    for (ULONG y = 0; y < h; y++) {
        UBYTE *row = raw + y * (stride + 1U);
        UBYTE filt = row[0];
        UBYTE *cur = row + 1U;
        UBYTE *prev = (y > 0) ? (raw + (y - 1U) * (stride + 1U) + 1U) : NULL;
        for (ULONG x = 0; x < stride; x++) {
            UBYTE a = (x >= bpp) ? cur[x - bpp] : 0;
            UBYTE b = prev ? prev[x] : 0;
            UBYTE c = (prev && x >= bpp) ? prev[x - bpp] : 0;
            if (filt == 1) cur[x] = (UBYTE)(cur[x] + a);
            else if (filt == 2) cur[x] = (UBYTE)(cur[x] + b);
            else if (filt == 3) cur[x] = (UBYTE)(cur[x] + (((ULONG)a + (ULONG)b) >> 1));
            else if (filt == 4) cur[x] = (UBYTE)(cur[x] + png_paeth(a, b, c));
        }
        UBYTE *drow = dst + y * w * 4U;
        if (ct == 6) {
            memcpy(drow, cur, w * 4U);
        } else {
            for (ULONG x = 0; x < w; x++) {
                drow[x * 4 + 0] = cur[x * 3 + 0];
                drow[x * 4 + 1] = cur[x * 3 + 1];
                drow[x * 4 + 2] = cur[x * 3 + 2];
                drow[x * 4 + 3] = 255;
            }
        }
    }
    am_FreeMem(raw, raw_sz);
    return 0;
}

static ULONG png_write_chunk(UBYTE *dst, ULONG type, const UBYTE *data, ULONG len) {
    am_wr32be(dst, len);
    am_wr32be(dst + 4, type);
    if (len && data) memcpy(dst + 8, data, len);
    ULONG crc = zc_crc32(0, dst + 4, len + 4);
    am_wr32be(dst + 8 + len, crc);
    return 12 + len;
}

/* Encode RGBA8 buffer to valid PNG in memory. Returns total PNG byte length, or -1 on error. */
LONG c_png_encode_memory(const UBYTE *rgba, ULONG w, ULONG h, UBYTE *dst, ULONG dcap) {
    if (!rgba || !w || !h || !dst || dcap < 64) return -1;
    ULONG stride = w * 4U;
    ULONG raw_sz = h * (stride + 1U);
    UBYTE *raw = (UBYTE *)am_AllocMem(raw_sz, MEMF_PUBLIC);
    if (!raw) return -2;
    for (ULONG y = 0; y < h; y++) {
        raw[y * (stride + 1U)] = 0; /* filter None */
        memcpy(raw + y * (stride + 1U) + 1U, rgba + y * stride, stride);
    }
    ULONG zcap = raw_sz + (raw_sz >> 3) + 64U;
    UBYTE *zbuf = (UBYTE *)am_AllocMem(zcap, MEMF_PUBLIC);
    if (!zbuf) { am_FreeMem(raw, raw_sz); return -2; }
    ULONG zlen = zcap;
    int rc = zc_zlib_compress(zbuf, &zlen, raw, raw_sz, 6);
    am_FreeMem(raw, raw_sz);
    if (rc != ZC_OK || 8 + 25 + 12 + zlen + 12 > dcap) {
        am_FreeMem(zbuf, zcap);
        return -3;
    }
    ULONG p = 0;
    memcpy(dst, g_png_sig, 8); p += 8;
    UBYTE ihdr[13];
    am_wr32be(ihdr, w); am_wr32be(ihdr + 4, h);
    ihdr[8] = 8; ihdr[9] = 6; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    p += png_write_chunk(dst + p, 0x49484452UL, ihdr, 13);
    p += png_write_chunk(dst + p, 0x49444154UL, zbuf, zlen);
    p += png_write_chunk(dst + p, 0x49454E44UL, NULL, 0);
    am_FreeMem(zbuf, zcap);
    return (LONG)p;
}

LONG c_png_get_IHDR(const UBYTE *src, ULONG slen, ULONG *w, ULONG *h, ULONG *bd_ct) {
    if (!src || slen < 33 || am_memcmp(src, g_png_sig, 8) != 0) return -1;
    if (am_rd32be(src + 12) != 0x49484452UL) return -1;
    if (w) *w = am_rd32be(src + 16);
    if (h) *h = am_rd32be(src + 20);
    if (bd_ct) *bd_ct = ((ULONG)src[24] << 8) | (ULONG)src[25];
    return 0;
}
CONST_STRPTR c_png_get_version(void) { return "1.6.40"; }
ULONG c_png_crc32(ULONG crc, const UBYTE *buf, ULONG len) { return zc_crc32(crc, buf, len); }

AMINET_LIB_BASE_STUBS(png, png_init)
LVO_FN3(_png_sig,  c_png_sig_cmp,              "%a0", "%d0", "%d1")
LVO_FN4(_png_cr,   c_png_create_read_struct,   "%a0", "%a1", "%a2", "%a3")
LVO_FN4(_png_cw,   c_png_create_write_struct,  "%a0", "%a1", "%a2", "%a3")
LVO_FN1(_png_dr,   c_png_destroy_read_struct,  "%a0")
LVO_FN1(_png_dw,   c_png_destroy_write_struct, "%a0")
LVO_FN6(_png_dec,  c_png_decode_memory,        "%a0", "%d0", "%a1", "%d1", "%a2", "%a3")
LVO_FN5(_png_enc,  c_png_encode_memory,        "%a0", "%d0", "%d1", "%a1", "%d2")
LVO_FN5(_png_ihdr, c_png_get_IHDR,             "%a0", "%d0", "%a1", "%a2", "%a3")
LVO_FN0(_png_ver,  c_png_get_version)
LVO_FN3(_png_crc,  c_png_crc32,                "%d0", "%a0", "%d1")

static const ULONG g_png_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_png_open_entry, (ULONG)_png_close_entry, (ULONG)_png_expunge_entry, (ULONG)_png_extfunc_entry,
    (ULONG)_png_sig,  /* -30 */ (ULONG)_png_cr,   /* -36 */
    (ULONG)_png_cw,   /* -42 */ (ULONG)_png_dr,   /* -48 */
    (ULONG)_png_dw,   /* -54 */ (ULONG)_png_dec,  /* -60 */
    (ULONG)_png_enc,  /* -66 */ (ULONG)_png_ihdr, /* -72 */
    (ULONG)_png_ver,  /* -78 */ (ULONG)_png_crc,  /* -84 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(png, "png.library", "png 16.0 (Clean-Room)", 16)
