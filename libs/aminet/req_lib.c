/* Clean-room req.library v2.8 (classic requester toolkit).
 * On-disk 68k Hunk shared library — 0 B ROM cost.
 * LVOs: -30..-114 (15 functions).
 */
#include "aminet_lib_common.h"

static struct Library *g_int = NULL;
static struct Library *g_gfx = NULL;
static struct Library *g_asl = NULL;
static WORD g_req_x = 120, g_req_y = 80;
static WORD g_req_w = 320, g_req_h = 120;

struct Library *req_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 2;
    lib->lib_Revision = 8;
    g_int = am_OpenLibrary("intuition.library", 36);
    g_gfx = am_OpenLibrary("graphics.library", 36);
    return lib;
}

void c_REQ_Center(APTR win, WORD w, WORD h) {
    (void)win;
    g_req_w = w; g_req_h = h;
    g_req_x = (WORD)((640 - w) / 2);
    g_req_y = (WORD)((480 - h) / 2);
}
void c_REQ_SetSize(WORD w, WORD h) { g_req_w = w; g_req_h = h; }
void c_REQ_SetLocation(WORD x, WORD y) { g_req_x = x; g_req_y = y; }
void c_REQ_ReadLocation(WORD *x, WORD *y) { if (x) *x = g_req_x; if (y) *y = g_req_y; }

LONG c_REQ_Format(STRPTR dst, CONST_STRPTR fmt, const ULONG *args) {
    if (!dst || !fmt) return 0;
    LONG o = 0, ai = 0;
    while (*fmt && o < 510) {
        if (*fmt != '%') { dst[o++] = *fmt++; continue; }
        fmt++;
        if (*fmt == '%') { dst[o++] = '%'; fmt++; continue; }
        if (*fmt == 'l') fmt++;
        char sp = *fmt ? *fmt++ : '\0';
        char tmp[32]; const char *s = tmp;
        if (sp == 's') { s = args ? (const char *)(uintptr_t)args[ai++] : ""; if (!s) s = ""; }
        else if (sp == 'd' || sp == 'i') {
            LONG v = (LONG)(args ? args[ai++] : 0);
            int p = 0; if (v < 0) { tmp[p++] = '-'; v = -v; }
            am_ultoa((ULONG)v, tmp + p, 10);
        } else if (sp == 'u') am_ultoa(args ? args[ai++] : 0, tmp, 10);
        else if (sp == 'x' || sp == 'X') am_ultoa(args ? args[ai++] : 0, tmp, 16);
        else if (sp == 'c') { tmp[0] = (char)(args ? args[ai++] : 0); tmp[1] = '\0'; }
        else { tmp[0] = sp; tmp[1] = '\0'; }
        while (*s && o < 510) dst[o++] = *s++;
    }
    dst[o] = '\0';
    return o;
}

