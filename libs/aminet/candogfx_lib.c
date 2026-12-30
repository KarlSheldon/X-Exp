/* Clean-room candogfx.library v1.0 (on-disk Amiga Hunk shared library).
 * Provides 19 public graphics helper LVOs (-30..-138) backed by graphics.library,
 * intuition.library, dos.library, and utility.library:
 *   -30 LoadBrush        -36 FreeBrush        -42 AllocBrushBitMap -48 FreeBrushBitMap
 *   -54 DrawBrush        -60 ScaleBitMap      -66 LoadPalette      -72 FadePalette
 *   -78 CyclePalette     -84 WipeRect         -90 DrawStyledText   -96 DrawBevelBox
 *  -102 DrawRoundedRect -108 GetPixel        -114 SetPixel        -120 RemapBrush
 *  -126 GetBrushInfo    -132 ResetEffects    -138 GetGfxCaps
 * 0 B ROM cost — staged into SYS:Libs/candogfx.library.
 */
#include "aminet_lib_common.h"

/* Minimal ABI-compatible Amiga BitMap (40 bytes) */
struct CGfxBitMap {
    UWORD BytesPerRow;
    UWORD Rows;
    UBYTE Flags;
    UBYTE Depth;
    UWORD pad;
    UBYTE *Planes[8];
};

/* Clean-room brush descriptor */
struct CanDoBrush {
    ULONG cb_Magic;       /* 'CDBR' */
    UWORD cb_Width;
    UWORD cb_Height;
    UWORD cb_Depth;
    UWORD cb_NumColors;
    ULONG cb_ViewModes;
    struct CGfxBitMap *cb_BitMap;
    UWORD *cb_Palette;    /* RGB4 entries */
    UBYTE *cb_Pixels;     /* Optional chunky index buffer (W*H) */
};

#define CDBR_MAGIC 0x43444252UL

/* Wipe modes */
#define CG_WIPE_NONE   0
#define CG_WIPE_LEFT   1
#define CG_WIPE_RIGHT  2
#define CG_WIPE_UP     3
#define CG_WIPE_DOWN   4
#define CG_WIPE_CENTER 5

/* Text style flags */
#define CG_TXT_NORMAL  0
#define CG_TXT_SHADOW  1
#define CG_TXT_OUTLINE 2
#define CG_TXT_EMBOSS  3

/* Exact 500-byte library base matching candogfx.library v1 ABI */
struct CanDoGfxBase {
    struct Library  Lib;            /*   0..33 */
    APTR            SegList;        /*  34..37 */
    struct Library *DOSBase;        /*  38..41 */
    struct Library *GfxBase;        /*  42..45 */
    struct Library *IntuitionBase;  /*  46..49 */
    struct Library *UtilityBase;    /*  50..53 */
    UWORD           CurPalette[32]; /*  54..117 */
    ULONG           EffectFlags;    /* 118..121 */
    UWORD           ClipLeft;       /* 122..123 */
    UWORD           ClipTop;        /* 124..125 */
    UWORD           ClipWidth;      /* 126..127 */
    UWORD           ClipHeight;     /* 128..129 */
    UBYTE           Reserved[370];  /* 130..499 */
};

_Static_assert(sizeof(struct CanDoGfxBase) == 500, "CanDoGfxBase must be 500 bytes");

static struct CanDoGfxBase *g_cg = NULL;

/* graphics.library LVO inline helpers */
static inline void cg_BltBitMap(struct CGfxBitMap *src, LONG sx, LONG sy,
                                struct CGfxBitMap *dst, LONG dx, LONG dy,
                                LONG w, LONG h, ULONG minterm) {
    if (!g_cg || !g_cg->GfxBase || !src || !dst) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)src; r.d[0] = (ULONG)sx; r.d[1] = (ULONG)sy;
    r.a[1] = (ULONG)(uintptr_t)dst; r.d[2] = (ULONG)dx; r.d[3] = (ULONG)dy;
    r.d[4] = (ULONG)w; r.d[5] = (ULONG)h; r.d[6] = minterm; r.d[7] = 0xFFU;
    (void)__amiga_lvo_call(g_cg->GfxBase, -30, &r);
}

