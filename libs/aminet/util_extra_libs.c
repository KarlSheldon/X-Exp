/* Clean-room Utility & Toolkit Libraries (0 B ROM cost, on-disk Hunk .library):
 *   -DUTIL_MUITOOLKIT -> muitoolkit.library v2.1
 *   -DUTIL_CONFIGIO   -> configio.library v1.11
 *   -DUTIL_CONTAINERS -> containers.library v1.0
 *   -DUTIL_MINIGL     -> minigl.library v2.5
 */
#include "aminet_lib_common.h"

#if defined(UTIL_MUITOOLKIT)
static struct Library *g_mui = NULL;
struct Library *mtk_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 2; lib->lib_Revision = 1;
    g_mui = am_OpenLibrary("muimaster.library", 19);
    return lib;
}
static APTR mtk_make(CONST_STRPTR cls, ULONG tag1, ULONG val1) {
    if (!g_mui) g_mui = am_OpenLibrary("muimaster.library", 19);
    if (!g_mui) return NULL;
    struct TagItem t[2] = { { tag1, val1 }, { TAG_DONE, 0 } };
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)cls; r.a[1] = (ULONG)(uintptr_t)t;
    return (APTR)(uintptr_t)__amiga_lvo_call(g_mui, -30 /* MUI_NewObjectA */, &r);
}
APTR c_MTK_MakeLabel(CONST_STRPTR s) { return mtk_make("Text.mui", 0x80421F7CU /* MUIA_Text_Contents */, (ULONG)(uintptr_t)s); }
APTR c_MTK_MakeButton(CONST_STRPTR s) { return mtk_make("Text.mui", 0x80421F7CU, (ULONG)(uintptr_t)s); }
APTR c_MTK_MakeString(CONST_STRPTR s) { return mtk_make("String.mui", 0x80428CDCU /* MUIA_String_Contents */, (ULONG)(uintptr_t)s); }
APTR c_MTK_MakeCycle(APTR entries) { return mtk_make("Cycle.mui", 0x80429629U /* MUIA_Cycle_Entries */, (ULONG)(uintptr_t)entries); }
APTR c_MTK_MakeCheckmark(ULONG sel) { return mtk_make("Image.mui", 0x8042654BU /* MUIA_Selected */, sel); }
ULONG c_MTK_Version(void) { return (2U << 16) | 1U; }

