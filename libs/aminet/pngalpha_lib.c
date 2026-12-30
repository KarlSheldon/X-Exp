/* Clean-room pngalpha.library v2.1 (PNG alpha extraction & Porter-Duff compositing).
 * On-disk 68k Hunk shared library — 0 B ROM cost.
 * LVOs: -30..-54 (5 functions).
 */
#include "zlib_core.h"

static struct Library *g_png = NULL;

struct Library *pnga_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 2;
    lib->lib_Revision = 1;
    return lib;
}

APTR c_PNGAlpha_DecodeMemory(const UBYTE *src, ULONG slen, ULONG *out_w, ULONG *out_h) {
    if (!g_png) g_png = am_OpenLibrary("png.library", 0);
    if (!g_png || !src || slen < 33) return NULL;
    ULONG w = 0, h = 0, bdct = 0;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)src; r.d[0] = slen;
    r.a[1] = (ULONG)(uintptr_t)&w; r.a[2] = (ULONG)(uintptr_t)&h; r.a[3] = (ULONG)(uintptr_t)&bdct;
    if ((LONG)__amiga_lvo_call(g_png, -72 /* png_get_IHDR */, &r) != 0 || !w || !h) return NULL;
    ULONG sz = w * h * 4U;
    ULONG *buf = (ULONG *)am_AllocMem(sz + 4, MEMF_PUBLIC | MEMF_CLEAR);
    if (!buf) return NULL;
    buf[0] = sz + 4;
    memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)src; r.d[0] = slen;
    r.a[1] = (ULONG)(uintptr_t)(buf + 1); r.d[1] = sz;
    r.a[2] = (ULONG)(uintptr_t)&w; r.a[3] = (ULONG)(uintptr_t)&h;
    if ((LONG)__amiga_lvo_call(g_png, -60 /* png_decode_memory */, &r) != 0) {
        am_FreeMem(buf, sz + 4);
        return NULL;
    }
    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
    return buf + 1;
}

/* Porter-Duff SrcOver: src RGBA8 over dst RGBA8 */
void c_PNGAlpha_CompositeRGBA(const UBYTE *src, UBYTE *dst, ULONG npix) {
    if (!src || !dst) return;
    for (ULONG i = 0; i < npix; i++) {
        ULONG sa = src[i * 4 + 3];
        ULONG inv = 255U - sa;
        dst[i * 4 + 0] = (UBYTE)((src[i * 4 + 0] * sa + dst[i * 4 + 0] * inv + 127U) / 255U);
        dst[i * 4 + 1] = (UBYTE)((src[i * 4 + 1] * sa + dst[i * 4 + 1] * inv + 127U) / 255U);
        dst[i * 4 + 2] = (UBYTE)((src[i * 4 + 2] * sa + dst[i * 4 + 2] * inv + 127U) / 255U);
        dst[i * 4 + 3] = (UBYTE)(sa + (dst[i * 4 + 3] * inv + 127U) / 255U);
    }
}

void c_PNGAlpha_ExtractAlpha(const UBYTE *rgba, UBYTE *alpha_out, ULONG npix) {
    if (!rgba || !alpha_out) return;
    for (ULONG i = 0; i < npix; i++) alpha_out[i] = rgba[i * 4 + 3];
}

void c_PNGAlpha_Free(APTR buf) {
    if (!buf) return;
    ULONG *p = ((ULONG *)buf) - 1;
    if (p[0] >= 4) am_FreeMem(p, p[0]);
}

ULONG c_PNGAlpha_GetVersion(void) { return (2U << 16) | 1U; }

AMINET_LIB_BASE_STUBS(pnga, pnga_init)
LVO_FN4(_pa_dec,  c_PNGAlpha_DecodeMemory,  "%a0", "%d0", "%a1", "%a2")
LVO_FN3(_pa_comp, c_PNGAlpha_CompositeRGBA, "%a0", "%a1", "%d0")
LVO_FN3(_pa_ext,  c_PNGAlpha_ExtractAlpha,  "%a0", "%a1", "%d0")
LVO_FN1(_pa_free, c_PNGAlpha_Free,          "%a0")
LVO_FN0(_pa_ver,  c_PNGAlpha_GetVersion)

static const ULONG g_pnga_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_pnga_open_entry, (ULONG)_pnga_close_entry, (ULONG)_pnga_expunge_entry, (ULONG)_pnga_extfunc_entry,
    (ULONG)_pa_dec,  /* -30 */
    (ULONG)_pa_comp, /* -36 */
    (ULONG)_pa_ext,  /* -42 */
    (ULONG)_pa_free, /* -48 */
    (ULONG)_pa_ver,  /* -54 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(pnga, "pngalpha.library", "pngalpha 2.1 (Clean-Room)", 2)