static inline void cg_BltBitMapRastPort(struct CGfxBitMap *src, LONG sx, LONG sy,
                                        APTR rp, LONG dx, LONG dy,
                                        LONG w, LONG h, ULONG minterm) {
    if (!g_cg || !g_cg->GfxBase || !src || !rp) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)src; r.d[0] = (ULONG)sx; r.d[1] = (ULONG)sy;
    r.a[1] = (ULONG)(uintptr_t)rp;  r.d[2] = (ULONG)dx; r.d[3] = (ULONG)dy;
    r.d[4] = (ULONG)w; r.d[5] = (ULONG)h; r.d[6] = minterm;
    (void)__amiga_lvo_call(g_cg->GfxBase, -606, &r);
}

static inline void cg_SetAPen(APTR rp, ULONG pen) {
    if (!g_cg || !g_cg->GfxBase || !rp) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = pen;
    (void)__amiga_lvo_call(g_cg->GfxBase, -342, &r);
}

static inline void cg_SetBPen(APTR rp, ULONG pen) {
    if (!g_cg || !g_cg->GfxBase || !rp) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = pen;
    (void)__amiga_lvo_call(g_cg->GfxBase, -348, &r);
}

static inline void cg_SetDrMd(APTR rp, ULONG mode) {
    if (!g_cg || !g_cg->GfxBase || !rp) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = mode;
    (void)__amiga_lvo_call(g_cg->GfxBase, -354, &r);
}

static inline void cg_Move(APTR rp, LONG x, LONG y) {
    if (!g_cg || !g_cg->GfxBase || !rp) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)x; r.d[1] = (ULONG)y;
    (void)__amiga_lvo_call(g_cg->GfxBase, -240, &r);
}

static inline void cg_Draw(APTR rp, LONG x, LONG y) {
    if (!g_cg || !g_cg->GfxBase || !rp) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)x; r.d[1] = (ULONG)y;
    (void)__amiga_lvo_call(g_cg->GfxBase, -246, &r);
}

static inline void cg_Text(APTR rp, CONST_STRPTR str, ULONG len) {
    if (!g_cg || !g_cg->GfxBase || !rp || !str || !len) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)rp; r.a[0] = (ULONG)(uintptr_t)str; r.d[0] = len;
    (void)__amiga_lvo_call(g_cg->GfxBase, -60, &r);
}

static inline void cg_RectFill(APTR rp, LONG x1, LONG y1, LONG x2, LONG y2) {
    if (!g_cg || !g_cg->GfxBase || !rp) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)rp;
    r.d[0] = (ULONG)x1; r.d[1] = (ULONG)y1;
    r.d[2] = (ULONG)x2; r.d[3] = (ULONG)y2;
    (void)__amiga_lvo_call(g_cg->GfxBase, -306, &r);
}

static inline LONG cg_ReadPixel(APTR rp, LONG x, LONG y) {
    if (!g_cg || !g_cg->GfxBase || !rp) return -1;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)x; r.d[1] = (ULONG)y;
    return (LONG)__amiga_lvo_call(g_cg->GfxBase, -318, &r);
}

static inline LONG cg_WritePixel(APTR rp, LONG x, LONG y) {
    if (!g_cg || !g_cg->GfxBase || !rp) return -1;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)x; r.d[1] = (ULONG)y;
    return (LONG)__amiga_lvo_call(g_cg->GfxBase, -324, &r);
}

static inline void cg_LoadRGB4(APTR vp, const UWORD *colors, LONG count) {
    if (!g_cg || !g_cg->GfxBase || !vp || !colors || count <= 0) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)vp;
    r.a[1] = (ULONG)(uintptr_t)colors;
    r.d[0] = (ULONG)count;
    (void)__amiga_lvo_call(g_cg->GfxBase, -192, &r);
}

struct Library *cgfx_init(struct CanDoGfxBase *cg, APTR seg, struct Library *sysbase) {
    g_sysbase = sysbase;
    g_cg = cg;
    cg->Lib.lib_Version = 1;
    cg->Lib.lib_Revision = 0;
    cg->SegList = seg;
    cg->DOSBase = am_OpenLibrary("dos.library", 36);
    cg->GfxBase = am_OpenLibrary("graphics.library", 36);
    cg->IntuitionBase = am_OpenLibrary("intuition.library", 36);
    cg->UtilityBase = am_OpenLibrary("utility.library", 36);
    cg->EffectFlags = 0;
    cg->ClipLeft = 0;
    cg->ClipTop = 0;
    cg->ClipWidth = 640;
    cg->ClipHeight = 480;
    return &cg->Lib;
}

