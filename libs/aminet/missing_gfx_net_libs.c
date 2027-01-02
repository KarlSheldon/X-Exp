/* Clean-room graphics, desktop, user/group, and network Amiga libraries (0 B ROM cost).
 * Compiled with one of:
 *   -DMV_LIB       -> mysticview.library
 *   -DCGXSYS_LIB   -> cgxsystem.library
 *   -DCGXVID_LIB   -> cgxvideo.library
 *   -DDOPUS_LIB    -> dopus.library
 *   -DACCOUNTS_LIB -> accounts.library
 *   -DSERVICES_LIB -> services.library
 *   -DIXNET_LIB    -> ixnet.library
 */
#include "aminet_lib_common.h"

#if defined(MV_LIB)
typedef struct {
    ULONG magic;
    APTR  win;
    APTR  pic;
    ULONG width, height, zoom, rot;
    ULONG flags;
} mv_ctx_t;

struct Library *mv_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 5; lib->lib_Revision = 0;
    return lib;
}
APTR c_MV_CreateA(APTR win, const struct TagItem *tags) {
    mv_ctx_t *m = (mv_ctx_t *)am_AllocMem(sizeof(*m), MEMF_PUBLIC | MEMF_CLEAR);
    if (!m) return NULL;
    m->magic = 0x4D564957UL;
    m->win = win;
    m->zoom = 100U;
    m->flags = am_tag_get(tags, TAG_USER + 1U, 0);
    return m;
}
void c_MV_Delete(mv_ctx_t *m) {
    if (m && m->magic == 0x4D564957UL) am_FreeMem(m, sizeof(*m));
}
LONG c_MV_SetAttrsA(mv_ctx_t *m, const struct TagItem *tags) {
    if (!m || !tags) return 0;
    LONG cnt = 0;
    for (const struct TagItem *t = tags; t->ti_Tag != TAG_DONE && cnt < 32; t++) {
        if (t->ti_Tag == TAG_USER + 2U) { m->pic = (APTR)(uintptr_t)t->ti_Data; cnt++; }
        else if (t->ti_Tag == TAG_USER + 3U) { m->zoom = t->ti_Data; cnt++; }
        else if (t->ti_Tag == TAG_USER + 4U) { m->rot = t->ti_Data; cnt++; }
    }
    return cnt;
}
LONG c_MV_GetAttrsA(mv_ctx_t *m, const struct TagItem *tags) {
    if (!m || !tags) return 0;
    LONG cnt = 0;
    for (const struct TagItem *t = tags; t->ti_Tag != TAG_DONE && cnt < 32; t++) {
        if (!t->ti_Data) continue;
        ULONG *out = (ULONG *)(uintptr_t)t->ti_Data;
        if (t->ti_Tag == TAG_USER + 2U) { *out = (ULONG)(uintptr_t)m->pic; cnt++; }
        else if (t->ti_Tag == TAG_USER + 3U) { *out = m->zoom; cnt++; }
        else if (t->ti_Tag == TAG_USER + 4U) { *out = m->rot; cnt++; }
    }
    return cnt;
}
BOOL c_MV_DrawOn(mv_ctx_t *m) { return (m && m->win) ? TRUE : FALSE; }
void c_MV_DrawOff(mv_ctx_t *m) { (void)m; }
BOOL c_MV_Refresh(mv_ctx_t *m) { return m ? TRUE : FALSE; }

AMINET_LIB_BASE_STUBS(mv, mv_init)
LVO_FN2(_mv_cre,  c_MV_CreateA,   "%a0", "%a1")
LVO_FN1(_mv_del,  c_MV_Delete,    "%a0")
LVO_FN2(_mv_seta, c_MV_SetAttrsA, "%a0", "%a1")
LVO_FN2(_mv_geta, c_MV_GetAttrsA, "%a0", "%a1")
LVO_FN1(_mv_on,   c_MV_DrawOn,    "%a0")
LVO_FN1(_mv_off,  c_MV_DrawOff,   "%a0")
LVO_FN1(_mv_ref,  c_MV_Refresh,   "%a0")
static const ULONG g_mv_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_mv_open_entry, (ULONG)_mv_close_entry, (ULONG)_mv_expunge_entry, (ULONG)_mv_extfunc_entry,
    (ULONG)_mv_cre, /* -30 */ (ULONG)_mv_del, /* -36 */ (ULONG)_mv_seta, /* -42 */
    (ULONG)_mv_geta, /* -48 */ (ULONG)_mv_on, /* -54 */ (ULONG)_mv_off, /* -60 */
    (ULONG)_mv_ref, /* -66 */ 0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(mv, "mysticview.library", "mysticview 5.0 (Clean-Room)", 5)

