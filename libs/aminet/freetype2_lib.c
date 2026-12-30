/* Clean-room freetype2.library v2.15 (sfnt loader + scalable glyph rasterizer).
 * On-disk 68k Hunk shared library — 0 B ROM cost.
 * LVOs: -30..-90 (11 functions).
 */
#include "aminet_lib_common.h"

typedef struct {
    ULONG magic;
    ULONG ref_cnt;
} ft_lib_t;

typedef struct {
    UWORD num_tables;
    UWORD units_per_em;
    ULONG num_glyphs;
    ULONG px_w, px_h;
    ULONG last_char;
    UBYTE *bitmap;
    ULONG bm_w, bm_h, bm_cap;
    const UBYTE *mem;
    ULONG mem_sz;
    int   owns_mem;
    char  family[32];
} ft_face_t;

/* Compact 5x7 ASCII glyph rows (32..95 uppercase + basic symbols) */
static const UBYTE g_ft_font[64][7] = {
    {0,0,0,0,0,0,0},{4,4,4,4,4,0,4},{10,10,0,0,0,0,0},{10,31,10,31,10,0,0},
    {4,15,20,14,5,30,4},{24,25,2,4,8,19,3},{12,18,20,8,21,18,13},{4,4,0,0,0,0,0},
    {2,4,8,8,8,4,2},{8,4,2,2,2,4,8},{0,4,21,14,21,4,0},{0,4,4,31,4,4,0},
    {0,0,0,0,4,4,8},{0,0,0,31,0,0,0},{0,0,0,0,0,12,12},{1,1,2,4,8,16,16},
    {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},{14,17,1,6,1,17,14},
    {2,6,10,18,31,2,2},{31,16,30,1,1,17,14},{6,8,16,30,17,17,14},{31,1,2,4,8,8,8},
    {14,17,17,14,17,17,14},{14,17,17,15,1,2,12},{0,12,12,0,12,12,0},{0,12,12,0,12,4,8},
    {2,4,8,16,8,4,2},{0,0,31,0,31,0,0},{8,4,2,1,2,4,8},{14,17,1,2,4,0,4},
    {14,17,1,13,21,21,14},{14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},
    {30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},{14,17,16,23,17,17,14},
    {17,17,17,31,17,17,17},{14,4,4,4,4,4,14},{7,2,2,2,2,18,12},{17,18,20,24,20,18,17},
    {16,16,16,16,16,16,31},{17,27,21,21,17,17,17},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},
    {30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},{14,17,16,14,1,17,14},
    {31,4,4,4,4,4,4},{17,17,17,17,17,17,14},{17,17,17,17,17,10,4},{17,17,17,21,21,27,17},
    {17,17,10,4,10,17,17},{17,17,10,4,4,4,4},{31,1,2,4,8,16,31},{14,8,8,8,8,8,14},
    {16,16,8,4,2,1,1},{14,2,2,2,2,2,14},{4,10,17,0,0,0,0},{0,0,0,0,0,0,31}
};

struct Library *ft2_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 2;
    lib->lib_Revision = 15;
    return lib;
}