/* ==================== Clean-Room BitMap & Brush Helpers ==================== */

struct CGfxBitMap *c_AllocBrushBitMap(ULONG width, ULONG height, ULONG depth) {
    if (width == 0 || height == 0 || width > 2048 || height > 2048) return NULL;
    if (depth == 0 || depth > 8) return NULL;
    UWORD bpr = (UWORD)(((width + 15U) / 16U) * 2U);
    ULONG plane_sz = (ULONG)bpr * height;
    struct CGfxBitMap *bm = (struct CGfxBitMap *)am_AllocMem(sizeof(*bm), MEMF_PUBLIC | MEMF_CLEAR);
    if (!bm) return NULL;
    bm->BytesPerRow = bpr;
    bm->Rows = (UWORD)height;
    bm->Depth = (UBYTE)depth;
    for (ULONG p = 0; p < depth; p++) {
        bm->Planes[p] = (UBYTE *)am_AllocMem(plane_sz, MEMF_PUBLIC | MEMF_CLEAR);
        if (!bm->Planes[p]) {
            for (ULONG q = 0; q < p; q++) am_FreeMem(bm->Planes[q], plane_sz);
            am_FreeMem(bm, sizeof(*bm));
            return NULL;
        }
    }
    return bm;
}

void c_FreeBrushBitMap(struct CGfxBitMap *bm) {
    if (!bm) return;
    ULONG plane_sz = (ULONG)bm->BytesPerRow * (ULONG)bm->Rows;
    for (ULONG p = 0; p < bm->Depth && p < 8; p++) {
        if (bm->Planes[p] && plane_sz) {
            am_FreeMem(bm->Planes[p], plane_sz);
            bm->Planes[p] = NULL;
        }
    }
    am_FreeMem(bm, sizeof(*bm));
}

/* Decode ByteRun1 packbits row into dst[0..dst_len-1] */
static ULONG cg_unpack_byterun1(const UBYTE *src, ULONG src_left, UBYTE *dst, ULONG dst_len) {
    ULONG sp = 0, dp = 0;
    while (dp < dst_len && sp < src_left) {
        BYTE cmd = (BYTE)src[sp++];
        if (cmd >= 0) {
            ULONG cnt = (ULONG)cmd + 1U;
            while (cnt-- > 0 && dp < dst_len && sp < src_left) dst[dp++] = src[sp++];
        } else if (cmd != -128) {
            ULONG cnt = (ULONG)(-cmd) + 1U;
            if (sp >= src_left) break;
            UBYTE val = src[sp++];
            while (cnt-- > 0 && dp < dst_len) dst[dp++] = val;
        }
    }
    return sp;
}

/* LVO -30: LoadBrush(a0=filename) -> struct CanDoBrush * */
struct CanDoBrush *c_LoadBrush(CONST_STRPTR name) {
    if (!g_cg || !g_cg->DOSBase || !name || name[0] == '\0') return NULL;
    BPTR fh = am_dos_Open(g_cg->DOSBase, name, 1005);
    if (!fh) return NULL;
    am_dos_Seek(g_cg->DOSBase, fh, 0, 1);
    LONG fsz = am_dos_Seek(g_cg->DOSBase, fh, 0, -1);
    if (fsz < 20 || fsz > 8 * 1024 * 1024) {
        am_dos_Close(g_cg->DOSBase, fh);
        return NULL;
    }
    UBYTE *raw = (UBYTE *)am_AllocMem((ULONG)fsz, MEMF_PUBLIC);
    if (!raw) { am_dos_Close(g_cg->DOSBase, fh); return NULL; }
    LONG got = am_dos_Read(g_cg->DOSBase, fh, raw, fsz);
    am_dos_Close(g_cg->DOSBase, fh);
    if (got != fsz ||
        raw[0] != 'F' || raw[1] != 'O' || raw[2] != 'R' || raw[3] != 'M' ||
        raw[8] != 'I' || raw[9] != 'L' || raw[10] != 'B' || raw[11] != 'M') {
        am_FreeMem(raw, (ULONG)fsz);
        return NULL;
    }

