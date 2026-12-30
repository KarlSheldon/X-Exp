/* Clean-room iff.library v23.2 (on-disk Amiga Hunk shared library).
 * Exact public iff_lib.fd ABI (19 LVOs: -30..-150 with mandatory 2-slot gap at -108/-114).
 * 0 B ROM cost — staged into SYS:Libs/iff.library.
 */
#include "aminet_lib_common.h"

#define IFFL_MAKE_ID(a,b,c,d) (((ULONG)(a)<<24)|((ULONG)(b)<<16)|((ULONG)(c)<<8)|(ULONG)(d))
#define ID_FORM IFFL_MAKE_ID('F','O','R','M')
#define ID_ILBM IFFL_MAKE_ID('I','L','B','M')
#define ID_BMHD IFFL_MAKE_ID('B','M','H','D')
#define ID_CMAP IFFL_MAKE_ID('C','M','A','P')
#define ID_CAMG IFFL_MAKE_ID('C','A','M','G')
#define ID_BODY IFFL_MAKE_ID('B','O','D','Y')

#define IFFL_MODE_READ  0UL
#define IFFL_MODE_WRITE 1UL
#define IFFL_COMPR_NONE     0x0000UL
#define IFFL_COMPR_BYTERUN1 0x0001UL

#define IFFL_ERROR_OPEN    16L
#define IFFL_ERROR_READ    17L
#define IFFL_ERROR_NOMEM   18L
#define IFFL_ERROR_NOTIFF  19L
#define IFFL_ERROR_WRITE   20L
#define IFFL_ERROR_NOILBM  24L
#define IFFL_ERROR_NOBMHD  25L
#define IFFL_ERROR_NOBODY  26L
#define IFFL_ERROR_BADCOMP 28L

struct IFFL_Chunk {
    LONG ckID;
    LONG ckSize;
};

struct IFFL_BMHD {
    UWORD w, h;
    WORD  x, y;
    UBYTE nPlanes;
    UBYTE masking;
    UBYTE compression;
    UBYTE pad1;
    UWORD transparentColor;
    UBYTE xAspect, yAspect;
    WORD  pageWidth, pageHeight;
};

struct iff_BitMap {
    UWORD BytesPerRow;
    UWORD Rows;
    UBYTE Flags;
    UBYTE Depth;
    UWORD pad;
    UBYTE *Planes[8];
};

typedef struct {
    ULONG mode;
    BPTR  fh;
    UBYTE *buf;
    ULONG  len;
    ULONG  cap;
    ULONG  chunk_stack[8];
    int    stack_sp;
} iff_han_t;

static struct Library *g_dos = NULL;
static LONG g_iff_err = 0;

struct Library *iffl_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 23;
    lib->lib_Revision = 2;
    g_dos = am_OpenLibrary("dos.library", 36);
    g_iff_err = 0;
    return lib;
}

LONG c_IFFL_CompressBlock(const UBYTE *src, UBYTE *dst, ULONG size, ULONG mode) {
    if (!src || !dst) return 0;
    if (mode == IFFL_COMPR_NONE) { memcpy(dst, src, size); return (LONG)size; }
    if (mode != IFFL_COMPR_BYTERUN1) { g_iff_err = IFFL_ERROR_BADCOMP; return 0; }
    ULONG sp = 0, dp = 0;
    while (sp < size) {
        ULONG run = 1;
        while (sp + run < size && run < 128 && src[sp + run] == src[sp]) run++;
        if (run >= 3) {
            dst[dp++] = (UBYTE)(BYTE)(1 - (LONG)run);
            dst[dp++] = src[sp];
            sp += run;
        } else {
            ULONG start = sp;
            ULONG lit = 0;
            while (sp < size && lit < 128) {
                if (sp + 2 < size && src[sp] == src[sp + 1] && src[sp] == src[sp + 2]) break;
                sp++; lit++;
            }
            if (!lit) { sp++; lit = 1; }
            dst[dp++] = (UBYTE)(lit - 1);
            memcpy(dst + dp, src + start, lit);
            dp += lit;
        }
    }
    return (LONG)dp;
}