AMINET_LIB_BASE_STUBS(mtk, mtk_init)
LVO_FN1(_mtk_lbl, c_MTK_MakeLabel,     "%a0")
LVO_FN1(_mtk_btn, c_MTK_MakeButton,    "%a0")
LVO_FN1(_mtk_str, c_MTK_MakeString,    "%a0")
LVO_FN1(_mtk_cyc, c_MTK_MakeCycle,     "%a0")
LVO_FN1(_mtk_chk, c_MTK_MakeCheckmark, "%d0")
LVO_FN0(_mtk_ver, c_MTK_Version)
static const ULONG g_mtk_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_mtk_open_entry, (ULONG)_mtk_close_entry, (ULONG)_mtk_expunge_entry, (ULONG)_mtk_extfunc_entry,
    (ULONG)_mtk_lbl, /* -30 */ (ULONG)_mtk_btn, /* -36 */ (ULONG)_mtk_str, /* -42 */
    (ULONG)_mtk_cyc, /* -48 */ (ULONG)_mtk_chk, /* -54 */ (ULONG)_mtk_ver, /* -60 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(mtk, "muitoolkit.library", "muitoolkit 2.1 (Clean-Room)", 2)

#elif defined(UTIL_CONFIGIO)
#define CFG_MAX 64
typedef struct { char key[32]; char val[96]; int used; } cfg_kv_t;
typedef struct { char path[96]; cfg_kv_t kv[CFG_MAX]; } cfg_t;

struct Library *cfg_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 1; lib->lib_Revision = 11; return lib;
}
cfg_t *c_CFG_Open(CONST_STRPTR path) {
    cfg_t *c = (cfg_t *)am_AllocMem(sizeof(*c), MEMF_PUBLIC | MEMF_CLEAR);
    if (!c) return NULL;
    if (path) am_strncpy(c->path, path, sizeof(c->path));
    return c;
}
void c_CFG_Close(cfg_t *c) { if (c) am_FreeMem(c, sizeof(*c)); }
LONG c_CFG_SetString(cfg_t *c, CONST_STRPTR key, CONST_STRPTR val) {
    if (!c || !key) return -1;
    int free_i = -1;
    for (int i = 0; i < CFG_MAX; i++) {
        if (c->kv[i].used && am_stricmp(c->kv[i].key, key) == 0) {
            am_strncpy(c->kv[i].val, val ? val : "", 96);
            return 0;
        }
        if (!c->kv[i].used && free_i < 0) free_i = i;
    }
    if (free_i < 0) return -2;
    c->kv[free_i].used = 1;
    am_strncpy(c->kv[free_i].key, key, 32);
    am_strncpy(c->kv[free_i].val, val ? val : "", 96);
    return 0;
}
CONST_STRPTR c_CFG_GetString(cfg_t *c, CONST_STRPTR key, CONST_STRPTR def) {
    if (!c || !key) return def ? def : "";
    for (int i = 0; i < CFG_MAX; i++) {
        if (c->kv[i].used && am_stricmp(c->kv[i].key, key) == 0) return c->kv[i].val;
    }
    return def ? def : "";
}
LONG c_CFG_SetInt(cfg_t *c, CONST_STRPTR key, LONG val) {
    char buf[24]; int p = 0;
    if (val < 0) { buf[p++] = '-'; val = -val; }
    am_ultoa((ULONG)val, buf + p, 10);
    return c_CFG_SetString(c, key, buf);
}
LONG c_CFG_GetInt(cfg_t *c, CONST_STRPTR key, LONG def) {
    CONST_STRPTR s = c_CFG_GetString(c, key, NULL);
    return (s && s[0]) ? am_atoi(s) : def;
}
LONG c_CFG_DeleteKey(cfg_t *c, CONST_STRPTR key) {
    if (!c || !key) return -1;
    for (int i = 0; i < CFG_MAX; i++) {
        if (c->kv[i].used && am_stricmp(c->kv[i].key, key) == 0) { c->kv[i].used = 0; return 0; }
    }
    return -1;
}
ULONG c_CFG_CountKeys(cfg_t *c) {
    if (!c) return 0;
    ULONG n = 0; for (int i = 0; i < CFG_MAX; i++) if (c->kv[i].used) n++;
    return n;
}
LONG c_CFG_Save(cfg_t *c, CONST_STRPTR path) {
    if (!c) return -1;
    CONST_STRPTR fn = (path && path[0]) ? path : c->path;
    if (!fn || !fn[0]) return -1;
    struct Library *dos = am_OpenLibrary("dos.library", 36);
    if (!dos) return -1;
    BPTR fh = am_dos_Open(dos, fn, 1006);
    if (!fh) { am_CloseLibrary(dos); return -1; }
    for (int i = 0; i < CFG_MAX; i++) {
        if (!c->kv[i].used) continue;
        am_dos_Write(dos, fh, c->kv[i].key, (LONG)am_strlen(c->kv[i].key));
        am_dos_Write(dos, fh, "=", 1);
        am_dos_Write(dos, fh, c->kv[i].val, (LONG)am_strlen(c->kv[i].val));
        am_dos_Write(dos, fh, "\n", 1);
    }
    am_dos_Close(dos, fh);
    am_CloseLibrary(dos);
    return 0;
}

AMINET_LIB_BASE_STUBS(cfg, cfg_init)
LVO_FN1(_cfg_open, c_CFG_Open,      "%a0")
LVO_FN1(_cfg_cls,  c_CFG_Close,     "%a0")
LVO_FN2(_cfg_save, c_CFG_Save,      "%a0", "%a1")
LVO_FN3(_cfg_gstr, c_CFG_GetString, "%a0", "%a1", "%a2")
LVO_FN3(_cfg_sstr, c_CFG_SetString, "%a0", "%a1", "%a2")
LVO_FN3(_cfg_gint, c_CFG_GetInt,    "%a0", "%a1", "%d0")
LVO_FN3(_cfg_sint, c_CFG_SetInt,    "%a0", "%a1", "%d0")
LVO_FN2(_cfg_del,  c_CFG_DeleteKey, "%a0", "%a1")
LVO_FN1(_cfg_cnt,  c_CFG_CountKeys, "%a0")
static const ULONG g_cfg_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_cfg_open_entry, (ULONG)_cfg_close_entry, (ULONG)_cfg_expunge_entry, (ULONG)_cfg_extfunc_entry,
    (ULONG)_cfg_open, /* -30 */ (ULONG)_cfg_cls, /* -36 */ (ULONG)_cfg_save, /* -42 */
    (ULONG)_cfg_gstr, /* -48 */ (ULONG)_cfg_sstr, /* -54 */ (ULONG)_cfg_gint, /* -60 */
    (ULONG)_cfg_sint, /* -66 */ (ULONG)_cfg_del, /* -72 */ (ULONG)_cfg_cnt, /* -78 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(cfg, "configio.library", "configio 1.11 (Clean-Room)", 1)

#elif defined(UTIL_CONTAINERS)
typedef struct { ULONG *items; ULONG len, cap; } cnt_arr_t;
#define MAP_MAX 64
typedef struct { char key[32]; ULONG val; int used; } cnt_me_t;
typedef struct { cnt_me_t e[MAP_MAX]; ULONG count; } cnt_map_t;

struct Library *cnt_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 1; lib->lib_Revision = 0; return lib;
}
cnt_arr_t *c_CNT_ArrayCreate(ULONG cap) {
    if (cap < 8) cap = 8;
    cnt_arr_t *a = (cnt_arr_t *)am_AllocMem(sizeof(*a), MEMF_PUBLIC | MEMF_CLEAR);
    if (!a) return NULL;
    a->items = (ULONG *)am_AllocMem(cap * 4U, MEMF_PUBLIC | MEMF_CLEAR);
    if (!a->items) { am_FreeMem(a, sizeof(*a)); return NULL; }
    a->cap = cap;
    return a;
}
void c_CNT_ArrayFree(cnt_arr_t *a) {
    if (!a) return;
    if (a->items && a->cap) am_FreeMem(a->items, a->cap * 4U);
    am_FreeMem(a, sizeof(*a));
}
LONG c_CNT_ArrayPush(cnt_arr_t *a, ULONG val) {
    if (!a) return -1;
    if (a->len >= a->cap) {
        ULONG ncap = a->cap * 2U;
        ULONG *nb = (ULONG *)am_AllocMem(ncap * 4U, MEMF_PUBLIC);
        if (!nb) return -2;
        memcpy(nb, a->items, a->len * 4U);
        am_FreeMem(a->items, a->cap * 4U);
        a->items = nb; a->cap = ncap;
    }
    a->items[a->len++] = val;
    return 0;
}
ULONG c_CNT_ArrayGet(cnt_arr_t *a, ULONG idx) { return (a && idx < a->len) ? a->items[idx] : 0; }
LONG c_CNT_ArraySet(cnt_arr_t *a, ULONG idx, ULONG val) {
    if (!a || idx >= a->len) return -1;
    a->items[idx] = val; return 0;
}
ULONG c_CNT_ArrayLen(cnt_arr_t *a) { return a ? a->len : 0; }
void c_CNT_ArraySort(cnt_arr_t *a) {
    if (!a || a->len < 2) return;
    for (ULONG i = 0; i < a->len; i++) {
        for (ULONG j = i + 1; j < a->len; j++) {
            if (a->items[j] < a->items[i]) {
                ULONG t = a->items[i]; a->items[i] = a->items[j]; a->items[j] = t;
            }
        }
    }
}
cnt_map_t *c_CNT_MapCreate(void) { return (cnt_map_t *)am_AllocMem(sizeof(cnt_map_t), MEMF_PUBLIC | MEMF_CLEAR); }
void c_CNT_MapFree(cnt_map_t *m) { if (m) am_FreeMem(m, sizeof(cnt_map_t)); }
LONG c_CNT_MapPut(cnt_map_t *m, CONST_STRPTR key, ULONG val) {
    if (!m || !key) return -1;
    int free_i = -1;
    for (int i = 0; i < MAP_MAX; i++) {
        if (m->e[i].used && am_strcmp(m->e[i].key, key) == 0) { m->e[i].val = val; return 0; }
        if (!m->e[i].used && free_i < 0) free_i = i;
    }
    if (free_i < 0) return -2;
    m->e[free_i].used = 1;
    am_strncpy(m->e[free_i].key, key, 32);
    m->e[free_i].val = val;
    m->count++;
    return 0;
}
ULONG c_CNT_MapGet(cnt_map_t *m, CONST_STRPTR key) {
    if (!m || !key) return 0;
    for (int i = 0; i < MAP_MAX; i++) {
        if (m->e[i].used && am_strcmp(m->e[i].key, key) == 0) return m->e[i].val;
    }
    return 0;
}
LONG c_CNT_MapRemove(cnt_map_t *m, CONST_STRPTR key) {
    if (!m || !key) return -1;
    for (int i = 0; i < MAP_MAX; i++) {
        if (m->e[i].used && am_strcmp(m->e[i].key, key) == 0) { m->e[i].used = 0; m->count--; return 0; }
    }
    return -1;
}
ULONG c_CNT_MapCount(cnt_map_t *m) { return m ? m->count : 0; }

AMINET_LIB_BASE_STUBS(cnt, cnt_init)
LVO_FN1(_cnt_ac,  c_CNT_ArrayCreate, "%d0")
LVO_FN1(_cnt_af,  c_CNT_ArrayFree,   "%a0")
LVO_FN2(_cnt_ap,  c_CNT_ArrayPush,   "%a0", "%d0")
LVO_FN2(_cnt_ag,  c_CNT_ArrayGet,    "%a0", "%d0")
LVO_FN3(_cnt_as,  c_CNT_ArraySet,    "%a0", "%d0", "%d1")
LVO_FN1(_cnt_al,  c_CNT_ArrayLen,    "%a0")
LVO_FN1(_cnt_aso, c_CNT_ArraySort,   "%a0")
LVO_FN0(_cnt_mc,  c_CNT_MapCreate)
LVO_FN1(_cnt_mf,  c_CNT_MapFree,     "%a0")
LVO_FN3(_cnt_mp,  c_CNT_MapPut,      "%a0", "%a1", "%d0")
LVO_FN2(_cnt_mg,  c_CNT_MapGet,      "%a0", "%a1")
LVO_FN2(_cnt_mr,  c_CNT_MapRemove,   "%a0", "%a1")
LVO_FN1(_cnt_mcn, c_CNT_MapCount,    "%a0")
static const ULONG g_cnt_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_cnt_open_entry, (ULONG)_cnt_close_entry, (ULONG)_cnt_expunge_entry, (ULONG)_cnt_extfunc_entry,
    (ULONG)_cnt_ac, /* -30 */ (ULONG)_cnt_af, /* -36 */ (ULONG)_cnt_ap, /* -42 */
    (ULONG)_cnt_ag, /* -48 */ (ULONG)_cnt_as, /* -54 */ (ULONG)_cnt_al, /* -60 */
    (ULONG)_cnt_aso, /* -66 */ (ULONG)_cnt_mc, /* -72 */ (ULONG)_cnt_mf, /* -78 */
    (ULONG)_cnt_mp, /* -84 */ (ULONG)_cnt_mg, /* -90 */ (ULONG)_cnt_mr, /* -96 */
    (ULONG)_cnt_mcn, /* -102 */ 0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(cnt, "containers.library", "containers 1.0 (Clean-Room)", 1)

