/* Clean-room newicon.library v40.1 (on-disk Amiga Hunk shared library).
 * Exact public newicon_lib.fd ABI (9 LVOs: -30..-78, -48..-60 private).
 * 0 B ROM cost — staged into SYS:Libs/newicon.library.
 */
#include "aminet_lib_common.h"

struct ni_NewIconBase {
    struct Library nib_Lib;
    APTR nib_SegList;
    LONG nib_Precision;
    LONG nib_Flags;
    LONG nib_DPMode;
    LONG nib_FOMode;
    LONG nib_Reserved;
};

struct ni_ChunkyImage {
    UWORD  Width;
    UWORD  Height;
    UWORD  NumColors;
    UWORD  Flags;
    UBYTE *Palette;
    UBYTE *ChunkyData;
};

struct ni_NewDiskObject {
    APTR ndo_StdObject;
    struct ni_ChunkyImage *ndo_NormalImage;
    struct ni_ChunkyImage *ndo_SelectedImage;
};

struct ni_Image {
    WORD   LeftEdge;
    WORD   TopEdge;
    WORD   Width;
    WORD   Height;
    WORD   Depth;
    UWORD *ImageData;
    UBYTE  PlanePick;
    UBYTE  PlaneOnOff;
    struct ni_Image *NextImage;
};

static struct Library *g_icon = NULL;

struct Library *ni_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    struct ni_NewIconBase *nb = (struct ni_NewIconBase *)lib;
    nb->nib_Lib.lib_Version = 40;
    nb->nib_Lib.lib_Revision = 1;
    nb->nib_SegList = seg;
    nb->nib_Precision = 0;
    nb->nib_Flags = (1L << 17) | (1L << 18); /* LIBRTG | LIBDIT */
    nb->nib_DPMode = 0;
    nb->nib_FOMode = 0;
    g_icon = am_OpenLibrary("icon.library", 36);
    return lib;
}

static struct ni_ChunkyImage *ni_make_default_chunky(ULONG def_type) {
    struct ni_ChunkyImage *ci = (struct ni_ChunkyImage *)am_AllocMem(sizeof(*ci), MEMF_PUBLIC | MEMF_CLEAR);
    if (!ci) return NULL;
    ci->Width = 16; ci->Height = 16; ci->NumColors = 4; ci->Flags = 1;
    ci->Palette = (UBYTE *)am_AllocMem(4 * 3, MEMF_PUBLIC | MEMF_CLEAR);
    ci->ChunkyData = (UBYTE *)am_AllocMem(16 * 16, MEMF_PUBLIC | MEMF_CLEAR);
    if (!ci->Palette || !ci->ChunkyData) {
        if (ci->Palette) am_FreeMem(ci->Palette, 12);
        if (ci->ChunkyData) am_FreeMem(ci->ChunkyData, 256);
        am_FreeMem(ci, sizeof(*ci));
        return NULL;
    }
    ci->Palette[3] = 0x55; ci->Palette[4] = 0x88; ci->Palette[5] = 0xCC;
    ci->Palette[6] = 0xEE; ci->Palette[7] = 0xEE; ci->Palette[8] = 0xEE;
    ci->Palette[9] = 0x22; ci->Palette[10] = 0x33; ci->Palette[11] = 0x44;
    for (int y = 2; y < 14; y++) {
        for (int x = 2; x < 14; x++) {
            UBYTE c = (x == 2 || y == 2 || x == 13 || y == 13) ? 3 : ((def_type == 3) ? 1 : 2);
            ci->ChunkyData[y * 16 + x] = c;
        }
    }
    return ci;
}

static void ni_free_chunky(struct ni_ChunkyImage *ci) {
    if (!ci) return;
    if (ci->Palette && ci->NumColors) am_FreeMem(ci->Palette, (ULONG)ci->NumColors * 3U);
    if (ci->ChunkyData && ci->Width && ci->Height) am_FreeMem(ci->ChunkyData, (ULONG)ci->Width * (ULONG)ci->Height);
    am_FreeMem(ci, sizeof(*ci));
}

struct ni_NewDiskObject *c_GetNewDiskObject(CONST_STRPTR name) {
    if (!g_icon) g_icon = am_OpenLibrary("icon.library", 36);
    if (!g_icon || !name) return NULL;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)name;
    APTR dobj = (APTR)(uintptr_t)__amiga_lvo_call(g_icon, -78 /* GetDiskObject */, &r);
    if (!dobj) return NULL;
    struct ni_NewDiskObject *ndo = (struct ni_NewDiskObject *)am_AllocMem(sizeof(*ndo), MEMF_PUBLIC | MEMF_CLEAR);
    if (!ndo) {
        memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)dobj;
        (void)__amiga_lvo_call(g_icon, -90 /* FreeDiskObject */, &r);
        return NULL;
    }
    ndo->ndo_StdObject = dobj;
    return ndo;
}

BOOL c_PutNewDiskObject(CONST_STRPTR name, struct ni_NewDiskObject *ndo) {
    if (!g_icon) g_icon = am_OpenLibrary("icon.library", 36);
    if (!g_icon || !name || !ndo || !ndo->ndo_StdObject) return FALSE;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)name;
    r.a[1] = (ULONG)(uintptr_t)ndo->ndo_StdObject;
    return (BOOL)__amiga_lvo_call(g_icon, -84 /* PutDiskObject */, &r);
}