LONG c_IFFL_DecompressBlock(const UBYTE *src, UBYTE *dst, ULONG size, ULONG mode) {
    if (!src || !dst) return 0;
    if (mode == IFFL_COMPR_NONE) { memcpy(dst, src, size); return (LONG)size; }
    if (mode != IFFL_COMPR_BYTERUN1) { g_iff_err = IFFL_ERROR_BADCOMP; return 0; }
    ULONG sp = 0, dp = 0;
    while (dp < size) {
        BYTE n = (BYTE)src[sp++];
        if (n >= 0) {
            ULONG cnt = (ULONG)n + 1;
            if (dp + cnt > size) cnt = size - dp;
            memcpy(dst + dp, src + sp, cnt);
            sp += (ULONG)n + 1;
            dp += cnt;
        } else if (n != -128) {
            ULONG cnt = (ULONG)(1 - (LONG)n);
            UBYTE v = src[sp++];
            if (dp + cnt > size) cnt = size - dp;
            for (ULONG i = 0; i < cnt; i++) dst[dp++] = v;
        }
    }
    return (LONG)sp;
}

APTR c_IFFL_OpenIFF(CONST_STRPTR fname, ULONG mode) {
    if (!fname) { g_iff_err = IFFL_ERROR_OPEN; return NULL; }
    if (!g_dos) g_dos = am_OpenLibrary("dos.library", 36);
    if (!g_dos) { g_iff_err = IFFL_ERROR_OPEN; return NULL; }
    iff_han_t *h = (iff_han_t *)am_AllocMem(sizeof(*h), MEMF_PUBLIC | MEMF_CLEAR);
    if (!h) { g_iff_err = IFFL_ERROR_NOMEM; return NULL; }
    h->mode = mode;
    if (mode == IFFL_MODE_WRITE) {
        h->fh = am_dos_Open(g_dos, fname, 1006);
        if (!h->fh) { am_FreeMem(h, sizeof(*h)); g_iff_err = IFFL_ERROR_OPEN; return NULL; }
        h->cap = 4096;
        h->buf = (UBYTE *)am_AllocMem(h->cap, MEMF_PUBLIC);
        if (!h->buf) { am_dos_Close(g_dos, h->fh); am_FreeMem(h, sizeof(*h)); g_iff_err = IFFL_ERROR_NOMEM; return NULL; }
        g_iff_err = 0;
        return h;
    }
    BPTR fh = am_dos_Open(g_dos, fname, 1005);
    if (!fh) { am_FreeMem(h, sizeof(*h)); g_iff_err = IFFL_ERROR_OPEN; return NULL; }
    am_dos_Seek(g_dos, fh, 0, 1);
    LONG fsz = am_dos_Seek(g_dos, fh, 0, -1);
    if (fsz < 12 || fsz > 2 * 1024 * 1024) {
        am_dos_Close(g_dos, fh); am_FreeMem(h, sizeof(*h)); g_iff_err = IFFL_ERROR_NOTIFF; return NULL;
    }
    h->buf = (UBYTE *)am_AllocMem((ULONG)fsz, MEMF_PUBLIC);
    if (!h->buf) { am_dos_Close(g_dos, fh); am_FreeMem(h, sizeof(*h)); g_iff_err = IFFL_ERROR_NOMEM; return NULL; }
    LONG got = am_dos_Read(g_dos, fh, h->buf, fsz);
    am_dos_Close(g_dos, fh);
    if (got < 12 || am_rd32be(h->buf) != ID_FORM) {
        am_FreeMem(h->buf, (ULONG)fsz); am_FreeMem(h, sizeof(*h)); g_iff_err = IFFL_ERROR_NOTIFF; return NULL;
    }
    h->len = (ULONG)got; h->cap = (ULONG)fsz;
    g_iff_err = 0;
    return h;
}