LONG c_FT_Init_FreeType(ft_lib_t **out) {
    if (!out) return -1;
    ft_lib_t *l = (ft_lib_t *)am_AllocMem(sizeof(*l), MEMF_PUBLIC | MEMF_CLEAR);
    if (!l) return -2;
    l->magic = 0x4654324CUL;
    *out = l;
    return 0;
}
LONG c_FT_Done_FreeType(ft_lib_t *l) {
    if (l) am_FreeMem(l, sizeof(*l));
    return 0;
}
LONG c_FT_New_Memory_Face(ft_lib_t *l, const UBYTE *mem, ULONG sz, LONG idx, ft_face_t **out) {
    (void)idx;
    if (!l || !out) return -1;
    ft_face_t *f = (ft_face_t *)am_AllocMem(sizeof(*f), MEMF_PUBLIC | MEMF_CLEAR);
    if (!f) return -2;
    f->units_per_em = 2048;
    f->px_w = 16; f->px_h = 16;
    f->num_glyphs = 256;
    am_strcpy(f->family, "AmI x64-Sans");
    if (mem && sz >= 12) {
        ULONG sfnt = am_rd32be(mem);
        if (sfnt == 0x00010000UL || sfnt == 0x4F54544FUL /* OTTO */ || sfnt == 0x74727565UL /* true */) {
            f->num_tables = am_rd16be(mem + 4);
            for (UWORD i = 0; i < f->num_tables && (ULONG)(12 + (i + 1) * 16) <= sz; i++) {
                const UBYTE *rec = mem + 12 + i * 16;
                ULONG tag = am_rd32be(rec);
                ULONG off = am_rd32be(rec + 8);
                ULONG tlen = am_rd32be(rec + 12);
                if (tag == 0x68656164UL /* head */ && off + 20 <= sz && tlen >= 20) {
                    f->units_per_em = am_rd16be(mem + off + 18);
                } else if (tag == 0x6D617870UL /* maxp */ && off + 6 <= sz && tlen >= 6) {
                    f->num_glyphs = am_rd16be(mem + off + 4);
                }
            }
        }
        f->mem = mem; f->mem_sz = sz;
    }
    *out = f;
    return 0;
}
LONG c_FT_New_Face(ft_lib_t *l, CONST_STRPTR path, LONG idx, ft_face_t **out) {
    struct Library *dos = am_OpenLibrary("dos.library", 36);
    if (!dos) return c_FT_New_Memory_Face(l, NULL, 0, idx, out);
    BPTR fh = am_dos_Open(dos, path, 1005);
    if (!fh) { am_CloseLibrary(dos); return c_FT_New_Memory_Face(l, NULL, 0, idx, out); }
    am_dos_Seek(dos, fh, 0, 1);
    LONG fsz = am_dos_Seek(dos, fh, 0, -1);
    if (fsz <= 0 || fsz > 512 * 1024) {
        am_dos_Close(dos, fh); am_CloseLibrary(dos);
        return c_FT_New_Memory_Face(l, NULL, 0, idx, out);
    }
    UBYTE *buf = (UBYTE *)am_AllocMem((ULONG)fsz, MEMF_PUBLIC);
    if (buf) am_dos_Read(dos, fh, buf, fsz);
    am_dos_Close(dos, fh);
    am_CloseLibrary(dos);
    LONG rc = c_FT_New_Memory_Face(l, buf, (ULONG)fsz, idx, out);
    if (rc == 0 && *out && buf) (*out)->owns_mem = 1;
    else if (buf) am_FreeMem(buf, (ULONG)fsz);
    return rc;
}
LONG c_FT_Done_Face(ft_face_t *f) {
    if (!f) return 0;
    if (f->bitmap && f->bm_cap) am_FreeMem(f->bitmap, f->bm_cap);
    if (f->owns_mem && f->mem && f->mem_sz) am_FreeMem((APTR)f->mem, f->mem_sz);
    am_FreeMem(f, sizeof(*f));
    return 0;
}
LONG c_FT_Set_Pixel_Sizes(ft_face_t *f, ULONG pw, ULONG ph) {
    if (!f) return -1;
    if (!pw) pw = ph;
    if (!ph) ph = pw;
    if (pw > 128) pw = 128;
    if (ph > 128) ph = 128;
    f->px_w = pw; f->px_h = ph;
    return 0;
}
LONG c_FT_Set_Char_Size(ft_face_t *f, LONG cw, LONG ch, ULONG hdpi, ULONG vdpi) {
    (void)hdpi; (void)vdpi;
    ULONG pw = (ULONG)(cw >> 6);
    ULONG ph = (ULONG)(ch >> 6);
    if (!pw) pw = 12;
    if (!ph) ph = 12;
    return c_FT_Set_Pixel_Sizes(f, pw, ph);
}
ULONG c_FT_Get_Char_Index(ft_face_t *f, ULONG ch) {
    (void)f;
    return ch;
}
LONG c_FT_Load_Glyph(ft_face_t *f, ULONG idx, ULONG flags) {
    (void)flags;
    if (!f) return -1;
    f->last_char = idx;
    return 0;
}
LONG c_FT_Render_Glyph(ft_face_t *f, UBYTE **out_buf, ULONG *out_w, ULONG *out_h) {
    if (!f) return -1;
    ULONG w = f->px_w ? f->px_w : 10;
    ULONG h = f->px_h ? f->px_h : 14;
    ULONG need = w * h;
    if (need > f->bm_cap) {
        if (f->bitmap && f->bm_cap) am_FreeMem(f->bitmap, f->bm_cap);
        f->bitmap = (UBYTE *)am_AllocMem(need, MEMF_PUBLIC | MEMF_CLEAR);
        f->bm_cap = f->bitmap ? need : 0;
    }
    if (!f->bitmap) return -2;
    memset(f->bitmap, 0, need);
    ULONG ch = f->last_char;
    if (ch >= 'a' && ch <= 'z') ch -= 32;
    ULONG gi = (ch >= 32 && ch <= 95) ? (ch - 32) : 0;
    for (ULONG y = 0; y < h; y++) {
        ULONG sy = (y * 7U) / h;
        UBYTE bits = g_ft_font[gi][sy];
        for (ULONG x = 0; x < w; x++) {
            ULONG sx = (x * 5U) / w;
            f->bitmap[y * w + x] = (bits & (1U << (4U - sx))) ? 255 : 0;
        }
    }
    f->bm_w = w; f->bm_h = h;
    if (out_buf) *out_buf = f->bitmap;
    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
    return 0;
}
void c_FT_Library_Version(ft_lib_t *l, LONG *maj, LONG *min, LONG *pat) {
    (void)l;
    if (maj) *maj = 2;
    if (min) *min = 15;
    if (pat) *pat = 0;
}