#elif defined(CGXSYS_LIB)
static struct Library *g_cgx = NULL;
struct Library *cgxsys_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 42; lib->lib_Revision = 0;
    g_cgx = am_OpenLibrary("cybergraphics.library", 40);
    return lib;
}
ULONG c_CGXS_IsCyberModeID(ULONG id) {
    if (!g_cgx) return 0;
    am_regs_t r; memset(&r, 0, sizeof(r)); r.d[0] = id;
    return __amiga_lvo_call(g_cgx, -54 /* IsCyberModeID */, &r);
}
ULONG c_CGXS_BestCModeIDTagList(const struct TagItem *tags) {
    if (!g_cgx) return 0xFFFFFFFFUL;
    am_regs_t r; memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)tags;
    return __amiga_lvo_call(g_cgx, -60 /* BestCModeIDTagList */, &r);
}
ULONG c_CGXS_GetCyberMapAttr(APTR bm, ULONG attr) {
    if (!g_cgx) return 0;
    am_regs_t r; memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)bm; r.d[0] = attr;
    return __amiga_lvo_call(g_cgx, -96 /* GetCyberMapAttr */, &r);
}
ULONG c_CGXS_GetCyberIDAttr(ULONG attr, ULONG id) {
    if (!g_cgx) return 0;
    am_regs_t r; memset(&r, 0, sizeof(r)); r.d[0] = attr; r.d[1] = id;
    return __amiga_lvo_call(g_cgx, -102 /* GetCyberIDAttr */, &r);
}
ULONG c_CGXS_AllocCModeListTagList(const struct TagItem *tags) {
    if (!g_cgx) return 0;
    am_regs_t r; memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)tags;
    return __amiga_lvo_call(g_cgx, -72 /* AllocCModeListTagList */, &r);
}
void c_CGXS_FreeCModeList(APTR list) {
    if (!g_cgx || !list) return;
    am_regs_t r; memset(&r, 0, sizeof(r)); r.a[0] = (ULONG)(uintptr_t)list;
    (void)__amiga_lvo_call(g_cgx, -78 /* FreeCModeList */, &r);
}