APTR c_IFFL_OldOpenIFF(CONST_STRPTR fname) { return c_IFFL_OpenIFF(fname, IFFL_MODE_READ); }
APTR c_IFFL_OldNewOpenIFF(CONST_STRPTR fname, ULONG memtype) { (void)memtype; return c_IFFL_OpenIFF(fname, IFFL_MODE_READ); }
APTR c_IFFL_OldPPOpenIFF(CONST_STRPTR fname, CONST_STRPTR pw) { (void)pw; return c_IFFL_OpenIFF(fname, IFFL_MODE_READ); }

void c_IFFL_CloseIFF(APTR handle) {
    if (!handle) return;
    iff_han_t *h = (iff_han_t *)handle;
    if (h->mode == IFFL_MODE_WRITE && h->fh && g_dos) {
        if (h->len) am_dos_Write(g_dos, h->fh, h->buf, (LONG)h->len);
        am_dos_Close(g_dos, h->fh);
    }
    if (h->buf && h->cap) am_FreeMem(h->buf, h->cap);
    am_FreeMem(h, sizeof(*h));
}

struct IFFL_Chunk *c_IFFL_FindChunk(APTR handle, ULONG id) {
    if (!handle) return NULL;
    iff_han_t *h = (iff_han_t *)handle;
    if (!h->buf || h->len < 12) return NULL;
    if (id == ID_FORM) return (struct IFFL_Chunk *)h->buf;
    ULONG pos = 12;
    while (pos + 8 <= h->len) {
        ULONG cid = am_rd32be(h->buf + pos);
        ULONG csz = am_rd32be(h->buf + pos + 4);
        if (cid == id) return (struct IFFL_Chunk *)(h->buf + pos);
        pos += 8 + ((csz + 1U) & ~1U);
    }
    return NULL;
}

struct IFFL_BMHD *c_IFFL_GetBMHD(APTR handle) {
    struct IFFL_Chunk *ck = c_IFFL_FindChunk(handle, ID_BMHD);
    return ck ? (struct IFFL_BMHD *)(ck + 1) : NULL;
}

LONG c_IFFL_GetColorTab(APTR handle, WORD *ctab) {
    if (!handle || !ctab) return 0;
    struct IFFL_Chunk *ck = c_IFFL_FindChunk(handle, ID_CMAP);
    if (!ck) return 0;
    const UBYTE *p = (const UBYTE *)(ck + 1);
    LONG count = ck->ckSize / 3;
    if (count > 256) count = 256;
    for (LONG i = 0; i < count; i++) {
        ctab[i] = (WORD)((((UWORD)p[i * 3] >> 4) << 8) | (((UWORD)p[i * 3 + 1] >> 4) << 4) | ((UWORD)p[i * 3 + 2] >> 4));
    }
    return count;
}

ULONG c_IFFL_GetViewModes(APTR handle) {
    struct IFFL_Chunk *ck = c_IFFL_FindChunk(handle, ID_CAMG);
    if (ck && ck->ckSize >= 4) return am_rd32be((const UBYTE *)(ck + 1));
    return 0;
}

BOOL c_IFFL_DecodePic(APTR handle, struct iff_BitMap *bm) {
    if (!handle || !bm) return FALSE;
    struct IFFL_BMHD *bmhd = c_IFFL_GetBMHD(handle);
    if (!bmhd) { g_iff_err = IFFL_ERROR_NOBMHD; return FALSE; }
    struct IFFL_Chunk *body = c_IFFL_FindChunk(handle, ID_BODY);
    if (!body) { g_iff_err = IFFL_ERROR_NOBODY; return FALSE; }
    const UBYTE *src = (const UBYTE *)(body + 1);
    ULONG bpr = (ULONG)((bmhd->w + 15U) / 16U) * 2U;
    ULONG planes = bmhd->nPlanes;
    if (planes > bm->Depth) planes = bm->Depth;
    if (planes > 8) planes = 8;
    UBYTE rowbuf[512];
    if (bpr > sizeof(rowbuf)) return FALSE;
    for (ULONG y = 0; y < bmhd->h && y < bm->Rows; y++) {
        for (ULONG p = 0; p < planes; p++) {
            if (bmhd->compression == 1) {
                LONG used = c_IFFL_DecompressBlock(src, rowbuf, bpr, IFFL_COMPR_BYTERUN1);
                src += used;
            } else {
                memcpy(rowbuf, src, bpr); src += bpr;
            }
            if (bm->Planes[p]) {
                ULONG cp = bpr < bm->BytesPerRow ? bpr : bm->BytesPerRow;
                memcpy(bm->Planes[p] + y * bm->BytesPerRow, rowbuf, cp);
            }
        }
    }
    return TRUE;
}