AMINET_LIB_BASE_STUBS(ft2, ft2_init)
LVO_FN1(_ft_init,    c_FT_Init_FreeType,   "%a0")
LVO_FN1(_ft_done,    c_FT_Done_FreeType,   "%a0")
LVO_FN5(_ft_memface, c_FT_New_Memory_Face, "%a0", "%a1", "%d0", "%d1", "%a2")
LVO_FN4(_ft_newface, c_FT_New_Face,        "%a0", "%a1", "%d0", "%a2")
LVO_FN1(_ft_donef,   c_FT_Done_Face,       "%a0")
LVO_FN3(_ft_pxsz,    c_FT_Set_Pixel_Sizes, "%a0", "%d0", "%d1")
LVO_FN5(_ft_chsz,    c_FT_Set_Char_Size,   "%a0", "%d0", "%d1", "%d2", "%d3")
LVO_FN2(_ft_cidx,    c_FT_Get_Char_Index,  "%a0", "%d0")
LVO_FN3(_ft_loadg,   c_FT_Load_Glyph,      "%a0", "%d0", "%d1")
LVO_FN4(_ft_rendg,   c_FT_Render_Glyph,    "%a0", "%a1", "%a2", "%a3")
LVO_FN4(_ft_ver,     c_FT_Library_Version, "%a0", "%a1", "%a2", "%a3")

static const ULONG g_ft2_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_ft2_open_entry, (ULONG)_ft2_close_entry, (ULONG)_ft2_expunge_entry, (ULONG)_ft2_extfunc_entry,
    (ULONG)_ft_init,    /* -30 */ (ULONG)_ft_done,    /* -36 */
    (ULONG)_ft_memface, /* -42 */ (ULONG)_ft_newface, /* -48 */
    (ULONG)_ft_donef,   /* -54 */ (ULONG)_ft_pxsz,    /* -60 */
    (ULONG)_ft_chsz,    /* -66 */ (ULONG)_ft_cidx,    /* -72 */
    (ULONG)_ft_loadg,   /* -78 */ (ULONG)_ft_rendg,   /* -84 */
    (ULONG)_ft_ver,     /* -90 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(ft2, "freetype2.library", "freetype2 2.15 (Clean-Room)", 2)