#elif defined(UTIL_MINIGL)
typedef struct {
    ULONG w, h;
    ULONG color;
    ULONG prim_mode;
    ULONG verts;
    ULONG clear_mask;
    ULONG flush_cnt;
} mgl_ctx_t;
static mgl_ctx_t *g_mgl_cur = NULL;
static struct Library *g_agl = NULL;

struct Library *mgl_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 2; lib->lib_Revision = 5;
    g_agl = am_OpenLibrary("agl.library", 0);
    return lib;
}
mgl_ctx_t *c_MGL_CreateContext(ULONG w, ULONG h) {
    mgl_ctx_t *c = (mgl_ctx_t *)am_AllocMem(sizeof(*c), MEMF_PUBLIC | MEMF_CLEAR);
    if (!c) return NULL;
    c->w = w ? w : 320; c->h = h ? h : 240; c->color = 0xFFFFFFFFUL;
    return c;
}
void c_MGL_DestroyContext(mgl_ctx_t *c) { if (g_mgl_cur == c) g_mgl_cur = NULL; if (c) am_FreeMem(c, sizeof(*c)); }
void c_MGL_MakeCurrent(mgl_ctx_t *c) { g_mgl_cur = c; }
void c_MGL_Clear(ULONG mask) {
    if (g_mgl_cur) g_mgl_cur->clear_mask = mask;
}
void c_MGL_Begin(ULONG mode) { if (g_mgl_cur) { g_mgl_cur->prim_mode = mode; g_mgl_cur->verts = 0; } }
void c_MGL_End(void) { if (g_mgl_cur) g_mgl_cur->prim_mode = 0; }
void c_MGL_Vertex3f(LONG x, LONG y, LONG z) { (void)x; (void)y; (void)z; if (g_mgl_cur) g_mgl_cur->verts++; }
void c_MGL_Color3f(ULONG r, ULONG g, ULONG b) {
    if (g_mgl_cur) g_mgl_cur->color = 0xFF000000UL | ((r & 0xFFU) << 16) | ((g & 0xFFU) << 8) | (b & 0xFFU);
}
void c_MGL_Flush(void) {
    if (g_mgl_cur) g_mgl_cur->flush_cnt++;
}
CONST_STRPTR c_MGL_GetString(ULONG name) {
    if (name == 0x1F00) return "AmI x64 MiniGL";
    if (name == 0x1F01) return g_agl ? "MiniGL 2.5 (agl.library)" : "MiniGL 2.5 (SW)";
    return "2.5";
}