static BOOL iff_buf_ensure(iff_han_t *h, ULONG add) {
    if (h->len + add <= h->cap) return TRUE;
    ULONG ncap = h->cap ? h->cap * 2U : 4096U;
    while (ncap < h->len + add) ncap *= 2U;
    if (ncap > 2U * 1024U * 1024U) return FALSE;
    UBYTE *nb = (UBYTE *)am_AllocMem(ncap, MEMF_PUBLIC);
    if (!nb) return FALSE;
    if (h->buf && h->len) memcpy(nb, h->buf, h->len);
    if (h->buf && h->cap) am_FreeMem(h->buf, h->cap);
    h->buf = nb; h->cap = ncap;
    return TRUE;
}

BOOL c_IFFL_PushChunk(APTR handle, ULONG type, ULONG id) {
    if (!handle) return FALSE;
    iff_han_t *h = (iff_han_t *)handle;
    if (h->stack_sp >= 8) return FALSE;
    if (type == ID_FORM || id == ID_FORM) {
        if (!iff_buf_ensure(h, 12)) return FALSE;
        h->chunk_stack[h->stack_sp++] = h->len;
        am_wr32be(h->buf + h->len, ID_FORM);
        am_wr32be(h->buf + h->len + 4, 0);
        am_wr32be(h->buf + h->len + 8, type ? type : id);
        h->len += 12;
        return TRUE;
    }
    if (!iff_buf_ensure(h, 8)) return FALSE;
    h->chunk_stack[h->stack_sp++] = h->len;
    am_wr32be(h->buf + h->len, id);
    am_wr32be(h->buf + h->len + 4, 0);
    h->len += 8;
    return TRUE;
}

BOOL c_IFFL_WriteChunkBytes(APTR handle, const void *buf, LONG size) {
    if (!handle || !buf || size < 0) return FALSE;
    iff_han_t *h = (iff_han_t *)handle;
    if (!iff_buf_ensure(h, (ULONG)size)) return FALSE;
    memcpy(h->buf + h->len, buf, (ULONG)size);
    h->len += (ULONG)size;
    return TRUE;
}

BOOL c_IFFL_PopChunk(APTR handle) {
    if (!handle) return FALSE;
    iff_han_t *h = (iff_han_t *)handle;
    if (h->stack_sp <= 0) return FALSE;
    ULONG start = h->chunk_stack[--h->stack_sp];
    ULONG sz = h->len - start - 8;
    am_wr32be(h->buf + start + 4, sz);
    if (h->len & 1U) {
        if (!iff_buf_ensure(h, 1)) return FALSE;
        h->buf[h->len++] = 0;
    }
    return TRUE;
}

