#include "wb_port.h"
#include "graphics/gfx.h"
#include "graphics/rastport.h"
#include "graphics/view.h"
#include "graphics/text.h"
#include "graphics/clip.h"
#include "graphics/layers.h"
#include "graphics/displayinfo.h"
#include "libraries/diskfont.h"
#include "utility/tagitem.h"
#ifdef PFS3_FREESTANDING
#include "xexp_guest.h"
#endif

/* Clean-room graphics.library v40.24 (RTG/VESA 32-bit ARGB compositor + DisplayInfo DB)
 * & layers.library v40.1 */

#define GFX_MAX_W       1920U
#define GFX_MAX_H       1200U
#define GFX_MAX_PIXELS  (1920U * 1080U) /* 7.91 MiB covers up to 1600x1200, 1680x1050, 1920x1080 */

static struct BitMap g_scr_bm;
static ULONG g_scr_w = 1024, g_scr_h = 768;
#ifdef PFS3_FREESTANDING
static ULONG g_phys_w = 1024, g_phys_h = 768;
#endif
static ULONG g_active_mode_id = RTG_DEFAULT_MODE_ID;
static UBYTE g_active_depth = 32;
static ULONG g_active_flags = GFX_MF_VESA_NATIVE;
static WORD  g_oscan_x = 0, g_oscan_y = 0;
static ULONG g_border_color = 0xFF0A0C10U;
static BOOL g_dirty = FALSE;
static LONG g_dx0 = 0, g_dy0 = 0, g_dx1 = 0, g_dy1 = 0;

/* MonitorSpec & DisplayInfo mode registry */
#define GFX_MAX_MONITORS 16
#define GFX_MAX_MODES    128
typedef struct gfx_mode_ent {
    ULONG id;
    char  name[DISPLAYNAMELEN];
    UWORD w, h;
    UBYTE max_depth;
    UBYTE pixfmt;
    ULONG prop_flags;
    ULONG emu_flags;
    int   mon_idx;
} gfx_mode_ent_t;

static struct MonitorSpec g_monitors[GFX_MAX_MONITORS];
static int g_monitor_cnt = 0;
static gfx_mode_ent_t g_modes[GFX_MAX_MODES];
static int g_mode_cnt = 0;
static BOOL g_di_seeded = FALSE;

static UBYTE gfx_default_pixfmt_for_depth(UBYTE depth) {
    if (depth >= 32) return 6;  /* RGBFB_A8R8G8B8 */
    if (depth >= 24) return 2;  /* RGBFB_R8G8B8 */
    if (depth >= 16) return 4;  /* RGBFB_R5G6B5PC */
    if (depth >= 15) return 5;  /* RGBFB_R5G5B5PC */
    return 1;                   /* RGBFB_CLUT */
}

static int gfx_find_mon_by_id(ULONG mon_id) {
    for (int i = 0; i < g_monitor_cnt; i++) {
        if (g_monitors[i].ms_MonitorID == mon_id) return i;
    }
    return -1;
}

static int gfx_find_mon_by_name(const char *name) {
    if (!name || !name[0]) return -1;
    char stem[32];
    size_t l = wb_strlen(name);
    if (l > 8 && wb_stricmp(name + l - 8, ".monitor") == 0) l -= 8;
    if (l >= sizeof(stem)) l = sizeof(stem) - 1;
    wb_memcpy(stem, name, l);
    stem[l] = 0;
    for (int i = 0; i < g_monitor_cnt; i++) {
        if (wb_stricmp(g_monitors[i].ms_Name, stem) == 0 ||
            wb_stricmp(g_monitors[i].ms_Name, name) == 0) return i;
    }
    return -1;
}

static int gfx_upsert_monitor(const struct MonitorSpec *ms) {
    int idx = gfx_find_mon_by_name(ms->ms_Name);
    if (idx < 0) idx = gfx_find_mon_by_id(ms->ms_MonitorID);
    if (idx < 0) {
        if (g_monitor_cnt >= GFX_MAX_MONITORS) return -1;
        idx = g_monitor_cnt++;
    }
    g_monitors[idx] = *ms;
    g_monitors[idx].ms_Loaded = TRUE;
    return idx;
}

static void gfx_upsert_mode(const gfx_mode_ent_t *me) {
    for (int i = 0; i < g_mode_cnt; i++) {
        if (g_modes[i].id == me->id) { g_modes[i] = *me; return; }
    }
    if (g_mode_cnt < GFX_MAX_MODES) g_modes[g_mode_cnt++] = *me;
}

static ULONG gfx_calc_prop_flags(const struct MonitorSpec *ms, ULONG emu_flags) {
    ULONG pf = DIPF_IS_WB | DIPF_IS_DRAGGABLE | DIPF_IS_SPRITES;
    if (emu_flags & GFX_MF_INTERLACE) pf |= DIPF_IS_LACE;
    if (wb_stricmp(ms->ms_Name, "PAL") == 0 || wb_stricmp(ms->ms_Name, "DblPAL") == 0 ||
        wb_strnicmp(ms->ms_Name, "Euro", 4) == 0) pf |= DIPF_IS_PAL;
    if (wb_stricmp(ms->ms_Chipset, "ECS") == 0) pf |= DIPF_IS_ECS;
    else if (wb_stricmp(ms->ms_Chipset, "AGA") == 0) pf |= (DIPF_IS_ECS | DIPF_IS_AA);
    else if (wb_stricmp(ms->ms_Chipset, "RTG") == 0 || wb_stricmp(ms->ms_Chipset, "VESA") == 0 ||
             wb_stricmp(ms->ms_Chipset, "PICASSO96") == 0 || wb_stricmp(ms->ms_Chipset, "PICASSOIV") == 0)
        pf |= DIPF_IS_FOREIGN;
    return pf;
}

static void gfx_ensure_di_seeded(void) {
    if (g_di_seeded) return;
    g_di_seeded = TRUE;
    struct MonitorSpec ms;
    wb_memset(&ms, 0, sizeof(ms));
    wb_strcpy(ms.ms_Name, "RTG_GOP");
    ms.ms_MonitorID = RTG_MONITOR_ID;
    wb_strcpy(ms.ms_Chipset, "RTG");
    wb_strcpy(ms.ms_HScanKHz, "48.3");
    wb_strcpy(ms.ms_VScanHz, "60");
    ms.ms_MaxDepth = 32;
    wb_strcpy(ms.ms_Aspect, "1:1");
    ms.ms_Flags = GFX_MF_VESA_NATIVE;
    int mi = gfx_upsert_monitor(&ms);
    static const struct { ULONG id; const char *name; UWORD w, h; } def_modes[4] = {
        { 0x50001100U, "RTG 640x480",   640, 480 },
        { 0x50001200U, "RTG 800x600",   800, 600 },
        { 0x50001300U, "RTG 1024x768", 1024, 768 },
        { 0x50001400U, "RTG 1280x720", 1280, 720 },
    };
    for (int i = 0; i < 4; i++) {
        gfx_mode_ent_t me;
        wb_memset(&me, 0, sizeof(me));
        me.id = def_modes[i].id;
        wb_strncpy(me.name, def_modes[i].name, DISPLAYNAMELEN - 1);
        me.w = def_modes[i].w;
        me.h = def_modes[i].h;
        me.max_depth = 32;
        me.pixfmt = gfx_default_pixfmt_for_depth(32);
        me.emu_flags = GFX_MF_VESA_NATIVE;
        me.prop_flags = gfx_calc_prop_flags(&g_monitors[mi], me.emu_flags);
        me.mon_idx = mi;
        gfx_upsert_mode(&me);
    }
}

static ULONG gfx_parse_u32(const char *s) {
    if (!s) return 0;
    while (*s == ' ' || *s == '\t') s++;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        ULONG v = 0;
        s += 2;
        while (*s) {
            char c = *s++;
            if (c >= '0' && c <= '9') v = (v << 4) | (ULONG)(c - '0');
            else if (c >= 'a' && c <= 'f') v = (v << 4) | (ULONG)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v = (v << 4) | (ULONG)(c - 'A' + 10);
            else break;
        }
        return v;
    }
    return (ULONG)wb_atoi(s);
}

static const char *gfx_csv_field(const char *s, char *out, size_t cap) {
    size_t n = 0;
    while (*s && *s != ',' && *s != '\r' && *s != '\n') {
        if (n + 1 < cap) out[n++] = *s;
        s++;
    }
    out[n] = 0;
    return (*s == ',') ? (s + 1) : s;
}

int gfx_load_monitor_file(const char *path) {
    if (!path || !path[0]) return -1;
    size_t pl = wb_strlen(path);
    if (pl > 5 && wb_stricmp(path + pl - 5, ".info") == 0) return -1;
    gfx_ensure_di_seeded();

    uint8_t *buf = NULL;
    uint32_t sz = 0;
    if (wb_file_read_all(path, &buf, &sz) != 0 || !buf) return -1;
    if (!wb_strstr((const char *)buf, "MONITOR_NAME=")) { wb_free(buf); return -1; }

    struct MonitorSpec ms;
    wb_memset(&ms, 0, sizeof(ms));
    wb_strcpy(ms.ms_Chipset, "AGA");
    wb_strcpy(ms.ms_HScanKHz, "15.6");
    wb_strcpy(ms.ms_VScanHz, "50");
    wb_strcpy(ms.ms_Aspect, "4:3");
    ms.ms_MaxDepth = 8;

    int mon_idx = -1;
    const char *p = (const char *)buf;
    char line[256];
    /* First pass: monitor header keys */
    while (*p) {
        size_t n = 0;
        while (*p && *p != '\n' && *p != '\r') {
            if (n + 1 < sizeof(line)) line[n++] = *p;
            p++;
        }
        line[n] = 0;
        while (*p == '\r' || *p == '\n') p++;
        if (wb_strncmp(line, "MONITOR_NAME=", 13) == 0) wb_strncpy(ms.ms_Name, line + 13, 31);
        else if (wb_strncmp(line, "MONITOR_ID=", 11) == 0) ms.ms_MonitorID = gfx_parse_u32(line + 11);
        else if (wb_strncmp(line, "CHIPSET=", 8) == 0) wb_strncpy(ms.ms_Chipset, line + 8, 11);
        else if (wb_strncmp(line, "HSCAN_KHZ=", 10) == 0) wb_strncpy(ms.ms_HScanKHz, line + 10, 11);
        else if (wb_strncmp(line, "VSCAN_HZ=", 9) == 0) wb_strncpy(ms.ms_VScanHz, line + 9, 11);
        else if (wb_strncmp(line, "MAX_DEPTH=", 10) == 0) ms.ms_MaxDepth = (UWORD)gfx_parse_u32(line + 10);
        else if (wb_strncmp(line, "ASPECT=", 7) == 0) wb_strncpy(ms.ms_Aspect, line + 7, 7);
        else if (wb_strncmp(line, "SCANLINES=1", 11) == 0) ms.ms_Flags |= GFX_MF_SCANLINES;
        else if (wb_strncmp(line, "INTERLACE=1", 11) == 0) ms.ms_Flags |= GFX_MF_INTERLACE;
        else if (wb_strncmp(line, "MONO=1", 6) == 0) ms.ms_Flags |= GFX_MF_MONO_A2024;
    }
    if (!ms.ms_Name[0]) { wb_free(buf); return -1; }
    if (wb_strcmp(ms.ms_Aspect, "4:3") == 0) ms.ms_Flags |= GFX_MF_ASPECT_4_3;
    mon_idx = gfx_upsert_monitor(&ms);
    if (mon_idx < 0) { wb_free(buf); return -1; }

    /* Second pass: MODE= entries */
    p = (const char *)buf;
    while (*p) {
        size_t n = 0;
        while (*p && *p != '\n' && *p != '\r') {
            if (n + 1 < sizeof(line)) line[n++] = *p;
            p++;
        }
        line[n] = 0;
        while (*p == '\r' || *p == '\n') p++;
        if (wb_strncmp(line, "MODE=", 5) == 0) {
            char f_id[24], f_name[48], f_w[16], f_h[16], f_d[16], f_f[24], f_pf[16];
            const char *q = line + 5;
            q = gfx_csv_field(q, f_id, sizeof(f_id));
            q = gfx_csv_field(q, f_name, sizeof(f_name));
            q = gfx_csv_field(q, f_w, sizeof(f_w));
            q = gfx_csv_field(q, f_h, sizeof(f_h));
            q = gfx_csv_field(q, f_d, sizeof(f_d));
            q = gfx_csv_field(q, f_f, sizeof(f_f));
            (void)gfx_csv_field(q, f_pf, sizeof(f_pf));
            gfx_mode_ent_t me;
            wb_memset(&me, 0, sizeof(me));
            me.id = gfx_parse_u32(f_id);
            wb_strncpy(me.name, f_name, DISPLAYNAMELEN - 1);
            me.w = (UWORD)gfx_parse_u32(f_w);
            me.h = (UWORD)gfx_parse_u32(f_h);
            me.max_depth = (UBYTE)(f_d[0] ? gfx_parse_u32(f_d) : ms.ms_MaxDepth);
            me.pixfmt = (UBYTE)(f_pf[0] ? gfx_parse_u32(f_pf) : gfx_default_pixfmt_for_depth(me.max_depth));
            me.emu_flags = f_f[0] ? gfx_parse_u32(f_f) : ms.ms_Flags;
            me.prop_flags = gfx_calc_prop_flags(&g_monitors[mon_idx], me.emu_flags);
            me.mon_idx = mon_idx;
            if (me.id && me.w >= 160 && me.h >= 160) gfx_upsert_mode(&me);
        }
    }
    wb_free(buf);
    return 0;
}

int gfx_load_monitors_dir(const char *dir) {
    if (!dir || !dir[0]) return 0;
    gfx_ensure_di_seeded();
    wb_dirent_t *ents = (wb_dirent_t *)wb_zalloc(sizeof(wb_dirent_t) * 48U);
    if (!ents) return 0;
    int n = wb_dir_list(dir, ents, 48);
    int loaded = 0;
    size_t dl = wb_strlen(dir);
    for (int i = 0; i < n; i++) {
        if (ents[i].is_dir) continue;
        size_t nl = wb_strlen(ents[i].name);
        if (nl > 5 && wb_stricmp(ents[i].name + nl - 5, ".info") == 0) continue;
        char fp[256];
        if (dl > 0 && (dir[dl - 1] == ':' || dir[dl - 1] == '/'))
            wb_snprintf(fp, sizeof(fp), "%s%s", dir, ents[i].name);
        else
            wb_snprintf(fp, sizeof(fp), "%s/%s", dir, ents[i].name);
        if (gfx_load_monitor_file(fp) == 0) loaded++;
    }
    wb_free(ents);
    return loaded;
}

int gfx_monitor_count(void) { gfx_ensure_di_seeded(); return g_monitor_cnt; }
const struct MonitorSpec *gfx_get_monitor(int idx) {
    gfx_ensure_di_seeded();
    return (idx >= 0 && idx < g_monitor_cnt) ? &g_monitors[idx] : NULL;
}

ULONG gfx_get_mode_flags(ULONG mode_id) {
    gfx_ensure_di_seeded();
    for (int i = 0; i < g_mode_cnt; i++) {
        if (g_modes[i].id == mode_id) return g_modes[i].emu_flags;
    }
    return 0U;
}

const char *gfx_active_monitor_name(void) {
    gfx_ensure_di_seeded();
    for (int i = 0; i < g_mode_cnt; i++) {
        if (g_modes[i].id == g_active_mode_id && g_modes[i].mon_idx >= 0 && g_modes[i].mon_idx < g_monitor_cnt) {
            return g_monitors[g_modes[i].mon_idx].ms_Name;
        }
    }
    return "RTG_GOP";
}

void gfx_set_border_color(ULONG argb) {
    g_border_color = argb ? argb : 0xFF0A0C10U;
#ifdef PFS3_FREESTANDING
    pv_w32(KPV_FB_BASE + 0x40, g_border_color);
#endif
}

/* Authentic AmigaOS 3.1/3.2 Palette Presets (first 16 pens + 240 RGB cube/ramp) */
static const ULONG g_preset_os31[8] = {
    0xFFAAAAAAU, /* 0: Background Grey */
    0xFF000000U, /* 1: Black (Shadow / Text) */
    0xFFFFFFFFU, /* 2: White (Shine) */
    0xFF6688BBU, /* 3: Amiga Active Blue */
    0xFFEE4444U, /* 4: Red */
    0xFF44AA44U, /* 5: Green */
    0xFFEEAA22U, /* 6: Gold/Orange */
    0xFF777777U, /* 7: Dark Grey */
};
static const ULONG g_preset_magicwb[8] = {
    0xFF959595U, 0xFF000000U, 0xFFFFFFFFU, 0xFF3B67A2U,
    0xFF7B7B7BU, 0xFFAFAFAFU, 0xFFAA907CU, 0xFFFFA997U,
};
static const ULONG g_preset_os32[8] = {
    0xFFB4B6BAU, 0xFF10141AU, 0xFFFFFFFFU, 0xFF2E69B5U,
    0xFFD9413BU, 0xFF3AA65DU, 0xFFF0B429U, 0xFF6E737BU,
};
static const ULONG g_preset_os13[8] = {
    0xFF0055AAU, 0xFFFFFFFFU, 0xFF000022U, 0xFFFF8800U,
    0xFFDD2222U, 0xFF22BB22U, 0xFFFFCC00U, 0xFF6699CCU,
};

static struct ColorMap *g_global_cm = NULL;

struct ColorMap *GetColorMap(LONG entries) {
    if (entries <= 0) entries = 256;
    struct ColorMap *cm = (struct ColorMap *)wb_zalloc(sizeof(struct ColorMap));
    if (!cm) return NULL;
    cm->Count = (UWORD)entries;
    cm->ColorTable = (ULONG *)wb_zalloc((size_t)entries * sizeof(ULONG));
    cm->PenLocked = (UBYTE *)wb_zalloc((size_t)entries);
    for (LONG i = 0; i < entries && i < 8; i++) cm->ColorTable[i] = g_preset_os31[i];
    for (LONG i = 8; i < entries; i++) {
        ULONG v = (ULONG)((i * 255) / entries);
        cm->ColorTable[i] = 0xFF000000U | (v << 16) | (v << 8) | v;
    }
    return cm;
}

void FreeColorMap(struct ColorMap *cm) {
    if (!cm) return;
    if (cm->ColorTable) wb_free(cm->ColorTable);
    if (cm->PenLocked) wb_free(cm->PenLocked);
    wb_free(cm);
}

void SetRGB32(struct ViewPort *vp, ULONG n, ULONG r, ULONG g, ULONG b) {
    if (!vp || !vp->ColorMap || n >= vp->ColorMap->Count) return;
    ULONG cr = r >> 24, cg = g >> 24, cb = b >> 24;
    vp->ColorMap->ColorTable[n] = 0xFF000000U | (cr << 16) | (cg << 8) | cb;
}

void GetRGB32(const struct ColorMap *cm, ULONG first, ULONG n, ULONG *table) {
    if (!cm || !table) return;
    for (ULONG i = 0; i < n && first + i < cm->Count; i++) {
        ULONG c = cm->ColorTable[first + i];
        table[i * 3 + 0] = ((c >> 16) & 0xFFU) * 0x01010101U;
        table[i * 3 + 1] = ((c >> 8)  & 0xFFU) * 0x01010101U;
        table[i * 3 + 2] = (c & 0xFFU) * 0x01010101U;
    }
}

LONG ObtainBestPenA(struct ColorMap *cm, ULONG r, ULONG g, ULONG b, const struct TagItem *tags) {
    (void)tags;
    if (!cm || cm->Count == 0) return 1;
    int cr = (int)(r >> 24), cg = (int)(g >> 24), cb = (int)(b >> 24);
    LONG best = 0, best_d = 0x7FFFFFFF;
    for (ULONG i = 0; i < cm->Count; i++) {
        ULONG c = cm->ColorTable[i];
        int pr = (int)((c >> 16) & 0xFFU), pg = (int)((c >> 8) & 0xFFU), pb = (int)(c & 0xFFU);
        int d = (cr - pr) * (cr - pr) + (cg - pg) * (cg - pg) + (cb - pb) * (cb - pb);
        if (d < best_d) { best_d = d; best = (LONG)i; }
    }
    return best;
}

void ReleasePen(struct ColorMap *cm, ULONG n) {
    if (cm && cm->PenLocked && n < cm->Count) cm->PenLocked[n] = 0;
}

LONG ObtainPen(struct ColorMap *cm, ULONG n, ULONG r, ULONG g, ULONG b, LONG f) {
    (void)f;
    if (!cm || cm->Count == 0) return -1;
    if (n == (ULONG)-1) {
        for (ULONG i = 0; i < cm->Count; i++) {
            if (cm->PenLocked && !cm->PenLocked[i]) {
                cm->PenLocked[i] = 1;
                ULONG cr = r >> 24, cg = g >> 24, cb = b >> 24;
                cm->ColorTable[i] = 0xFF000000U | (cr << 16) | (cg << 8) | cb;
                return (LONG)i;
            }
        }
        return -1;
    }
    if (n >= cm->Count) return -1;
    if (cm->PenLocked && cm->PenLocked[n]) return -1;
    if (cm->PenLocked) cm->PenLocked[n] = 1;
    ULONG cr = r >> 24, cg = g >> 24, cb = b >> 24;
    cm->ColorTable[n] = 0xFF000000U | (cr << 16) | (cg << 8) | cb;
    return (LONG)n;
}

extern void rtg_attach_bitmap_from_alloc(struct BitMap *bm, ULONG flags, struct BitMap *friend_bm);
extern void rtg_detach_bitmap_on_free(struct BitMap *bm);