    UWORD w = 0, h = 0, depth = 0, comp = 0, mask = 0;
    ULONG camg = 0;
    const UBYTE *cmap = NULL;
    ULONG cmap_sz = 0;
    const UBYTE *body = NULL;
    ULONG body_sz = 0;

    ULONG pos = 12;
    while (pos + 8 <= (ULONG)fsz) {
        ULONG tag = am_rd32be(raw + pos);
        ULONG csz = am_rd32be(raw + pos + 4);
        pos += 8;
        if (pos + csz > (ULONG)fsz) break;
        if (tag == 0x424D4844UL && csz >= 20) { /* BMHD */
            w = am_rd16be(raw + pos);
            h = am_rd16be(raw + pos + 2);
            depth = raw[pos + 8];
            mask = raw[pos + 9];
            comp = raw[pos + 10];
        } else if (tag == 0x434D4150UL) { /* CMAP */
            cmap = raw + pos;
            cmap_sz = csz;
        } else if (tag == 0x43414D47UL && csz >= 4) { /* CAMG */
            camg = am_rd32be(raw + pos);
        } else if (tag == 0x424F4459UL) { /* BODY */
            body = raw + pos;
            body_sz = csz;
        }
        pos += csz + (csz & 1U);
    }

    if (w == 0 || h == 0 || depth == 0 || depth > 8 || !body) {
        am_FreeMem(raw, (ULONG)fsz);
        return NULL;
    }

    struct CanDoBrush *br = (struct CanDoBrush *)am_AllocMem(sizeof(*br), MEMF_PUBLIC | MEMF_CLEAR);
    if (!br) { am_FreeMem(raw, (ULONG)fsz); return NULL; }
    br->cb_Magic = CDBR_MAGIC;
    br->cb_Width = w;
    br->cb_Height = h;
    br->cb_Depth = depth;
    br->cb_ViewModes = camg;
    br->cb_BitMap = c_AllocBrushBitMap(w, h, depth);
    if (!br->cb_BitMap) {
        am_FreeMem(br, sizeof(*br));
        am_FreeMem(raw, (ULONG)fsz);
        return NULL;
    }

    if (cmap && cmap_sz >= 3) {
        UWORD ncolors = (UWORD)(cmap_sz / 3U);
        if (ncolors > 256) ncolors = 256;
        br->cb_NumColors = ncolors;
        br->cb_Palette = (UWORD *)am_AllocMem((ULONG)ncolors * sizeof(UWORD), MEMF_PUBLIC);
        if (br->cb_Palette) {
            for (UWORD i = 0; i < ncolors; i++) {
                UBYTE rr = (UBYTE)(cmap[i * 3 + 0] >> 4);
                UBYTE gg = (UBYTE)(cmap[i * 3 + 1] >> 4);
                UBYTE bb = (UBYTE)(cmap[i * 3 + 2] >> 4);
                br->cb_Palette[i] = (UWORD)((rr << 8) | (gg << 4) | bb);
            }
        }
    }

    ULONG bpr = br->cb_BitMap->BytesPerRow;
    ULONG nplanes = depth + ((mask == 1) ? 1U : 0U);
    ULONG bpos = 0;
    UBYTE scratch[256];
    for (UWORD y = 0; y < h; y++) {
        for (ULONG p = 0; p < nplanes; p++) {
            UBYTE *dst = (p < depth) ? (br->cb_BitMap->Planes[p] + (ULONG)y * bpr) : scratch;
            ULONG dlen = (p < depth) ? bpr : (bpr <= sizeof(scratch) ? bpr : sizeof(scratch));
            if (comp == 1) {
                bpos += cg_unpack_byterun1(body + bpos, body_sz - bpos, dst, dlen);
            } else {
                ULONG copy = (body_sz - bpos < dlen) ? (body_sz - bpos) : dlen;
                memcpy(dst, body + bpos, copy);
                bpos += dlen;
            }
            if (bpos > body_sz) bpos = body_sz;
        }
    }

    am_FreeMem(raw, (ULONG)fsz);
    return br;
}