BOOL c_IFFL_SaveClip(CONST_STRPTR name, struct iff_BitMap *bm, WORD *ctab, ULONG crmd,
                     LONG x, LONG y, LONG w, LONG h) {
    (void)x; (void)y;
    if (!name || !bm) return FALSE;
    APTR iff = c_IFFL_OpenIFF(name, IFFL_MODE_WRITE);
    if (!iff) return FALSE;
    c_IFFL_PushChunk(iff, ID_ILBM, ID_FORM);
    struct IFFL_BMHD bmhd;
    memset(&bmhd, 0, sizeof(bmhd));
    bmhd.w = (UWORD)w; bmhd.h = (UWORD)h;
    bmhd.nPlanes = bm->Depth;
    bmhd.compression = crmd ? 1 : 0;
    bmhd.pageWidth = (WORD)w; bmhd.pageHeight = (WORD)h;
    c_IFFL_PushChunk(iff, ID_ILBM, ID_BMHD);
    c_IFFL_WriteChunkBytes(iff, &bmhd, sizeof(bmhd));
    c_IFFL_PopChunk(iff);
    if (ctab) {
        ULONG ncols = 1UL << (bm->Depth <= 8 ? bm->Depth : 8);
        c_IFFL_PushChunk(iff, ID_ILBM, ID_CMAP);
        for (ULONG i = 0; i < ncols; i++) {
            UWORD v = (UWORD)ctab[i];
            UBYTE rgb[3] = { (UBYTE)(((v >> 8) & 15) * 17), (UBYTE)(((v >> 4) & 15) * 17), (UBYTE)((v & 15) * 17) };
            c_IFFL_WriteChunkBytes(iff, rgb, 3);
        }
        c_IFFL_PopChunk(iff);
    }
    c_IFFL_PushChunk(iff, ID_ILBM, ID_BODY);
    ULONG bpr = (ULONG)((w + 15) / 16) * 2;
    UBYTE cbuf[640];
    for (LONG r = 0; r < h && r < bm->Rows; r++) {
        for (ULONG p = 0; p < bm->Depth && p < 8; p++) {
            if (!bm->Planes[p]) continue;
            const UBYTE *row = bm->Planes[p] + r * bm->BytesPerRow;
            if (bmhd.compression && bpr <= 480) {
                LONG cl = c_IFFL_CompressBlock(row, cbuf, bpr, IFFL_COMPR_BYTERUN1);
                c_IFFL_WriteChunkBytes(iff, cbuf, cl);
            } else {
                c_IFFL_WriteChunkBytes(iff, row, (LONG)bpr);
            }
        }
    }
    c_IFFL_PopChunk(iff);
    c_IFFL_PopChunk(iff);
    c_IFFL_CloseIFF(iff);
    return TRUE;
}

BOOL c_IFFL_SaveBitMap(CONST_STRPTR name, struct iff_BitMap *bm, WORD *ctab, ULONG crmd) {
    if (!bm) return FALSE;
    return c_IFFL_SaveClip(name, bm, ctab, crmd, 0, 0, bm->BytesPerRow * 8, bm->Rows);
}

LONG c_IFFL_IFFError(void) { return g_iff_err; }
BOOL c_IFFL_ModifyFrame(APTR mod, struct iff_BitMap *bm) {
    if (!mod || !bm || !bm->BytesPerRow || !bm->Rows) return FALSE;
    const UBYTE *base = (const UBYTE *)mod;
    ULONG bpr = (ULONG)bm->BytesPerRow;
    ULONG rows = (ULONG)bm->Rows;
    ULONG planes = (ULONG)bm->Depth;
    if (planes > 8) planes = 8;
    for (ULONG p = 0; p < planes; p++) {
        ULONG poff = am_rd32be(base + p * 4UL);
        if (!poff || !bm->Planes[p]) continue;
        const UBYTE *src = base + poff;
        UBYTE *dst_plane = bm->Planes[p];
        for (ULONG col = 0; col < bpr; col++) {
            UBYTE op_cnt = *src++;
            ULONG y = 0;
            UBYTE *dst = dst_plane + col;
            for (UBYTE k = 0; k < op_cnt; k++) {
                UBYTE op = *src++;
                if (op & 0x80U) {
                    ULONG cnt = (ULONG)(op & 0x7FU);
                    for (ULONG i = 0; i < cnt; i++) {
                        UBYTE b = *src++;
                        if (y < rows) {
                            *dst = b;
                            dst += bpr;
                            y++;
                        }
                    }
                } else if (op == 0U) {
                    ULONG cnt = (ULONG)(*src++);
                    UBYTE val = *src++;
                    for (ULONG i = 0; i < cnt; i++) {
                        if (y < rows) {
                            *dst = val;
                            dst += bpr;
                            y++;
                        }
                    }
                } else {
                    ULONG skip = (ULONG)op;
                    y += skip;
                    dst += skip * bpr;
                }
            }
        }
    }
    return TRUE;
}
ULONG c_iffl_resv(void) { return 0; }