AMINET_LIB_BASE_STUBS(cgxsys, cgxsys_init)
LVO_FN1(_cxs_is,   c_CGXS_IsCyberModeID,        "%d0")
LVO_FN1(_cxs_best, c_CGXS_BestCModeIDTagList,   "%a0")
LVO_FN2(_cxs_map,  c_CGXS_GetCyberMapAttr,      "%a0", "%d0")
LVO_FN2(_cxs_id,   c_CGXS_GetCyberIDAttr,       "%d0", "%d1")
LVO_FN1(_cxs_al,   c_CGXS_AllocCModeListTagList,"%a0")
LVO_FN1(_cxs_fr,   c_CGXS_FreeCModeList,        "%a0")
static const ULONG g_cgxsys_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_cgxsys_open_entry, (ULONG)_cgxsys_close_entry, (ULONG)_cgxsys_expunge_entry, (ULONG)_cgxsys_extfunc_entry,
    (ULONG)_cxs_is, /* -30 */ (ULONG)_cxs_best, /* -36 */ (ULONG)_cxs_map, /* -42 */
    (ULONG)_cxs_id, /* -48 */ (ULONG)_cxs_al, /* -54 */ (ULONG)_cxs_fr, /* -60 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(cgxsys, "cgxsystem.library", "cgxsystem 42.0 (Clean-Room)", 42)

#elif defined(CGXVID_LIB)
typedef struct {
    ULONG magic;
    ULONG w, h, fmt;
    APTR  buf;
    ULONG bytes;
    APTR  win;
    LONG  locked;
} cgx_vlayer_t;

struct Library *cgxvid_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 42; lib->lib_Revision = 0;
    return lib;
}
APTR c_CV_CreateVLayerHandleTagList(APTR scr, const struct TagItem *tags) {
    (void)scr;
    ULONG w = am_tag_get(tags, TAG_USER + 1U, 320);
    ULONG h = am_tag_get(tags, TAG_USER + 2U, 240);
    if (!w) w = 320; if (!h) h = 240;
    cgx_vlayer_t *v = (cgx_vlayer_t *)am_AllocMem(sizeof(*v), MEMF_PUBLIC | MEMF_CLEAR);
    if (!v) return NULL;
    v->magic = 0x564C4159UL; v->w = w; v->h = h;
    v->bytes = w * h * 4U;
    v->buf = am_AllocMem(v->bytes, MEMF_PUBLIC | MEMF_CLEAR);
    if (!v->buf) { am_FreeMem(v, sizeof(*v)); return NULL; }
    return v;
}
ULONG c_CV_DeleteVLayerHandle(cgx_vlayer_t *v) {
    if (!v || v->magic != 0x564C4159UL) return 0;
    if (v->buf && v->bytes) am_FreeMem(v->buf, v->bytes);
    am_FreeMem(v, sizeof(*v));
    return 1;
}
ULONG c_CV_AttachVLayerTagList(cgx_vlayer_t *v, APTR win, const struct TagItem *tags) {
    (void)tags;
    if (!v || !win) return 1;
    v->win = win;
    return 0;
}
ULONG c_CV_DetachVLayer(cgx_vlayer_t *v) {
    if (!v) return 1;
    v->win = NULL;
    return 0;
}
ULONG c_CV_LockVLayer(cgx_vlayer_t *v) {
    if (!v) return 0;
    v->locked++;
    return (ULONG)(uintptr_t)v->buf;
}
void c_CV_UnlockVLayer(cgx_vlayer_t *v) {
    if (v && v->locked > 0) v->locked--;
}
ULONG c_CV_GetVLayerAttr(cgx_vlayer_t *v, ULONG attr) {
    if (!v) return 0;
    if (attr == TAG_USER + 1U) return v->w;
    if (attr == TAG_USER + 2U) return v->h;
    return (ULONG)(uintptr_t)v->buf;
}

AMINET_LIB_BASE_STUBS(cgxvid, cgxvid_init)
LVO_FN2(_cv_cre, c_CV_CreateVLayerHandleTagList, "%a0", "%a1")
LVO_FN1(_cv_del, c_CV_DeleteVLayerHandle,        "%a0")
LVO_FN3(_cv_att, c_CV_AttachVLayerTagList,       "%a0", "%a1", "%a2")
LVO_FN1(_cv_det, c_CV_DetachVLayer,              "%a0")
LVO_FN1(_cv_lck, c_CV_LockVLayer,                "%a0")
LVO_FN1(_cv_ulk, c_CV_UnlockVLayer,              "%a0")
LVO_FN2(_cv_gat, c_CV_GetVLayerAttr,             "%a0", "%d0")
static const ULONG g_cgxvid_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_cgxvid_open_entry, (ULONG)_cgxvid_close_entry, (ULONG)_cgxvid_expunge_entry, (ULONG)_cgxvid_extfunc_entry,
    (ULONG)_cv_cre, /* -30 */ (ULONG)_cv_del, /* -36 */ (ULONG)_cv_att, /* -42 */
    (ULONG)_cv_det, /* -48 */ (ULONG)_cv_lck, /* -54 */ (ULONG)_cv_ulk, /* -60 */
    (ULONG)_cv_gat, /* -66 */ 0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(cgxvid, "cgxvideo.library", "cgxvideo 42.0 (Clean-Room)", 42)