/* LVO -36: FreeBrush(a0=brush) */
void c_FreeBrush(struct CanDoBrush *br) {
    if (!br || br->cb_Magic != CDBR_MAGIC) return;
    if (br->cb_BitMap) c_FreeBrushBitMap(br->cb_BitMap);
    if (br->cb_Palette && br->cb_NumColors) {
        am_FreeMem(br->cb_Palette, (ULONG)br->cb_NumColors * sizeof(UWORD));
    }
    if (br->cb_Pixels && br->cb_Width && br->cb_Height) {
        am_FreeMem(br->cb_Pixels, (ULONG)br->cb_Width * (ULONG)br->cb_Height);
    }
    br->cb_Magic = 0;
    am_FreeMem(br, sizeof(*br));
}

/* LVO -54: DrawBrush(a0=brush, a1=rp, d0=x, d1=y) */
LONG c_DrawBrush(struct CanDoBrush *br, APTR rp, LONG x, LONG y) {
    if (!br || br->cb_Magic != CDBR_MAGIC || !br->cb_BitMap || !rp) return 0;
    cg_BltBitMapRastPort(br->cb_BitMap, 0, 0, rp, x, y, br->cb_Width, br->cb_Height, 0xC0U);
    return 1;
}

static inline UBYTE cg_bm_getpx(const struct CGfxBitMap *bm, ULONG x, ULONG y) {
    ULONG byte_idx = (ULONG)y * bm->BytesPerRow + (x >> 3);
    UBYTE bit_mask = (UBYTE)(0x80U >> (x & 7U));
    UBYTE col = 0;
    for (ULONG p = 0; p < bm->Depth && p < 8; p++) {
        if (bm->Planes[p] && (bm->Planes[p][byte_idx] & bit_mask)) {
            col |= (UBYTE)(1U << p);
        }
    }
    return col;
}

static inline void cg_bm_setpx(struct CGfxBitMap *bm, ULONG x, ULONG y, UBYTE col) {
    ULONG byte_idx = (ULONG)y * bm->BytesPerRow + (x >> 3);
    UBYTE bit_mask = (UBYTE)(0x80U >> (x & 7U));
    for (ULONG p = 0; p < bm->Depth && p < 8; p++) {
        if (!bm->Planes[p]) continue;
        if (col & (UBYTE)(1U << p)) bm->Planes[p][byte_idx] |= bit_mask;
        else bm->Planes[p][byte_idx] &= (UBYTE)~bit_mask;
    }
}

/* LVO -60: ScaleBitMap(a0=src, a1=dst, d0=srcW, d1=srcH, d2=dstW, d3=dstH) */
LONG c_ScaleBitMap(struct CGfxBitMap *src, struct CGfxBitMap *dst,
                   ULONG sw, ULONG sh, ULONG dw, ULONG dh) {
    if (!src || !dst || sw == 0 || sh == 0 || dw == 0 || dh == 0) return 0;
    if (sw > 2048 || sh > 2048 || dw > 2048 || dh > 2048) return 0;
    for (ULONG y = 0; y < dh; y++) {
        ULONG sy = (y * sh) / dh;
        if (sy >= src->Rows) sy = src->Rows - 1;
        if (y >= dst->Rows) break;
        for (ULONG x = 0; x < dw; x++) {
            ULONG sx = (x * sw) / dw;
            UBYTE c = cg_bm_getpx(src, sx, sy);
            cg_bm_setpx(dst, x, y, c);
        }
    }
    return 1;
}

/* LVO -66: LoadPalette(a0=vp, a1=colors_rgb4, d0=count) */
LONG c_LoadPalette(APTR vp, const UWORD *colors, LONG count) {
    if (!colors || count <= 0) return 0;
    if (count > 32) count = 32;
    if (g_cg) {
        for (LONG i = 0; i < count; i++) g_cg->CurPalette[i] = colors[i];
    }
    if (vp) cg_LoadRGB4(vp, colors, count);
    return count;
}