AMINET_LIB_BASE_STUBS(mgl, mgl_init)
LVO_FN2(_mgl_cre,  c_MGL_CreateContext,  "%d0", "%d1")
LVO_FN1(_mgl_dest, c_MGL_DestroyContext, "%a0")
LVO_FN1(_mgl_cur,  c_MGL_MakeCurrent,    "%a0")
LVO_FN1(_mgl_clr,  c_MGL_Clear,          "%d0")
LVO_FN1(_mgl_beg,  c_MGL_Begin,          "%d0")
LVO_FN0(_mgl_end,  c_MGL_End)
LVO_FN3(_mgl_vtx,  c_MGL_Vertex3f,       "%d0", "%d1", "%d2")
LVO_FN3(_mgl_col,  c_MGL_Color3f,        "%d0", "%d1", "%d2")
LVO_FN0(_mgl_fls,  c_MGL_Flush)
LVO_FN1(_mgl_str,  c_MGL_GetString,      "%d0")
static const ULONG g_mgl_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_mgl_open_entry, (ULONG)_mgl_close_entry, (ULONG)_mgl_expunge_entry, (ULONG)_mgl_extfunc_entry,
    (ULONG)_mgl_cre, /* -30 */ (ULONG)_mgl_dest, /* -36 */ (ULONG)_mgl_cur, /* -42 */
    (ULONG)_mgl_clr, /* -48 */ (ULONG)_mgl_beg, /* -54 */ (ULONG)_mgl_end, /* -60 */
    (ULONG)_mgl_vtx, /* -66 */ (ULONG)_mgl_col, /* -72 */ (ULONG)_mgl_fls, /* -78 */
    (ULONG)_mgl_str, /* -84 */ 0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(mgl, "minigl.library", "minigl 2.5 (Clean-Room)", 2)
#endif
