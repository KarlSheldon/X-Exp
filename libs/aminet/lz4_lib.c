/* Clean-room lz4.library v1.12 (standard LZ4 block compressor/decompressor).
 * On-disk 68k Hunk shared library — 0 B ROM cost.
 * LVOs: -30..-72 (8 functions).
 */
#include "aminet_lib_common.h"

struct Library *lz4_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 1;
    lib->lib_Revision = 12;
    return lib;
}

LONG c_LZ4_versionNumber(void) { return 11200L; }
CONST_STRPTR c_LZ4_versionString(void) { return "1.12.0"; }
LONG c_LZ4_compressBound(LONG isz) {
    if (isz < 0) return 0;
    return isz + (isz / 255) + 16;
}

LONG c_LZ4_compress_default(const UBYTE *src, UBYTE *dst, LONG srcSize, LONG dstCap) {
    if (!src || !dst || srcSize < 0 || dstCap <= 0) return 0;
    LONG si = 0, di = 0, anchor = 0;
    while (si + 4 <= srcSize) {
        LONG best_len = 0, best_off = 0;
        LONG wstart = (si > 4096) ? (si - 4096) : 0;
        for (LONG j = si - 1; j >= wstart; j--) {
            if (src[j] == src[si] && src[j+1] == src[si+1] && src[j+2] == src[si+2] && src[j+3] == src[si+3]) {
                LONG l = 4;
                while (si + l < srcSize && src[j + l] == src[si + l]) l++;
                if (l > best_len) { best_len = l; best_off = si - j; if (l >= 64) break; }
            }
        }
        if (best_len >= 4) {
            LONG lit = si - anchor;
            LONG mlen = best_len - 4;
            if (di + 1 + lit + 2 + 16 > dstCap) return 0;
            dst[di++] = (UBYTE)(((lit < 15 ? lit : 15) << 4) | (mlen < 15 ? mlen : 15));
            if (lit >= 15) {
                LONG t = lit - 15;
                while (t >= 255) { if (di >= dstCap) return 0; dst[di++] = 255; t -= 255; }
                if (di >= dstCap) return 0;
                dst[di++] = (UBYTE)t;
            }
            if (lit) {
                if (di + lit > dstCap) return 0;
                memcpy(dst + di, src + anchor, (unsigned long)lit);
                di += lit;
            }
            if (di + 2 > dstCap) return 0;
            dst[di++] = (UBYTE)(best_off & 0xFF);
            dst[di++] = (UBYTE)((best_off >> 8) & 0xFF);
            if (mlen >= 15) {
                LONG t = mlen - 15;
                while (t >= 255) { if (di >= dstCap) return 0; dst[di++] = 255; t -= 255; }
                if (di >= dstCap) return 0;
                dst[di++] = (UBYTE)t;
            }
            si += best_len;
            anchor = si;
        } else {
            si++;
        }
    }
    LONG lit = srcSize - anchor;
    if (di + 1 + lit + (lit / 255) + 1 > dstCap) return 0;
    dst[di++] = (UBYTE)((lit < 15 ? lit : 15) << 4);
    if (lit >= 15) {
        LONG t = lit - 15;
        while (t >= 255) { dst[di++] = 255; t -= 255; }
        dst[di++] = (UBYTE)t;
    }
    if (lit) { memcpy(dst + di, src + anchor, (unsigned long)lit); di += lit; }
    return di;
}

LONG c_LZ4_decompress_safe(const UBYTE *src, UBYTE *dst, LONG compSize, LONG dstCap) {
    if (!src || !dst || compSize < 0 || dstCap < 0) return -1;
    LONG si = 0, di = 0;
    while (si < compSize) {
        UBYTE tok = src[si++];
        LONG lit = tok >> 4;
        if (lit == 15) {
            UBYTE b;
            do { if (si >= compSize) return -1; b = src[si++]; lit += b; } while (b == 255);
        }
        if (si + lit > compSize || di + lit > dstCap) return -1;
        if (lit) { memcpy(dst + di, src + si, (unsigned long)lit); si += lit; di += lit; }
        if (si >= compSize) break;
        if (si + 2 > compSize) return -1;
        LONG off = (LONG)src[si] | ((LONG)src[si + 1] << 8);
        si += 2;
        if (off <= 0 || off > di) return -1;
        LONG mlen = (tok & 0x0FU) + 4;
        if ((tok & 0x0FU) == 15) {
            UBYTE b;
            do { if (si >= compSize) return -1; b = src[si++]; mlen += b; } while (b == 255);
        }
        if (di + mlen > dstCap) return -1;
        for (LONG k = 0; k < mlen; k++) dst[di + k] = dst[di - off + k];
        di += mlen;
    }
    return di;
}

LONG c_LZ4_compress_HC(const UBYTE *src, UBYTE *dst, LONG srcSize, LONG dstCap, LONG lvl) {
    (void)lvl;
    return c_LZ4_compress_default(src, dst, srcSize, dstCap);
}
LONG c_LZ4_compress_fast(const UBYTE *src, UBYTE *dst, LONG srcSize, LONG dstCap, LONG accel) {
    (void)accel;
    return c_LZ4_compress_default(src, dst, srcSize, dstCap);
}
LONG c_LZ4_decompress_safe_partial(const UBYTE *src, UBYTE *dst, LONG compSize, LONG targetOut, LONG dstCap) {
    LONG r = c_LZ4_decompress_safe(src, dst, compSize, dstCap);
    if (r < 0) return r;
    return (r > targetOut) ? targetOut : r;
}

AMINET_LIB_BASE_STUBS(lz4, lz4_init)
LVO_FN0(_lz4_ver,   c_LZ4_versionNumber)
LVO_FN0(_lz4_vstr,  c_LZ4_versionString)
LVO_FN1(_lz4_bound, c_LZ4_compressBound,          "%d0")
LVO_FN4(_lz4_comp,  c_LZ4_compress_default,       "%a0", "%a1", "%d0", "%d1")
LVO_FN4(_lz4_dec,   c_LZ4_decompress_safe,        "%a0", "%a1", "%d0", "%d1")
LVO_FN5(_lz4_hc,    c_LZ4_compress_HC,            "%a0", "%a1", "%d0", "%d1", "%d2")
LVO_FN5(_lz4_fast,  c_LZ4_compress_fast,          "%a0", "%a1", "%d0", "%d1", "%d2")
LVO_FN5(_lz4_part,  c_LZ4_decompress_safe_partial,"%a0", "%a1", "%d0", "%d1", "%d2")

static const ULONG g_lz4_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_lz4_open_entry, (ULONG)_lz4_close_entry, (ULONG)_lz4_expunge_entry, (ULONG)_lz4_extfunc_entry,
    (ULONG)_lz4_ver,   /* -30 */ (ULONG)_lz4_vstr,  /* -36 */
    (ULONG)_lz4_bound, /* -42 */ (ULONG)_lz4_comp,  /* -48 */
    (ULONG)_lz4_dec,   /* -54 */ (ULONG)_lz4_hc,    /* -60 */
    (ULONG)_lz4_fast,  /* -66 */ (ULONG)_lz4_part,  /* -72 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(lz4, "lz4.library", "lz4 1.12 (Clean-Room)", 1)