#elif defined(DOPUS_LIB)
/* Clean-room dopus.library v22.1 helper routines for DirectoryOpus 4 */
static struct Library *g_dos = NULL;
struct Library *dopus_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 22; lib->lib_Revision = 1;
    g_dos = am_OpenLibrary("dos.library", 36);
    return lib;
}
LONG c_DP_FileRequest(APTR fr) { (void)fr; return 0; }
static struct Library *g_gfx = NULL;
static ULONG g_dp_seed = 0x12345678UL;
void c_DP_Do3DBox(APTR rp, LONG x, LONG y, LONG w, LONG h, LONG hi, LONG lo) {
    if (!rp || w <= 0 || h <= 0) return;
    if (!g_gfx) g_gfx = am_OpenLibrary("graphics.library", 36);
    if (!g_gfx) return;
    am_regs_t r;
    memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)hi;
    (void)__amiga_lvo_call(g_gfx, -342 /* SetAPen */, &r);
    memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)x; r.d[1] = (ULONG)(y + h - 1);
    (void)__amiga_lvo_call(g_gfx, -240 /* Move */, &r);
    memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)x; r.d[1] = (ULONG)y;
    (void)__amiga_lvo_call(g_gfx, -246 /* Draw */, &r);
    memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)(x + w - 1); r.d[1] = (ULONG)y;
    (void)__amiga_lvo_call(g_gfx, -246 /* Draw */, &r);
    memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)lo;
    (void)__amiga_lvo_call(g_gfx, -342 /* SetAPen */, &r);
    memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)(x + w - 1); r.d[1] = (ULONG)(y + h - 1);
    (void)__amiga_lvo_call(g_gfx, -246 /* Draw */, &r);
    memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)x; r.d[1] = (ULONG)(y + h - 1);
    (void)__amiga_lvo_call(g_gfx, -246 /* Draw */, &r);
}
void c_DP_StrCombine(STRPTR buf, CONST_STRPTR s1, CONST_STRPTR s2, LONG max) {
    if (!buf || max <= 0) return;
    LONG i = 0;
    if (s1) { while (*s1 && i + 1 < max) buf[i++] = *s1++; }
    if (s2) { while (*s2 && i + 1 < max) buf[i++] = *s2++; }
    buf[i] = '\0';
}
LONG c_DP_StrToUpper(CONST_STRPTR src, STRPTR dst) {
    if (!src || !dst) return 0;
    LONG n = 0;
    while (src[n]) {
        char c = src[n];
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        dst[n++] = c;
    }
    dst[n] = '\0';
    return n;
}
LONG c_DP_StrToLower(CONST_STRPTR src, STRPTR dst) {
    if (!src || !dst) return 0;
    LONG n = 0;
    while (src[n]) {
        char c = src[n];
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        dst[n++] = c;
    }
    dst[n] = '\0';
    return n;
}
BOOL c_DP_CheckExist(CONST_STRPTR name, LONG *size) {
    if (!g_dos || !name) return FALSE;
    BPTR lk = am_dos_Lock(g_dos, name, -2);
    if (!lk) return FALSE;
    UBYTE fib[260]; memset(fib, 0, sizeof(fib));
    LONG ok = am_dos_Examine(g_dos, lk, fib);
    am_dos_UnLock(g_dos, lk);
    if (!ok) return FALSE;
    if (size) *size = am_rd32be(fib + 124);
    return (am_rd32be(fib + 4) > 0) ? 1 : -1;
}
void c_DP_TackOn(STRPTR path, CONST_STRPTR file, LONG max) {
    if (!path || !file || max <= 0) return;
    LONG l = (LONG)am_strlen(path);
    if (l > 0 && path[l - 1] != '/' && path[l - 1] != ':' && l + 1 < max) path[l++] = '/';
    while (*file && l + 1 < max) path[l++] = *file++;
    path[l] = '\0';
}
STRPTR c_DP_BaseName(CONST_STRPTR path) {
    if (!path) return (STRPTR)"";
    const char *b = path;
    for (const char *p = path; *p; p++) {
        if (*p == '/' || *p == ':') b = p + 1;
    }
    return (STRPTR)b;
}
void c_DP_Seed(ULONG s) { g_dp_seed = s; }
ULONG c_DP_LAllocRemember(APTR *key, ULONG size, ULONG type) {
    (void)key;
    return (ULONG)(uintptr_t)am_AllocMem(size ? size : 1U, type ? type : (MEMF_PUBLIC | MEMF_CLEAR));
}