/* LVO -72: FadePalette(a0=vp, a1=src_rgb4, d0=count, d1=level_0_to_16) */
LONG c_FadePalette(APTR vp, const UWORD *src, LONG count, LONG level) {
    if (!src || count <= 0) return 0;
    if (count > 32) count = 32;
    if (level < 0) level = 0;
    if (level > 16) level = 16;
    UWORD faded[32];
    for (LONG i = 0; i < count; i++) {
        UWORD c = src[i];
        UWORD rr = (UWORD)((((c >> 8) & 0xF) * (UWORD)level) >> 4);
        UWORD gg = (UWORD)((((c >> 4) & 0xF) * (UWORD)level) >> 4);
        UWORD bb = (UWORD)(((c & 0xF) * (UWORD)level) >> 4);
        faded[i] = (UWORD)((rr << 8) | (gg << 4) | bb);
    }
    if (vp) cg_LoadRGB4(vp, faded, count);
    return 1;
}

/* LVO -78: CyclePalette(a0=vp, d0=start, d1=end, d2=dir) */
LONG c_CyclePalette(APTR vp, LONG start, LONG end, LONG dir) {
    if (!g_cg) return 0;
    if (start < 0) start = 0;
    if (end > 31) end = 31;
    if (start >= end) return 0;
    if (dir >= 0) {
        UWORD last = g_cg->CurPalette[end];
        for (LONG i = end; i > start; i--) g_cg->CurPalette[i] = g_cg->CurPalette[i - 1];
        g_cg->CurPalette[start] = last;
    } else {
        UWORD first = g_cg->CurPalette[start];
        for (LONG i = start; i < end; i++) g_cg->CurPalette[i] = g_cg->CurPalette[i + 1];
        g_cg->CurPalette[end] = first;
    }
    if (vp) cg_LoadRGB4(vp, g_cg->CurPalette, 32);
    return 1;
}

/* LVO -84: WipeRect(a0=rp, d0=left, d1=top, d2=width, d3=height, d4=mode) */
LONG c_WipeRect(APTR rp, LONG left, LONG top, LONG w, LONG h, LONG mode) {
    if (!rp || w <= 0 || h <= 0) return 0;
    LONG x2 = left + w - 1;
    LONG y2 = top + h - 1;
    LONG steps = 8;
    for (LONG s = 1; s <= steps; s++) {
        switch (mode) {
            case CG_WIPE_LEFT:
                cg_RectFill(rp, x2 - (w * s) / steps + 1, top, x2, y2);
                break;
            case CG_WIPE_RIGHT:
                cg_RectFill(rp, left, top, left + (w * s) / steps - 1, y2);
                break;
            case CG_WIPE_UP:
                cg_RectFill(rp, left, y2 - (h * s) / steps + 1, x2, y2);
                break;
            case CG_WIPE_DOWN:
                cg_RectFill(rp, left, top, x2, top + (h * s) / steps - 1);
                break;
            case CG_WIPE_CENTER: {
                LONG hw = (w * s) / (steps * 2);
                LONG hh = (h * s) / (steps * 2);
                LONG cx = left + w / 2;
                LONG cy = top + h / 2;
                cg_RectFill(rp, cx - hw, cy - hh, cx + hw, cy + hh);
                break;
            }
            default:
                cg_RectFill(rp, left, top, x2, y2);
                return 1;
        }
    }
    cg_RectFill(rp, left, top, x2, y2);
    return 1;
}

/* LVO -90: DrawStyledText(a0=rp, a1=text, d0=x, d1=y, d2=fgpen, d3=style) */
LONG c_DrawStyledText(APTR rp, CONST_STRPTR text, LONG x, LONG y, ULONG fgpen, ULONG style) {
    if (!rp || !text) return 0;
    ULONG len = am_strlen(text);
    if (len == 0) return 0;
    cg_SetDrMd(rp, 0 /* JAM1 */);
    if (style == CG_TXT_SHADOW) {
        cg_SetAPen(rp, 1);
        cg_Move(rp, x + 1, y + 1);
        cg_Text(rp, text, len);
    } else if (style == CG_TXT_OUTLINE) {
        cg_SetAPen(rp, 1);
        cg_Move(rp, x - 1, y); cg_Text(rp, text, len);
        cg_Move(rp, x + 1, y); cg_Text(rp, text, len);
        cg_Move(rp, x, y - 1); cg_Text(rp, text, len);
        cg_Move(rp, x, y + 1); cg_Text(rp, text, len);
    } else if (style == CG_TXT_EMBOSS) {
        cg_SetAPen(rp, 2);
        cg_Move(rp, x - 1, y - 1); cg_Text(rp, text, len);
        cg_SetAPen(rp, 1);
        cg_Move(rp, x + 1, y + 1); cg_Text(rp, text, len);
    }
    cg_SetAPen(rp, fgpen);
    cg_Move(rp, x, y);
    cg_Text(rp, text, len);
    return (LONG)len;
}