struct BitMap *AllocBitMap(ULONG sx, ULONG sy, ULONG depth, ULONG flags, struct BitMap *friend_bm) {
    if (sx == 0 || sy == 0 || sx > 4096U || sy > 4096U) return NULL;
    struct BitMap *bm = (struct BitMap *)wb_zalloc(sizeof(struct BitMap));
    if (!bm) return NULL;
    BOOL want_rtg = ((flags & 0x80U /* BMF_SPECIALFMT */) || depth > 8U ||
                     (friend_bm && (friend_bm->Flags & BMF_RTG_ARGB32))) ? TRUE : FALSE;
    if (!want_rtg) {
        ULONG d = depth ? depth : 1U;
        if (d > 8U) d = 8U;
        ULONG plane_bpr = ((sx + 15U) / 16U) * 2U;
        ULONG total = plane_bpr * sy * d;
        UBYTE *mem = (UBYTE *)wb_zalloc(total);
        if (!mem) { wb_free(bm); return NULL; }
        bm->Rows = (UWORD)sy;
        bm->Depth = (UBYTE)d;
        bm->Flags = (UBYTE)(flags & (BMF_CLEAR | BMF_DISPLAYABLE | BMF_INTERLEAVED | BMF_STANDARD));
        if (flags & BMF_INTERLEAVED) {
            bm->BytesPerRow = (UWORD)(plane_bpr * d);
            for (ULONG p = 0; p < d; p++) bm->Planes[p] = mem + p * plane_bpr;
        } else {
            bm->BytesPerRow = (UWORD)plane_bpr;
            for (ULONG p = 0; p < d; p++) bm->Planes[p] = mem + p * (plane_bpr * sy);
        }
        bm->bm_Width = sx;
        bm->bm_Height = sy;
        bm->bm_Stride = plane_bpr;
        bm->bm_ARGB = NULL;
        bm->bm_OwnsARGB = FALSE;
        return bm;
    }
    bm->bm_Width = sx;
    bm->bm_Height = sy;
    bm->bm_Stride = sx;
    bm->Rows = (UWORD)sy;
    bm->BytesPerRow = (UWORD)(sx * 4U);
    bm->Depth = (UBYTE)(depth ? depth : 32);
    bm->Flags = (UBYTE)((flags & 0xFFU) | BMF_RTG_ARGB32);
    size_t bm_bytes = (size_t)sx * (size_t)sy * 4U;
#ifdef PFS3_FREESTANDING
    bm->bm_ARGB = (bm_bytes >= 65536U)
        ? (ULONG *)exec_alloc_mem((ULONG)bm_bytes, MEMF_PUBLIC | MEMF_CLEAR)
        : (ULONG *)wb_zalloc(bm_bytes);
    if (!bm->bm_ARGB) {
        bm->bm_ARGB = (bm_bytes >= 65536U)
            ? (ULONG *)wb_zalloc(bm_bytes)
            : (ULONG *)exec_alloc_mem((ULONG)bm_bytes, MEMF_PUBLIC | MEMF_CLEAR);
    }
#else
    bm->bm_ARGB = (ULONG *)wb_zalloc(bm_bytes);
#endif
    if (!bm->bm_ARGB) { wb_free(bm); return NULL; }
    bm->bm_OwnsARGB = TRUE;
    rtg_attach_bitmap_from_alloc(bm, flags, friend_bm);
    return bm;
}

void FreeBitMap(struct BitMap *bm) {
    if (!bm) return;
    rtg_detach_bitmap_on_free(bm);
    if (bm->bm_OwnsARGB && bm->bm_ARGB) {
#ifdef PFS3_FREESTANDING
        if ((uintptr_t)bm->bm_ARGB >= 0x80000000UL)
            exec_free_mem(bm->bm_ARGB, bm->bm_Stride * bm->bm_Height * 4U);
        else
#endif
            wb_free(bm->bm_ARGB);
    } else if (!(bm->Flags & BMF_RTG_ARGB32) && bm->Planes[0]) {
        wb_free(bm->Planes[0]);
    }
    wb_free(bm);
}

void gfx_init_compositor(void) {
    gfx_ensure_di_seeded();
#ifdef PFS3_FREESTANDING
    ULONG w = pv_r32(KPV_FB_BASE + 0x00);
    ULONG h = pv_r32(KPV_FB_BASE + 0x04);
    if (w >= 320 && w <= GFX_MAX_W && h >= 200 && h <= GFX_MAX_H) {
        g_phys_w = w; g_phys_h = h;
        g_scr_w = w; g_scr_h = h;
    }
    if (!g_scr_bm.bm_ARGB) {
        g_scr_bm.bm_ARGB = (ULONG *)exec_alloc_mem(GFX_MAX_PIXELS * 4U, MEMF_PUBLIC | MEMF_CLEAR);
    }
#else
    if (!g_scr_bm.bm_ARGB) {
        g_scr_bm.bm_ARGB = (ULONG *)wb_zalloc((size_t)GFX_MAX_PIXELS * 4U);
    }
#endif
    g_scr_bm.bm_Width = g_scr_w;
    g_scr_bm.bm_Height = g_scr_h;
    g_scr_bm.bm_Stride = g_scr_w;
    g_scr_bm.Rows = (UWORD)g_scr_h;
    g_scr_bm.BytesPerRow = (UWORD)(g_scr_w * 4U);
    g_scr_bm.Depth = 32;
    g_scr_bm.Flags = BMF_RTG_ARGB32;
    if (!g_global_cm) g_global_cm = GetColorMap(256);
    g_dirty = FALSE;
}

int gfx_set_display_mode(ULONG mode_id, ULONG w, ULONG h, UBYTE depth, ULONG mode_flags, WORD oscan_x, WORD oscan_y) {
    if (!g_scr_bm.bm_ARGB) gfx_init_compositor();
    gfx_ensure_di_seeded();
    if (w == 0 || h == 0) {
        for (int i = 0; i < g_mode_cnt; i++) {
            if (g_modes[i].id == mode_id) {
                if (w == 0) w = g_modes[i].w;
                if (h == 0) h = g_modes[i].h;
                if (depth == 0) depth = g_modes[i].max_depth;
                break;
            }
        }
    }
    if (w < 320U) w = 320U;
    if (w > GFX_MAX_W) w = GFX_MAX_W;
    if (h < 200U) h = 200U;
    if (h > GFX_MAX_H) h = GFX_MAX_H;
    if ((ULONG)w * (ULONG)h > GFX_MAX_PIXELS) {
        h = GFX_MAX_PIXELS / w;
    }
    if (depth == 0 || depth > 32) depth = 32;

    g_active_mode_id = mode_id ? mode_id : RTG_DEFAULT_MODE_ID;
    g_scr_w = w;
    g_scr_h = h;
    g_active_depth = depth;
    g_active_flags = mode_flags;
    g_oscan_x = oscan_x;
    g_oscan_y = oscan_y;

    g_scr_bm.bm_Width = w;
    g_scr_bm.bm_Height = h;
    g_scr_bm.bm_Stride = w;
    g_scr_bm.Rows = (UWORD)h;
    g_scr_bm.BytesPerRow = (UWORD)(w * 4U);
    wb_memset(g_scr_bm.bm_ARGB, 0, (size_t)w * (size_t)h * 4U);

#ifdef PFS3_FREESTANDING
    pv_w32(KPV_FB_BASE + 0x30, w);
    pv_w32(KPV_FB_BASE + 0x34, h);
    pv_w32(KPV_FB_BASE + 0x38, (ULONG)depth);
    pv_w32(KPV_FB_BASE + 0x3C, mode_flags);
    pv_w32(KPV_FB_BASE + 0x40, g_border_color);
    pv_w32(KPV_FB_BASE + 0x54, ((ULONG)(UWORD)oscan_x) | ((ULONG)(UWORD)oscan_y << 16));
    pv_w32(KPV_FB_BASE + 0x0C, 6);
    /* Re-read physical GOP resolution in case native VESA/BGA switched hardware resolution */
    ULONG nw = pv_r32(KPV_FB_BASE + 0x00);
    ULONG nh = pv_r32(KPV_FB_BASE + 0x04);
    if (nw >= 320 && nh >= 200) { g_phys_w = nw; g_phys_h = nh; }
#endif
    g_dirty = FALSE;
    gfx_invalidate_rect(0, 0, (LONG)g_scr_w, (LONG)g_scr_h);
    return 0;
}

void gfx_get_active_mode(ULONG *mode_id, ULONG *w, ULONG *h, UBYTE *depth, ULONG *mode_flags, WORD *oscan_x, WORD *oscan_y) {
    if (mode_id) *mode_id = g_active_mode_id;
    if (w) *w = g_scr_w;
    if (h) *h = g_scr_h;
    if (depth) *depth = g_active_depth;
    if (mode_flags) *mode_flags = g_active_flags;
    if (oscan_x) *oscan_x = g_oscan_x;
    if (oscan_y) *oscan_y = g_oscan_y;
}

void gfx_set_palette_preset(int preset_id) {
    if (!g_global_cm) g_global_cm = GetColorMap(256);
    const ULONG *src = g_preset_os31;
    if (preset_id == 1) src = g_preset_magicwb;
    else if (preset_id == 2) src = g_preset_os32;
    else if (preset_id == 3) src = g_preset_os13;
    for (int i = 0; i < 8; i++) g_global_cm->ColorTable[i] = src[i];
}

struct BitMap *gfx_get_screen_bm(void) {
    if (!g_scr_bm.bm_ARGB) gfx_init_compositor();
    return &g_scr_bm;
}

struct ColorMap *gfx_get_global_cm(void) {
    if (!g_global_cm) g_global_cm = GetColorMap(256);
    return g_global_cm;
}

const ULONG *gfx_get_screen_pixels(ULONG *out_w, ULONG *out_h) {
    if (!g_scr_bm.bm_ARGB) gfx_init_compositor();
    if (out_w) *out_w = g_scr_w;
    if (out_h) *out_h = g_scr_h;
    return g_scr_bm.bm_ARGB;
}

void gfx_invalidate_rect(LONG x, LONG y, LONG w, LONG h) {
    if (w <= 0 || h <= 0) return;
    LONG x0 = x < 0 ? 0 : x;
    LONG y0 = y < 0 ? 0 : y;
    LONG x1 = x + w; if (x1 > (LONG)g_scr_w) x1 = (LONG)g_scr_w;
    LONG y1 = y + h; if (y1 > (LONG)g_scr_h) y1 = (LONG)g_scr_h;
    if (x1 <= x0 || y1 <= y0) return;
    if (!g_dirty) {
        g_dirty = TRUE;
        g_dx0 = x0; g_dy0 = y0; g_dx1 = x1; g_dy1 = y1;
    } else {
        if (x0 < g_dx0) g_dx0 = x0;
        if (y0 < g_dy0) g_dy0 = y0;
        if (x1 > g_dx1) g_dx1 = x1;
        if (y1 > g_dy1) g_dy1 = y1;
    }
}

extern BOOL gfx_has_active_sprites(void);
extern BOOL gfx_get_sprite_dirty_bounds(LONG *x0, LONG *y0, LONG *x1, LONG *y1);
extern void gfx_composite_sprites_before_present(struct BitMap *scr_bm);
extern void gfx_restore_sprites_after_present(struct BitMap *scr_bm);

extern BOOL gfx_composite_active_multiscreen(struct BitMap *dst_bm);
static BOOL g_in_raw_present = FALSE;

void gfx_present(void) {
#ifdef PFS3_FREESTANDING
    if (!g_scr_bm.bm_ARGB) return;
    BOOL has_spr = gfx_has_active_sprites();
    if (!g_dirty && !has_spr) return;
    if (!g_in_raw_present && gfx_composite_active_multiscreen(&g_scr_bm)) {
        gfx_invalidate_rect(0, 0, (LONG)g_scr_w, (LONG)g_scr_h);
    }
    if (has_spr) gfx_composite_sprites_before_present(&g_scr_bm);
    LONG sx0 = 0, sy0 = 0, sx1 = 0, sy1 = 0;
    if (gfx_get_sprite_dirty_bounds(&sx0, &sy0, &sx1, &sy1)) {
        gfx_invalidate_rect(sx0, sy0, sx1 - sx0, sy1 - sy0);
    }
    ULONG visual_flags = g_active_flags & ~GFX_MF_VESA_NATIVE;
    if (g_scr_w != g_phys_w || g_scr_h != g_phys_h || visual_flags != 0 || g_active_depth < 24) {
        pv_w32(KPV_FB_BASE + 0x10, 0);
        pv_w32(KPV_FB_BASE + 0x14, 0);
        pv_w32(KPV_FB_BASE + 0x18, g_scr_w);
        pv_w32(KPV_FB_BASE + 0x1C, g_scr_h);
        pv_w32(KPV_FB_BASE + 0x2C, g_scr_bm.bm_Stride);
        pv_w32(KPV_FB_BASE + 0x28, k68_pv_buf_to_pa(g_scr_bm.bm_ARGB));
        pv_w32(KPV_FB_BASE + 0x0C, 7);
    } else if (g_dirty) {
        LONG w = g_dx1 - g_dx0, h = g_dy1 - g_dy0;
        if (w > 0 && h > 0) {
            ULONG *start = g_scr_bm.bm_ARGB + (ULONG)g_dy0 * g_scr_bm.bm_Stride + (ULONG)g_dx0;
            pv_w32(KPV_FB_BASE + 0x10, (ULONG)g_dx0);
            pv_w32(KPV_FB_BASE + 0x14, (ULONG)g_dy0);
            pv_w32(KPV_FB_BASE + 0x18, (ULONG)w);
            pv_w32(KPV_FB_BASE + 0x1C, (ULONG)h);
            pv_w32(KPV_FB_BASE + 0x2C, g_scr_bm.bm_Stride);
            pv_w32(KPV_FB_BASE + 0x28, k68_pv_buf_to_pa(start));
            pv_w32(KPV_FB_BASE + 0x0C, 4);
        }
    }
    if (has_spr) gfx_restore_sprites_after_present(&g_scr_bm);
#endif
    g_dirty = FALSE;
}

void gfx_present_full(void) {
    gfx_invalidate_rect(0, 0, (LONG)g_scr_w, (LONG)g_scr_h);
    gfx_present();
}

void gfx_present_full_raw(void) {
    g_in_raw_present = TRUE;
    gfx_present_full();
    g_in_raw_present = FALSE;
}

void InitRastPort(struct RastPort *rp) {
    if (!rp) return;
    wb_memset(rp, 0, sizeof(*rp));
    rp->BitMap = gfx_get_screen_bm();
    rp->ColorMap = g_global_cm ? g_global_cm : GetColorMap(256);
    rp->FgPen = 1;
    rp->BgPen = 0;
    rp->DrawMode = JAM1;
}

ULONG gfx_pen_to_argb(const struct RastPort *rp, ULONG pen) {
    const struct ColorMap *cm = (rp && rp->ColorMap) ? rp->ColorMap : g_global_cm;
    if (cm && pen < cm->Count) return cm->ColorTable[pen];
    return g_preset_os31[pen & 7U];
}

void SetAPen(struct RastPort *rp, ULONG pen) { if (rp) { rp->FgPen = (UBYTE)pen; rp->UseFgARGB = FALSE; } }
void SetBPen(struct RastPort *rp, ULONG pen) { if (rp) rp->BgPen = (UBYTE)pen; }
void SetDrMd(struct RastPort *rp, ULONG mode) { if (rp) rp->DrawMode = (UBYTE)mode; }
void SetABPenDrMd(struct RastPort *rp, ULONG a, ULONG b, ULONG m) {
    if (!rp) return;
    rp->FgPen = (UBYTE)a; rp->BgPen = (UBYTE)b; rp->DrawMode = (UBYTE)m; rp->UseFgARGB = FALSE;
}
ULONG GetAPen(const struct RastPort *rp) { return rp ? (ULONG)rp->FgPen : 0U; }
ULONG GetBPen(const struct RastPort *rp) { return rp ? (ULONG)rp->BgPen : 0U; }
ULONG GetDrMd(const struct RastPort *rp) { return rp ? (ULONG)rp->DrawMode : 0U; }
void SetRast(struct RastPort *rp, ULONG pen) {
    if (!rp || !rp->BitMap) return;
    gfx_fill_rect_argb(rp, -rp->OriginX, -rp->OriginY, (LONG)rp->BitMap->bm_Width, (LONG)rp->BitMap->bm_Height, gfx_pen_to_argb(rp, pen));
}
void EraseRect(struct RastPort *rp, LONG xMin, LONG yMin, LONG xMax, LONG yMax) {
    if (!rp) return;
    gfx_fill_rect_argb(rp, xMin, yMin, xMax - xMin + 1, yMax - yMin + 1, gfx_pen_to_argb(rp, rp->BgPen));
}
void gfx_set_fg_argb(struct RastPort *rp, ULONG argb) { if (rp) { rp->UseFgARGB = TRUE; rp->FgARGB = argb; } }
void gfx_set_bg_argb(struct RastPort *rp, ULONG argb) { if (rp) rp->BgARGB = argb; }
void gfx_clear_argb_override(struct RastPort *rp) { if (rp) rp->UseFgARGB = FALSE; }

static struct TextFont *g_res_fonts[32];
static int g_res_font_cnt = 0;

int font_resident_list_count(void) { return g_res_font_cnt; }
struct TextFont *font_resident_list_get(int idx) {
    return (idx >= 0 && idx < g_res_font_cnt) ? g_res_fonts[idx] : NULL;
}

void AddFont(struct TextFont *tf) {
    if (!tf) return;
    for (int i = 0; i < g_res_font_cnt; i++) {
        if (g_res_fonts[i] == tf) return;
    }
    if (g_res_font_cnt < 32) g_res_fonts[g_res_font_cnt++] = tf;
}

void RemFont(struct TextFont *tf) {
    if (!tf) return;
    for (int i = 0; i < g_res_font_cnt; i++) {
        if (g_res_fonts[i] == tf) {
            for (int j = i; j + 1 < g_res_font_cnt; j++) g_res_fonts[j] = g_res_fonts[j + 1];
            g_res_font_cnt--;
            return;
        }
    }
}

void StripFont(struct TextFont *tf) {
    if (!tf) return;
    tf->tf_Style &= (UBYTE)~FSF_TAGGED;
}

ULONG ExtendFont(struct TextFont *tf, const struct TagItem *fontTags) {
    (void)fontTags;
    if (!tf) return 0;
    return 1;
}

void SetFont(struct RastPort *rp, struct TextFont *tf) {
    if (!rp || !tf) return;
    rp->Font = tf;
    rp->TxHeight = tf->tf_YSize;
    rp->TxWidth = tf->tf_XSize;
    rp->TxBaseline = tf->tf_Baseline;
}

ULONG AskSoftStyle(struct RastPort *rp) {
    ULONG all = FSF_BOLD | FSF_ITALIC | FSF_UNDERLINED | FSF_EXTENDED;
    if (!rp || !rp->Font) return all;
    return all & ~((ULONG)rp->Font->tf_Style & (FSF_BOLD | FSF_ITALIC));
}

ULONG SetSoftStyle(struct RastPort *rp, ULONG style, ULONG enable) {
    if (!rp) return 0;
    ULONG mask = enable & AskSoftStyle(rp);
    rp->AlgoStyle = (UBYTE)((rp->AlgoStyle & ~mask) | (style & mask));
    ULONG hard = rp->Font ? (ULONG)rp->Font->tf_Style : 0;
    return (ULONG)(rp->AlgoStyle | hard);
}

static inline ULONG active_fg(const struct RastPort *rp) {
    return rp->UseFgARGB ? rp->FgARGB : gfx_pen_to_argb(rp, rp->FgPen);
}

static inline BOOL bm_is_rtg(const struct BitMap *bm) {
    return (bm && (bm->Flags & BMF_RTG_ARGB32) && bm->bm_ARGB) ? TRUE : FALSE;
}

static ULONG bm_planar_read_pen(const struct BitMap *bm, LONG x, LONG y) {
    if (!bm || x < 0 || y < 0 || y >= (LONG)bm->Rows || (x >> 3) >= (LONG)bm->BytesPerRow) return 0;
    ULONG depth = (bm->Depth > 8) ? 8U : (ULONG)bm->Depth;
    ULONG byte_off = (ULONG)y * (ULONG)bm->BytesPerRow + (ULONG)(x >> 3);
    UBYTE bit_mask = (UBYTE)(0x80U >> (x & 7));
    ULONG pen = 0;
    for (ULONG p = 0; p < depth; p++) {
        const UBYTE *pl = bm->Planes[p];
        if (pl == (const UBYTE *)(uintptr_t)0xFFFFFFFFUL) {
            pen |= (1UL << p);
        } else if (pl && (pl[byte_off] & bit_mask)) {
            pen |= (1UL << p);
        }
    }
    return pen;
}

static void bm_planar_write_pen(struct BitMap *bm, LONG x, LONG y, ULONG pen, UBYTE draw_mode) {
    if (!bm || x < 0 || y < 0 || y >= (LONG)bm->Rows || (x >> 3) >= (LONG)bm->BytesPerRow) return;
    ULONG depth = (bm->Depth > 8) ? 8U : (ULONG)bm->Depth;
    ULONG byte_off = (ULONG)y * (ULONG)bm->BytesPerRow + (ULONG)(x >> 3);
    UBYTE bit_mask = (UBYTE)(0x80U >> (x & 7));
    for (ULONG p = 0; p < depth; p++) {
        UBYTE *pl = bm->Planes[p];
        if (!pl || pl == (UBYTE *)(uintptr_t)0xFFFFFFFFUL) continue;
        if (draw_mode & COMPLEMENT) {
            pl[byte_off] ^= bit_mask;
        } else if ((pen >> p) & 1U) {
            pl[byte_off] |= bit_mask;
        } else {
            pl[byte_off] &= (UBYTE)~bit_mask;
        }
    }
}

static ULONG argb_to_pen(const struct RastPort *rp, ULONG argb) {
    const struct ColorMap *cm = (rp && rp->ColorMap) ? rp->ColorMap : g_global_cm;
    ULONG cnt = (cm && cm->Count) ? (cm->Count < 16U ? (ULONG)cm->Count : 16U) : 8U;
    LONG sr = (LONG)((argb >> 16) & 0xFFU);
    LONG sg = (LONG)((argb >> 8) & 0xFFU);
    LONG sb = (LONG)(argb & 0xFFU);
    ULONG best = 0;
    LONG best_d = 0x7FFFFFFF;
    for (ULONG i = 0; i < cnt; i++) {
        ULONG c = cm ? cm->ColorTable[i] : g_preset_os31[i & 7U];
        if ((c & 0x00FFFFFFU) == (argb & 0x00FFFFFFU)) return i;
        LONG dr = sr - (LONG)((c >> 16) & 0xFFU);
        LONG dg = sg - (LONG)((c >> 8) & 0xFFU);
        LONG db = sb - (LONG)(c & 0xFFU);
        LONG d = dr * dr + dg * dg + db * db;
        if (d < best_d) { best_d = d; best = i; }
    }
    return best;
}

static inline BOOL clip_rect(const struct RastPort *rp, LONG *x0, LONG *y0, LONG *x1, LONG *y1) {
    if (!rp || !bm_is_rtg(rp->BitMap)) return FALSE;
    LONG bx0 = 0, by0 = 0, bx1 = (LONG)rp->BitMap->bm_Width, by1 = (LONG)rp->BitMap->bm_Height;
    if (rp->HasClip) {
        if (rp->ClipBounds.MinX > bx0) bx0 = rp->ClipBounds.MinX;
        if (rp->ClipBounds.MinY > by0) by0 = rp->ClipBounds.MinY;
        if (rp->ClipBounds.MaxX + 1 < bx1) bx1 = rp->ClipBounds.MaxX + 1;
        if (rp->ClipBounds.MaxY + 1 < by1) by1 = rp->ClipBounds.MaxY + 1;
    }
    if (*x0 < bx0) *x0 = bx0;
    if (*y0 < by0) *y0 = by0;
    if (*x1 > bx1) *x1 = bx1;
    if (*y1 > by1) *y1 = by1;
    return (*x1 > *x0 && *y1 > *y0);
}