AMINET_LIB_BASE_STUBS(dopus, dopus_init)
LVO_FN1(_dp_fr,    c_DP_FileRequest,      "%a0")
LVO_FN7(_dp_3db,   c_DP_Do3DBox,          "%a0", "%d0", "%d1", "%d2", "%d3", "%d4", "%d5")
LVO_FN4(_dp_comb,  c_DP_StrCombine,       "%a0", "%a1", "%a2", "%d0")
LVO_FN2(_dp_up,    c_DP_StrToUpper,       "%a0", "%a1")
LVO_FN2(_dp_lo,    c_DP_StrToLower,       "%a0", "%a1")
LVO_FN2(_dp_ex,    c_DP_CheckExist,       "%a0", "%a1")
LVO_FN3(_dp_tack,  c_DP_TackOn,           "%a0", "%a1", "%d0")
LVO_FN1(_dp_base,  c_DP_BaseName,         "%a0")
LVO_FN1(_dp_seed,  c_DP_Seed,             "%d0")
LVO_FN3(_dp_lall,  c_DP_LAllocRemember,   "%a0", "%d0", "%d1")
static const ULONG g_dopus_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_dopus_open_entry, (ULONG)_dopus_close_entry, (ULONG)_dopus_expunge_entry, (ULONG)_dopus_extfunc_entry,
    (ULONG)_dp_fr, /* -30 */ (ULONG)_dp_3db, /* -36 */ (ULONG)_dp_comb, /* -42 */
    (ULONG)_dp_up, /* -48 */ (ULONG)_dp_lo, /* -54 */ (ULONG)_dp_ex, /* -60 */
    (ULONG)_dp_tack, /* -66 */ (ULONG)_dp_base, /* -72 */ (ULONG)_dp_seed, /* -78 */
    (ULONG)_dp_lall, /* -84 */ 0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(dopus, "dopus.library", "dopus 22.1 (Clean-Room)", 22)

#elif defined(ACCOUNTS_LIB)
typedef struct {
    char  ui_UserName[32];
    ULONG ui_UserID;
    ULONG ui_PrimaryGroupID;
    ULONG ui_Flags;
} acc_user_t;
typedef struct {
    char  gi_GroupName[32];
    ULONG gi_GroupID;
} acc_group_t;

struct Library *acc_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 40; lib->lib_Revision = 1;
    return lib;
}
APTR c_ACC_AllocUserInfo(void) {
    return am_AllocMem(sizeof(acc_user_t), MEMF_PUBLIC | MEMF_CLEAR);
}
void c_ACC_FreeUserInfo(APTR ui) { if (ui) am_FreeMem(ui, sizeof(acc_user_t)); }
APTR c_ACC_AllocGroupInfo(void) {
    return am_AllocMem(sizeof(acc_group_t), MEMF_PUBLIC | MEMF_CLEAR);
}
void c_ACC_FreeGroupInfo(APTR gi) { if (gi) am_FreeMem(gi, sizeof(acc_group_t)); }
ULONG c_ACC_IDToUser(ULONG uid, acc_user_t *ui) {
    if (!ui) return 0;
    ui->ui_UserID = uid;
    ui->ui_PrimaryGroupID = uid;
    am_strcpy(ui->ui_UserName, (uid == 0) ? "root" : "amiga");
    return 0;
}
ULONG c_ACC_IDToGroup(ULONG gid, acc_group_t *gi) {
    if (!gi) return 0;
    gi->gi_GroupID = gid;
    am_strcpy(gi->gi_GroupName, (gid == 0) ? "wheel" : "users");
    return 0;
}
ULONG c_ACC_NameToUser(CONST_STRPTR name, acc_user_t *ui) {
    if (!ui || !name) return 1;
    am_strncpy(ui->ui_UserName, name, 31);
    ui->ui_UserID = (am_stricmp(name, "root") == 0) ? 0U : 1000U;
    ui->ui_PrimaryGroupID = ui->ui_UserID;
    return 0;
}
ULONG c_ACC_NameToGroup(CONST_STRPTR name, acc_group_t *gi) {
    if (!gi || !name) return 1;
    am_strncpy(gi->gi_GroupName, name, 31);
    gi->gi_GroupID = (am_stricmp(name, "wheel") == 0) ? 0U : 1000U;
    return 0;
}

AMINET_LIB_BASE_STUBS(acc, acc_init)
LVO_FN0(_acc_au,  c_ACC_AllocUserInfo)
LVO_FN1(_acc_fu,  c_ACC_FreeUserInfo,  "%a0")
LVO_FN0(_acc_ag,  c_ACC_AllocGroupInfo)
LVO_FN1(_acc_fg,  c_ACC_FreeGroupInfo, "%a0")
LVO_FN2(_acc_iu,  c_ACC_IDToUser,      "%d0", "%a0")
LVO_FN2(_acc_ig,  c_ACC_IDToGroup,     "%d0", "%a0")
LVO_FN2(_acc_nu,  c_ACC_NameToUser,    "%a0", "%a1")
LVO_FN2(_acc_ng,  c_ACC_NameToGroup,   "%a0", "%a1")
static const ULONG g_acc_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_acc_open_entry, (ULONG)_acc_close_entry, (ULONG)_acc_expunge_entry, (ULONG)_acc_extfunc_entry,
    (ULONG)_acc_au, /* -30 */ (ULONG)_acc_fu, /* -36 */ (ULONG)_acc_ag, /* -42 */
    (ULONG)_acc_fg, /* -48 */ (ULONG)_acc_iu, /* -54 */ (ULONG)_acc_ig, /* -60 */
    (ULONG)_acc_nu, /* -66 */ (ULONG)_acc_ng, /* -72 */ 0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(acc, "accounts.library", "accounts 40.1 (Clean-Room)", 40)