LONG c_REQ_TextRequest(APTR tr) {
    if (!tr || !g_int) return 0;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = 0; r.a[1] = (ULONG)(uintptr_t)tr; r.a[2] = 0; r.a[3] = 0;
    return (LONG)__amiga_lvo_call(g_int, -588 /* EasyRequestArgs */, &r);
}
LONG c_REQ_GetLong(APTR gs) { return gs ? 1 : 0; }
ULONG c_REQ_RawKeyToAscii(ULONG rawkey, ULONG qual) {
    static const char map[64] = {
        '`','1','2','3','4','5','6','7','8','9','0','-','=','\\',0,'0',
        'q','w','e','r','t','y','u','i','o','p','[',']',0,'1','2','3',
        'a','s','d','f','g','h','j','k','l',';','\'',0,0,'4','5','6',
        0,'z','x','c','v','b','n','m',',','.','/',0,'.','7','8','9'
    };
    if (rawkey == 0x40) return ' ';
    if (rawkey == 0x41) return 8;
    if (rawkey == 0x44) return '\r';
    if (rawkey == 0x45) return 27;
    if (rawkey >= 64) return 0;
    char c = map[rawkey];
    if ((qual & 0x03U) && c >= 'a' && c <= 'z') c = (char)(c - 32);
    return (ULONG)(unsigned char)c;
}
LONG c_REQ_NewGetString(APTR gs) { return gs ? 1 : 0; }
BOOL c_REQ_FileRequester(APTR fr) {
    if (!fr) return FALSE;
    if (!g_asl) g_asl = am_OpenLibrary("asl.library", 36);
    return g_asl ? TRUE : FALSE;
}
LONG c_REQ_ColorRequester(LONG init_col) { return init_col & 0xFF; }
void c_REQ_DrawBox(APTR rp, LONG x, LONG y, LONG w, LONG h, LONG hi_pen, LONG lo_pen) {
    if (!g_gfx || !rp || w <= 0 || h <= 0) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)hi_pen;
    (void)__amiga_lvo_call(g_gfx, -342 /* SetAPen */, &r);
    memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)x; r.d[1] = (ULONG)(y + h - 1);
    (void)__amiga_lvo_call(g_gfx, -240 /* Move */, &r);
    memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)x; r.d[1] = (ULONG)y;
    (void)__amiga_lvo_call(g_gfx, -246 /* Draw */, &r);
    memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)(x + w - 1); r.d[1] = (ULONG)y;
    (void)__amiga_lvo_call(g_gfx, -246 /* Draw */, &r);
    memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)lo_pen;
    (void)__amiga_lvo_call(g_gfx, -342 /* SetAPen */, &r);
    memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)(x + w - 1); r.d[1] = (ULONG)(y + h - 1);
    (void)__amiga_lvo_call(g_gfx, -246 /* Draw */, &r);
    memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)x; r.d[1] = (ULONG)(y + h - 1);
    (void)__amiga_lvo_call(g_gfx, -246 /* Draw */, &r);
}
LONG c_REQ_SimpleRequest(CONST_STRPTR text, CONST_STRPTR title) {
    if (!g_int || !text) return 0;
    struct { ULONG es_StructSize, es_Flags; CONST_STRPTR es_Title, es_TextFormat, es_GadgetFormat; } es;
    es.es_StructSize = sizeof(es); es.es_Flags = 0;
    es.es_Title = title ? title : "Request";
    es.es_TextFormat = text;
    es.es_GadgetFormat = "OK";
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = 0; r.a[1] = (ULONG)(uintptr_t)&es; r.a[2] = 0; r.a[3] = 0;
    return (LONG)__amiga_lvo_call(g_int, -588, &r);
}
LONG c_REQ_TwoGadRequest(CONST_STRPTR text, CONST_STRPTR pos, CONST_STRPTR neg) {
    if (!g_int || !text) return 0;
    char gfmt[96];
    const char *p = pos ? pos : "OK";
    const char *n = neg ? neg : "Cancel";
    int k = 0;
    while (*p && k < 44) gfmt[k++] = *p++;
    gfmt[k++] = '|';
    while (*n && k < 94) gfmt[k++] = *n++;
    gfmt[k] = '\0';
    struct { ULONG es_StructSize, es_Flags; CONST_STRPTR es_Title, es_TextFormat, es_GadgetFormat; } es;
    es.es_StructSize = sizeof(es); es.es_Flags = 0;
    es.es_Title = "Confirm";
    es.es_TextFormat = text;
    es.es_GadgetFormat = gfmt;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = 0; r.a[1] = (ULONG)(uintptr_t)&es; r.a[2] = 0; r.a[3] = 0;
    return (LONG)__amiga_lvo_call(g_int, -588, &r);
}
ULONG c_REQ_GetFontHeightAndWidth(APTR rp, UWORD *w_out, UWORD *h_out) {
    UWORD fw = 8, fh = 8;
    if (rp) {
        UWORD *tf = *(UWORD **)((UBYTE *)rp + 52); /* rp->Font */
        if (tf) { fh = tf[10] ? tf[10] : 8; fw = tf[12] ? tf[12] : 8; }
    }
    if (w_out) *w_out = fw;
    if (h_out) *h_out = fh;
    return ((ULONG)fh << 16) | (ULONG)fw;
}

AMINET_LIB_BASE_STUBS(req, req_init)
LVO_FN3(_req_center, c_REQ_Center,              "%a0", "%d0", "%d1")
LVO_FN2(_req_setsz,  c_REQ_SetSize,             "%d0", "%d1")
LVO_FN2(_req_setloc, c_REQ_SetLocation,         "%d0", "%d1")
LVO_FN2(_req_rdloc,  c_REQ_ReadLocation,        "%a0", "%a1")
LVO_FN3(_req_fmt,    c_REQ_Format,              "%a0", "%a1", "%a2")
LVO_FN1(_req_txt,    c_REQ_TextRequest,         "%a0")
LVO_FN1(_req_glong,  c_REQ_GetLong,             "%a0")
LVO_FN2(_req_rkey,   c_REQ_RawKeyToAscii,       "%d0", "%d1")
LVO_FN1(_req_gstr,   c_REQ_NewGetString,        "%a0")
LVO_FN1(_req_freq,   c_REQ_FileRequester,       "%a0")
LVO_FN1(_req_col,    c_REQ_ColorRequester,      "%d0")
LVO_FN7(_req_box,    c_REQ_DrawBox,             "%a0", "%d0", "%d1", "%d2", "%d3", "%d4", "%d5")
LVO_FN2(_req_simp,   c_REQ_SimpleRequest,       "%a0", "%a1")
LVO_FN3(_req_twog,   c_REQ_TwoGadRequest,       "%a0", "%a1", "%a2")
LVO_FN3(_req_fhw,    c_REQ_GetFontHeightAndWidth,"%a0", "%a1", "%a2")

static const ULONG g_req_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_req_open_entry, (ULONG)_req_close_entry, (ULONG)_req_expunge_entry, (ULONG)_req_extfunc_entry,
    (ULONG)_req_center, /* -30 */ (ULONG)_req_setsz,  /* -36 */
    (ULONG)_req_setloc, /* -42 */ (ULONG)_req_rdloc,  /* -48 */
    (ULONG)_req_fmt,    /* -54 */ (ULONG)_req_txt,    /* -60 */
    (ULONG)_req_glong,  /* -66 */ (ULONG)_req_rkey,   /* -72 */
    (ULONG)_req_gstr,   /* -78 */ (ULONG)_req_freq,   /* -84 */
    (ULONG)_req_col,    /* -90 */ (ULONG)_req_box,    /* -96 */
    (ULONG)_req_simp,   /* -102 */ (ULONG)_req_twog,  /* -108 */
    (ULONG)_req_fhw,    /* -114 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(req, "req.library", "req 2.8 (Clean-Room)", 2)