static inline void put_px_clip(struct RastPort *rp, LONG x, LONG y, ULONG argb) {
    if (!rp || !bm_is_rtg(rp->BitMap)) return;
    if (x < 0 || y < 0 || x >= (LONG)rp->BitMap->bm_Width || y >= (LONG)rp->BitMap->bm_Height) return;
    if (rp->HasClip) {
        if (x < rp->ClipBounds.MinX || x > rp->ClipBounds.MaxX ||
            y < rp->ClipBounds.MinY || y > rp->ClipBounds.MaxY) return;
    }
    if (rp->Layer && !Layer_PointVisible(rp->Layer, x, y)) return;
    ULONG *px = &rp->BitMap->bm_ARGB[(ULONG)y * rp->BitMap->bm_Stride + (ULONG)x];
    if (rp->DrawMode & COMPLEMENT) {
        *px = 0xFF000000U | ((~(*px)) & 0x00FFFFFFU);
    } else {
        *px = argb;
    }
}

static inline ULONG blend_argb(ULONG dst, ULONG src, UBYTE alpha) {
    if (alpha == 0) return dst;
    if (alpha == 255) return src | 0xFF000000U;
    ULONG inv = 255U - alpha;
    ULONG r = (((src >> 16) & 0xFFU) * alpha + ((dst >> 16) & 0xFFU) * inv + 127U) / 255U;
    ULONG g = (((src >> 8)  & 0xFFU) * alpha + ((dst >> 8)  & 0xFFU) * inv + 127U) / 255U;
    ULONG b = ((src & 0xFFU) * alpha + (dst & 0xFFU) * inv + 127U) / 255U;
    return 0xFF000000U | (r << 16) | (g << 8) | b;
}

LONG WritePixel(struct RastPort *rp, LONG x, LONG y) {
    if (!rp || !rp->BitMap) return -1;
    x += rp->OriginX; y += rp->OriginY;
    if (!bm_is_rtg(rp->BitMap)) {
        bm_planar_write_pen(rp->BitMap, x, y, rp->FgPen, rp->DrawMode);
        return 0;
    }
    put_px_clip(rp, x, y, active_fg(rp));
    gfx_invalidate_rect(x, y, 1, 1);
    return 0;
}

LONG ReadPixel(struct RastPort *rp, LONG x, LONG y) {
    if (!rp || !rp->BitMap) return -1;
    x += rp->OriginX; y += rp->OriginY;
    if (!bm_is_rtg(rp->BitMap)) {
        return (LONG)bm_planar_read_pen(rp->BitMap, x, y);
    }
    if (x < 0 || y < 0 || x >= (LONG)rp->BitMap->bm_Width || y >= (LONG)rp->BitMap->bm_Height) return -1;
    return (LONG)rp->BitMap->bm_ARGB[(ULONG)y * rp->BitMap->bm_Stride + (ULONG)x];
}

void Move(struct RastPort *rp, LONG x, LONG y) { if (rp) { rp->cp_x = (WORD)x; rp->cp_y = (WORD)y; } }