/* LVO -96: DrawBevelBox(a0=rp, d0=x, d1=y, d2=w, d3=h, d4=recessed) */
LONG c_DrawBevelBox(APTR rp, LONG x, LONG y, LONG w, LONG h, LONG recessed) {
    if (!rp || w < 2 || h < 2) return 0;
    ULONG shine = recessed ? 1U : 2U;
    ULONG shadow = recessed ? 2U : 1U;
    LONG x2 = x + w - 1;
    LONG y2 = y + h - 1;
    cg_SetAPen(rp, shine);
    cg_Move(rp, x, y2); cg_Draw(rp, x, y); cg_Draw(rp, x2, y);
    cg_SetAPen(rp, shadow);
    cg_Move(rp, x2, y + 1); cg_Draw(rp, x2, y2); cg_Draw(rp, x + 1, y2);
    return 1;
}

/* LVO -102: DrawRoundedRect(a0=rp, d0=x, d1=y, d2=w, d3=h, d4=pen) */
LONG c_DrawRoundedRect(APTR rp, LONG x, LONG y, LONG w, LONG h, ULONG pen) {
    if (!rp || w < 4 || h < 4) return 0;
    LONG x2 = x + w - 1;
    LONG y2 = y + h - 1;
    cg_SetAPen(rp, pen);
    cg_Move(rp, x + 2, y);  cg_Draw(rp, x2 - 2, y);
    cg_Move(rp, x + 2, y2); cg_Draw(rp, x2 - 2, y2);
    cg_Move(rp, x, y + 2);  cg_Draw(rp, x, y2 - 2);
    cg_Move(rp, x2, y + 2); cg_Draw(rp, x2, y2 - 2);
    cg_WritePixel(rp, x + 1, y + 1);
    cg_WritePixel(rp, x2 - 1, y + 1);
    cg_WritePixel(rp, x + 1, y2 - 1);
    cg_WritePixel(rp, x2 - 1, y2 - 1);
    return 1;
}

/* LVO -108: GetPixel(a0=rp, d0=x, d1=y) */
LONG c_GetPixel(APTR rp, LONG x, LONG y) {
    return cg_ReadPixel(rp, x, y);
}

/* LVO -114: SetPixel(a0=rp, d0=x, d1=y, d2=pen) */
LONG c_SetPixel(APTR rp, LONG x, LONG y, ULONG pen) {
    if (!rp) return -1;
    cg_SetAPen(rp, pen);
    return cg_WritePixel(rp, x, y);
}

/* LVO -120: RemapBrush(a0=brush, a1=lut256) */
LONG c_RemapBrush(struct CanDoBrush *br, const UBYTE *lut) {
    if (!br || br->cb_Magic != CDBR_MAGIC || !br->cb_BitMap || !lut) return 0;
    struct CGfxBitMap *bm = br->cb_BitMap;
    for (ULONG y = 0; y < br->cb_Height; y++) {
        for (ULONG x = 0; x < br->cb_Width; x++) {
            UBYTE c = cg_bm_getpx(bm, x, y);
            cg_bm_setpx(bm, x, y, lut[c]);
        }
    }
    return 1;
}

/* LVO -126: GetBrushInfo(a0=brush, a1=out_u32_4) -> width, height, depth, ncolors */
LONG c_GetBrushInfo(struct CanDoBrush *br, ULONG *out4) {
    if (!br || br->cb_Magic != CDBR_MAGIC) return 0;
    if (out4) {
        out4[0] = br->cb_Width;
        out4[1] = br->cb_Height;
        out4[2] = br->cb_Depth;
        out4[3] = br->cb_NumColors;
    }
    return 1;
}

/* LVO -132: ResetEffects(void) */
void c_ResetEffects(void) {
    if (!g_cg) return;
    g_cg->EffectFlags = 0;
    g_cg->ClipLeft = 0;
    g_cg->ClipTop = 0;
    g_cg->ClipWidth = 640;
    g_cg->ClipHeight = 480;
}