#elif defined(SERVICES_LIB)
typedef struct {
    const char *name;
    ULONG port;
    const char *proto;
} svc_ent_t;
static const svc_ent_t g_svc_tbl[5] = {
    { "http",   80U,  "tcp" },
    { "https",  443U, "tcp" },
    { "ftp",    21U,  "tcp" },
    { "ssh",    22U,  "tcp" },
    { "domain", 53U,  "udp" }
};
static ULONG g_svc_lock_cnt = 0;

struct Library *svc_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 40; lib->lib_Revision = 1;
    return lib;
}
APTR c_SVC_FindServiceA(CONST_STRPTR name, const struct TagItem *tags) {
    (void)tags;
    if (!name) return NULL;
    for (int i = 0; i < 5; i++) {
        if (am_stricmp(name, g_svc_tbl[i].name) == 0) return (APTR)&g_svc_tbl[i];
    }
    return NULL;
}
ULONG c_SVC_GetServiceAttrsA(APTR svc, const struct TagItem *tags) {
    const svc_ent_t *e = (const svc_ent_t *)svc;
    if (!e || !tags) return 0;
    ULONG cnt = 0;
    for (const struct TagItem *t = tags; t->ti_Tag != TAG_DONE && cnt < 16; t++) {
        if (!t->ti_Data) continue;
        if (t->ti_Tag == TAG_USER + 1U) { *(ULONG *)(uintptr_t)t->ti_Data = e->port; cnt++; }
        else if (t->ti_Tag == TAG_USER + 2U) { *(const char **)(uintptr_t)t->ti_Data = e->proto; cnt++; }
        else if (t->ti_Tag == TAG_USER + 3U) { *(const char **)(uintptr_t)t->ti_Data = e->name; cnt++; }
    }
    return cnt;
}
ULONG c_SVC_GetSvcCount(void) { return 5U; }
ULONG c_SVC_LockServiceList(void) { return ++g_svc_lock_cnt; }
void c_SVC_UnlockServiceList(void) { if (g_svc_lock_cnt > 0) g_svc_lock_cnt--; }

AMINET_LIB_BASE_STUBS(svc, svc_init)
LVO_FN2(_svc_find, c_SVC_FindServiceA,      "%a0", "%a1")
LVO_FN2(_svc_geta, c_SVC_GetServiceAttrsA,  "%a0", "%a1")
LVO_FN0(_svc_cnt,  c_SVC_GetSvcCount)
LVO_FN0(_svc_lck,  c_SVC_LockServiceList)
LVO_FN0(_svc_ulk,  c_SVC_UnlockServiceList)
static const ULONG g_svc_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_svc_open_entry, (ULONG)_svc_close_entry, (ULONG)_svc_expunge_entry, (ULONG)_svc_extfunc_entry,
    (ULONG)_svc_find, /* -30 */ (ULONG)_svc_geta, /* -36 */ (ULONG)_svc_cnt, /* -42 */
    (ULONG)_svc_lck, /* -48 */ (ULONG)_svc_ulk, /* -54 */ 0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(svc, "services.library", "services 40.1 (Clean-Room)", 40)