void gfx_draw_line_argb(struct RastPort *rp, LONG x0, LONG y0, LONG x1, LONG y1, ULONG argb) {
    if (!rp) return;
    x0 += rp->OriginX; y0 += rp->OriginY;
    x1 += rp->OriginX; y1 += rp->OriginY;
    LONG dx = x1 - x0; if (dx < 0) dx = -dx;
    LONG sx = x0 < x1 ? 1 : -1;
    LONG dy = y1 - y0; if (dy > 0) dy = -dy;
    LONG sy = y0 < y1 ? 1 : -1;
    LONG err = dx + dy;
    LONG minx = x0 < x1 ? x0 : x1, miny = y0 < y1 ? y0 : y1;
    LONG maxx = x0 > x1 ? x0 : x1, maxy = y0 > y1 ? y0 : y1;
    for (;;) {
        put_px_clip(rp, x0, y0, argb);
        if (x0 == x1 && y0 == y1) break;
        LONG e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
    gfx_invalidate_rect(minx, miny, maxx - minx + 1, maxy - miny + 1);
}

void Draw(struct RastPort *rp, LONG x, LONG y) {
    if (!rp) return;
    if (rp->BitMap && !bm_is_rtg(rp->BitMap)) {
        LONG x0 = (LONG)rp->cp_x + rp->OriginX, y0 = (LONG)rp->cp_y + rp->OriginY;
        LONG x1 = x + rp->OriginX, y1 = y + rp->OriginY;
        LONG dx = x1 - x0; if (dx < 0) dx = -dx;
        LONG sx = x0 < x1 ? 1 : -1;
        LONG dy = y1 - y0; if (dy > 0) dy = -dy;
        LONG sy = y0 < y1 ? 1 : -1;
        LONG err = dx + dy;
        for (;;) {
            bm_planar_write_pen(rp->BitMap, x0, y0, rp->FgPen, rp->DrawMode);
            if (x0 == x1 && y0 == y1) break;
            LONG e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }
        rp->cp_x = (WORD)x; rp->cp_y = (WORD)y;
        return;
    }
    gfx_draw_line_argb(rp, rp->cp_x, rp->cp_y, x, y, active_fg(rp));
    rp->cp_x = (WORD)x; rp->cp_y = (WORD)y;
}

void gfx_fill_rect_argb(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, ULONG argb) {
    if (!rp || w <= 0 || h <= 0) return;
    if (rp->BitMap && !bm_is_rtg(rp->BitMap)) {
        LONG ox = rp->OriginX, oy = rp->OriginY;
        ULONG pen = argb_to_pen(rp, argb);
        LONG x0 = x + ox, y0 = y + oy;
        LONG x1 = x0 + w, y1 = y0 + h;
        for (LONG py = y0; py < y1; py++) {
            for (LONG px = x0; px < x1; px++) {
                bm_planar_write_pen(rp->BitMap, px, py, pen, rp->DrawMode);
            }
        }
        return;
    }
    LONG x0 = x + rp->OriginX, y0 = y + rp->OriginY;
    LONG x1 = x0 + w, y1 = y0 + h;
    if (!clip_rect(rp, &x0, &y0, &x1, &y1)) return;
    ULONG stride = rp->BitMap->bm_Stride;
    if (!rp->Layer && !(rp->DrawMode & COMPLEMENT)) {
        LONG rw = x1 - x0, rh = y1 - y0;
#ifdef PFS3_FREESTANDING
        if (rw * rh >= 64 && xexp_ready(XEXP_CAP_INTUITION) &&
            xexp_k_call(XEXP_OP_FILL_RECT, NULL, rp->BitMap->bm_ARGB,
                        stride, (uint32_t)x0, (uint32_t)y0, (uint32_t)rw, (uint32_t)rh, argb, 0, 0) == 0U) {
            goto done_fill;
        }
#endif
        if (rw * rh < 256 || !gfx_pv_fill_rect(rp->BitMap->bm_ARGB, stride, x0, y0, rw, rh, argb)) {
            for (LONG py = y0; py < y1; py++) {
                ULONG *row = rp->BitMap->bm_ARGB + (ULONG)py * stride;
                for (LONG px = x0; px < x1; px++) row[px] = argb;
            }
        }
    } else if (rp->Layer && !(rp->DrawMode & COMPLEMENT)) {
        for (struct ClipRect *cr = rp->Layer->ClipRect; cr; cr = cr->Next) {
            if (cr->lobs) continue;
            LONG rx0 = cr->bounds.MinX > x0 ? cr->bounds.MinX : x0;
            LONG ry0 = cr->bounds.MinY > y0 ? cr->bounds.MinY : y0;
            LONG rx1 = (cr->bounds.MaxX + 1) < x1 ? (cr->bounds.MaxX + 1) : x1;
            LONG ry1 = (cr->bounds.MaxY + 1) < y1 ? (cr->bounds.MaxY + 1) : y1;
            if (rx1 <= rx0 || ry1 <= ry0) continue;
            LONG rw = rx1 - rx0, rh = ry1 - ry0;
#ifdef PFS3_FREESTANDING
            if (rw * rh >= 64 && xexp_ready(XEXP_CAP_INTUITION) &&
                xexp_k_call(XEXP_OP_FILL_RECT, NULL, rp->BitMap->bm_ARGB,
                            stride, (uint32_t)rx0, (uint32_t)ry0, (uint32_t)rw, (uint32_t)rh, argb, 0, 0) == 0U) {
                continue;
            }
#endif
            if (rw * rh < 256 || !gfx_pv_fill_rect(rp->BitMap->bm_ARGB, stride, rx0, ry0, rw, rh, argb)) {
                for (LONG py = ry0; py < ry1; py++) {
                    ULONG *row = rp->BitMap->bm_ARGB + (ULONG)py * stride;
                    for (LONG px = rx0; px < rx1; px++) row[px] = argb;
                }
            }
        }
    } else {
        for (LONG py = y0; py < y1; py++) {
            for (LONG px = x0; px < x1; px++) put_px_clip(rp, px, py, argb);
        }
    }
#ifdef PFS3_FREESTANDING
done_fill:
#endif
    gfx_invalidate_rect(x0, y0, x1 - x0, y1 - y0);
}

void RectFill(struct RastPort *rp, LONG xMin, LONG yMin, LONG xMax, LONG yMax) {
    if (!rp) return;
    if (rp->BitMap && !bm_is_rtg(rp->BitMap)) {
        LONG ox = rp->OriginX, oy = rp->OriginY;
        for (LONG py = yMin; py <= yMax; py++) {
            for (LONG px = xMin; px <= xMax; px++) {
                bm_planar_write_pen(rp->BitMap, px + ox, py + oy, rp->FgPen, rp->DrawMode);
            }
        }
        return;
    }
    gfx_fill_rect_argb(rp, xMin, yMin, xMax - xMin + 1, yMax - yMin + 1, active_fg(rp));
}

void gfx_draw_bevel(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, BOOL recessed, ULONG shine, ULONG shadow) {
    if (!rp || w < 2 || h < 2) return;
    ULONG top = recessed ? shadow : shine;
    ULONG bot = recessed ? shine : shadow;
    gfx_fill_rect_argb(rp, x, y, w, 1, top);
    gfx_fill_rect_argb(rp, x, y, 1, h, top);
    gfx_fill_rect_argb(rp, x, y + h - 1, w, 1, bot);
    gfx_fill_rect_argb(rp, x + w - 1, y, 1, h, bot);
}

static inline ULONG clamp_u8_int(int v) {
    if (v < 0) return 0U;
    if (v > 255) return 255U;
    return (ULONG)v;
}

ULONG gfx_argb_shade(ULONG argb, int delta) {
    int r = (int)((argb >> 16) & 0xFFU) + delta;
    int g = (int)((argb >> 8)  & 0xFFU) + delta;
    int b = (int)(argb & 0xFFU) + delta;
    return 0xFF000000U | (clamp_u8_int(r) << 16) | (clamp_u8_int(g) << 8) | clamp_u8_int(b);
}

int gfx_argb_luma(ULONG argb) {
    int r = (int)((argb >> 16) & 0xFFU);
    int g = (int)((argb >> 8)  & 0xFFU);
    int b = (int)(argb & 0xFFU);
    return (r * 3 + g * 6 + b) / 10;
}

void gfx_fill_gradient_v_argb(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, ULONG top_argb, ULONG bot_argb) {
    if (!rp || w <= 0 || h <= 0) return;
    if (h == 1 || (top_argb & 0x00FFFFFFU) == (bot_argb & 0x00FFFFFFU)) {
        gfx_fill_rect_argb(rp, x, y, w, h, top_argb | 0xFF000000U);
        return;
    }
    int r0 = (int)((top_argb >> 16) & 0xFFU);
    int g0 = (int)((top_argb >> 8)  & 0xFFU);
    int b0 = (int)(top_argb & 0xFFU);
    int dr = (int)((bot_argb >> 16) & 0xFFU) - r0;
    int dg = (int)((bot_argb >> 8)  & 0xFFU) - g0;
    int db = (int)(bot_argb & 0xFFU) - b0;
    LONG denom = h - 1;
    for (LONG row = 0; row < h; row++) {
        ULONG r = clamp_u8_int(r0 + (dr * (int)row) / (int)denom);
        ULONG g = clamp_u8_int(g0 + (dg * (int)row) / (int)denom);
        ULONG b = clamp_u8_int(b0 + (db * (int)row) / (int)denom);
        gfx_fill_rect_argb(rp, x, y + row, w, 1, 0xFF000000U | (r << 16) | (g << 8) | b);
    }
}

void gfx_draw_rect_xor(LONG x, LONG y, LONG w, LONG h) {
    struct RastPort rp; InitRastPort(&rp);
    SetDrMd(&rp, COMPLEMENT);
    gfx_draw_line_argb(&rp, x, y, x + w, y, 0xFFFFFFFFU);
    gfx_draw_line_argb(&rp, x, y + h, x + w, y + h, 0xFFFFFFFFU);
    gfx_draw_line_argb(&rp, x, y, x, y + h, 0xFFFFFFFFU);
    gfx_draw_line_argb(&rp, x + w, y, x + w, y + h, 0xFFFFFFFFU);
}

void gfx_draw_pattern_rect(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, int pattern_id, ULONG c0, ULONG c1) {
    if (!rp || w <= 0 || h <= 0) return;
    if (pattern_id == 0) { gfx_fill_rect_argb(rp, x, y, w, h, c0); return; }
    LONG x0 = x + rp->OriginX, y0 = y + rp->OriginY;
    LONG x1 = x0 + w, y1 = y0 + h;
    if (!clip_rect(rp, &x0, &y0, &x1, &y1)) return;
    ULONG stride = rp->BitMap->bm_Stride;
    if (rp->Layer) {
        for (LONG py = y0; py < y1; py++) {
            ULONG *row = rp->BitMap->bm_ARGB + (ULONG)py * stride;
            for (LONG px = x0; px < x1; px++) {
                if (!Layer_PointVisible(rp->Layer, px, py)) continue;
                BOOL alt = FALSE;
                if (pattern_id == 1) alt = (((py & 15) == 0) || ((px & 15) == 0));
                else if (pattern_id == 2) alt = (((px ^ py) & 1) != 0);
                else if (pattern_id == 3) alt = (((px + py) & 7) == 0 || ((px - py) & 7) == 0);
                else if (pattern_id == 4) alt = ((py & 3) == 0);
                row[px] = alt ? c1 : c0;
            }
        }
        gfx_invalidate_rect(x0, y0, x1 - x0, y1 - y0);
        return;
    }
    if (pattern_id == 1) {
        for (LONG py = y0; py < y1; py++) {
            ULONG *row = rp->BitMap->bm_ARGB + (ULONG)py * stride;
            if ((py & 15) == 0) {
                for (LONG px = x0; px < x1; px++) row[px] = c1;
            } else {
                for (LONG px = x0; px < x1; px++) row[px] = c0;
                LONG first = (x0 + 15) & ~15L;
                for (LONG px = first; px < x1; px += 16) row[px] = c1;
            }
        }
        gfx_invalidate_rect(x0, y0, x1 - x0, y1 - y0);
        return;
    }
    for (LONG py = y0; py < y1; py++) {
        ULONG *row = rp->BitMap->bm_ARGB + (ULONG)py * stride;
        for (LONG px = x0; px < x1; px++) {
            BOOL alt = FALSE;
            if (pattern_id == 2) alt = (((px ^ py) & 1) != 0);                     /* classic dither */
            else if (pattern_id == 3) alt = (((px + py) & 7) == 0 || ((px - py) & 7) == 0); /* linen */
            else if (pattern_id == 4) alt = ((py & 3) == 0);                            /* subtle stripes */
            row[px] = alt ? c1 : c0;
        }
    }
    gfx_invalidate_rect(x0, y0, x1 - x0, y1 - y0);
}

void DrawEllipse(struct RastPort *rp, LONG xc, LONG yc, LONG a, LONG b) {
    if (!rp || a <= 0 || b <= 0) return;
    ULONG col = active_fg(rp);
    LONG ox = xc + rp->OriginX, oy = yc + rp->OriginY;
    /* Integer midpoint ellipse approximation */
    LONG x = 0, y = b;
    int64_t a2 = (int64_t)a * a, b2 = (int64_t)b * b;
    int64_t d1 = b2 - a2 * b + (a2 / 4);
    while (b2 * x <= a2 * y) {
        put_px_clip(rp, ox + x, oy + y, col);
        put_px_clip(rp, ox - x, oy + y, col);
        put_px_clip(rp, ox + x, oy - y, col);
        put_px_clip(rp, ox - x, oy - y, col);
        if (d1 < 0) { d1 += b2 * (2 * x + 3); }
        else { d1 += b2 * (2 * x + 3) + a2 * (-2 * y + 2); y--; }
        x++;
    }
    int64_t d2 = b2 * (x + 1) * (x + 1) + a2 * (y - 1) * (y - 1) - a2 * b2;
    while (y >= 0) {
        put_px_clip(rp, ox + x, oy + y, col);
        put_px_clip(rp, ox - x, oy + y, col);
        put_px_clip(rp, ox + x, oy - y, col);
        put_px_clip(rp, ox - x, oy - y, col);
        if (d2 > 0) { d2 += a2 * (-2 * y + 3); }
        else { d2 += b2 * (2 * x + 2) + a2 * (-2 * y + 3); x++; }
        y--;
    }
    gfx_invalidate_rect(ox - a, oy - b, a * 2 + 1, b * 2 + 1);
}

static struct AreaInfo g_area_fallback;

void AreaMove(struct RastPort *rp, LONG x, LONG y) {
    if (!rp) return;
    g_area_fallback.count = 1;
    g_area_fallback.x[0] = g_area_fallback.start_x = (WORD)x;
    g_area_fallback.y[0] = g_area_fallback.start_y = (WORD)y;
}
void AreaDraw(struct RastPort *rp, LONG x, LONG y) {
    if (!rp || g_area_fallback.count >= RP_MAX_AREA_PTS) return;
    g_area_fallback.x[g_area_fallback.count] = (WORD)x;
    g_area_fallback.y[g_area_fallback.count] = (WORD)y;
    g_area_fallback.count++;
}
void AreaEnd(struct RastPort *rp) {
    if (!rp || g_area_fallback.count < 3) return;
    int n = g_area_fallback.count;
    LONG miny = 9999, maxy = -9999;
    for (int i = 0; i < n; i++) {
        if (g_area_fallback.y[i] < miny) miny = g_area_fallback.y[i];
        if (g_area_fallback.y[i] > maxy) maxy = g_area_fallback.y[i];
    }
    ULONG col = active_fg(rp);
    LONG xs[RP_MAX_AREA_PTS];
    for (LONG y = miny; y <= maxy; y++) {
        int nx = 0;
        for (int i = 0, j = n - 1; i < n; j = i++) {
            LONG yi = g_area_fallback.y[i], yj = g_area_fallback.y[j];
            if ((yi <= y && yj > y) || (yj <= y && yi > y)) {
                xs[nx++] = g_area_fallback.x[i] + ((y - yi) * (g_area_fallback.x[j] - g_area_fallback.x[i])) / (yj - yi);
            }
        }
        for (int a = 1; a < nx; a++) { LONG k = xs[a], b = a - 1; while (b >= 0 && xs[b] > k) { xs[b+1] = xs[b]; b--; } xs[b+1] = k; }
        for (int a = 0; a + 1 < nx; a += 2) {
            gfx_fill_rect_argb(rp, xs[a], y, xs[a + 1] - xs[a] + 1, 1, col);
        }
    }
    g_area_fallback.count = 0;
}

static ULONG rtg_apply_minterm(ULONG sp, ULONG dp, ULONG mt_hi, ULONG bg) {
    switch (mt_hi) {
        case 0x00U: return bg;
        case 0x30U: return 0xFF000000U | ((~sp) & 0x00FFFFFFU);
        case 0x50U: return 0xFF000000U | ((~dp) & 0x00FFFFFFU);
        case 0x60U: return 0xFF000000U | ((sp ^ dp) & 0x00FFFFFFU);
        case 0x80U: return 0xFF000000U | ((sp & dp) & 0x00FFFFFFU);
        case 0xC0U: return sp;
        case 0xE0U: return ((sp >> 24) == 0) ? dp : (0xFF000000U | ((sp | dp) & 0x00FFFFFFU));
        case 0xF0U: return 0xFFFFFFFFU;
        default:    return sp;
    }
}

LONG BltBitMapMask(const struct BitMap *src, LONG xs, LONG ys, struct BitMap *dst, LONG xd, LONG yd, LONG w, LONG h, ULONG mt, ULONG mask) {
    gfx_flush_hw_blitter();
    if (!src || !dst || w <= 0 || h <= 0) return 0;
    BOOL src_rtg = bm_is_rtg(src);
    BOOL dst_rtg = bm_is_rtg(dst);
    ULONG mt_hi = mt & 0xF0U;

    if (src_rtg && dst_rtg) {
        if (xs < 0) { xd -= xs; w += xs; xs = 0; }
        if (ys < 0) { yd -= ys; h += ys; ys = 0; }
        if (xd < 0) { xs -= xd; w += xd; xd = 0; }
        if (yd < 0) { ys -= yd; h += yd; yd = 0; }
        if (xs + w > (LONG)src->bm_Width)  w = (LONG)src->bm_Width  - xs;
        if (xd + w > (LONG)dst->bm_Width)  w = (LONG)dst->bm_Width  - xd;
        if (ys + h > (LONG)src->bm_Height) h = (LONG)src->bm_Height - ys;
        if (yd + h > (LONG)dst->bm_Height) h = (LONG)dst->bm_Height - yd;
        if (w <= 0 || h <= 0) return 0;
        ULONG bg = gfx_pen_to_argb(NULL, 0);
        if (w * h >= 256 && ((mask & 0xFFU) == 0xFFU)) {
            if (gfx_pv_blit_argb(src->bm_ARGB, src->bm_Stride, xs, ys,
                                 dst->bm_ARGB, dst->bm_Stride, xd, yd,
                                 w, h, mt_hi, bg)) {
                return (LONG)h;
            }
        }
        LONG r_start = 0, r_end = h, r_step = 1;
        LONG c_start = 0, c_end = w, c_step = 1;
        if (src == dst) {
            if (yd > ys) { r_start = h - 1; r_end = -1; r_step = -1; }
            else if (yd == ys && xd > xs) { c_start = w - 1; c_end = -1; c_step = -1; }
        }
        for (LONG r = r_start; r != r_end; r += r_step) {
            const ULONG *sr = src->bm_ARGB + (ULONG)(ys + r) * src->bm_Stride + (ULONG)xs;
            ULONG       *dr = dst->bm_ARGB + (ULONG)(yd + r) * dst->bm_Stride + (ULONG)xd;
            if (mt_hi == 0xC0U && c_step == 1 && (src != dst || yd != ys)) {
                wb_memcpy(dr, sr, (size_t)w * 4U);
            } else {
                for (LONG c = c_start; c != c_end; c += c_step) {
                    dr[c] = rtg_apply_minterm(sr[c], dr[c], mt_hi, bg);
                }
            }
        }
        return (LONG)h;
    }

    LONG r_start = 0, r_end = h, r_step = 1;
    LONG c_start = 0, c_end = w, c_step = 1;
    if (src == dst) {
        if (yd > ys) { r_start = h - 1; r_end = -1; r_step = -1; }
        else if (yd == ys && xd > xs) { c_start = w - 1; c_end = -1; c_step = -1; }
    }

    if (!src_rtg && !dst_rtg) {
        ULONG sd = (src->Depth > 8) ? 8U : (ULONG)src->Depth;
        ULONG dd = (dst->Depth > 8) ? 8U : (ULONG)dst->Depth;
        LONG planes_hit = 0;
        if (mt_hi == 0xC0U && ((xs & 7) == 0) && ((xd & 7) == 0) && ((w & 7) == 0) &&
            xs >= 0 && ys >= 0 && xd >= 0 && yd >= 0 &&
            (ys + h) <= (LONG)src->Rows && (yd + h) <= (LONG)dst->Rows &&
            ((xs + w) >> 3) <= (LONG)src->BytesPerRow && ((xd + w) >> 3) <= (LONG)dst->BytesPerRow) {
            size_t nb = (size_t)(w >> 3);
            for (ULONG p = 0; p < dd; p++) {
                if (!((mask >> p) & 1U)) continue;
                UBYTE *dpl = dst->Planes[p];
                if (!dpl || dpl == (UBYTE *)(uintptr_t)0xFFFFFFFFUL) continue;
                const UBYTE *spl = (p < sd) ? src->Planes[p] : NULL;
                for (LONG r = r_start; r != r_end; r += r_step) {
                    UBYTE *drow = dpl + (ULONG)(yd + r) * (ULONG)dst->BytesPerRow + (ULONG)(xd >> 3);
                    if (!spl) wb_memset(drow, 0, nb);
                    else if (spl == (const UBYTE *)(uintptr_t)0xFFFFFFFFUL) wb_memset(drow, 0xFF, nb);
                    else {
                        const UBYTE *srow = spl + (ULONG)(ys + r) * (ULONG)src->BytesPerRow + (ULONG)(xs >> 3);
                        if (drow == srow) continue;
                        if (drow > srow && drow < srow + nb) {
                            for (size_t bi = nb; bi > 0; bi--) drow[bi - 1] = srow[bi - 1];
                        } else {
                            wb_memcpy(drow, srow, nb);
                        }
                    }
                }
                planes_hit++;
            }
            return planes_hit;
        }
        for (ULONG p = 0; p < dd; p++) {
            if (!((mask >> p) & 1U)) continue;
            UBYTE *dpl = dst->Planes[p];
            if (!dpl || dpl == (UBYTE *)(uintptr_t)0xFFFFFFFFUL) continue;
            planes_hit++;
            const UBYTE *spl = (p < sd) ? src->Planes[p] : NULL;
            for (LONG r = r_start; r != r_end; r += r_step) {
                LONG sy = ys + r, dy = yd + r;
                if (sy < 0 || dy < 0 || sy >= (LONG)src->Rows || dy >= (LONG)dst->Rows) continue;
                for (LONG c = c_start; c != c_end; c += c_step) {
                    LONG sx = xs + c, dx = xd + c;
                    if (sx < 0 || dx < 0 || (sx >> 3) >= (LONG)src->BytesPerRow || (dx >> 3) >= (LONG)dst->BytesPerRow) continue;
                    ULONG s_off = (ULONG)sy * (ULONG)src->BytesPerRow + (ULONG)(sx >> 3);
                    ULONG d_off = (ULONG)dy * (ULONG)dst->BytesPerRow + (ULONG)(dx >> 3);
                    UBYTE s_msk = (UBYTE)(0x80U >> (sx & 7));
                    UBYTE d_msk = (UBYTE)(0x80U >> (dx & 7));
                    ULONG sb = 0;
                    if (spl == (const UBYTE *)(uintptr_t)0xFFFFFFFFUL) sb = 1U;
                    else if (spl && (spl[s_off] & s_msk)) sb = 1U;
                    ULONG db = (dpl[d_off] & d_msk) ? 1U : 0U;
                    ULONG out_bit = (mt >> (4U + (sb << 1) + db)) & 1U;
                    if (out_bit) dpl[d_off] |= d_msk;
                    else dpl[d_off] &= (UBYTE)~d_msk;
                }
            }
        }
        return planes_hit;
    }

    if (!src_rtg && dst_rtg) {
        ULONG sd = (src->Depth > 8) ? 8U : (ULONG)src->Depth;
        ULONG pmask = (1UL << (sd ? sd : 1U)) - 1UL;
        ULONG bg = gfx_pen_to_argb(NULL, 0);
        ULONG lut[256];
        for (ULONG pi = 0; pi < 256U; pi++) lut[pi] = gfx_pen_to_argb(NULL, pi);
        for (LONG r = r_start; r != r_end; r += r_step) {
            LONG sy = ys + r, dy = yd + r;
            if (sy < 0 || dy < 0 || sy >= (LONG)src->Rows || dy >= (LONG)dst->bm_Height) continue;
            for (LONG c = c_start; c != c_end; c += c_step) {
                LONG sx = xs + c, dx = xd + c;
                if (sx < 0 || dx < 0 || (sx >> 3) >= (LONG)src->BytesPerRow || dx >= (LONG)dst->bm_Width) continue;
                ULONG pen = bm_planar_read_pen(src, sx, sy) & mask;
                ULONG *dp = &dst->bm_ARGB[(ULONG)dy * dst->bm_Stride + (ULONG)dx];
                if (mt_hi == 0x00U)      *dp = bg;
                else if (mt_hi == 0x30U) *dp = lut[(pen ^ pmask) & 0xFFU];
                else if (mt_hi == 0x50U) *dp = 0xFF000000U | ((~(*dp)) & 0x00FFFFFFU);
                else if (mt_hi == 0x60U) { if (pen) *dp = 0xFF000000U | ((~(*dp)) & 0x00FFFFFFU); }
                else if (mt_hi == 0x80U) *dp = pen ? (0xFF000000U | ((lut[pen & 0xFFU] & *dp) & 0x00FFFFFFU)) : bg;
                else if (mt_hi == 0xE0U) { if (pen) *dp = lut[pen & 0xFFU]; }
                else if (mt_hi == 0xF0U) *dp = 0xFFFFFFFFU;
                else                     *dp = lut[pen & 0xFFU];
            }
        }
        return (LONG)h;
    }

    /* RTG -> Planar */
    ULONG dd = (dst->Depth > 8) ? 8U : (ULONG)dst->Depth;
    for (LONG r = r_start; r != r_end; r += r_step) {
        LONG sy = ys + r, dy = yd + r;
        if (sy < 0 || dy < 0 || sy >= (LONG)src->bm_Height || dy >= (LONG)dst->Rows) continue;
        for (LONG c = c_start; c != c_end; c += c_step) {
            LONG sx = xs + c, dx = xd + c;
            if (sx < 0 || dx < 0 || sx >= (LONG)src->bm_Width || (dx >> 3) >= (LONG)dst->BytesPerRow) continue;
            ULONG spen = argb_to_pen(NULL, src->bm_ARGB[(ULONG)sy * src->bm_Stride + (ULONG)sx]);
            ULONG d_off = (ULONG)dy * (ULONG)dst->BytesPerRow + (ULONG)(dx >> 3);
            UBYTE d_msk = (UBYTE)(0x80U >> (dx & 7));
            for (ULONG p = 0; p < dd; p++) {
                if (!((mask >> p) & 1U)) continue;
                UBYTE *dpl = dst->Planes[p];
                if (!dpl || dpl == (UBYTE *)(uintptr_t)0xFFFFFFFFUL) continue;
                ULONG sb = (spen >> p) & 1U;
                ULONG db = (dpl[d_off] & d_msk) ? 1U : 0U;
                ULONG out_bit = (mt >> (4U + (sb << 1) + db)) & 1U;
                if (out_bit) dpl[d_off] |= d_msk;
                else dpl[d_off] &= (UBYTE)~d_msk;
            }
        }
    }
    return (LONG)h;
}

LONG BltBitMap(const struct BitMap *src, LONG xs, LONG ys, struct BitMap *dst, LONG xd, LONG yd, LONG w, LONG h, ULONG mt) {
    return BltBitMapMask(src, xs, ys, dst, xd, yd, w, h, mt, 0xFFUL);
}

void BltBitMapRastPort(const struct BitMap *src, LONG xs, LONG ys, struct RastPort *rp, LONG xd, LONG yd, LONG w, LONG h, ULONG mt) {
    gfx_flush_hw_blitter();
    if (!src || !rp || !rp->BitMap || w <= 0 || h <= 0) return;
    if (!bm_is_rtg(rp->BitMap)) {
        BltBitMap(src, xs, ys, rp->BitMap, xd + rp->OriginX, yd + rp->OriginY, w, h, mt);
        return;
    }
    xd += rp->OriginX; yd += rp->OriginY;
    LONG r_start = 0, r_end = h, r_step = 1;
    LONG c_start = 0, c_end = w, c_step = 1;
    if (src == rp->BitMap) {
        if (yd > ys) { r_start = h - 1; r_end = -1; r_step = -1; }
        else if (yd == ys && xd > xs) { c_start = w - 1; c_end = -1; c_step = -1; }
    }
    UBYTE old_dm = rp->DrawMode;
    rp->DrawMode = JAM1;
    ULONG mt_hi = mt & 0xF0U;
    ULONG bg = gfx_pen_to_argb(rp, 0);
    struct BitMap *dbm = rp->BitMap;
    LONG dw = (LONG)dbm->bm_Width, dh = (LONG)dbm->bm_Height;
    if (bm_is_rtg(src)) {
        for (LONG r = r_start; r != r_end; r += r_step) {
            LONG sy = ys + r, dy = yd + r;
            if (sy < 0 || sy >= (LONG)src->bm_Height || dy < 0 || dy >= dh) continue;
            for (LONG c = c_start; c != c_end; c += c_step) {
                LONG sx = xs + c, dx = xd + c;
                if (sx < 0 || sx >= (LONG)src->bm_Width || dx < 0 || dx >= dw) continue;
                ULONG sp = src->bm_ARGB[(ULONG)sy * src->bm_Stride + (ULONG)sx];
                ULONG dp = dbm->bm_ARGB[(ULONG)dy * dbm->bm_Stride + (ULONG)dx];
                put_px_clip(rp, dx, dy, rtg_apply_minterm(sp, dp, mt_hi, bg));
            }
        }
    } else {
        ULONG sd = (src->Depth > 8) ? 8U : (ULONG)src->Depth;
        ULONG pmask = (1UL << (sd ? sd : 1U)) - 1UL;
        for (LONG r = r_start; r != r_end; r += r_step) {
            LONG sy = ys + r, dy = yd + r;
            if (sy < 0 || sy >= (LONG)src->Rows || dy < 0 || dy >= dh) continue;
            for (LONG c = c_start; c != c_end; c += c_step) {
                LONG sx = xs + c, dx = xd + c;
                if (sx < 0 || (sx >> 3) >= (LONG)src->BytesPerRow || dx < 0 || dx >= dw) continue;
                ULONG pen = bm_planar_read_pen(src, sx, sy);
                ULONG dp = dbm->bm_ARGB[(ULONG)dy * dbm->bm_Stride + (ULONG)dx];
                if (mt_hi == 0x00U) {
                    put_px_clip(rp, dx, dy, bg);
                } else if (mt_hi == 0x30U) {
                    put_px_clip(rp, dx, dy, gfx_pen_to_argb(rp, pen ^ pmask));
                } else if (mt_hi == 0x50U) {
                    put_px_clip(rp, dx, dy, 0xFF000000U | ((~dp) & 0x00FFFFFFU));
                } else if (mt_hi == 0x60U) {
                    if (pen != 0) put_px_clip(rp, dx, dy, 0xFF000000U | ((~dp) & 0x00FFFFFFU));
                } else if (mt_hi == 0x80U) {
                    put_px_clip(rp, dx, dy, pen ? (0xFF000000U | ((gfx_pen_to_argb(rp, pen) & dp) & 0x00FFFFFFU)) : bg);
                } else if (mt_hi == 0xE0U) {
                    if (pen != 0) put_px_clip(rp, dx, dy, gfx_pen_to_argb(rp, pen));
                } else if (mt_hi == 0xF0U) {
                    put_px_clip(rp, dx, dy, 0xFFFFFFFFU);
                } else {
                    put_px_clip(rp, dx, dy, gfx_pen_to_argb(rp, pen));
                }
            }
        }
    }
    rp->DrawMode = old_dm;
    gfx_invalidate_rect(xd, yd, w, h);
}

void ClipBlit(struct RastPort *srcRP, LONG xs, LONG ys, struct RastPort *dstRP, LONG xd, LONG yd, LONG w, LONG h, ULONG mt) {
    if (!srcRP || !dstRP) return;
    BltBitMapRastPort(srcRP->BitMap, xs + srcRP->OriginX, ys + srcRP->OriginY, dstRP, xd, yd, w, h, mt);
}

void gfx_blit_argb_opaque(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, const ULONG *src, LONG src_stride) {
    LONG ox, oy, dx0, dy0, dx1, dy1, bm_w, bm_h;
    ULONG dst_stride;
    if (!rp || !src || !rp->BitMap || !rp->BitMap->bm_ARGB || w <= 0 || h <= 0) return;
    if (!src_stride) src_stride = w;
    ox = x + rp->OriginX;
    oy = y + rp->OriginY;
    bm_w = (LONG)rp->BitMap->bm_Width;
    bm_h = (LONG)rp->BitMap->bm_Height;
    dst_stride = rp->BitMap->bm_Stride;
    dx0 = ox; dy0 = oy; dx1 = ox + w; dy1 = oy + h;
    if (dx0 < 0) dx0 = 0;
    if (dy0 < 0) dy0 = 0;
    if (dx1 > bm_w) dx1 = bm_w;
    if (dy1 > bm_h) dy1 = bm_h;
    if (rp->HasClip) {
        if (dx0 < rp->ClipBounds.MinX) dx0 = rp->ClipBounds.MinX;
        if (dy0 < rp->ClipBounds.MinY) dy0 = rp->ClipBounds.MinY;
        if (dx1 > rp->ClipBounds.MaxX + 1) dx1 = rp->ClipBounds.MaxX + 1;
        if (dy1 > rp->ClipBounds.MaxY + 1) dy1 = rp->ClipBounds.MaxY + 1;
    }
    if (dx0 >= dx1 || dy0 >= dy1) return;

    if (!rp->Layer) {
        LONG rw = dx1 - dx0, rh = dy1 - dy0;
        LONG sx0 = dx0 - ox;
#ifdef PFS3_FREESTANDING
        if (rw * rh >= 64 && xexp_ready(XEXP_CAP_INTUITION) &&
            xexp_k_call(XEXP_OP_BLIT_COPY, src, rp->BitMap->bm_ARGB,
                        (uint32_t)src_stride, dst_stride, (uint32_t)rw, (uint32_t)rh,
                        (uint32_t)sx0, (uint32_t)(dy0 - oy), (uint32_t)dx0, (uint32_t)dy0) == 0U) {
            goto done_opaque;
        }
#endif
        if (rw * rh < 256 || !gfx_pv_blit_argb(src, (ULONG)src_stride, sx0, dy0 - oy,
                                               rp->BitMap->bm_ARGB, dst_stride, dx0, dy0,
                                               rw, rh, 0xC0U, 0U)) {
            size_t span_bytes = (size_t)rw * 4U;
            for (LONG dy = dy0; dy < dy1; dy++) {
                const ULONG *srow = src + (ULONG)(dy - oy) * (ULONG)src_stride + (ULONG)sx0;
                ULONG *drow = rp->BitMap->bm_ARGB + (ULONG)dy * dst_stride + (ULONG)dx0;
                wb_memcpy(drow, srow, span_bytes);
            }
        }
#ifdef PFS3_FREESTANDING
done_opaque: ;
#endif
    } else if (!rp->Layer->ClipRegion) {
        const struct Layer *lay = rp->Layer;
        LONG lx0 = dx0, ly0 = dy0, lx1 = dx1, ly1 = dy1;
        if (lx0 < lay->bounds.MinX) lx0 = lay->bounds.MinX;
        if (ly0 < lay->bounds.MinY) ly0 = lay->bounds.MinY;
        if (lx1 > lay->bounds.MaxX + 1) lx1 = lay->bounds.MaxX + 1;
        if (ly1 > lay->bounds.MaxY + 1) ly1 = lay->bounds.MaxY + 1;
        for (const struct ClipRect *cr = lay->ClipRect; cr; cr = cr->Next) {
            if (cr->lobs) continue;
            LONG rx0 = lx0, ry0 = ly0, rx1 = lx1, ry1 = ly1;
            if (rx0 < cr->bounds.MinX) rx0 = cr->bounds.MinX;
            if (ry0 < cr->bounds.MinY) ry0 = cr->bounds.MinY;
            if (rx1 > cr->bounds.MaxX + 1) rx1 = cr->bounds.MaxX + 1;
            if (ry1 > cr->bounds.MaxY + 1) ry1 = cr->bounds.MaxY + 1;
            if (rx0 >= rx1 || ry0 >= ry1) continue;
            LONG rw = rx1 - rx0, rh = ry1 - ry0;
            LONG sx0 = rx0 - ox;
            if (rw * rh < 256 || !gfx_pv_blit_argb(src, (ULONG)src_stride, sx0, ry0 - oy,
                                                   rp->BitMap->bm_ARGB, dst_stride, rx0, ry0,
                                                   rw, rh, 0xC0U, 0U)) {
                size_t span_bytes = (size_t)rw * 4U;
                for (LONG dy = ry0; dy < ry1; dy++) {
                    const ULONG *srow = src + (ULONG)(dy - oy) * (ULONG)src_stride + (ULONG)sx0;
                    ULONG *drow = rp->BitMap->bm_ARGB + (ULONG)dy * dst_stride + (ULONG)rx0;
                    wb_memcpy(drow, srow, span_bytes);
                }
            }
        }
    } else {
        for (LONG dy = dy0; dy < dy1; dy++) {
            const ULONG *srow = src + (ULONG)(dy - oy) * (ULONG)src_stride;
            ULONG *drow = rp->BitMap->bm_ARGB + (ULONG)dy * dst_stride;
            for (LONG dx = dx0; dx < dx1; dx++) {
                if (Layer_PointVisible(rp->Layer, dx, dy)) {
                    drow[dx] = srow[dx - ox];
                }
            }
        }
    }
    gfx_invalidate_rect(dx0, dy0, dx1 - dx0, dy1 - dy0);
}

void gfx_blit_argb_alpha(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, const ULONG *src, LONG src_stride) {
    LONG ox, oy, dx0, dy0, dx1, dy1, bm_w, bm_h;
    ULONG dst_stride;
    if (!rp || !src || !rp->BitMap || !rp->BitMap->bm_ARGB || w <= 0 || h <= 0) return;
    if (!src_stride) src_stride = w;
    ox = x + rp->OriginX;
    oy = y + rp->OriginY;
    bm_w = (LONG)rp->BitMap->bm_Width;
    bm_h = (LONG)rp->BitMap->bm_Height;
    dst_stride = rp->BitMap->bm_Stride;
    dx0 = ox; dy0 = oy; dx1 = ox + w; dy1 = oy + h;
    if (dx0 < 0) dx0 = 0;
    if (dy0 < 0) dy0 = 0;
    if (dx1 > bm_w) dx1 = bm_w;
    if (dy1 > bm_h) dy1 = bm_h;
    if (rp->HasClip) {
        if (dx0 < rp->ClipBounds.MinX) dx0 = rp->ClipBounds.MinX;
        if (dy0 < rp->ClipBounds.MinY) dy0 = rp->ClipBounds.MinY;
        if (dx1 > rp->ClipBounds.MaxX + 1) dx1 = rp->ClipBounds.MaxX + 1;
        if (dy1 > rp->ClipBounds.MaxY + 1) dy1 = rp->ClipBounds.MaxY + 1;
    }
    if (dx0 >= dx1 || dy0 >= dy1) return;

    if (!rp->Layer) {
#ifdef PFS3_FREESTANDING
        LONG rw = dx1 - dx0, rh = dy1 - dy0;
        if (rw * rh >= 64 && xexp_ready(XEXP_CAP_INTUITION) &&
            xexp_k_call(XEXP_OP_BLIT_ALPHA, src, rp->BitMap->bm_ARGB,
                        (uint32_t)src_stride, dst_stride, (uint32_t)rw, (uint32_t)rh,
                        (uint32_t)(dx0 - ox), (uint32_t)(dy0 - oy), (uint32_t)dx0, (uint32_t)dy0) == 0U) {
            goto done_alpha;
        }
#endif
        for (LONG dy = dy0; dy < dy1; dy++) {
            const ULONG *srow = src + (ULONG)(dy - oy) * (ULONG)src_stride;
            ULONG *drow = rp->BitMap->bm_ARGB + (ULONG)dy * dst_stride;
            for (LONG dx = dx0; dx < dx1; dx++) {
                ULONG px = srow[dx - ox];
                UBYTE a = (UBYTE)(px >> 24);
                if (a == 255U) drow[dx] = px;
                else if (a != 0U) drow[dx] = blend_argb(drow[dx], px, a);
            }
        }
#ifdef PFS3_FREESTANDING
done_alpha: ;
#endif
    } else if (!rp->Layer->ClipRegion) {
        const struct Layer *lay = rp->Layer;
        LONG lx0 = dx0, ly0 = dy0, lx1 = dx1, ly1 = dy1;
        if (lx0 < lay->bounds.MinX) lx0 = lay->bounds.MinX;
        if (ly0 < lay->bounds.MinY) ly0 = lay->bounds.MinY;
        if (lx1 > lay->bounds.MaxX + 1) lx1 = lay->bounds.MaxX + 1;
        if (ly1 > lay->bounds.MaxY + 1) ly1 = lay->bounds.MaxY + 1;
        for (const struct ClipRect *cr = lay->ClipRect; cr; cr = cr->Next) {
            if (cr->lobs) continue;
            LONG rx0 = lx0, ry0 = ly0, rx1 = lx1, ry1 = ly1;
            if (rx0 < cr->bounds.MinX) rx0 = cr->bounds.MinX;
            if (ry0 < cr->bounds.MinY) ry0 = cr->bounds.MinY;
            if (rx1 > cr->bounds.MaxX + 1) rx1 = cr->bounds.MaxX + 1;
            if (ry1 > cr->bounds.MaxY + 1) ry1 = cr->bounds.MaxY + 1;
            if (rx0 >= rx1 || ry0 >= ry1) continue;
            for (LONG dy = ry0; dy < ry1; dy++) {
                const ULONG *srow = src + (ULONG)(dy - oy) * (ULONG)src_stride;
                ULONG *drow = rp->BitMap->bm_ARGB + (ULONG)dy * dst_stride;
                for (LONG dx = rx0; dx < rx1; dx++) {
                    ULONG px = srow[dx - ox];
                    UBYTE a = (UBYTE)(px >> 24);
                    if (a == 255U) drow[dx] = px;
                    else if (a != 0U) drow[dx] = blend_argb(drow[dx], px, a);
                }
            }
        }
    } else {
        for (LONG dy = dy0; dy < dy1; dy++) {
            const ULONG *srow = src + (ULONG)(dy - oy) * (ULONG)src_stride;
            ULONG *drow = rp->BitMap->bm_ARGB + (ULONG)dy * dst_stride;
            for (LONG dx = dx0; dx < dx1; dx++) {
                if (!Layer_PointVisible(rp->Layer, dx, dy)) continue;
                ULONG px = srow[dx - ox];
                UBYTE a = (UBYTE)(px >> 24);
                if (a == 255U) drow[dx] = px;
                else if (a != 0U) drow[dx] = blend_argb(drow[dx], px, a);
            }
        }
    }
    gfx_invalidate_rect(dx0, dy0, dx1 - dx0, dy1 - dy0);
}

void gfx_blit_argb_scaled(struct RastPort *rp, LONG dx, LONG dy, LONG dw, LONG dh, const ULONG *src, LONG sw, LONG sh) {
    if (!rp || !src || !rp->BitMap || !rp->BitMap->bm_ARGB || dw <= 0 || dh <= 0 || sw <= 0 || sh <= 0) return;
    LONG ox = dx + rp->OriginX, oy = dy + rp->OriginY;
    LONG bm_w = (LONG)rp->BitMap->bm_Width, bm_h = (LONG)rp->BitMap->bm_Height;
    ULONG stride = rp->BitMap->bm_Stride;
#ifdef PFS3_FREESTANDING
    if (!rp->Layer && !rp->HasClip && ox >= 0 && oy >= 0 && ox + dw <= bm_w && oy + dh <= bm_h &&
        dw * dh >= 256 && xexp_ready(XEXP_CAP_INTUITION | XEXP_CAP_DATATYPES)) {
        ULONG *tmp = (ULONG *)wb_malloc((size_t)dw * (size_t)dh * 4U);
        if (tmp) {
            if (xexp_k_call(XEXP_OP_DT_SCALE_BILINEAR, src, tmp, (uint32_t)sw, (uint32_t)sh,
                            (uint32_t)dw, (uint32_t)dh, 0, 0, 0, 0) == 0U &&
                xexp_k_call(XEXP_OP_BLIT_COPY, tmp, rp->BitMap->bm_ARGB,
                            (uint32_t)dw, stride, (uint32_t)dw, (uint32_t)dh,
                            0, 0, (uint32_t)ox, (uint32_t)oy) == 0U) {
                wb_free(tmp);
                gfx_invalidate_rect(ox, oy, dw, dh);
                return;
            }
            wb_free(tmp);
        }
    }
#endif
    for (LONG r = 0; r < dh; r++) {
        LONG py = oy + r;
        if (py < 0 || py >= bm_h) continue;
        if (rp->HasClip && (py < rp->ClipBounds.MinY || py > rp->ClipBounds.MaxY)) continue;
        LONG sy = (LONG)(((int64_t)r * sh) / dh);
        if (sy < 0) sy = 0;
        if (sy >= sh) sy = sh - 1;
        const ULONG *srow = src + (ULONG)sy * (ULONG)sw;
        ULONG *drow = rp->BitMap->bm_ARGB + (ULONG)py * stride;
        for (LONG c = 0; c < dw; c++) {
            LONG px = ox + c;
            if (px < 0 || px >= bm_w) continue;
            if (rp->HasClip && (px < rp->ClipBounds.MinX || px > rp->ClipBounds.MaxX)) continue;
            if (rp->Layer && !Layer_PointVisible(rp->Layer, px, py)) continue;
            LONG sx = (LONG)(((int64_t)c * sw) / dw);
            if (sx < 0) sx = 0;
            if (sx >= sw) sx = sw - 1;
            drow[px] = srow[sx] | 0xFF000000U;
        }
    }
    gfx_invalidate_rect(ox, oy, dw, dh);
}

void ScrollRaster(struct RastPort *rp, LONG dx, LONG dy, LONG xMin, LONG yMin, LONG xMax, LONG yMax) {
    if (!rp || !rp->BitMap || !rp->BitMap->bm_ARGB) return;
    LONG x0 = xMin + rp->OriginX, y0 = yMin + rp->OriginY;
    LONG x1 = xMax + rp->OriginX + 1, y1 = yMax + rp->OriginY + 1;
    if (!clip_rect(rp, &x0, &y0, &x1, &y1)) return;
    LONG w = x1 - x0, h = y1 - y0;
    ULONG stride = rp->BitMap->bm_Stride;
    ULONG bg = gfx_pen_to_argb(rp, rp->BgPen);
    if (dy > 0) {
        if (dy >= h) { gfx_fill_rect_argb(rp, xMin, yMin, w, h, bg); return; }
        for (LONG y = y0; y < y1 - dy; y++) {
            ULONG *dst = rp->BitMap->bm_ARGB + (ULONG)y * stride;
            ULONG *src = rp->BitMap->bm_ARGB + (ULONG)(y + dy) * stride;
            if (!rp->Layer) {
                wb_memmove(dst + x0, src + x0, (size_t)w * 4U);
            } else {
                for (LONG x = x0; x < x1; x++) {
                    if (Layer_PointVisible(rp->Layer, x, y) && Layer_PointVisible(rp->Layer, x, y + dy))
                        dst[x] = src[x];
                }
            }
        }
        gfx_fill_rect_argb(rp, xMin, yMax - dy + 1, w, dy, bg);
    } else if (dy < 0) {
        LONG sdy = -dy;
        if (sdy >= h) { gfx_fill_rect_argb(rp, xMin, yMin, w, h, bg); return; }
        for (LONG y = y1 - 1; y >= y0 + sdy; y--) {
            ULONG *dst = rp->BitMap->bm_ARGB + (ULONG)y * stride;
            ULONG *src = rp->BitMap->bm_ARGB + (ULONG)(y - sdy) * stride;
            if (!rp->Layer) {
                wb_memmove(dst + x0, src + x0, (size_t)w * 4U);
            } else {
                for (LONG x = x0; x < x1; x++) {
                    if (Layer_PointVisible(rp->Layer, x, y) && Layer_PointVisible(rp->Layer, x, y - sdy))
                        dst[x] = src[x];
                }
            }
        }
        gfx_fill_rect_argb(rp, xMin, yMin, w, sdy, bg);
    }
    if (dx > 0) {
        if (dx >= w) { gfx_fill_rect_argb(rp, xMin, yMin, w, h, bg); return; }
        for (LONG y = y0; y < y1; y++) {
            ULONG *row = rp->BitMap->bm_ARGB + (ULONG)y * stride;
            if (!rp->Layer) {
                wb_memmove(row + x0, row + x0 + dx, (size_t)(w - dx) * 4U);
            } else {
                for (LONG x = x0; x < x1 - dx; x++) {
                    if (Layer_PointVisible(rp->Layer, x, y) && Layer_PointVisible(rp->Layer, x + dx, y))
                        row[x] = row[x + dx];
                }
            }
        }
        gfx_fill_rect_argb(rp, xMax - dx + 1, yMin, dx, h, bg);
    } else if (dx < 0) {
        LONG sdx = -dx;
        if (sdx >= w) { gfx_fill_rect_argb(rp, xMin, yMin, w, h, bg); return; }
        for (LONG y = y0; y < y1; y++) {
            ULONG *row = rp->BitMap->bm_ARGB + (ULONG)y * stride;
            if (!rp->Layer) {
                wb_memmove(row + x0 + sdx, row + x0, (size_t)(w - sdx) * 4U);
            } else {
                for (LONG x = x1 - 1; x >= x0 + sdx; x--) {
                    if (Layer_PointVisible(rp->Layer, x, y) && Layer_PointVisible(rp->Layer, x - sdx, y))
                        row[x] = row[x - sdx];
                }
            }
        }
        gfx_fill_rect_argb(rp, xMin, yMin, sdx, h, bg);
    }
    gfx_invalidate_rect(x0, y0, w, h);
}

/* Unified Text Rendering across ALL 4 Font Engines! */
static struct TextFont *g_fallback_font = NULL;
static struct TextFont *get_rp_font(struct RastPort *rp) {
    if (rp && rp->Font) return rp->Font;
    if (!g_fallback_font) g_fallback_font = font_builtin_topaz(8);
    return g_fallback_font;
}

ULONG gfx_decode_utf8_or_latin1(const char *str, int len, int *idx) {
    int i = *idx;
    if (i >= len) return 0;
    UBYTE b0 = (UBYTE)str[i];
    if (b0 < 0x80U) { *idx = i + 1; return (ULONG)b0; }
    if ((b0 & 0xE0U) == 0xC0U && i + 1 < len) {
        UBYTE b1 = (UBYTE)str[i + 1];
        if ((b1 & 0xC0U) == 0x80U) {
            ULONG cp = (((ULONG)(b0 & 0x1FU)) << 6) | (ULONG)(b1 & 0x3FU);
            if (cp >= 0x80U) { *idx = i + 2; return cp; }
        }
    } else if ((b0 & 0xF0U) == 0xE0U && i + 2 < len) {
        UBYTE b1 = (UBYTE)str[i + 1], b2 = (UBYTE)str[i + 2];
        if ((b1 & 0xC0U) == 0x80U && (b2 & 0xC0U) == 0x80U) {
            ULONG cp = (((ULONG)(b0 & 0x0FU)) << 12) | (((ULONG)(b1 & 0x3FU)) << 6) | (ULONG)(b2 & 0x3FU);
            if (cp >= 0x800U && (cp < 0xD800U || cp > 0xDFFFU)) { *idx = i + 3; return cp; }
        }
    } else if ((b0 & 0xF8U) == 0xF0U && i + 3 < len) {
        UBYTE b1 = (UBYTE)str[i + 1], b2 = (UBYTE)str[i + 2], b3 = (UBYTE)str[i + 3];
        if ((b1 & 0xC0U) == 0x80U && (b2 & 0xC0U) == 0x80U && (b3 & 0xC0U) == 0x80U) {
            ULONG cp = (((ULONG)(b0 & 0x07U)) << 18) | (((ULONG)(b1 & 0x3FU)) << 12) |
                       (((ULONG)(b2 & 0x3FU)) << 6)  | (ULONG)(b3 & 0x3FU);
            if (cp >= 0x10000U && cp <= 0x10FFFFU) { *idx = i + 4; return cp; }
        }
    }
    *idx = i + 1;
    return (ULONG)b0;
}

static BOOL  g_txt_aa = TRUE;
static BOOL  g_txt_shadow = FALSE;
static ULONG g_txt_shadow_argb = 0U; /* 0 = auto contrast shadow */

void gfx_set_text_fx(BOOL aa, BOOL shadow, ULONG shadow_argb) {
    g_txt_aa = aa;
    g_txt_shadow = shadow;
    g_txt_shadow_argb = shadow_argb;
}

void gfx_get_text_fx(BOOL *aa, BOOL *shadow, ULONG *shadow_argb) {
    if (aa) *aa = g_txt_aa;
    if (shadow) *shadow = g_txt_shadow;
    if (shadow_argb) *shadow_argb = g_txt_shadow_argb;
}

void gfx_set_default_text_fx(BOOL aa, BOOL shadow) {
    g_txt_aa = aa;
    g_txt_shadow = shadow;
    g_txt_shadow_argb = 0U;
}

static void gfx_draw_text_mode(struct RastPort *rp, LONG x, LONG y, const char *str, int count,
                               ULONG fg_argb, ULONG bg_argb, ULONG draw_mode) {
    if (!rp || !str || !rp->BitMap) return;
    if (count < 0) count = (int)wb_strlen(str);
    if (count == 0) return;
    struct TextFont *tf = get_rp_font(rp);
    if (!tf || !wb_font_is_native(tf) || !tf->tf_RenderGlyph) return;
    BOOL draw_bg = (draw_mode & JAM2) != 0;
    BOOL inv = (draw_mode & INVERSVID) != 0;
    BOOL comp = (draw_mode & COMPLEMENT) != 0;
    BOOL use_aa = g_txt_aa;
    BOOL use_shadow = g_txt_shadow && !comp;
    ULONG sh_col = g_txt_shadow_argb;
    if (use_shadow && sh_col == 0U) {
        sh_col = (gfx_argb_luma(fg_argb) >= 128) ? 0x99000000U : 0x55FFFFFFU;
    }
    if (!bm_is_rtg(rp->BitMap)) {
        ULONG fg_pen = inv && draw_bg ? rp->BgPen : rp->FgPen;
        ULONG bg_pen = inv && draw_bg ? rp->FgPen : rp->BgPen;
        UBYTE style = (UBYTE)(tf->tf_Style | rp->AlgoStyle);
        LONG pen_x = x + rp->OriginX;
        LONG baseline_y = y + rp->OriginY;
        ULONG prev_cp = 0;
        for (int i = 0; i < count && str[i]; ) {
            ULONG cp = gfx_decode_utf8_or_latin1(str, count, &i);
            if (prev_cp && tf->tf_KernPair) pen_x += tf->tf_KernPair(tf, prev_cp, cp);
            const wb_glyph_t *g = tf->tf_RenderGlyph(tf, cp, style);
            if (!g) { pen_x += tf->tf_XSize ? tf->tf_XSize : 8; continue; }
            if (draw_bg) {
                LONG by0 = baseline_y - (LONG)tf->tf_Baseline;
                LONG by1 = by0 + (LONG)tf->tf_YSize;
                for (LONG ry = by0; ry < by1; ry++) {
                    for (LONG rx = pen_x; rx < pen_x + g->advance_x; rx++) {
                        bm_planar_write_pen(rp->BitMap, rx, ry, bg_pen, JAM1);
                    }
                }
            }
            if (g->alpha && g->width > 0 && g->height > 0) {
                LONG gx0 = pen_x + g->left;
                LONG gy0 = baseline_y - g->top;
                for (UWORD r = 0; r < g->height; r++) {
                    const UBYTE *arow = g->alpha + (ULONG)r * g->width;
                    for (UWORD c = 0; c < g->width; c++) {
                        if (arow[c] >= 128) {
                            bm_planar_write_pen(rp->BitMap, gx0 + c, gy0 + r, fg_pen,
                                                (UBYTE)(comp ? COMPLEMENT : JAM1));
                        }
                    }
                }
            }
            pen_x += g->advance_x;
            prev_cp = cp;
        }
        return;
    }
    if (inv && draw_bg) {
        ULONG tmp = fg_argb; fg_argb = bg_argb; bg_argb = tmp;
    }
    UBYTE style = (UBYTE)(tf->tf_Style | rp->AlgoStyle);
    LONG pen_x = x + rp->OriginX;
    LONG baseline_y = y + rp->OriginY;
    LONG start_x = pen_x;
    ULONG prev_cp = 0;
    for (int i = 0; i < count && str[i]; ) {
        ULONG cp = gfx_decode_utf8_or_latin1(str, count, &i);
        if (prev_cp && tf->tf_KernPair) pen_x += tf->tf_KernPair(tf, prev_cp, cp);
        const wb_glyph_t *g = tf->tf_RenderGlyph(tf, cp, style);
        if (!g) { pen_x += tf->tf_XSize ? tf->tf_XSize : 8; continue; }
        if (draw_bg) {
            LONG by0 = baseline_y - (LONG)tf->tf_Baseline;
            LONG by1 = by0 + (LONG)tf->tf_YSize;
            for (LONG ry = by0; ry < by1; ry++) {
                if (ry < 0 || ry >= (LONG)rp->BitMap->bm_Height) continue;
                if (rp->HasClip && (ry < rp->ClipBounds.MinY || ry > rp->ClipBounds.MaxY)) continue;
                for (LONG rx = pen_x; rx < pen_x + g->advance_x; rx++) {
                    if (rx < 0 || rx >= (LONG)rp->BitMap->bm_Width) continue;
                    if (rp->HasClip && (rx < rp->ClipBounds.MinX || rx > rp->ClipBounds.MaxX)) continue;
                    if (rp->Layer && !Layer_PointVisible(rp->Layer, rx, ry)) continue;
                    rp->BitMap->bm_ARGB[(ULONG)ry * rp->BitMap->bm_Stride + (ULONG)rx] = bg_argb;
                }
            }
        }
        if (g->alpha && g->width > 0 && g->height > 0) {
            LONG gx0 = pen_x + g->left;
            LONG gy0 = baseline_y - g->top;
            if (use_shadow) {
                UBYTE sa = (UBYTE)((sh_col >> 24) & 0xFFU);
                if (sa == 0) sa = 160U;
                for (UWORD r = 0; r < g->height; r++) {
                    LONG dy = gy0 + r + 1;
                    if (dy < 0 || dy >= (LONG)rp->BitMap->bm_Height) continue;
                    if (rp->HasClip && (dy < rp->ClipBounds.MinY || dy > rp->ClipBounds.MaxY)) continue;
                    ULONG *drow = rp->BitMap->bm_ARGB + (ULONG)dy * rp->BitMap->bm_Stride;
                    const UBYTE *arow = g->alpha + (ULONG)r * g->width;
                    for (UWORD c = 0; c < g->width; c++) {
                        UBYTE a = arow[c];
                        if (a == 0) continue;
                        if (!use_aa) a = (a >= 128) ? 255 : 0;
                        if (a == 0) continue;
                        LONG dx = gx0 + c + 1;
                        if (dx < 0 || dx >= (LONG)rp->BitMap->bm_Width) continue;
                        if (rp->HasClip && (dx < rp->ClipBounds.MinX || dx > rp->ClipBounds.MaxX)) continue;
                        if (rp->Layer && !Layer_PointVisible(rp->Layer, dx, dy)) continue;
                        UBYTE ea = (UBYTE)(((ULONG)a * (ULONG)sa) / 255U);
                        if (ea) drow[dx] = blend_argb(drow[dx], sh_col, ea);
                    }
                }
            }
            for (UWORD r = 0; r < g->height; r++) {
                LONG dy = gy0 + r;
                if (dy < 0 || dy >= (LONG)rp->BitMap->bm_Height) continue;
                if (rp->HasClip && (dy < rp->ClipBounds.MinY || dy > rp->ClipBounds.MaxY)) continue;
                ULONG *drow = rp->BitMap->bm_ARGB + (ULONG)dy * rp->BitMap->bm_Stride;
                const UBYTE *arow = g->alpha + (ULONG)r * g->width;
                for (UWORD c = 0; c < g->width; c++) {
                    UBYTE a = arow[c];
                    if (a == 0) continue;
                    if (!use_aa) a = (a >= 128) ? 255 : 0;
                    if (a == 0) continue;
                    LONG dx = gx0 + c;
                    if (dx < 0 || dx >= (LONG)rp->BitMap->bm_Width) continue;
                    if (rp->HasClip && (dx < rp->ClipBounds.MinX || dx > rp->ClipBounds.MaxX)) continue;
                    if (rp->Layer && !Layer_PointVisible(rp->Layer, dx, dy)) continue;
                    if (comp) {
                        if (a >= 128) drow[dx] ^= 0x00FFFFFFU;
                    } else {
                        drow[dx] = blend_argb(drow[dx], fg_argb, a);
                    }
                }
            }
        }
        pen_x += g->advance_x;
        prev_cp = cp;
    }
    if ((style & FSF_UNDERLINED) && pen_x > start_x && !comp) {
        gfx_fill_rect_argb(rp, start_x - rp->OriginX, y + 1, pen_x - start_x, 1, fg_argb);
    }
    gfx_invalidate_rect(start_x - 2, baseline_y - (LONG)tf->tf_Baseline - 2,
                        (pen_x - start_x) + (use_shadow ? 6 : 4), (LONG)tf->tf_YSize + 7);
}

void gfx_draw_text_argb(struct RastPort *rp, LONG x, LONG y, const char *str, int count,
                        ULONG fg_argb, ULONG bg_argb, BOOL draw_bg) {
    gfx_draw_text_mode(rp, x, y, str, count, fg_argb, bg_argb, draw_bg ? JAM2 : JAM1);
}

void GfxText(struct RastPort *rp, const char *str, ULONG count) {
    if (!rp || !str) return;
    ULONG fg = active_fg(rp);
    ULONG bg = gfx_pen_to_argb(rp, rp->BgPen);
    gfx_draw_text_mode(rp, rp->cp_x, rp->cp_y, str, (int)count, fg, bg, rp->DrawMode);
    rp->cp_x = (WORD)(rp->cp_x + TextLength(rp, str, count));
}

WORD TextLength(struct RastPort *rp, const char *str, ULONG count) {
    if (!str) return 0;
    struct TextFont *tf = get_rp_font(rp);
    if (!tf || !wb_font_is_native(tf) || !tf->tf_RenderGlyph) return (WORD)(count * (tf && tf->tf_XSize ? tf->tf_XSize : 8));
    UBYTE style = (UBYTE)(tf->tf_Style | (rp ? rp->AlgoStyle : 0));
    LONG width = 0;
    ULONG prev = 0;
    int len = (int)count;
    for (int i = 0; i < len && str[i]; ) {
        ULONG cp = gfx_decode_utf8_or_latin1(str, len, &i);
        if (prev && tf->tf_KernPair) width += tf->tf_KernPair(tf, prev, cp);
        const wb_glyph_t *g = tf->tf_RenderGlyph(tf, cp, style);
        width += g ? g->advance_x : (tf->tf_XSize ? tf->tf_XSize : 8);
        prev = cp;
    }
    return (WORD)width;
}

void TextExtent(struct RastPort *rp, const char *str, ULONG count, struct TextExtent *te) {
    if (!te) return;
    wb_memset(te, 0, sizeof(*te));
    struct TextFont *tf = get_rp_font(rp);
    WORD w = TextLength(rp, str, count);
    UWORD h = tf ? tf->tf_YSize : 8;
    UWORD bl = tf ? tf->tf_Baseline : 6;
    te->te_Width = (UWORD)(w > 0 ? w : 0);
    te->te_Height = h;
    te->te_Extent.MinX = 0;
    te->te_Extent.MinY = (WORD)(-(WORD)bl);
    te->te_Extent.MaxX = w;
    te->te_Extent.MaxY = (WORD)(h - bl);
}

void FontExtent(const struct TextFont *tf, struct TextExtent *te) {
    if (!te) return;
    wb_memset(te, 0, sizeof(*te));
    if (!tf) return;
    te->te_Width = tf->tf_XSize;
    te->te_Height = tf->tf_YSize;
    te->te_Extent.MinX = 0;
    te->te_Extent.MinY = (WORD)(-(WORD)tf->tf_Baseline);
    te->te_Extent.MaxX = (WORD)(tf->tf_XSize ? (WORD)(tf->tf_XSize - 1) : 0);
    te->te_Extent.MaxY = (WORD)((WORD)tf->tf_YSize - (WORD)tf->tf_Baseline - 1);
}

ULONG TextFit(struct RastPort *rp, const char *str, ULONG strLen, struct TextExtent *te,
              const struct TextExtent *constrainingExtent, LONG strDirection,
              ULONG constrainingBitWidth, ULONG constrainingBitHeight) {
    if (te) wb_memset(te, 0, sizeof(*te));
    if (!str || strLen == 0) return 0;
    struct TextFont *tf = get_rp_font(rp);
    if (!tf || !wb_font_is_native(tf) || !tf->tf_RenderGlyph) return 0;
    UWORD h = tf->tf_YSize;
    UWORD bl = tf->tf_Baseline;
    ULONG max_w = constrainingBitWidth;
    ULONG max_h = constrainingBitHeight;
    if (constrainingExtent) {
        if (constrainingExtent->te_Width > 0 && constrainingExtent->te_Width < max_w)
            max_w = constrainingExtent->te_Width;
        if (constrainingExtent->te_Height > 0 && constrainingExtent->te_Height < max_h)
            max_h = constrainingExtent->te_Height;
    }
    if (max_h > 0 && h > max_h) return 0;
    UBYTE style = (UBYTE)(tf->tf_Style | (rp ? rp->AlgoStyle : 0));
    LONG width = 0;
    ULONG prev = 0;
    int fit_bytes = 0;
    int len = (int)strLen;
    (void)strDirection;
    for (int i = 0; i < len && str[i]; ) {
        int next_i = i;
        ULONG cp = gfx_decode_utf8_or_latin1(str, len, &next_i);
        LONG step = 0;
        if (prev && tf->tf_KernPair) step += tf->tf_KernPair(tf, prev, cp);
        const wb_glyph_t *g = tf->tf_RenderGlyph(tf, cp, style);
        step += g ? g->advance_x : (tf->tf_XSize ? tf->tf_XSize : 8);
        if (width + step > (LONG)max_w) break;
        width += step;
        prev = cp;
        fit_bytes = next_i;
        i = next_i;
    }
    if (te) {
        te->te_Width = (UWORD)(width > 0 ? width : 0);
        te->te_Height = h;
        te->te_Extent.MinX = 0;
        te->te_Extent.MinY = (WORD)(-(WORD)bl);
        te->te_Extent.MaxX = (WORD)(width > 0 ? width : 0);
        te->te_Extent.MaxY = (WORD)(h - bl);
    }
    return (ULONG)fit_bytes;
}

/* ==================== layers.library v40.1 ==================== */
struct Layer_Info *NewLayerInfo(void) {
    struct Layer_Info *li = (struct Layer_Info *)wb_zalloc(sizeof(struct Layer_Info));
    if (li) { li->ScreenW = (WORD)g_scr_w; li->ScreenH = (WORD)g_scr_h; }
    return li;
}
void DisposeLayerInfo(struct Layer_Info *li) {
    ULONG a = (ULONG)(uintptr_t)li;
    if (!li) return;
#ifdef PFS3_FREESTANDING
    if (a >= 0x00E00000U && a < 0x01000000U) return;
#else
    (void)a;
#endif
    while (li->top_layer) DeleteLayer(0, li->top_layer);
    wb_free(li);
}

static void free_cliprects(struct ClipRect *cr) {
    while (cr) { struct ClipRect *nx = cr->Next; wb_free(cr); cr = nx; }
}

static struct ClipRect *alloc_cr(LONG x0, LONG y0, LONG x1, LONG y1, struct Layer *obscured_by) {
    struct ClipRect *cr = (struct ClipRect *)wb_zalloc(sizeof(struct ClipRect));
    if (!cr) return NULL;
    cr->bounds.MinX = (WORD)x0; cr->bounds.MinY = (WORD)y0;
    cr->bounds.MaxX = (WORD)x1; cr->bounds.MaxY = (WORD)y1;
    cr->lobs = obscured_by;
    return cr;
}

static BOOL rects_overlap(const struct Rectangle *a, const struct Rectangle *b) {
    return !(a->MaxX < b->MinX || a->MinX > b->MaxX || a->MaxY < b->MinY || a->MinY > b->MaxY);
}

/* Recompute non-overlapping visible ClipRects for every layer in z-order (front->back) */
void Layer_RebuildClipRects(struct Layer_Info *li) {
    if (!li) return;
    for (struct Layer *l = li->top_layer; l; l = l->back) {
        free_cliprects(l->ClipRect);
        l->ClipRect = NULL;
        if (l->Flags & LAYERHIDDEN) continue;
        l->ClipRect = alloc_cr(l->bounds.MinX, l->bounds.MinY, l->bounds.MaxX, l->bounds.MaxY, NULL);
        /* Subtract every visible layer strictly in front of l */
        for (struct Layer *f = li->top_layer; f && f != l; f = f->back) {
            if (f->Flags & LAYERHIDDEN) continue;
            struct ClipRect *out_head = NULL;
            struct ClipRect *cur = l->ClipRect;
            while (cur) {
                struct ClipRect *nx = cur->Next;
                if (cur->lobs || !rects_overlap(&cur->bounds, &f->bounds)) {
                    cur->Next = out_head; out_head = cur;
                } else {
                    struct Rectangle r = cur->bounds;
                    struct Rectangle s = f->bounds;
                    wb_free(cur);
                    /* Top band */
                    if (s.MinY > r.MinY) {
                        struct ClipRect *c = alloc_cr(r.MinX, r.MinY, r.MaxX, s.MinY - 1, NULL);
                        c->Next = out_head; out_head = c;
                    }
                    /* Bottom band */
                    if (s.MaxY < r.MaxY) {
                        struct ClipRect *c = alloc_cr(r.MinX, s.MaxY + 1, r.MaxX, r.MaxY, NULL);
                        c->Next = out_head; out_head = c;
                    }
                    LONG my0 = s.MinY > r.MinY ? s.MinY : r.MinY;
                    LONG my1 = s.MaxY < r.MaxY ? s.MaxY : r.MaxY;
                    /* Left band */
                    if (s.MinX > r.MinX) {
                        struct ClipRect *c = alloc_cr(r.MinX, my0, s.MinX - 1, my1, NULL);
                        c->Next = out_head; out_head = c;
                    }
                    /* Right band */
                    if (s.MaxX < r.MaxX) {
                        struct ClipRect *c = alloc_cr(s.MaxX + 1, my0, r.MaxX, my1, NULL);
                        c->Next = out_head; out_head = c;
                    }
                }
                cur = nx;
            }
            l->ClipRect = out_head;
        }
    }
}

BOOL Layer_PointVisible(const struct Layer *layer, LONG x, LONG y) {
    if (!layer) return TRUE;
    if (x < layer->bounds.MinX || x > layer->bounds.MaxX || y < layer->bounds.MinY || y > layer->bounds.MaxY) return FALSE;
    if (layer->ClipRegion) {
        BOOL in_reg = FALSE;
        for (struct RegionRectangle *rr = layer->ClipRegion->RegionRectangle; rr; rr = rr->Next) {
            if (x >= layer->bounds.MinX + rr->bounds.MinX && x <= layer->bounds.MinX + rr->bounds.MaxX &&
                y >= layer->bounds.MinY + rr->bounds.MinY && y <= layer->bounds.MinY + rr->bounds.MaxY) {
                in_reg = TRUE;
                break;
            }
        }
        if (!in_reg) return FALSE;
    }
    for (struct ClipRect *cr = layer->ClipRect; cr; cr = cr->Next) {
        if (!cr->lobs && x >= cr->bounds.MinX && x <= cr->bounds.MaxX &&
            y >= cr->bounds.MinY && y <= cr->bounds.MaxY) return TRUE;
    }
    return FALSE;
}

static struct Layer *create_layer_common(struct Layer_Info *li, struct BitMap *bm, LONG x0, LONG y0, LONG x1, LONG y1, LONG flags, BOOL upfront) {
    if (!li) return NULL;
    struct Layer *l = (struct Layer *)wb_zalloc(sizeof(struct Layer));
    if (!l) return NULL;
    l->bounds.MinX = (WORD)x0; l->bounds.MinY = (WORD)y0;
    l->bounds.MaxX = (WORD)x1; l->bounds.MaxY = (WORD)y1;
    l->Width = (WORD)(x1 - x0 + 1);
    l->Height = (WORD)(y1 - y0 + 1);
    l->Flags = (UWORD)flags;
    l->LayerInfo = li;
    l->rp = (struct RastPort *)wb_zalloc(sizeof(struct RastPort));
    InitRastPort(l->rp);
    l->rp->BitMap = bm ? bm : gfx_get_screen_bm();
    l->rp->Layer = l;

    if (upfront || !li->top_layer) {
        l->front = NULL;
        l->back = li->top_layer;
        if (li->top_layer) li->top_layer->front = l;
        li->top_layer = l;
    } else {
        struct Layer *tail = li->top_layer;
        while (tail->back) tail = tail->back;
        tail->back = l;
        l->front = tail;
    }
    Layer_RebuildClipRects(li);
    return l;
}

struct Layer *CreateUpfrontLayer(struct Layer_Info *li, struct BitMap *bm, LONG x0, LONG y0, LONG x1, LONG y1, LONG flags, struct BitMap *bm2) {
    (void)bm2;
    return create_layer_common(li, bm, x0, y0, x1, y1, flags, TRUE);
}
struct Layer *CreateBehindLayer(struct Layer_Info *li, struct BitMap *bm, LONG x0, LONG y0, LONG x1, LONG y1, LONG flags, struct BitMap *bm2) {
    (void)bm2;
    return create_layer_common(li, bm, x0, y0, x1, y1, flags, FALSE);
}
BOOL DeleteLayer(LONG dummy, struct Layer *l) {
    (void)dummy;
    if (!l) return FALSE;
    struct Layer_Info *li = l->LayerInfo;
    if (l->front) l->front->back = l->back;
    else if (li) li->top_layer = l->back;
    if (l->back) l->back->front = l->front;
    free_cliprects(l->ClipRect);
    if (l->rp) wb_free(l->rp);
    wb_free(l);
    if (li) Layer_RebuildClipRects(li);
    return TRUE;
}
BOOL UpfrontLayer(LONG dummy, struct Layer *l) {
    (void)dummy;
    if (!l || !l->LayerInfo || l == l->LayerInfo->top_layer) return TRUE;
    struct Layer_Info *li = l->LayerInfo;
    if (l->front) l->front->back = l->back;
    if (l->back) l->back->front = l->front;
    l->front = NULL;
    l->back = li->top_layer;
    if (li->top_layer) li->top_layer->front = l;
    li->top_layer = l;
    Layer_RebuildClipRects(li);
    return TRUE;
}
BOOL BehindLayer(LONG dummy, struct Layer *l) {
    (void)dummy;
    if (!l || !l->LayerInfo || !l->back) return TRUE;
    struct Layer_Info *li = l->LayerInfo;
    if (l->front) l->front->back = l->back;
    else li->top_layer = l->back;
    l->back->front = l->front;
    struct Layer *tail = li->top_layer;
    while (tail->back) tail = tail->back;
    tail->back = l; l->front = tail; l->back = NULL;
    Layer_RebuildClipRects(li);
    return TRUE;
}
BOOL MoveLayer(LONG dummy, struct Layer *l, LONG dx, LONG dy) {
    (void)dummy; if (!l) return FALSE;
    l->bounds.MinX = (WORD)(l->bounds.MinX + dx); l->bounds.MaxX = (WORD)(l->bounds.MaxX + dx);
    l->bounds.MinY = (WORD)(l->bounds.MinY + dy); l->bounds.MaxY = (WORD)(l->bounds.MaxY + dy);
    Layer_RebuildClipRects(l->LayerInfo);
    return TRUE;
}
BOOL SizeLayer(LONG dummy, struct Layer *l, LONG dx, LONG dy) {
    (void)dummy; if (!l) return FALSE;
    l->bounds.MaxX = (WORD)(l->bounds.MaxX + dx);
    l->bounds.MaxY = (WORD)(l->bounds.MaxY + dy);
    l->Width = (WORD)(l->bounds.MaxX - l->bounds.MinX + 1);
    l->Height = (WORD)(l->bounds.MaxY - l->bounds.MinY + 1);
    Layer_RebuildClipRects(l->LayerInfo);
    return TRUE;
}
BOOL MoveSizeLayer(struct Layer *l, LONG dx, LONG dy, LONG dw, LONG dh) {
    if (!l) return FALSE;
    l->bounds.MinX = (WORD)(l->bounds.MinX + dx);
    l->bounds.MinY = (WORD)(l->bounds.MinY + dy);
    l->bounds.MaxX = (WORD)(l->bounds.MaxX + dx + dw);
    l->bounds.MaxY = (WORD)(l->bounds.MaxY + dy + dh);
    l->Width = (WORD)(l->bounds.MaxX - l->bounds.MinX + 1);
    l->Height = (WORD)(l->bounds.MaxY - l->bounds.MinY + 1);
    Layer_RebuildClipRects(l->LayerInfo);
    return TRUE;
}
struct Layer *WhichLayer(struct Layer_Info *li, LONG x, LONG y) {
    if (!li) return NULL;
    for (struct Layer *l = li->top_layer; l; l = l->back) {
        if (l->Flags & LAYERHIDDEN) continue;
        if (x >= l->bounds.MinX && x <= l->bounds.MaxX && y >= l->bounds.MinY && y <= l->bounds.MaxY) return l;
    }
    return NULL;
}
void LockLayer(LONG d, struct Layer *l) { (void)d; if (l) l->Locked = TRUE; }
void UnlockLayer(struct Layer *l) { if (l) l->Locked = FALSE; }
void LockLayers(struct Layer_Info *li) {
    if (!li) return;
    li->Flags |= 0x0001;
    for (struct Layer *l = li->top_layer; l; l = l->back) l->Locked = TRUE;
}
void UnlockLayers(struct Layer_Info *li) {
    if (!li) return;
    for (struct Layer *l = li->top_layer; l; l = l->back) l->Locked = FALSE;
    li->Flags &= ~0x0001;
}
BOOL BeginUpdate(struct Layer *l) { if (l) l->Flags |= LAYERUPDATING; return TRUE; }
void EndUpdate(struct Layer *l, BOOL flag) { (void)flag; if (l) l->Flags &= ~LAYERUPDATING; }
struct Region *InstallClipRegion(struct Layer *l, struct Region *r) {
    if (!l) return NULL;
    struct Region *old = l->ClipRegion;
    l->ClipRegion = r;
    return old;
}

ULONG GetBitMapAttr(const struct BitMap *bm, ULONG attrnum) {
    if (!bm) return 0;
    switch (attrnum) {
        case 0:  return bm->bm_Height ? bm->bm_Height : (ULONG)bm->Rows; /* BMA_HEIGHT */
        case 4:  return (ULONG)bm->Depth;                                /* BMA_DEPTH  */
        case 8:  return bm->bm_Width ? bm->bm_Width : (ULONG)(bm->BytesPerRow * 8U); /* BMA_WIDTH */
        case 12: return (ULONG)bm->Flags;                                /* BMA_FLAGS  */
        default: return 0;
    }
}

void InitRastPort_NDK(APTR rp_raw) {
    if (!rp_raw) return;
    UBYTE *b = (UBYTE *)rp_raw;
    wb_memset(b, 0, 100); /* Exact NDK 3.2 sizeof(struct RastPort) */
    b[24] = 0xFF;         /* Mask */
    b[25] = 1;            /* FgPen */
    b[26] = 0;            /* BgPen */
    b[28] = JAM1;         /* DrawMode */
}

void LoadRGB32(struct ViewPort *vp, const ULONG *table) {
    if (!vp || !table) return;
    const ULONG *p = table;
    for (;;) {
        ULONG hdr = *p++;
        ULONG count = hdr >> 16;
        ULONG first = hdr & 0xFFFFU;
        if (count == 0) break;
        for (ULONG i = 0; i < count; i++) {
            ULONG r = *p++, g = *p++, b = *p++;
            SetRGB32(vp, first + i, r, g, b);
        }
    }
}

struct ColorMap *gfx_get_global_colormap(void) {
    if (!g_global_cm) g_global_cm = GetColorMap(256);
    return g_global_cm;
}

int gfx_mode_count(void) {
    gfx_ensure_di_seeded();
    return g_mode_cnt;
}

BOOL gfx_mode_get_by_index(int idx, ULONG *id, char *name, UWORD *w, UWORD *h,
                           UBYTE *depth, UBYTE *pixfmt, ULONG *prop_flags,
                           ULONG *emu_flags, char *mon_name) {
    gfx_ensure_di_seeded();
    if (idx < 0 || idx >= g_mode_cnt) return FALSE;
    const gfx_mode_ent_t *me = &g_modes[idx];
    if (id) *id = me->id;
    if (name) { wb_strncpy(name, me->name, DISPLAYNAMELEN - 1); name[DISPLAYNAMELEN - 1] = 0; }
    if (w) *w = me->w;
    if (h) *h = me->h;
    if (depth) *depth = me->max_depth;
    if (pixfmt) *pixfmt = me->pixfmt ? me->pixfmt : gfx_default_pixfmt_for_depth(me->max_depth);
    if (prop_flags) *prop_flags = me->prop_flags;
    if (emu_flags) *emu_flags = me->emu_flags;
    if (mon_name) {
        const char *mn = (me->mon_idx >= 0 && me->mon_idx < g_monitor_cnt) ? g_monitors[me->mon_idx].ms_Name : "RTG_GOP";
        wb_strncpy(mon_name, mn, 31);
        mon_name[31] = 0;
    }
    return TRUE;
}

BOOL gfx_mode_get_by_id(ULONG id, char *name, UWORD *w, UWORD *h,
                        UBYTE *depth, UBYTE *pixfmt, ULONG *prop_flags,
                        ULONG *emu_flags, char *mon_name) {
    gfx_ensure_di_seeded();
    for (int i = 0; i < g_mode_cnt; i++) {
        if (g_modes[i].id == id) {
            return gfx_mode_get_by_index(i, NULL, name, w, h, depth, pixfmt, prop_flags, emu_flags, mon_name);
        }
    }
    return FALSE;
}

void gfx_register_rtg_mode(ULONG id, const char *name, UWORD w, UWORD h,
                           UBYTE depth, UBYTE pixfmt, ULONG emu_flags,
                           const char *mon_name, ULONG mon_id) {
    gfx_ensure_di_seeded();
    int mi = -1;
    if (mon_name && mon_name[0]) mi = gfx_find_mon_by_name(mon_name);
    if (mi < 0 && mon_id) mi = gfx_find_mon_by_id(mon_id);
    if (mi < 0) {
        struct MonitorSpec ms;
        wb_memset(&ms, 0, sizeof(ms));
        wb_strncpy(ms.ms_Name, mon_name ? mon_name : "PicassoIV", 31);
        ms.ms_MonitorID = mon_id ? mon_id : PICASSOIV_MONITOR_ID;
        wb_strcpy(ms.ms_Chipset, "PICASSO96");
        wb_strcpy(ms.ms_HScanKHz, "31-95");
        wb_strcpy(ms.ms_VScanHz, "60-85");
        ms.ms_MaxDepth = 32;
        wb_strcpy(ms.ms_Aspect, "1:1");
        ms.ms_Flags = GFX_MF_VESA_NATIVE;
        mi = gfx_upsert_monitor(&ms);
    }
    if (mi < 0) return;
    gfx_mode_ent_t me;
    wb_memset(&me, 0, sizeof(me));
    me.id = id;
    if (name) wb_strncpy(me.name, name, DISPLAYNAMELEN - 1);
    me.w = w;
    me.h = h;
    me.max_depth = depth ? depth : 32;
    me.pixfmt = pixfmt ? pixfmt : gfx_default_pixfmt_for_depth(me.max_depth);
    me.emu_flags = emu_flags;
    me.prop_flags = gfx_calc_prop_flags(&g_monitors[mi], emu_flags) | DIPF_IS_FOREIGN;
    me.mon_idx = mi;
    gfx_upsert_mode(&me);
}

void InitBitMap(struct BitMap *bm, LONG depth, LONG width, LONG height) {
    if (!bm) return;
    bm->BytesPerRow = (UWORD)(((width + 15) / 16) * 2);
    bm->Rows = (UWORD)height;
    bm->Flags = 0;
    bm->Depth = (UBYTE)depth;
    bm->pad = 0;
}

void SetRGB4(struct ViewPort *vp, LONG n, ULONG r, ULONG g, ULONG b) {
    SetRGB32(vp, (ULONG)n, (r & 0xFU) * 0x11111111U, (g & 0xFU) * 0x11111111U, (b & 0xFU) * 0x11111111U);
}

LONG GetRGB4(const struct ColorMap *cm, LONG entry) {
    if (!cm || entry < 0 || entry >= cm->Count) return -1;
    ULONG c = cm->ColorTable[entry];
    return (LONG)((((c >> 20) & 0xFU) << 8) | (((c >> 12) & 0xFU) << 4) | ((c >> 4) & 0xFU));
}

void LoadRGB4(struct ViewPort *vp, const UWORD *colors, LONG count) {
    if (!vp || !colors) return;
    for (LONG i = 0; i < count; i++) {
        UWORD c = colors[i];
        SetRGB4(vp, i, (c >> 8) & 0xFU, (c >> 4) & 0xFU, c & 0xFU);
    }
}

void WriteChunkyPixels(struct RastPort *rp, ULONG xstart, ULONG ystart, ULONG xstop, ULONG ystop,
                       const UBYTE *array, LONG bytesperrow) {
    if (!rp || !rp->BitMap || !rp->BitMap->bm_ARGB || !array || bytesperrow <= 0) return;
    struct ColorMap *cm = rp->ColorMap ? rp->ColorMap : g_global_cm;
    LONG ox = rp->OriginX, oy = rp->OriginY;
    for (ULONG y = ystart; y <= ystop; y++) {
        LONG py = (LONG)y + oy;
        if (py < 0 || py >= (LONG)rp->BitMap->bm_Height) continue;
        const UBYTE *row = array + (y - ystart) * (ULONG)bytesperrow;
        for (ULONG x = xstart; x <= xstop; x++) {
            LONG px = (LONG)x + ox;
            if (px < 0 || px >= (LONG)rp->BitMap->bm_Width) continue;
            UBYTE pen = row[x - xstart];
            ULONG col = (cm && pen < cm->Count) ? cm->ColorTable[pen] : g_preset_os31[pen & 7U];
            put_px_clip(rp, px, py, col);
        }
    }
    gfx_invalidate_rect((LONG)xstart + ox, (LONG)ystart + oy,
                        (LONG)(xstop - xstart + 1), (LONG)(ystop - ystart + 1));
}

struct MonitorSpec *OpenMonitor(const char *monitorName, ULONG displayID) {
    gfx_ensure_di_seeded();
    int idx = -1;
    if (monitorName && monitorName[0]) {
        idx = gfx_find_mon_by_name(monitorName);
    }
    if (idx < 0 && displayID != 0 && displayID != INVALID_ID) {
        ULONG fam = displayID & 0xFFFFF000U;
        for (int i = 0; i < g_mode_cnt; i++) {
            if (g_modes[i].id == displayID) { idx = g_modes[i].mon_idx; break; }
        }
        if (idx < 0) idx = gfx_find_mon_by_id(fam);
    }
    return (idx >= 0 && idx < g_monitor_cnt) ? &g_monitors[idx] : NULL;
}

void CloseMonitor(struct MonitorSpec *monitorSpec) {
    (void)monitorSpec;
}

DisplayInfoHandle FindDisplayInfo(ULONG displayID) {
    gfx_ensure_di_seeded();
    if (displayID == INVALID_ID) return NULL;
    for (int i = 0; i < g_mode_cnt; i++) {
        if (g_modes[i].id == displayID) return (DisplayInfoHandle)&g_modes[i];
    }
    return NULL;
}

ULONG NextDisplayInfo(ULONG displayID) {
    gfx_ensure_di_seeded();
    if (g_mode_cnt <= 0) return INVALID_ID;
    if (displayID == INVALID_ID) return g_modes[0].id;
    for (int i = 0; i < g_mode_cnt; i++) {
        if (g_modes[i].id == displayID) {
            return (i + 1 < g_mode_cnt) ? g_modes[i + 1].id : INVALID_ID;
        }
    }
    return INVALID_ID;
}

ULONG GetDisplayInfoData(DisplayInfoHandle handle, UBYTE *buf, ULONG size, ULONG tagID, ULONG displayID) {
    gfx_ensure_di_seeded();
    if (!buf || size == 0) return 0;
    const gfx_mode_ent_t *me = (const gfx_mode_ent_t *)handle;
    if (!me) me = (const gfx_mode_ent_t *)FindDisplayInfo(displayID);
    if (!me) return 0;
    const struct MonitorSpec *ms = (me->mon_idx >= 0 && me->mon_idx < g_monitor_cnt) ? &g_monitors[me->mon_idx] : &g_monitors[0];

    if (tagID == DTAG_DISP) {
        struct DisplayInfo di;
        wb_memset(&di, 0, sizeof(di));
        di.Header.StructID = DTAG_DISP;
        di.Header.DisplayID = me->id;
        di.Header.Length = (ULONG)sizeof(di);
        di.NotAvailable = 0;
        di.PropertyFlags = me->prop_flags;
        di.Resolution.x = (WORD)((me->emu_flags & GFX_MF_ASPECT_4_3) ? 44 : 22);
        di.Resolution.y = (WORD)((me->emu_flags & GFX_MF_ASPECT_4_3) ? 52 : 22);
        di.PixelSpeed = (UWORD)((me->emu_flags & GFX_MF_VESA_NATIVE) ? 14 : 70);
        di.NumStdSprites = 8;
        di.PaletteRange = (UWORD)((me->max_depth <= 4) ? 16 : 256);
        di.SpriteResolution.x = di.Resolution.x;
        di.SpriteResolution.y = di.Resolution.y;
        if (me->emu_flags & GFX_MF_MONO_A2024) {
            di.RedBits = 2; di.GreenBits = 2; di.BlueBits = 2;
        } else if (me->max_depth <= 4 || wb_stricmp(ms->ms_Chipset, "ECS") == 0) {
            di.RedBits = 4; di.GreenBits = 4; di.BlueBits = 4;
        } else {
            di.RedBits = 8; di.GreenBits = 8; di.BlueBits = 8;
        }
        ULONG cp = size < (ULONG)sizeof(di) ? size : (ULONG)sizeof(di);
        wb_memcpy(buf, &di, cp);
        return cp;
    } else if (tagID == DTAG_DIMS) {
        struct DimensionInfo dm;
        wb_memset(&dm, 0, sizeof(dm));
        dm.Header.StructID = DTAG_DIMS;
        dm.Header.DisplayID = me->id;
        dm.Header.Length = (ULONG)sizeof(dm);
        dm.MaxDepth = (UWORD)me->max_depth;
        dm.MinRasterWidth = 160;
        dm.MinRasterHeight = 160;
        dm.MaxRasterWidth = (UWORD)GFX_MAX_W;
        dm.MaxRasterHeight = (UWORD)GFX_MAX_H;
        dm.Nominal.MinX = 0; dm.Nominal.MinY = 0;
        dm.Nominal.MaxX = (WORD)(me->w - 1); dm.Nominal.MaxY = (WORD)(me->h - 1);
        dm.TxtOScan = dm.Nominal;
        dm.StdOScan = dm.Nominal;
        dm.MaxOScan.MinX = 0; dm.MaxOScan.MinY = 0;
        dm.MaxOScan.MaxX = (WORD)(me->w + 31); dm.MaxOScan.MaxY = (WORD)(me->h + 23);
        dm.VideoOScan = dm.MaxOScan;
        ULONG cp = size < (ULONG)sizeof(dm) ? size : (ULONG)sizeof(dm);
        wb_memcpy(buf, &dm, cp);
        return cp;
    } else if (tagID == DTAG_MNTR) {
        struct MonitorInfo mi;
        wb_memset(&mi, 0, sizeof(mi));
        mi.Header.StructID = DTAG_MNTR;
        mi.Header.DisplayID = me->id;
        mi.Header.Length = (ULONG)sizeof(mi);
        mi.Mspc = (struct MonitorSpec *)ms;
        mi.ViewResolution.x = (WORD)((me->emu_flags & GFX_MF_ASPECT_4_3) ? 44 : 22);
        mi.ViewResolution.y = (WORD)((me->emu_flags & GFX_MF_ASPECT_4_3) ? 52 : 22);
        mi.TotalRows = (UWORD)me->h;
        mi.TotalColorClocks = (UWORD)(me->w / 2);
        mi.Compatibility = 1; /* MCOMPAT_MIXED */
        ULONG cp = size < (ULONG)sizeof(mi) ? size : (ULONG)sizeof(mi);
        wb_memcpy(buf, &mi, cp);
        return cp;
    } else if (tagID == DTAG_NAME) {
        struct NameInfo ni;
        wb_memset(&ni, 0, sizeof(ni));
        ni.Header.StructID = DTAG_NAME;
        ni.Header.DisplayID = me->id;
        ni.Header.Length = (ULONG)sizeof(ni);
        wb_strncpy((char *)ni.Name, me->name, DISPLAYNAMELEN - 1);
        ULONG cp = size < (ULONG)sizeof(ni) ? size : (ULONG)sizeof(ni);
        wb_memcpy(buf, &ni, cp);
        return cp;
    }
    return 0;
}

ULONG GetVPModeID(const struct ViewPort *vp) {
    gfx_ensure_di_seeded();
    if (!vp) return g_active_mode_id;
    if (vp->DWidth == (WORD)g_scr_w && vp->DHeight == (WORD)g_scr_h) return g_active_mode_id;
    for (int i = 0; i < g_mode_cnt; i++) {
        if ((WORD)g_modes[i].w == vp->DWidth && (WORD)g_modes[i].h == vp->DHeight) return g_modes[i].id;
    }
    return g_active_mode_id;
}

LONG ModeNotAvailable(ULONG modeID) {
    return (FindDisplayInfo(modeID) != NULL) ? 0L : 1L;
}

ULONG BestModeIDA(const struct TagItem *tags) {
    gfx_ensure_di_seeded();
    if (!tags) return g_active_mode_id;
    ULONG want_w = 0, want_h = 0, want_depth = 0, mon_id = 0;
    ULONG must_have = 0, must_not = 0;
    struct TagItem *p = (struct TagItem *)tags, *ti;
    while ((ti = NextTagItem(&p)) != NULL) {
        switch (ti->ti_Tag) {
            case BIDTAG_DesiredWidth:    want_w = (ULONG)ti->ti_Data; break;
            case BIDTAG_DesiredHeight:   want_h = (ULONG)ti->ti_Data; break;
            case BIDTAG_NominalWidth:    if (!want_w) want_w = (ULONG)ti->ti_Data; break;
            case BIDTAG_NominalHeight:   if (!want_h) want_h = (ULONG)ti->ti_Data; break;
            case BIDTAG_Depth:           want_depth = (ULONG)ti->ti_Data; break;
            case BIDTAG_MonitorID:       mon_id = (ULONG)ti->ti_Data; break;
            case BIDTAG_DIPFMustHave:    must_have = (ULONG)ti->ti_Data; break;
            case BIDTAG_DIPFMustNotHave: must_not = (ULONG)ti->ti_Data; break;
            default: break;
        }
    }
    if (!want_w) want_w = g_scr_w;
    if (!want_h) want_h = g_scr_h;

    ULONG best_id = INVALID_ID;
    ULONG best_score = 0xFFFFFFFFU;
    for (int i = 0; i < g_mode_cnt; i++) {
        const gfx_mode_ent_t *me = &g_modes[i];
        if ((me->prop_flags & must_have) != must_have) continue;
        if ((me->prop_flags & must_not) != 0) continue;
        if (want_depth && me->max_depth < want_depth) continue;
        if (mon_id) {
            ULONG mf = (me->mon_idx >= 0 && me->mon_idx < g_monitor_cnt) ? g_monitors[me->mon_idx].ms_MonitorID : 0U;
            if ((mf & 0xFFFFF000U) != (mon_id & 0xFFFFF000U)) continue;
        }
        ULONG dw = (me->w > want_w) ? (me->w - want_w) : (want_w - me->w);
        ULONG dh = (me->h > want_h) ? (me->h - want_h) : (want_h - me->h);
        ULONG score = dw + dh;
        if (score < best_score) { best_score = score; best_id = me->id; }
    }
    return (best_id != INVALID_ID) ? best_id : g_active_mode_id;
}

void LockLayerInfo(struct Layer_Info *li)   { if (li) li->Flags |= 0x0002; }
void UnlockLayerInfo(struct Layer_Info *li) { if (li) li->Flags &= ~0x0002; }

/* ==================== Region APIs ==================== */
struct Region *NewRegion(void) {
    return (struct Region *)wb_zalloc(sizeof(struct Region));
}

void ClearRegion(struct Region *region) {
    if (!region) return;
    struct RegionRectangle *rr = region->RegionRectangle;
    while (rr) {
        struct RegionRectangle *nx = rr->Next;
        wb_free(rr);
        rr = nx;
    }
    region->RegionRectangle = NULL;
    region->bounds.MinX = region->bounds.MinY = 0;
    region->bounds.MaxX = region->bounds.MaxY = 0;
}

void DisposeRegion(struct Region *region) {
    if (!region) return;
    ClearRegion(region);
    wb_free(region);
}

static void reg_recalc_bounds(struct Region *region) {
    struct RegionRectangle *rr = region->RegionRectangle;
    if (!rr) {
        region->bounds.MinX = region->bounds.MinY = 0;
        region->bounds.MaxX = region->bounds.MaxY = 0;
        return;
    }
    region->bounds = rr->bounds;
    for (rr = rr->Next; rr; rr = rr->Next) {
        if (rr->bounds.MinX < region->bounds.MinX) region->bounds.MinX = rr->bounds.MinX;
        if (rr->bounds.MinY < region->bounds.MinY) region->bounds.MinY = rr->bounds.MinY;
        if (rr->bounds.MaxX > region->bounds.MaxX) region->bounds.MaxX = rr->bounds.MaxX;
        if (rr->bounds.MaxY > region->bounds.MaxY) region->bounds.MaxY = rr->bounds.MaxY;
    }
}

BOOL OrRectRegion(struct Region *region, const struct Rectangle *rect) {
    if (!region || !rect || rect->MaxX < rect->MinX || rect->MaxY < rect->MinY) return FALSE;
    struct RegionRectangle *rr = (struct RegionRectangle *)wb_zalloc(sizeof(struct RegionRectangle));
    if (!rr) return FALSE;
    rr->bounds = *rect;
    rr->Next = region->RegionRectangle;
    if (region->RegionRectangle) region->RegionRectangle->Prev = rr;
    region->RegionRectangle = rr;
    reg_recalc_bounds(region);
    return TRUE;
}

BOOL AndRectRegion(struct Region *region, const struct Rectangle *rect) {
    if (!region || !rect) return FALSE;
    struct RegionRectangle *rr = region->RegionRectangle;
    struct RegionRectangle *out = NULL;
    while (rr) {
        struct RegionRectangle *nx = rr->Next;
        WORD x0 = rr->bounds.MinX > rect->MinX ? rr->bounds.MinX : rect->MinX;
        WORD y0 = rr->bounds.MinY > rect->MinY ? rr->bounds.MinY : rect->MinY;
        WORD x1 = rr->bounds.MaxX < rect->MaxX ? rr->bounds.MaxX : rect->MaxX;
        WORD y1 = rr->bounds.MaxY < rect->MaxY ? rr->bounds.MaxY : rect->MaxY;
        if (x1 >= x0 && y1 >= y0) {
            rr->bounds.MinX = x0; rr->bounds.MinY = y0;
            rr->bounds.MaxX = x1; rr->bounds.MaxY = y1;
            rr->Prev = NULL; rr->Next = out;
            if (out) out->Prev = rr;
            out = rr;
        } else {
            wb_free(rr);
        }
        rr = nx;
    }
    region->RegionRectangle = out;
    reg_recalc_bounds(region);
    return TRUE;
}

BOOL ClearRectRegion(struct Region *region, const struct Rectangle *rect) {
    if (!region || !rect) return FALSE;
    struct RegionRectangle *rr = region->RegionRectangle;
    struct RegionRectangle *out = NULL;
    while (rr) {
        struct RegionRectangle *nx = rr->Next;
        if (!rects_overlap(&rr->bounds, rect)) {
            rr->Prev = NULL; rr->Next = out;
            if (out) out->Prev = rr;
            out = rr;
        } else {
            struct Rectangle r = rr->bounds;
            wb_free(rr);
            if (rect->MinY > r.MinY) {
                struct RegionRectangle *c = (struct RegionRectangle *)wb_zalloc(sizeof(*c));
                if (c) { c->bounds.MinX = r.MinX; c->bounds.MinY = r.MinY; c->bounds.MaxX = r.MaxX; c->bounds.MaxY = (WORD)(rect->MinY - 1); c->Next = out; if (out) out->Prev = c; out = c; }
            }
            if (rect->MaxY < r.MaxY) {
                struct RegionRectangle *c = (struct RegionRectangle *)wb_zalloc(sizeof(*c));
                if (c) { c->bounds.MinX = r.MinX; c->bounds.MinY = (WORD)(rect->MaxY + 1); c->bounds.MaxX = r.MaxX; c->bounds.MaxY = r.MaxY; c->Next = out; if (out) out->Prev = c; out = c; }
            }
            WORD my0 = rect->MinY > r.MinY ? rect->MinY : r.MinY;
            WORD my1 = rect->MaxY < r.MaxY ? rect->MaxY : r.MaxY;
            if (rect->MinX > r.MinX) {
                struct RegionRectangle *c = (struct RegionRectangle *)wb_zalloc(sizeof(*c));
                if (c) { c->bounds.MinX = r.MinX; c->bounds.MinY = my0; c->bounds.MaxX = (WORD)(rect->MinX - 1); c->bounds.MaxY = my1; c->Next = out; if (out) out->Prev = c; out = c; }
            }
            if (rect->MaxX < r.MaxX) {
                struct RegionRectangle *c = (struct RegionRectangle *)wb_zalloc(sizeof(*c));
                if (c) { c->bounds.MinX = (WORD)(rect->MaxX + 1); c->bounds.MinY = my0; c->bounds.MaxX = r.MaxX; c->bounds.MaxY = my1; c->Next = out; if (out) out->Prev = c; out = c; }
            }
        }
        rr = nx;
    }
    region->RegionRectangle = out;
    reg_recalc_bounds(region);
    return TRUE;
}

/* ==================== OCS/ECS $00DFF000 Software Blitter Engine ==================== */
#ifndef PFS3_FREESTANDING
static inline uint16_t blt_r16(volatile const UBYTE *regs, uint32_t off) {
    return (uint16_t)(((uint16_t)regs[off] << 8) | (uint16_t)regs[off + 1U]);
}

static inline void blt_w16(volatile UBYTE *regs, uint32_t off, uint16_t val) {
    regs[off]      = (UBYTE)(val >> 8);
    regs[off + 1U] = (UBYTE)(val & 0xFFU);
}

static inline uint32_t blt_r32(volatile const UBYTE *regs, uint32_t off) {
    return ((uint32_t)blt_r16(regs, off) << 16) | (uint32_t)blt_r16(regs, off + 2U);
}

static inline void blt_w32(volatile UBYTE *regs, uint32_t off, uint32_t val) {
    blt_w16(regs, off,      (uint16_t)(val >> 16));
    blt_w16(regs, off + 2U, (uint16_t)(val & 0xFFFFU));
}

static inline uint16_t blt_mem_r16(uintptr_t ptr_base, uint32_t addr) {
#ifdef PFS3_FREESTANDING
    return *(volatile uint16_t *)(ptr_base + (uintptr_t)addr);
#else
    const UBYTE *p = (const UBYTE *)(ptr_base + (uintptr_t)addr);
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
#endif
}

static inline void blt_mem_w16(uintptr_t ptr_base, uint32_t addr, uint16_t val) {
#ifdef PFS3_FREESTANDING
    *(volatile uint16_t *)(ptr_base + (uintptr_t)addr) = val;
#else
    UBYTE *p = (UBYTE *)(ptr_base + (uintptr_t)addr);
    p[0] = (UBYTE)(val >> 8);
    p[1] = (UBYTE)(val & 0xFFU);
#endif
}

static inline uint16_t blt_eval_minterm(uint16_t a, uint16_t b, uint16_t c, uint32_t lf) {
    switch (lf) {
        case 0xCAU: return (uint16_t)((a & b) | ((uint16_t)(~a) & c));
        case 0xFCU: return (uint16_t)(a | b);
        case 0xF0U: return a;
        case 0xCCU: return b;
        case 0xAAU: return c;
        case 0x00U: return 0U;
        case 0xFFU: return 0xFFFFU;
        default: {
            uint16_t na = (uint16_t)(~a);
            uint16_t nb = (uint16_t)(~b);
            uint16_t nc = (uint16_t)(~c);
            uint16_t r = 0U;
            if (lf & 0x80U) r |= (uint16_t)(a & b & c);
            if (lf & 0x40U) r |= (uint16_t)(a & b & nc);
            if (lf & 0x20U) r |= (uint16_t)(a & nb & c);
            if (lf & 0x10U) r |= (uint16_t)(a & nb & nc);
            if (lf & 0x08U) r |= (uint16_t)(na & b & c);
            if (lf & 0x04U) r |= (uint16_t)(na & b & nc);
            if (lf & 0x02U) r |= (uint16_t)(na & nb & c);
            if (lf & 0x01U) r |= (uint16_t)(na & nb & nc);
            return r;
        }
    }
}

static BOOL g_blt_zero = TRUE;
BOOL gfx_hw_blt_zero_flag(void) { return g_blt_zero; }

int gfx_exec_hw_blitter_at(volatile UBYTE *regs, uintptr_t ptr_base) {
    if (!regs) return 0;
    uint16_t bltsize = blt_r16(regs, 0x58U);
    uint16_t bltsizh = blt_r16(regs, 0x5EU);
    if (bltsize == 0U && bltsizh == 0U) return 0;

    blt_w16(regs, 0x58U, 0U);
    blt_w16(regs, 0x5EU, 0U);

    uint32_t h, w;
    if (bltsize != 0U) {
        h = (uint32_t)((bltsize >> 6) & 0x3FFU);
        if (h == 0U) h = 1024U;
        w = (uint32_t)(bltsize & 0x3FU);
        if (w == 0U) w = 64U;
    } else {
        h = (uint32_t)(blt_r16(regs, 0x5CU) & 0x7FFFU);
        if (h == 0U) h = 32768U;
        w = (uint32_t)(bltsizh & 0x7FFU);
        if (w == 0U) w = 2048U;
    }
    if (h > 4096U || w > 512U) return 0;

    uint16_t bltcon0 = blt_r16(regs, 0x40U);
    uint16_t bltcon1 = blt_r16(regs, 0x42U);

    uint32_t ash  = (uint32_t)(bltcon0 >> 12);
    uint32_t usea = (bltcon0 & 0x0800U) != 0U;
    uint32_t useb = (bltcon0 & 0x0400U) != 0U;
    uint32_t usec = (bltcon0 & 0x0200U) != 0U;
    uint32_t used = (bltcon0 & 0x0100U) != 0U;
    uint32_t lf   = (uint32_t)(bltcon0 & 0x00FFU);

    uint32_t cpt = blt_r32(regs, 0x48U) & ~1U;
    uint32_t bpt = blt_r32(regs, 0x4CU) & ~1U;
    uint32_t apt = blt_r32(regs, 0x50U) & ~1U;
    uint32_t dpt = blt_r32(regs, 0x54U) & ~1U;

    int32_t cmod = (int32_t)(int16_t)(blt_r16(regs, 0x60U) & 0xFFFEU);
    int32_t bmod = (int32_t)(int16_t)(blt_r16(regs, 0x62U) & 0xFFFEU);
    int32_t amod = (int32_t)(int16_t)(blt_r16(regs, 0x64U) & 0xFFFEU);
    int32_t dmod = (int32_t)(int16_t)(blt_r16(regs, 0x66U) & 0xFFFEU);

    uint16_t cdat = blt_r16(regs, 0x70U);
    uint16_t bdat = blt_r16(regs, 0x72U);
    uint16_t adat = blt_r16(regs, 0x74U);

    /* Hardware Line Mode (BLTCON1 bit 0 = 1) */
    if (bltcon1 & 0x0001U) {
#ifdef PFS3_FREESTANDING
        if (cpt < 0x1000U || (cpt >= 0x00DFF000U && cpt < 0x01000000U)) return 0;
#endif
        int32_t err  = (int32_t)(int16_t)(apt & 0xFFFFU);
        uint32_t oct = (uint32_t)((bltcon1 >> 2) & 7U);
        BOOL sign    = (bltcon1 & 0x0040U) != 0U;
        BOOL sing    = (bltcon1 & 0x0002U) != 0U;
        uint32_t bsh = (uint32_t)(bltcon1 >> 12);
        uint32_t px  = ash;
        uint32_t cur_c = cpt;
        uint16_t pat_idx = (uint16_t)bsh;
        uint32_t all_zero = 1U;
        /* Octant decode: bit2=SUD, bit1=SUL, bit0=AUL */
        int32_t dx_major = (oct & 4U) ? ((oct & 1U) ? -1 : 1) : ((oct & 2U) ? -1 : 1);
        int32_t dy_major = (oct & 4U) ? ((oct & 2U) ? -cmod : cmod) : ((oct & 1U) ? -cmod : cmod);
        BOOL swap_xy = (oct & 4U) == 0U;
        BOOL drew_row = FALSE;

        for (uint32_t i = 0; i < h; i++) {
            uint16_t bbit = (uint16_t)((bdat >> (pat_idx & 15U)) & 1U);
            if (!sing || !drew_row) {
                uint16_t oldw = blt_mem_r16(ptr_base, cur_c);
                uint16_t a_m  = (uint16_t)((adat & 0x8000U) >> px);
                if (!a_m) a_m = (uint16_t)(0x8000U >> px);
                uint16_t b_m  = bbit ? 0xFFFFU : 0x0000U;
                uint16_t neww = blt_eval_minterm(a_m, b_m, oldw, lf);
                if (neww != 0U) all_zero = 0U;
                blt_mem_w16(ptr_base, cur_c, neww);
                drew_row = TRUE;
            }
            pat_idx = (uint16_t)((pat_idx + 1U) & 15U);

            /* Advance major axis */
            if (!swap_xy) {
                if (dx_major > 0) { px++; if (px >= 16U) { px = 0U; cur_c += 2U; } }
                else { if (px == 0U) { px = 15U; cur_c -= 2U; } else px--; }
            } else {
                cur_c = (uint32_t)((int32_t)cur_c + dy_major);
                drew_row = FALSE;
            }
            /* Error term & minor axis */
            if (sign) {
                err += bmod;
            } else {
                err += amod;
                if (!swap_xy) {
                    cur_c = (uint32_t)((int32_t)cur_c + dy_major);
                    drew_row = FALSE;
                } else {
                    if (dx_major > 0) { px++; if (px >= 16U) { px = 0U; cur_c += 2U; } }
                    else { if (px == 0U) { px = 15U; cur_c -= 2U; } else px--; }
                }
            }
            sign = (err < 0);
        }
        blt_w32(regs, 0x48U, cur_c);
        blt_w32(regs, 0x54U, cur_c);
        g_blt_zero = (all_zero != 0U) ? TRUE : FALSE;
        return 1;
    }

    uint32_t bsh  = (uint32_t)(bltcon1 >> 12);
    uint32_t desc = (bltcon1 & 0x0002U) != 0U;
    BOOL ife = (bltcon1 & 0x0008U) != 0U;
    BOOL efe = (bltcon1 & 0x0010U) != 0U;
    BOOL do_fill = (desc != 0U) && (ife || efe);
    uint32_t fci = (bltcon1 & 0x0004U) != 0U ? 1U : 0U;

    uint16_t fwmask = blt_r16(regs, 0x44U);
    uint16_t lwmask = blt_r16(regs, 0x46U);

#ifdef PFS3_FREESTANDING
    if (usea && apt < 0x1000U) return 0;
    if (useb && bpt < 0x1000U) return 0;
    if (usec && cpt < 0x1000U) return 0;
    if (used) {
        if (dpt < 0x1000U) return 0;
        if (dpt >= 0x00DFF000U && dpt < 0x01000000U) return 0;
    }
#endif

    int32_t step = desc ? -2 : 2;
    int32_t c_line_mod = desc ? -cmod : cmod;
    int32_t b_line_mod = desc ? -bmod : bmod;
    int32_t a_line_mod = desc ? -amod : amod;
    int32_t d_line_mod = desc ? -dmod : dmod;

    uint16_t a_prev = 0U;
    uint16_t b_prev = 0U;
    uint32_t all_zero = 1U;

    for (uint32_t y = 0; y < h; y++) {
        uint32_t fill_carry = fci;
        for (uint32_t x = 0; x < w; x++) {
            uint16_t a_raw;
            if (usea) {
                a_raw = blt_mem_r16(ptr_base, apt);
                apt += (uint32_t)step;
            } else {
                a_raw = adat;
            }
            if (x == 0U)     a_raw &= fwmask;
            if (x == w - 1U) a_raw &= lwmask;

            uint16_t a_sh;
            if (ash == 0U) {
                a_sh = a_raw;
            } else if (!desc) {
                a_sh = (uint16_t)(((uint32_t)a_prev << (16U - ash)) | ((uint32_t)a_raw >> ash));
            } else {
                a_sh = (uint16_t)(((uint32_t)a_raw << ash) | ((uint32_t)a_prev >> (16U - ash)));
            }
            a_prev = a_raw;

            uint16_t b_raw;
            if (useb) {
                b_raw = blt_mem_r16(ptr_base, bpt);
                bpt += (uint32_t)step;
            } else {
                b_raw = bdat;
            }

            uint16_t b_sh;
            if (bsh == 0U) {
                b_sh = b_raw;
            } else if (!desc) {
                b_sh = (uint16_t)(((uint32_t)b_prev << (16U - bsh)) | ((uint32_t)b_raw >> bsh));
            } else {
                b_sh = (uint16_t)(((uint32_t)b_raw << bsh) | ((uint32_t)b_prev >> (16U - bsh)));
            }
            b_prev = b_raw;

            uint16_t c_raw;
            if (usec) {
                c_raw = blt_mem_r16(ptr_base, cpt);
                cpt += (uint32_t)step;
            } else {
                c_raw = cdat;
            }

            uint16_t res = blt_eval_minterm(a_sh, b_sh, c_raw, lf);
            if (do_fill) {
                uint16_t fout = 0U;
                for (uint32_t bi = 0; bi < 16U; bi++) {
                    uint32_t bit = (uint32_t)((res >> bi) & 1U);
                    uint32_t out_b = ife ? (fill_carry | bit) : (fill_carry ^ bit);
                    if (bit) fill_carry ^= 1U;
                    if (out_b) fout |= (uint16_t)(1U << bi);
                }
                res = fout;
            }
            if (res != 0U) all_zero = 0U;
            if (used) {
                blt_mem_w16(ptr_base, dpt, res);
                dpt += (uint32_t)step;
            }
        }
        if (usea) apt += (uint32_t)a_line_mod;
        if (useb) bpt += (uint32_t)b_line_mod;
        if (usec) cpt += (uint32_t)c_line_mod;
        if (used) dpt += (uint32_t)d_line_mod;
    }

    if (usea) blt_w32(regs, 0x50U, apt);
    if (useb) blt_w32(regs, 0x4CU, bpt);
    if (usec) blt_w32(regs, 0x48U, cpt);
    if (used) blt_w32(regs, 0x54U, dpt);
    g_blt_zero = (all_zero != 0U) ? TRUE : FALSE;
    return 1;
}
#else
BOOL gfx_hw_blt_zero_flag(void) {
    return ((*(volatile UWORD *)(uintptr_t)0x00DFF002U) & 0x2000U) != 0U;
}
int gfx_exec_hw_blitter_at(volatile UBYTE *regs, uintptr_t ptr_base) {
    (void)ptr_base;
    if (!regs) return 0;
    /* Host HLE Blitter executes synchronously on BLTSIZE/BLTSIZH write; sync via DMACONR read */
    (void)*(volatile UWORD *)(uintptr_t)0x00DFF002U;
    return 1;
}
#endif

void gfx_flush_hw_blitter(void) {
#ifdef PFS3_FREESTANDING
    (void)gfx_exec_hw_blitter_at((volatile UBYTE *)(uintptr_t)0x00DFF000U, 0U);
#endif
}

void WaitBlit(void) { gfx_flush_hw_blitter(); }
void OwnBlitter(void) { gfx_flush_hw_blitter(); }
void DisownBlitter(void) { gfx_flush_hw_blitter(); }
void WaitTOF(void) {
#ifdef PFS3_FREESTANDING
    gfx_wait_vblank();
#endif
}

void BltClear(APTR memBlock, ULONG byteCount, ULONG flags) {
    gfx_flush_hw_blitter();
    if (!memBlock || byteCount == 0) return;
    ULONG total = byteCount;
    if (flags & 4U) { /* rows in high 16 bits, bytes-per-row in low 16 bits */
        ULONG rows = (byteCount >> 16) & 0xFFFFU;
        ULONG bpr  = byteCount & 0xFFFFU;
        total = rows * bpr;
        if (total == 0) return;
    }
    if (flags & 2U) { /* 16-bit pattern in high 16 bits */
        UWORD pat = (UWORD)(flags >> 16);
        UWORD *wp = (UWORD *)memBlock;
        ULONG nw = total / 2U;
        for (ULONG i = 0; i < nw; i++) wp[i] = pat;
    } else {
        wb_memset(memBlock, 0, total);
    }
}

void BltTemplate(const UBYTE *src, LONG srcX, LONG srcMod, struct RastPort *rp,
                 LONG dstX, LONG dstY, LONG sizeX, LONG sizeY) {
    gfx_flush_hw_blitter();
    if (!src || !rp || !rp->BitMap || sizeX <= 0 || sizeY <= 0) return;
    BOOL inv = (rp->DrawMode & INVERSVID) != 0;
    BOOL comp = (rp->DrawMode & COMPLEMENT) != 0;
    BOOL jam2 = ((rp->DrawMode & 3U) == JAM2);
    BOOL dst_rtg = bm_is_rtg(rp->BitMap);
    ULONG fg = active_fg(rp);
    ULONG bg = gfx_pen_to_argb(rp, rp->BgPen);
    LONG ox = rp->OriginX, oy = rp->OriginY;
    for (LONG y = 0; y < sizeY; y++) {
        const UBYTE *row = src + y * srcMod;
        LONG dy = dstY + y + oy;
        for (LONG x = 0; x < sizeX; x++) {
            LONG sx = srcX + x;
            LONG dx = dstX + x + ox;
            BOOL bit = ((row[sx >> 3] & (0x80U >> (sx & 7))) != 0) ^ inv;
            if (dst_rtg) {
                if (comp) {
                    if (bit) put_px_clip(rp, dx, dy, fg);
                } else if (bit) {
                    put_px_clip(rp, dx, dy, fg);
                } else if (jam2) {
                    put_px_clip(rp, dx, dy, bg);
                }
            } else {
                if (comp) {
                    if (bit) bm_planar_write_pen(rp->BitMap, dx, dy, rp->FgPen, COMPLEMENT);
                } else if (bit) {
                    bm_planar_write_pen(rp->BitMap, dx, dy, rp->FgPen, JAM1);
                } else if (jam2) {
                    bm_planar_write_pen(rp->BitMap, dx, dy, rp->BgPen, JAM1);
                }
            }
        }
    }
    if (dst_rtg) gfx_invalidate_rect(dstX + ox, dstY + oy, sizeX, sizeY);
}

void BltPattern(struct RastPort *rp, const UBYTE *mask, LONG xMin, LONG yMin,
                LONG xMax, LONG yMax, ULONG maskBPR) {
    gfx_flush_hw_blitter();
    if (!rp || xMax < xMin || yMax < yMin) return;
    const UWORD *ptrn = rp->AreaPtrn;
    LONG ph = (ptrn && rp->AreaPtSz >= 0) ? (1L << (rp->AreaPtSz & 7)) : 0;
    if (!mask && !ptrn) { RectFill(rp, xMin, yMin, xMax, yMax); return; }
    BOOL dst_rtg = (rp->BitMap && bm_is_rtg(rp->BitMap)) ? TRUE : FALSE;
    ULONG fg = active_fg(rp);
    ULONG bg = gfx_pen_to_argb(rp, rp->BgPen);
    BOOL jam2 = ((rp->DrawMode & 3U) == JAM2);
    BOOL inv = (rp->DrawMode & INVERSVID) != 0;
    LONG ox = rp->OriginX, oy = rp->OriginY;
    for (LONG y = yMin; y <= yMax; y++) {
        const UBYTE *mrow = mask ? (mask + (ULONG)(y - yMin) * maskBPR) : NULL;
        UWORD pword = (ptrn && ph > 0) ? ptrn[(ULONG)(y & (ph - 1))] : 0xFFFFU;
        for (LONG x = xMin; x <= xMax; x++) {
            LONG sx = x - xMin;
            if (mrow && (mrow[sx >> 3] & (0x80U >> (sx & 7))) == 0) continue;
            BOOL pbit = ((pword & (0x8000U >> (x & 15))) != 0) ^ inv;
            if (dst_rtg) {
                if (pbit) put_px_clip(rp, x + ox, y + oy, fg);
                else if (jam2) put_px_clip(rp, x + ox, y + oy, bg);
            } else {
                if (pbit) WritePixel(rp, x, y);
                else if (jam2) bm_planar_write_pen(rp->BitMap, x + ox, y + oy, rp->BgPen, JAM1);
            }
        }
    }
    if (dst_rtg) gfx_invalidate_rect(xMin + ox, yMin + oy, xMax - xMin + 1, yMax - yMin + 1);
}

void PolyDraw(struct RastPort *rp, LONG count, const WORD *polyTable) {
    if (!rp || !polyTable || count <= 0) return;
    for (LONG i = 0; i < count; i++) {
        Draw(rp, polyTable[i * 2], polyTable[i * 2 + 1]);
    }
}

UBYTE *AllocRaster(ULONG width, ULONG height) {
    ULONG bpr = ((width + 15U) / 16U) * 2U;
    ULONG sz = bpr * height;
    return sz ? (UBYTE *)wb_zalloc(sz) : NULL;
}

void FreeRaster(UBYTE *p, ULONG width, ULONG height) {
    (void)width; (void)height;
    if (p) wb_free(p);
}

LONG ReadPixelLine8(struct RastPort *rp, ULONG xstart, ULONG ystart, ULONG width, UBYTE *array, struct RastPort *tempRP) {
    (void)tempRP;
    if (!rp || !array) return 0;
    for (ULONG x = 0; x < width; x++) array[x] = (UBYTE)ReadPixel(rp, (LONG)(xstart + x), (LONG)ystart);
    return (LONG)width;
}

LONG WritePixelLine8(struct RastPort *rp, ULONG xstart, ULONG ystart, ULONG width, UBYTE *array, struct RastPort *tempRP) {
    (void)tempRP;
    if (!rp || !array) return 0;
    WriteChunkyPixels(rp, xstart, ystart, xstart + width - 1U, ystart, array, width);
    return (LONG)width;
}

LONG ReadPixelArray8(struct RastPort *rp, ULONG xstart, ULONG ystart, ULONG xstop, ULONG ystop, UBYTE *array, struct RastPort *tempRP) {
    (void)tempRP;
    if (!rp || !array || xstop < xstart || ystop < ystart) return 0;
    ULONG w = xstop - xstart + 1U;
    LONG tot = 0;
    for (ULONG y = ystart; y <= ystop; y++) {
        tot += ReadPixelLine8(rp, xstart, y, w, array + (y - ystart) * w, tempRP);
    }
    return tot;
}

LONG WritePixelArray8(struct RastPort *rp, ULONG xstart, ULONG ystart, ULONG xstop, ULONG ystop, UBYTE *array, struct RastPort *tempRP) {
    (void)tempRP;
    if (!rp || !array || xstop < xstart || ystop < ystart) return 0;
    WriteChunkyPixels(rp, xstart, ystart, xstop, ystop, array, xstop - xstart + 1U);
    return (LONG)((xstop - xstart + 1U) * (ystop - ystart + 1U));
}

ULONG GetOutlinePen(const struct RastPort *rp) { return rp ? (ULONG)rp->AOlPen : 0U; }

void ClearEOL(struct RastPort *rp) {
    if (!rp || !rp->BitMap) return;
    LONG h = (LONG)(rp->TxHeight ? rp->TxHeight : 8);
    LONG y0 = (LONG)rp->cp_y - (LONG)(rp->TxBaseline ? rp->TxBaseline : 6);
    LONG x1 = (LONG)rp->BitMap->bm_Width - 1;
    if (x1 >= rp->cp_x) {
        gfx_fill_rect_argb(rp, rp->cp_x, y0, x1 - rp->cp_x + 1, h, gfx_pen_to_argb(rp, rp->BgPen));
    }
}

void ClearScreen(struct RastPort *rp) {
    if (!rp) return;
    SetRast(rp, rp->BgPen);
    rp->cp_x = 0; rp->cp_y = 0;
}

void InitArea(struct AreaInfo *ai, APTR vectorBuffer, LONG maxVectors) {
    (void)vectorBuffer; (void)maxVectors;
    if (ai) wb_memset(ai, 0, sizeof(*ai));
    g_area_fallback.count = 0;
}

void WaitBOVP(struct ViewPort *vp) { (void)vp; gfx_present(); }
void LockLayerRom(struct Layer *l) { if (l) l->Locked = TRUE; }
void UnlockLayerRom(struct Layer *l) { if (l) l->Locked = FALSE; }

void SetRGB4CM(struct ColorMap *cm, LONG index, ULONG r, ULONG g, ULONG b) {
    if (!cm || !cm->ColorTable || index < 0 || index >= cm->Count) return;
    ULONG rr = (r & 0xFU) * 0x11U;
    ULONG gg = (g & 0xFU) * 0x11U;
    ULONG bb = (b & 0xFU) * 0x11U;
    cm->ColorTable[index] = 0xFF000000U | (rr << 16) | (gg << 8) | bb;
}

void ScrollLayer(LONG dummy, struct Layer *l, LONG dx, LONG dy) {
    (void)dummy;
    if (!l || !l->rp) return;
    ScrollRaster(l->rp, dx, dy, l->bounds.MinX, l->bounds.MinY, l->bounds.MaxX, l->bounds.MaxY);
}

/* ==================== Remaining NDK 3.2R4 layers.library LVOs ==================== */

void InitLayers(struct Layer_Info *li) {
    if (!li) return;
    wb_memset(li, 0, sizeof(*li));
}

void SwapBitsRastPortClipRect(struct RastPort *rp, APTR cr) {
    (void)rp; (void)cr;
}

LONG FattenLayerInfo(struct Layer_Info *li) {
    if (!li) return FALSE;
    li->Flags |= 0x0004;
    return TRUE;
}

void ThinLayerInfo(struct Layer_Info *li) {
    if (li) li->Flags &= ~0x0004;
}

LONG MoveLayerInFrontOf(struct Layer *layer_to_move, struct Layer *other_layer) {
    if (!layer_to_move || !layer_to_move->LayerInfo) return FALSE;
    struct Layer_Info *li = layer_to_move->LayerInfo;
    if (layer_to_move == other_layer) return TRUE;
    /* Unlink layer_to_move */
    struct Layer **pp = &li->top_layer;
    while (*pp) {
        if (*pp == layer_to_move) { *pp = layer_to_move->back; break; }
        pp = &(*pp)->back;
    }
    if (!other_layer) {
        /* Move to back */
        struct Layer **tail = &li->top_layer;
        while (*tail) tail = &(*tail)->back;
        layer_to_move->back = NULL;
        layer_to_move->front = NULL;
        *tail = layer_to_move;
    } else {
        /* Insert immediately in front of other_layer */
        pp = &li->top_layer;
        while (*pp && *pp != other_layer) pp = &(*pp)->back;
        layer_to_move->back = *pp;
        *pp = layer_to_move;
    }
    Layer_RebuildClipRects(li);
    return TRUE;
}

extern ULONG CallHookPkt(struct Hook *hook, APTR object, APTR paramPacket);

struct Layer *CreateUpfrontHookLayer(struct Layer_Info *li, struct BitMap *bm,
                                     LONG x0, LONG y0, LONG x1, LONG y1,
                                     LONG flags, struct Hook *hook, struct BitMap *bm2) {
    struct Layer *l = create_layer_common(li, bm, x0, y0, x1, y1, flags, TRUE);
    (void)bm2;
    if (l) l->BackFill = hook;
    return l;
}

struct Layer *CreateBehindHookLayer(struct Layer_Info *li, struct BitMap *bm,
                                    LONG x0, LONG y0, LONG x1, LONG y1,
                                    LONG flags, struct Hook *hook, struct BitMap *bm2) {
    struct Layer *l = create_layer_common(li, bm, x0, y0, x1, y1, flags, FALSE);
    (void)bm2;
    if (l) l->BackFill = hook;
    return l;
}

struct Hook *InstallLayerHook(struct Layer *layer, struct Hook *hook) {
    if (!layer) return NULL;
    struct Hook *old = layer->BackFill;
    layer->BackFill = hook;
    return old;
}

struct Hook *InstallLayerInfoHook(struct Layer_Info *li, struct Hook *hook) {
    if (!li) return NULL;
    struct Hook *old = (struct Hook *)li->BlankHook;
    li->BlankHook = hook;
    return old;
}

void SortLayerCR(struct Layer *layer, LONG dx, LONG dy) {
    if (!layer || !layer->ClipRect || !layer->ClipRect->Next) return;
    int swapped;
    do {
        swapped = 0;
        struct ClipRect **pp = &layer->ClipRect;
        while (*pp && (*pp)->Next) {
            struct ClipRect *a = *pp;
            struct ClipRect *b = a->Next;
            int out_of_order = 0;
            if (dy > 0) {
                if (a->bounds.MinY < b->bounds.MinY || (a->bounds.MinY == b->bounds.MinY && dx > 0 && a->bounds.MinX < b->bounds.MinX)) out_of_order = 1;
            } else if (dy < 0) {
                if (a->bounds.MinY > b->bounds.MinY || (a->bounds.MinY == b->bounds.MinY && dx < 0 && a->bounds.MinX > b->bounds.MinX)) out_of_order = 1;
            } else if (dx > 0 && a->bounds.MinX < b->bounds.MinX) out_of_order = 1;
            else if (dx < 0 && a->bounds.MinX > b->bounds.MinX) out_of_order = 1;
            if (out_of_order) {
                a->Next = b->Next;
                b->Next = a;
                b->prev = a->prev;
                a->prev = b;
                if (a->Next) a->Next->prev = a;
                *pp = b;
                swapped = 1;
            }
            pp = &(*pp)->Next;
        }
    } while (swapped);
}

void DoHookClipRects(struct Hook *hook, struct RastPort *rp, const struct Rectangle *rect) {
    if (!hook || !rp) return;
    struct Rectangle bounds;
    if (rect) bounds = *rect;
    else {
        bounds.MinX = 0; bounds.MinY = 0;
        bounds.MaxX = rp->BitMap ? (WORD)(rp->BitMap->bm_Width - 1) : 0;
        bounds.MaxY = rp->BitMap ? (WORD)(rp->BitMap->bm_Height - 1) : 0;
    }
    struct {
        struct Layer *layer;
        struct Rectangle bounds;
        LONG offx;
        LONG offy;
    } msg;
    msg.layer = rp->Layer;
    msg.bounds = bounds;
    msg.offx = bounds.MinX;
    msg.offy = bounds.MinY;
    CallHookPkt(hook, rp, &msg);
}

BOOL LayerOccluded(const struct Layer *layer) {
    if (!layer || !layer->LayerInfo) return FALSE;
    for (struct Layer *f = layer->LayerInfo->top_layer; f && f != layer; f = f->back) {
        if (f->Flags & LAYERHIDDEN) continue;
        if (f->bounds.MinX <= layer->bounds.MaxX && f->bounds.MaxX >= layer->bounds.MinX &&
            f->bounds.MinY <= layer->bounds.MaxY && f->bounds.MaxY >= layer->bounds.MinY) {
            return TRUE;
        }
    }
    return FALSE;
}

BOOL HideLayer(struct Layer *layer) {
    if (!layer) return FALSE;
    layer->Flags |= LAYERHIDDEN;
    if (layer->LayerInfo) Layer_RebuildClipRects(layer->LayerInfo);
    return TRUE;
}

BOOL ShowLayer(struct Layer *layer, struct Layer *in_front_of) {
    if (!layer) return FALSE;
    layer->Flags &= ~LAYERHIDDEN;
    if (in_front_of) MoveLayerInFrontOf(layer, in_front_of);
    else if (layer->LayerInfo) Layer_RebuildClipRects(layer->LayerInfo);
    return TRUE;
}

BOOL SetLayerInfoBounds(struct Layer_Info *li, const struct Rectangle *bounds) {
    if (!li || !bounds) return FALSE;
    if (bounds->MaxX >= bounds->MinX && bounds->MaxY >= bounds->MinY) {
        li->ScreenW = (WORD)(bounds->MaxX - bounds->MinX + 1);
        li->ScreenH = (WORD)(bounds->MaxY - bounds->MinY + 1);
    }
    return TRUE;
}

#ifdef __m68k__
_Static_assert(offsetof(struct Layer, LayerInfo) == 68, "NDK Layer.LayerInfo");
_Static_assert(offsetof(struct Layer, BackFill) == 118, "NDK Layer.BackFill");
_Static_assert(offsetof(struct Layer, ClipRegion) == 126, "NDK Layer.ClipRegion");
_Static_assert(offsetof(struct Layer, DamageList) == 156, "NDK Layer.DamageList");
#endif