/* LVO -138: GetGfxCaps(void) */
ULONG c_GetGfxCaps(void) {
    return 0x0000000FUL; /* ILBM | SCALE | WIPE | PALETTE */
}

AMINET_LIB_BASE_STUBS(cgfx, cgfx_init)
LVO_FN1(_cgfx_loadbr,    c_LoadBrush,        "%a0")
LVO_FN1(_cgfx_freebr,    c_FreeBrush,        "%a0")
LVO_FN3(_cgfx_allocbm,   c_AllocBrushBitMap, "%d0", "%d1", "%d2")
LVO_FN1(_cgfx_freebm,    c_FreeBrushBitMap,  "%a0")
LVO_FN4(_cgfx_drawbr,    c_DrawBrush,        "%a0", "%a1", "%d0", "%d1")
LVO_FN6(_cgfx_scalebm,   c_ScaleBitMap,      "%a0", "%a1", "%d0", "%d1", "%d2", "%d3")
LVO_FN3(_cgfx_loadpal,   c_LoadPalette,      "%a0", "%a1", "%d0")
LVO_FN4(_cgfx_fadepal,   c_FadePalette,      "%a0", "%a1", "%d0", "%d1")
LVO_FN4(_cgfx_cyclepal,  c_CyclePalette,     "%a0", "%d0", "%d1", "%d2")
LVO_FN6(_cgfx_wiperect,  c_WipeRect,         "%a0", "%d0", "%d1", "%d2", "%d3", "%d4")
LVO_FN6(_cgfx_styledtxt, c_DrawStyledText,   "%a0", "%a1", "%d0", "%d1", "%d2", "%d3")
LVO_FN6(_cgfx_bevelbox,  c_DrawBevelBox,     "%a0", "%d0", "%d1", "%d2", "%d3", "%d4")
LVO_FN6(_cgfx_roundrect, c_DrawRoundedRect,  "%a0", "%d0", "%d1", "%d2", "%d3", "%d4")
LVO_FN3(_cgfx_getpx,     c_GetPixel,         "%a0", "%d0", "%d1")
LVO_FN4(_cgfx_setpx,     c_SetPixel,         "%a0", "%d0", "%d1", "%d2")
LVO_FN2(_cgfx_remapbr,   c_RemapBrush,       "%a0", "%a1")
LVO_FN2(_cgfx_brinfo,    c_GetBrushInfo,     "%a0", "%a1")
LVO_FN0(_cgfx_resetfx,   c_ResetEffects)
LVO_FN0(_cgfx_caps,      c_GetGfxCaps)

static const ULONG g_cgfx_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_cgfx_open_entry, (ULONG)_cgfx_close_entry, (ULONG)_cgfx_expunge_entry, (ULONG)_cgfx_extfunc_entry,
    (ULONG)_cgfx_loadbr,    /* -30  */
    (ULONG)_cgfx_freebr,    /* -36  */
    (ULONG)_cgfx_allocbm,   /* -42  */
    (ULONG)_cgfx_freebm,    /* -48  */
    (ULONG)_cgfx_drawbr,    /* -54  */
    (ULONG)_cgfx_scalebm,   /* -60  */
    (ULONG)_cgfx_loadpal,   /* -66  */
    (ULONG)_cgfx_fadepal,   /* -72  */
    (ULONG)_cgfx_cyclepal,  /* -78  */
    (ULONG)_cgfx_wiperect,  /* -84  */
    (ULONG)_cgfx_styledtxt, /* -90  */
    (ULONG)_cgfx_bevelbox,  /* -96  */
    (ULONG)_cgfx_roundrect, /* -102 */
    (ULONG)_cgfx_getpx,     /* -108 */
    (ULONG)_cgfx_setpx,     /* -114 */
    (ULONG)_cgfx_remapbr,   /* -120 */
    (ULONG)_cgfx_brinfo,    /* -126 */
    (ULONG)_cgfx_resetfx,   /* -132 */
    (ULONG)_cgfx_caps,      /* -138 */
    0xFFFFFFFFUL
};

AMINET_LIB_ROMTAG_EX(cgfx, "candogfx.library",
                     "candogfx 1.0 (28.12.2026) AmI x64 Clean-Room\r\n",
                     1, sizeof(struct CanDoGfxBase))