AMINET_LIB_BASE_STUBS(iffl, iffl_init)
LVO_FN1(lvo_iff_oldopen,  c_IFFL_OldOpenIFF,      "%a0")
LVO_FN1(lvo_iff_close,    c_IFFL_CloseIFF,        "%a1")
LVO_FN2(lvo_iff_find,     c_IFFL_FindChunk,       "%a1", "%d0")
LVO_FN1(lvo_iff_bmhd,     c_IFFL_GetBMHD,         "%a1")
LVO_FN2(lvo_iff_ctab,     c_IFFL_GetColorTab,     "%a1", "%a0")
LVO_FN2(lvo_iff_dec,      c_IFFL_DecodePic,       "%a1", "%a0")
LVO_FN4(lvo_iff_savebm,   c_IFFL_SaveBitMap,      "%a0", "%a1", "%a2", "%d0")
LVO_FN8(lvo_iff_saveclip, c_IFFL_SaveClip,        "%a0", "%a1", "%a2", "%d0", "%d1", "%d2", "%d3", "%d4")
LVO_FN0(lvo_iff_err,      c_IFFL_IFFError)
LVO_FN1(lvo_iff_vmode,    c_IFFL_GetViewModes,    "%a1")
LVO_FN2(lvo_iff_oldnew,   c_IFFL_OldNewOpenIFF,   "%a0", "%d0")
LVO_FN2(lvo_iff_modfr,    c_IFFL_ModifyFrame,     "%a1", "%a0")
LVO_FN2(lvo_iff_oldpp,    c_IFFL_OldPPOpenIFF,    "%a0", "%a1")
LVO_FN0(lvo_iff_resv,     c_iffl_resv)
LVO_FN2(lvo_iff_open,     c_IFFL_OpenIFF,         "%a0", "%d0")
LVO_FN3(lvo_iff_push,     c_IFFL_PushChunk,       "%a0", "%d0", "%d1")
LVO_FN1(lvo_iff_pop,      c_IFFL_PopChunk,        "%a0")
LVO_FN3(lvo_iff_wbytes,   c_IFFL_WriteChunkBytes, "%a0", "%a1", "%d0")
LVO_FN4(lvo_iff_comp,     c_IFFL_CompressBlock,   "%a0", "%a1", "%d0", "%d1")
LVO_FN4(lvo_iff_decomp,   c_IFFL_DecompressBlock, "%a0", "%a1", "%d0", "%d1")

static const APTR g_iffl_functable[] = {
    (APTR)_iffl_open_entry,
    (APTR)_iffl_close_entry,
    (APTR)_iffl_expunge_entry,
    (APTR)_iffl_extfunc_entry,
    (APTR)lvo_iff_oldopen,  /* -30 */
    (APTR)lvo_iff_close,    /* -36 */
    (APTR)lvo_iff_find,     /* -42 */
    (APTR)lvo_iff_bmhd,     /* -48 */
    (APTR)lvo_iff_ctab,     /* -54 */
    (APTR)lvo_iff_dec,      /* -60 */
    (APTR)lvo_iff_savebm,   /* -66 */
    (APTR)lvo_iff_saveclip, /* -72 */
    (APTR)lvo_iff_err,      /* -78 */
    (APTR)lvo_iff_vmode,    /* -84 */
    (APTR)lvo_iff_oldnew,   /* -90 */
    (APTR)lvo_iff_modfr,    /* -96 */
    (APTR)lvo_iff_oldpp,    /* -102 */
    (APTR)lvo_iff_resv,     /* -108 gap */
    (APTR)lvo_iff_resv,     /* -114 gap */
    (APTR)lvo_iff_open,     /* -120 */
    (APTR)lvo_iff_push,     /* -126 */
    (APTR)lvo_iff_pop,      /* -132 */
    (APTR)lvo_iff_wbytes,   /* -138 */
    (APTR)lvo_iff_comp,     /* -144 */
    (APTR)lvo_iff_decomp,   /* -150 */
    (APTR)-1
};

AMINET_LIB_ROMTAG(iffl, "iff.library", "iff 23.2 (Clean-Room)", 23)