void c_FreeNewDiskObject(struct ni_NewDiskObject *ndo) {
    if (!ndo) return;
    if (ndo->ndo_StdObject && g_icon) {
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)ndo->ndo_StdObject;
        (void)__amiga_lvo_call(g_icon, -90 /* FreeDiskObject */, &r);
    }
    ni_free_chunky(ndo->ndo_NormalImage);
    ni_free_chunky(ndo->ndo_SelectedImage);
    am_FreeMem(ndo, sizeof(*ndo));
}

struct ni_Image *c_RemapChunkyImage(struct ni_ChunkyImage *ci, APTR screen) {
    (void)screen;
    if (!ci || !ci->Width || !ci->Height) return NULL;
    UWORD bpr = (UWORD)(((ci->Width + 15U) / 16U) * 2U);
    ULONG psz = (ULONG)bpr * (ULONG)ci->Height * 2UL;
    struct ni_Image *img = (struct ni_Image *)am_AllocMem(sizeof(*img), MEMF_PUBLIC | MEMF_CLEAR);
    UWORD *data = (UWORD *)am_AllocMem(psz, MEMF_PUBLIC | MEMF_CLEAR);
    if (!img || !data) {
        if (img) am_FreeMem(img, sizeof(*img));
        if (data) am_FreeMem(data, psz);
        return NULL;
    }
    UBYTE *planes = (UBYTE *)data;
    ULONG plane_bytes = (ULONG)bpr * (ULONG)ci->Height;
    if (ci->ChunkyData) {
        for (UWORD y = 0; y < ci->Height; y++) {
            for (UWORD x = 0; x < ci->Width; x++) {
                UBYTE px = ci->ChunkyData[y * ci->Width + x];
                if (px & 1U) planes[y * bpr + (x >> 3)] |= (UBYTE)(0x80U >> (x & 7));
                if (px & 2U) planes[plane_bytes + y * bpr + (x >> 3)] |= (UBYTE)(0x80U >> (x & 7));
            }
        }
    }
    img->Width = (WORD)ci->Width;
    img->Height = (WORD)ci->Height;
    img->Depth = 2;
    img->ImageData = data;
    img->PlanePick = 0x03;
    return img;
}

void c_FreeRemappedImage(struct ni_Image *img, APTR screen) {
    (void)screen;
    if (!img) return;
    if (img->ImageData) {
        ULONG bpr = (ULONG)(((img->Width + 15) / 16) * 2);
        ULONG psz = bpr * (ULONG)img->Height * (ULONG)(img->Depth ? img->Depth : 1);
        am_FreeMem(img->ImageData, psz);
    }
    am_FreeMem(img, sizeof(*img));
}

struct ni_NewDiskObject *c_GetDefNewDiskObject(ULONG def_type) {
    if (!g_icon) g_icon = am_OpenLibrary("icon.library", 36);
    struct ni_NewDiskObject *ndo = (struct ni_NewDiskObject *)am_AllocMem(sizeof(*ndo), MEMF_PUBLIC | MEMF_CLEAR);
    if (!ndo) return NULL;
    if (g_icon) {
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.d[0] = def_type;
        ndo->ndo_StdObject = (APTR)(uintptr_t)__amiga_lvo_call(g_icon, -120 /* GetDefDiskObject */, &r);
    }
    ndo->ndo_NormalImage = ni_make_default_chunky(def_type);
    return ndo;
}

ULONG c_ni_priv(APTR p) { (void)p; return 0; }

AMINET_LIB_BASE_STUBS(ni, ni_init)
LVO_FN1(lvo_ni_get,    c_GetNewDiskObject,    "%a0")
LVO_FN2(lvo_ni_put,    c_PutNewDiskObject,    "%a0", "%a1")
LVO_FN1(lvo_ni_free,   c_FreeNewDiskObject,   "%a0")
LVO_FN1(lvo_ni_priv,   c_ni_priv,             "%a0")
LVO_FN2(lvo_ni_remap,  c_RemapChunkyImage,    "%a0", "%a1")
LVO_FN2(lvo_ni_fremap, c_FreeRemappedImage,   "%a0", "%a1")
LVO_FN1(lvo_ni_getdef, c_GetDefNewDiskObject, "%d0")

static const APTR g_ni_functable[] = {
    (APTR)_ni_open_entry,
    (APTR)_ni_close_entry,
    (APTR)_ni_expunge_entry,
    (APTR)_ni_extfunc_entry,
    (APTR)lvo_ni_get,    /* -30 */
    (APTR)lvo_ni_put,    /* -36 */
    (APTR)lvo_ni_free,   /* -42 */
    (APTR)lvo_ni_priv,   /* -48 private1 */
    (APTR)lvo_ni_priv,   /* -54 private2 */
    (APTR)lvo_ni_priv,   /* -60 private3 */
    (APTR)lvo_ni_remap,  /* -66 */
    (APTR)lvo_ni_fremap, /* -72 */
    (APTR)lvo_ni_getdef, /* -78 */
    (APTR)-1
};

AMINET_LIB_ROMTAG_EX(ni, "newicon.library", "newicon 40.1 (Clean-Room)", 40, sizeof(struct ni_NewIconBase))