#elif defined(IXNET_LIB)
/* Clean-room ixnet.library v48.0 forwarding BSD sockets to bsdsocket.library */
static struct Library *g_sb = NULL;
struct Library *ixn_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 48; lib->lib_Revision = 0;
    g_sb = am_OpenLibrary("bsdsocket.library", 4);
    return lib;
}
LONG c_IXN_socket(LONG dom, LONG type, LONG proto) {
    if (!g_sb) return -1;
    am_regs_t r; memset(&r, 0, sizeof(r)); r.d[0]=dom; r.d[1]=type; r.d[2]=proto;
    return (LONG)__amiga_lvo_call(g_sb, -30, &r);
}
LONG c_IXN_bind(LONG s, APTR a, LONG l) {
    if (!g_sb) return -1;
    am_regs_t r; memset(&r, 0, sizeof(r)); r.d[0]=s; r.a[0]=(ULONG)(uintptr_t)a; r.d[1]=l;
    return (LONG)__amiga_lvo_call(g_sb, -36, &r);
}
LONG c_IXN_listen(LONG s, LONG b) {
    if (!g_sb) return -1;
    am_regs_t r; memset(&r, 0, sizeof(r)); r.d[0]=s; r.d[1]=b;
    return (LONG)__amiga_lvo_call(g_sb, -42, &r);
}
LONG c_IXN_accept(LONG s, APTR a, LONG *l) {
    if (!g_sb) return -1;
    am_regs_t r; memset(&r, 0, sizeof(r)); r.d[0]=s; r.a[0]=(ULONG)(uintptr_t)a; r.a[1]=(ULONG)(uintptr_t)l;
    return (LONG)__amiga_lvo_call(g_sb, -48, &r);
}
LONG c_IXN_connect(LONG s, APTR a, LONG l) {
    if (!g_sb) return -1;
    am_regs_t r; memset(&r, 0, sizeof(r)); r.d[0]=s; r.a[0]=(ULONG)(uintptr_t)a; r.d[1]=l;
    return (LONG)__amiga_lvo_call(g_sb, -54, &r);
}
LONG c_IXN_send(LONG s, APTR m, LONG l, LONG f) {
    if (!g_sb) return -1;
    am_regs_t r; memset(&r, 0, sizeof(r)); r.d[0]=s; r.a[0]=(ULONG)(uintptr_t)m; r.d[1]=l; r.d[2]=f;
    return (LONG)__amiga_lvo_call(g_sb, -66, &r);
}
LONG c_IXN_recv(LONG s, APTR m, LONG l, LONG f) {
    if (!g_sb) return -1;
    am_regs_t r; memset(&r, 0, sizeof(r)); r.d[0]=s; r.a[0]=(ULONG)(uintptr_t)m; r.d[1]=l; r.d[2]=f;
    return (LONG)__amiga_lvo_call(g_sb, -78, &r);
}
LONG c_IXN_close(LONG s) {
    if (!g_sb) return -1;
    am_regs_t r; memset(&r, 0, sizeof(r)); r.d[0]=s;
    return (LONG)__amiga_lvo_call(g_sb, -120, &r);
}
LONG c_IXN_errno(void) {
    if (!g_sb) return 0;
    am_regs_t r; memset(&r, 0, sizeof(r));
    return (LONG)__amiga_lvo_call(g_sb, -162, &r);
}

AMINET_LIB_BASE_STUBS(ixn, ixn_init)
LVO_FN3(_ixn_sock, c_IXN_socket,  "%d0", "%d1", "%d2")
LVO_FN3(_ixn_bind, c_IXN_bind,    "%d0", "%a0", "%d1")
LVO_FN2(_ixn_lstn, c_IXN_listen,  "%d0", "%d1")
LVO_FN3(_ixn_acc,  c_IXN_accept,  "%d0", "%a0", "%a1")
LVO_FN3(_ixn_conn, c_IXN_connect, "%d0", "%a0", "%d1")
LVO_FN4(_ixn_send, c_IXN_send,    "%d0", "%a0", "%d1", "%d2")
LVO_FN4(_ixn_recv, c_IXN_recv,    "%d0", "%a0", "%d1", "%d2")
LVO_FN1(_ixn_cls,  c_IXN_close,   "%d0")
LVO_FN0(_ixn_err,  c_IXN_errno)
static const ULONG g_ixn_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_ixn_open_entry, (ULONG)_ixn_close_entry, (ULONG)_ixn_expunge_entry, (ULONG)_ixn_extfunc_entry,
    (ULONG)_ixn_sock, /* -30 */ (ULONG)_ixn_bind, /* -36 */ (ULONG)_ixn_lstn, /* -42 */
    (ULONG)_ixn_acc, /* -48 */ (ULONG)_ixn_conn, /* -54 */ (ULONG)_ixn_send, /* -60 */
    (ULONG)_ixn_recv, /* -66 */ (ULONG)_ixn_cls, /* -72 */ (ULONG)_ixn_err, /* -78 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(ixn, "ixnet.library", "ixnet 48.0 (Clean-Room)", 48)
#endif
